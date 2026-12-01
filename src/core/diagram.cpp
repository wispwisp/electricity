// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/diagram.h"

#include "core/project.h"

#include <QHash>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

const DeviceVariant *variantOf(const Project &project, const PlacedDevice &device)
{
    const DeviceType *type = project.catalog().deviceType(device.type);
    return type ? type->variant(device.poles) : nullptr;
}

// Trace rule 1: the nets, by union-find over conductor keys. A net is known by its root's index.
class Nets
{
public:
    explicit Nets(const Project &project)
    {
        for (const QString &terminal : project.terminalIds()) {
            const QString key = conductorKey(terminal);
            if (!m_index.contains(key)) {
                m_index.insert(key, static_cast<int>(m_parent.size()));
                m_parent.append(static_cast<int>(m_parent.size()));
            }
        }
        for (const Wire &w : project.wires())
            join(w.from, w.to);
        for (const Busbar &b : project.busbars()) {
            const QStringList terminals = project.busbarTerminals(b);
            for (qsizetype i = 1; i < terminals.size(); ++i)
                join(terminals.first(), terminals.at(i));
        }
        for (const PlacedDevice &d : project.devices()) {
            if (const DeviceVariant *variant = variantOf(project, d)) {
                for (const ContactSpec &c : variant->links)
                    join(terminalId(d.id, c.top), terminalId(d.id, c.bottom));
            }
        }
    }

    // -1 for an unknown terminal
    [[nodiscard]] int of(const QString &terminal) const
    {
        int i = m_index.value(conductorKey(terminal), -1);
        while (i >= 0 && m_parent[i] != i)
            i = m_parent[i];
        return i;
    }

private:
    // All holes of a bar are one conductor, as in the simulation.
    static QString conductorKey(const QString &terminal)
    {
        const QString object = terminalObject(terminal);
        return object == u"nbar" || object == u"pebar" ? object : terminal;
    }

    void join(const QString &a, const QString &b)
    {
        const int rootA = of(a);
        const int rootB = of(b);
        if (rootA >= 0 && rootB >= 0)
            m_parent[rootA] = rootB;
    }

    QHash<QString, int> m_index;
    QList<int> m_parent;
};

// Trace rule 2: the nets holding a supply, bar or device terminal with role N.
QSet<int> anchoredNets(const Project &project, const Nets &nets)
{
    QSet<int> anchored;
    for (const QString &terminal : project.terminalIds()) {
        if (!project.load(terminalObject(terminal))
            && project.terminalRole(terminal) == Conductor::N)
            anchored.insert(nets.of(terminal));
    }
    return anchored;
}

// The N-anchored nets that hold the supply's N or the N bar, not only a device's N terminal.
QSet<int> neutralNets(const Project &project, const Nets &nets)
{
    QSet<int> neutral;
    for (const QString &terminal : project.terminalIds()) {
        const QString object = terminalObject(terminal);
        if (!project.load(object) && !project.device(object)
            && project.terminalRole(terminal) == Conductor::N)
            neutral.insert(nets.of(terminal));
    }
    return neutral;
}

// The nets holding a terminal with role PE: the supply's, the PE bar, a load's.
QSet<int> earthedNets(const Project &project, const Nets &nets)
{
    QSet<int> earthed;
    for (const QString &terminal : project.terminalIds()) {
        if (project.terminalRole(terminal) == Conductor::PE)
            earthed.insert(nets.of(terminal));
    }
    return earthed;
}

std::complex<double> complexPower(const PlacedLoad &load)
{
    const double tanPhi = std::sqrt(1 - load.powerFactor * load.powerFactor) / load.powerFactor;
    return { static_cast<double>(load.power), load.power * tanPhi };
}

class Trace
{
public:
    explicit Trace(const Project &project)
        : m_project(project)
        , m_nets(project)
        , m_anchored(anchoredNets(project, m_nets))
        , m_neutral(neutralNets(project, m_nets))
        , m_earthed(earthedNets(project, m_nets))
    {
    }

    Diagram run()
    {
        m_diagram.nodes.append(DiagramNode{});
        addFeed();
        const int supplyNet = m_nets.of(u"supply:L"_s);
        m_output.append(supplyNet);
        // The supply's L joined to N: the diagram is the supply alone.
        if (m_anchored.contains(supplyNet)) {
            warnNeutral(supplyNet, {});
            return m_diagram;
        }
        m_feeder.insert(supplyNet, 0);
        warnEarth(supplyNet, 0);
        tracePhase(supplyNet);
        feedLoads();
        warnNoFeed();
        addLines(0);
        // A warning's line is known only once the lines are made.
        for (const auto &[warning, node] : m_warnedLines) {
            const int line = m_diagram.nodes[node].line;
            m_diagram.warnings[warning].line = line;
            if (line >= 0)
                m_diagram.lines[line].marked = true;
        }
        checkNeutral();
        for (const DiagramLine &l : m_diagram.lines)
            m_diagram.power += l.power;
        m_diagram.current = std::abs(m_totalPower) / m_project.supplySettings().voltage;
        return m_diagram;
    }

private:
    void addFeed()
    {
        const QString supplyL = u"supply:L"_s;
        const auto feed = std::ranges::find_if(m_project.wires(), [&supplyL](const Wire &w) {
            return w.from == supplyL || w.to == supplyL;
        });
        if (feed == m_project.wires().end())
            return;
        m_diagram.feedSection = feed->section;
        m_diagram.feedMaterial = feed->material;
    }

    [[nodiscard]] QList<PlacedDevice> devicesInOrder() const
    {
        QList<PlacedDevice> devices = m_project.devices();
        std::ranges::sort(devices, [](const PlacedDevice &a, const PlacedDevice &b) {
            return std::tie(a.row, a.module) < std::tie(b.row, b.module);
        });
        return devices;
    }

    // Trace rule 3, breadth-first from the supply's net.
    void tracePhase(int supplyNet)
    {
        const QList<PlacedDevice> devices = devicesInOrder();
        QList<int> queue{ supplyNet };
        for (qsizetype next = 0; next < queue.size(); ++next) {
            const int net = queue[next];
            for (const PlacedDevice &d : devices) {
                if (nodeOf(m_diagram, d.id) >= 0)
                    continue;
                const DeviceVariant *variant = variantOf(m_project, d);
                if (!variant)
                    continue;
                for (qsizetype i = 0; i < variant->contacts.size(); ++i) {
                    const ContactSpec &c = variant->contacts[i];
                    const int top = m_nets.of(terminalId(d.id, c.top));
                    const int bottom = m_nets.of(terminalId(d.id, c.bottom));
                    if (top != net && bottom != net)
                        continue;
                    m_lPole.insert(d.id, static_cast<int>(i));
                    if (feed(d.id, net, top == net ? bottom : top))
                        queue.append(m_output.last());
                    break;
                }
            }
        }
    }

    // Adds the device's node under the input's feeder; whether its output is to be searched.
    bool feed(const QString &deviceId, int input, int output)
    {
        const int node = static_cast<int>(m_diagram.nodes.size());
        m_diagram.nodes.append(DiagramNode{ deviceId, {}, -1, false });
        m_diagram.nodes[m_feeder.value(input)].children.append(node);
        if (output == input) {
            warn(DiagramWarning::Kind::Bypassed, { deviceId });
            m_diagram.nodes[node].marked = true;
            m_output.append(-1);
            return false;
        }
        if (m_feeder.contains(output)) {
            const int other = m_feeder.value(output);
            if (holdsLoadL(output)) {
                warn(DiagramWarning::Kind::TwoFeeds, { m_diagram.nodes[other].device, deviceId },
                     other);
                m_diagram.nodes[other].marked = true;
            } else {
                warn(DiagramWarning::Kind::Loop, { deviceId });
            }
            m_diagram.nodes[node].marked = true;
            m_output.append(-1);
            return false;
        }
        m_feeder.insert(output, node);
        m_output.append(output);
        warnEarth(output, node);
        // An output joined to N is reached, but the phase goes no further.
        if (m_anchored.contains(output)) {
            warnNeutral(output, deviceId);
            m_diagram.nodes[node].marked = true;
            return false;
        }
        return true;
    }

    // An N-anchored net the device's output (the supply's L for "") is in: joined to N if the net
    // holds the supply's N or the N bar, else the phase is only on a device's N terminal.
    void warnNeutral(int net, const QString &deviceId)
    {
        if (m_neutral.contains(net)) {
            warn(DiagramWarning::Kind::LineToNeutral,
                 deviceId.isEmpty() ? QStringList() : QStringList{ deviceId });
        } else {
            warn(DiagramWarning::Kind::PhaseOnNeutral, { deviceId, neutralDevice(net) });
        }
    }

    // The first device, by (row, module), with a terminal of role N in the net; "" if none.
    [[nodiscard]] QString neutralDevice(int net) const
    {
        for (const PlacedDevice &d : devicesInOrder()) {
            const DeviceVariant *variant = variantOf(m_project, d);
            if (!variant)
                continue;
            for (const TerminalSpec &t : variant->terminals) {
                if (t.role == Conductor::N && m_nets.of(terminalId(d.id, t.name)) == net)
                    return d.id;
            }
        }
        return {};
    }

    // A reached net joined to PE is a short to earth; the phase goes on through it.
    void warnEarth(int net, int node)
    {
        if (!m_earthed.contains(net))
            return;
        const QString &device = m_diagram.nodes[node].device;
        warn(DiagramWarning::Kind::LineToEarth,
             device.isEmpty() ? QStringList() : QStringList{ device });
        m_diagram.nodes[node].marked = true;
    }

    // Appends a warning; with a node, its line is that node's, set at the end, and marked.
    void warn(DiagramWarning::Kind kind, const QStringList &objects, int node = -1)
    {
        if (node >= 0)
            m_warnedLines.append({ static_cast<int>(m_diagram.warnings.size()), node });
        DiagramWarning w;
        w.kind = kind;
        w.objects = objects;
        m_diagram.warnings.append(w);
    }

    [[nodiscard]] bool holdsLoadL(int net) const
    {
        return std::ranges::any_of(m_project.loads(), [&](const PlacedLoad &l) {
            const LoadType *type = m_project.catalog().loadType(l.type);
            return type && !type->plugsIn && m_nets.of(terminalId(l.id, u"L"_s)) == net;
        });
    }

    // Trace rule 4: each wired load by the reached net it is fed from.
    void feedLoads()
    {
        QList<QStringList> twoFeeds; // the feeders of each TwoFeeds warned
        for (const PlacedLoad &l : m_project.loads()) {
            const LoadType *type = m_project.catalog().loadType(l.type);
            if (!type || type->plugsIn)
                continue;
            const int lNet = m_nets.of(terminalId(l.id, u"L"_s));
            const int nNet = m_nets.of(terminalId(l.id, u"N"_s));
            const bool lReached = m_feeder.contains(lNet);
            const bool nReached = m_feeder.contains(nNet) && !m_anchored.contains(nNet);
            if (lReached) {
                m_fedLoads[lNet].append(l.id);
                if (nReached && nNet != lNet) {
                    const QStringList feeders{ m_diagram.nodes[m_feeder.value(lNet)].device,
                                               m_diagram.nodes[m_feeder.value(nNet)].device };
                    // once for the two nets, however many loads join them
                    if (!twoFeeds.contains(feeders)) {
                        twoFeeds << feeders;
                        warn(DiagramWarning::Kind::TwoFeeds, feeders, m_feeder.value(lNet));
                    }
                }
            } else if (nReached) {
                m_fedLoads[nNet].append(l.id);
                warn(DiagramWarning::Kind::Swapped, { l.id }, m_feeder.value(nNet));
            } else {
                if (!m_unfed.contains(lNet))
                    m_unfedOrder.append(lNet);
                m_unfed[lNet].append(l.id);
            }
        }
    }

    // Trace rule 6: the devices, then the loads, that nothing feeds.
    void warnNoFeed()
    {
        for (const PlacedDevice &d : devicesInOrder()) {
            if (nodeOf(m_diagram, d.id) < 0)
                warn(DiagramWarning::Kind::NoFeed, { d.id });
        }
        for (const int net : m_unfedOrder)
            warn(DiagramWarning::Kind::NoFeed, m_unfed.value(net));
    }

    // Trace rule 5, depth-first: the node's line, then each child's subtree.
    void addLines(int node)
    {
        const int output = m_output[node];
        const QStringList loads = m_fedLoads.value(output);
        const bool feedsDevice = !m_diagram.nodes[node].children.isEmpty();
        const bool spare = node > 0 && output >= 0 && loads.isEmpty() && !feedsDevice
                && !m_anchored.contains(output);
        if (!loads.isEmpty() || spare) {
            m_diagram.nodes[node].line = static_cast<int>(m_diagram.lines.size());
            m_diagram.lines.append(lineFor(m_diagram.nodes[node].device, !feedsDevice, loads));
        }
        for (const int child : m_diagram.nodes[node].children)
            addLines(child);
    }

    struct Edge
    {
        int a, b;
        QString device;
    };

    // Trace rule 7's N graph: every device contact except the L pole of a device in the tree.
    [[nodiscard]] QList<Edge> neutralEdges() const
    {
        QList<Edge> edges;
        for (const PlacedDevice &d : m_project.devices()) {
            const DeviceVariant *variant = variantOf(m_project, d);
            if (!variant)
                continue;
            for (qsizetype i = 0; i < variant->contacts.size(); ++i) {
                if (m_lPole.value(d.id, -1) == i)
                    continue;
                const ContactSpec &c = variant->contacts[i];
                edges.append({ m_nets.of(terminalId(d.id, c.top)),
                               m_nets.of(terminalId(d.id, c.bottom)), d.id });
            }
        }
        return edges;
    }

    // The nets reached from start in the N graph, with the edges of the removed devices cut.
    static QSet<int> reach(const QList<Edge> &edges, int start, const QString &removed = {})
    {
        QSet<int> seen{ start };
        QList<int> queue{ start };
        for (qsizetype next = 0; next < queue.size(); ++next) {
            for (const Edge &e : edges) {
                if (e.device == removed)
                    continue;
                for (const auto &[from, to] : { std::pair{ e.a, e.b }, std::pair{ e.b, e.a } }) {
                    if (from == queue[next] && !seen.contains(to)) {
                        seen.insert(to);
                        queue.append(to);
                    }
                }
            }
        }
        return seen;
    }

    // Trace rule 7 for every line, in order.
    void checkNeutral()
    {
        const QList<Edge> edges = neutralEdges();
        const int supplyN = m_nets.of(u"supply:N"_s);
        const QList<PlacedDevice> devices = devicesInOrder();
        for (int line = 0; line < m_diagram.lines.size(); ++line) {
            const QStringList loads = m_diagram.lines[line].loads;
            if (loads.isEmpty() || m_anchored.contains(lineNet(line)))
                continue;
            QStringList withoutN;
            QList<int> nNets;
            for (const QString &id : loads) {
                const int net = loadNeutralNet(id);
                if (reach(edges, net).contains(supplyN))
                    nNets.append(net);
                else
                    withoutN.append(id);
            }
            if (!withoutN.isEmpty()) {
                DiagramWarning w;
                w.kind = DiagramWarning::Kind::NoNeutral;
                w.objects = withoutN;
                w.line = line;
                m_diagram.warnings.append(w);
                m_diagram.lines[line].marked = true;
            }
            if (nNets.isEmpty())
                continue;
            const QStringList path = pathOf(line);
            DiagramWarning w;
            w.kind = DiagramWarning::Kind::NeutralMismatch;
            w.line = line;
            for (const PlacedDevice &d : devices) {
                const DeviceVariant *variant = variantOf(m_project, d);
                if (nodeOf(m_diagram, d.id) < 0 || !variant || variant->contacts.size() < 2)
                    continue;
                // Either check warns when any one of the line's loads' N meets it, not all.
                if (path.contains(d.id)) {
                    const bool bypassed = std::ranges::any_of(nNets, [&](int net) {
                        return reach(edges, net, d.id).contains(supplyN);
                    });
                    if (bypassed)
                        w.bypassed.append(d.id);
                } else if (std::ranges::any_of(nNets, [&](int net) {
                               return neutralThrough(edges, net, d, supplyN);
                           })) {
                    w.through.append(d.id);
                }
            }
            if (!w.bypassed.isEmpty() || !w.through.isEmpty()) {
                m_diagram.warnings.append(w);
                m_diagram.lines[line].marked = true;
            }
        }
    }

    // Whether the N net reaches one end of an N pole of the device without it, and the other
    // end reaches the supply's N.
    [[nodiscard]] bool neutralThrough(const QList<Edge> &edges, int net, const PlacedDevice &d,
                                      int supplyN) const
    {
        const QSet<int> reached = reach(edges, net, d.id);
        const DeviceVariant *variant = variantOf(m_project, d);
        for (qsizetype i = 0; i < variant->contacts.size(); ++i) {
            if (m_lPole.value(d.id, -1) == i)
                continue;
            const int a = m_nets.of(terminalId(d.id, variant->contacts[i].top));
            const int b = m_nets.of(terminalId(d.id, variant->contacts[i].bottom));
            if ((reached.contains(a) && reach(edges, b, d.id).contains(supplyN))
                || (reached.contains(b) && reach(edges, a, d.id).contains(supplyN)))
                return true;
        }
        return false;
    }

    // A swapped load's neutral is on its L terminal.
    [[nodiscard]] int loadNeutralNet(const QString &loadId) const
    {
        const int lNet = m_nets.of(terminalId(loadId, u"L"_s));
        return m_nets.of(terminalId(loadId, m_feeder.contains(lNet) ? u"N"_s : u"L"_s));
    }

    [[nodiscard]] int lineNet(int line) const
    {
        for (int node = 0; node < m_diagram.nodes.size(); ++node) {
            if (m_diagram.nodes[node].line == line)
                return m_output[node];
        }
        return -1;
    }

    // The line's device and its ancestors; empty for the supply's own line.
    [[nodiscard]] QStringList pathOf(int line) const
    {
        QStringList path;
        int node = -1;
        for (int i = 0; i < m_diagram.nodes.size(); ++i) {
            if (m_diagram.nodes[i].line == line)
                node = i;
        }
        while (node > 0) {
            path.append(m_diagram.nodes[node].device);
            for (int i = 0; i < m_diagram.nodes.size(); ++i) {
                if (m_diagram.nodes[i].children.contains(node)) {
                    node = i;
                    break;
                }
            }
        }
        return path;
    }

    DiagramLine lineFor(const QString &deviceId, bool ownBreaker, const QStringList &loads)
    {
        DiagramLine line;
        line.device = deviceId;
        line.ownBreaker = !deviceId.isEmpty() && ownBreaker;
        line.loads = loads;
        std::complex<double> power;
        for (const PlacedLoad &l : m_project.loads()) {
            const bool appliance = !l.socket.isEmpty() && loads.contains(l.socket);
            if (appliance)
                line.appliances << l.id;
            if (appliance || loads.contains(l.id)) {
                line.power += l.power;
                power += complexPower(l);
            }
        }
        line.current = std::abs(power) / m_project.supplySettings().voltage;
        m_totalPower += power;
        addCables(line);
        return line;
    }

    // Trace rule 8's cables: each cable once across the diagram, to the first line that has it.
    void addCables(DiagramLine &line)
    {
        for (const Wire &w : m_project.wires()) {
            if (m_cabled.contains(w.id)
                || !(line.loads.contains(terminalObject(w.from))
                     || line.loads.contains(terminalObject(w.to))))
                continue;
            const QStringList wires = m_project.cableWires(w.from, w.to);
            DiagramCable cable;
            for (const QString &id : wires) {
                const Wire *c = m_project.wire(id);
                cable.sections << c->section;
                if (c->material == Material::Aluminium)
                    cable.material = Material::Aluminium;
                m_cabled.insert(id);
            }
            std::ranges::sort(cable.sections, std::greater<>());
            line.length += m_project.wire(wires.first())->length;
            if (!line.cables.contains(cable))
                line.cables << cable;
        }
    }

    const Project &m_project;
    const Nets m_nets;
    const QSet<int> m_anchored;
    const QSet<int> m_neutral; // N-anchored by the supply's N or the N bar
    const QSet<int> m_earthed;
    Diagram m_diagram;
    QList<int> m_output;                // by node: its output net; -1 if it has none
    QHash<int, int> m_feeder;           // reached net -> the node it is the output of
    QHash<int, QStringList> m_fedLoads; // reached net -> its fed wired loads, in loads() order
    QList<std::pair<int, int>> m_warnedLines; // warning index, node whose line it names
    QHash<int, QStringList> m_unfed;          // L net -> wired loads fed by no one
    QList<int> m_unfedOrder;                  // those nets, by their first load
    QHash<QString, int> m_lPole;              // device -> index of the contact that feeds it
    QSet<QString> m_cabled;                   // wires already in a line's cables
    std::complex<double> m_totalPower;
};

} // namespace

Diagram traceDiagram(const Project &project)
{
    return Trace(project).run();
}

int nodeOf(const Diagram &diagram, const QString &deviceId)
{
    const auto it = std::ranges::find(diagram.nodes, deviceId, &DiagramNode::device);
    return it == diagram.nodes.end() ? -1 : static_cast<int>(it - diagram.nodes.begin());
}
