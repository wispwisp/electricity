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
#include <utility>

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

// The project's nets, what their terminals make of them, and its devices by (row, module).
struct Wiring
{
    explicit Wiring(const Project &p)
        : project(p)
        , nets(p)
        , anchored(anchoredNets(p, nets))
        , neutral(neutralNets(p, nets))
        , earthed(earthedNets(p, nets))
        , devices(p.devices())
    {
        std::ranges::sort(devices, [](const PlacedDevice &a, const PlacedDevice &b) {
            return std::tie(a.row, a.module) < std::tie(b.row, b.module);
        });
    }

    const Project &project;
    Nets nets;
    QSet<int> anchored;
    QSet<int> neutral; // N-anchored by the supply's N or the N bar
    QSet<int> earthed;
    QList<PlacedDevice> devices;
};

// The warnings as found. The nodes and lines they concern are made later, so both are known by
// their device, "" for the supply.
struct Findings
{
    // Returns the warning's index.
    int warn(DiagramWarning::Kind kind, const QStringList &objects)
    {
        DiagramWarning w;
        w.kind = kind;
        w.objects = objects;
        warnings.append(w);
        return static_cast<int>(warnings.size()) - 1;
    }

    // Its line is the device's, set and marked once the lines are made.
    void warnLine(DiagramWarning::Kind kind, const QStringList &objects, const QString &device)
    {
        warnedLines.append({ warn(kind, objects), device });
    }

    QList<DiagramWarning> warnings;
    QSet<QString> marked;                       // the devices whose nodes are marked
    QList<std::pair<int, QString>> warnedLines; // warning index, device whose line it names
};

// Trace rule 3: the phase followed from the supply's net, breadth-first.
class Walk
{
public:
    Walk(const Wiring &wiring, Findings &findings)
        : m_wiring(wiring)
        , m_findings(findings)
    {
    }

    // Reaches the supply terminal's net; false if it is joined to N, where nothing is traced.
    bool start(const QString &supplyTerminal)
    {
        const int net = m_wiring.nets.of(supplyTerminal);
        if (m_wiring.anchored.contains(net)) {
            warnNeutral(net, {});
            return false;
        }
        reach(net, {});
        m_level = { net };
        return true;
    }

    // Searches one level of nets; whether there is another.
    bool advance()
    {
        for (const int net : std::exchange(m_level, {})) {
            for (const PlacedDevice &d : m_wiring.devices) {
                if (m_lPole.contains(d.id))
                    continue;
                const DeviceVariant *variant = variantOf(m_wiring.project, d);
                if (!variant)
                    continue;
                for (qsizetype i = 0; i < variant->contacts.size(); ++i) {
                    const ContactSpec &c = variant->contacts[i];
                    const int top = m_wiring.nets.of(terminalId(d.id, c.top));
                    const int bottom = m_wiring.nets.of(terminalId(d.id, c.bottom));
                    if (top != net && bottom != net)
                        continue;
                    m_lPole.insert(d.id, static_cast<int>(i));
                    feed(d.id, net, top == net ? bottom : top);
                    break;
                }
            }
        }
        return !m_level.isEmpty();
    }

    // The devices it feeds, as found.
    [[nodiscard]] const QStringList &devices() const { return m_devices; }
    [[nodiscard]] bool reached(int net) const { return m_feeder.contains(net); }
    // The device whose output the reached net is; "" for the supply's.
    [[nodiscard]] QString feederOf(int net) const { return m_feeder.value(net); }
    // The device that feeds the device; "" for the supply.
    [[nodiscard]] QString parentOf(const QString &deviceId) const
    {
        return m_parent.value(deviceId);
    }
    // The net the device feeds, the supply's for ""; -1 if none.
    [[nodiscard]] int outputOf(const QString &deviceId) const
    {
        return m_output.value(deviceId, -1);
    }
    // The index of the contact that feeds the device; -1 if none does.
    [[nodiscard]] int lPoleOf(const QString &deviceId) const { return m_lPole.value(deviceId, -1); }

private:
    void reach(int net, const QString &deviceId)
    {
        m_feeder.insert(net, deviceId);
        m_output.insert(deviceId, net);
        warnEarth(net, deviceId);
    }

    // Adds the device under the input's feeder, and its output to the next level if it is to be
    // searched.
    void feed(const QString &deviceId, int input, int output)
    {
        m_devices.append(deviceId);
        m_parent.insert(deviceId, m_feeder.value(input));
        if (output == input) {
            m_findings.warn(DiagramWarning::Kind::Bypassed, { deviceId });
            m_findings.marked.insert(deviceId);
            return;
        }
        if (m_feeder.contains(output)) {
            const QString other = m_feeder.value(output);
            if (holdsLoadL(output)) {
                m_findings.warnLine(DiagramWarning::Kind::TwoFeeds, { other, deviceId }, other);
                m_findings.marked.insert(other);
            } else {
                m_findings.warn(DiagramWarning::Kind::Loop, { deviceId });
            }
            m_findings.marked.insert(deviceId);
            return;
        }
        reach(output, deviceId);
        // An output joined to N is reached, but the phase goes no further.
        if (m_wiring.anchored.contains(output)) {
            warnNeutral(output, deviceId);
            m_findings.marked.insert(deviceId);
            return;
        }
        m_level.append(output);
    }

    // An N-anchored net the device's output (the supply's L for "") is in: joined to N if the net
    // holds the supply's N or the N bar, else the phase is only on a device's N terminal.
    void warnNeutral(int net, const QString &deviceId)
    {
        if (m_wiring.neutral.contains(net)) {
            m_findings.warn(DiagramWarning::Kind::LineToNeutral,
                            deviceId.isEmpty() ? QStringList() : QStringList{ deviceId });
        } else {
            m_findings.warn(DiagramWarning::Kind::PhaseOnNeutral, { deviceId, neutralDevice(net) });
        }
    }

    // The first device, by (row, module), with a terminal of role N in the net; "" if none.
    [[nodiscard]] QString neutralDevice(int net) const
    {
        for (const PlacedDevice &d : m_wiring.devices) {
            const DeviceVariant *variant = variantOf(m_wiring.project, d);
            if (!variant)
                continue;
            for (const TerminalSpec &t : variant->terminals) {
                if (t.role == Conductor::N && m_wiring.nets.of(terminalId(d.id, t.name)) == net)
                    return d.id;
            }
        }
        return {};
    }

    // A reached net joined to PE is a short to earth; the phase goes on through it.
    void warnEarth(int net, const QString &deviceId)
    {
        if (!m_wiring.earthed.contains(net))
            return;
        m_findings.warn(DiagramWarning::Kind::LineToEarth,
                        deviceId.isEmpty() ? QStringList() : QStringList{ deviceId });
        m_findings.marked.insert(deviceId);
    }

    [[nodiscard]] bool holdsLoadL(int net) const
    {
        const Project &project = m_wiring.project;
        return std::ranges::any_of(project.loads(), [&](const PlacedLoad &l) {
            const LoadType *type = project.catalog().loadType(l.type);
            return type && !type->plugsIn && m_wiring.nets.of(terminalId(l.id, u"L"_s)) == net;
        });
    }

    const Wiring &m_wiring;
    Findings &m_findings;
    QList<int> m_level; // the nets to search next
    QStringList m_devices;
    QHash<int, QString> m_feeder; // reached net -> the device it is the output of
    QHash<QString, QString> m_parent;
    QHash<QString, int> m_output;
    QHash<QString, int> m_lPole; // device -> index of the contact that feeds it
};

// Trace rules 4-9: the diagram of what the walk found.
class Trace
{
public:
    explicit Trace(const Project &project)
        : m_project(project)
        , m_wiring(project)
        , m_walk(m_wiring, m_findings)
    {
    }

    Diagram run()
    {
        m_diagram.nodes.append(DiagramNode{});
        addFeed();
        // The supply's L joined to N: the diagram is the supply alone.
        if (!m_walk.start(u"supply:L"_s)) {
            m_diagram.warnings = m_findings.warnings;
            return m_diagram;
        }
        while (m_walk.advance()) { }
        addNodes();
        feedLoads();
        warnNoFeed();
        addLines(0);
        // A warning's line is known only once the lines are made.
        for (const auto &[warning, device] : m_findings.warnedLines) {
            const int line = m_diagram.nodes[nodeOf(m_diagram, device)].line;
            m_findings.warnings[warning].line = line;
            if (line >= 0)
                m_diagram.lines[line].marked = true;
        }
        m_diagram.warnings = m_findings.warnings;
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

    // A node for each device, under its feeder's.
    void addNodes()
    {
        for (const QString &device : m_walk.devices()) {
            const int node = static_cast<int>(m_diagram.nodes.size());
            m_diagram.nodes.append(DiagramNode{ device, {}, -1, false });
            m_diagram.nodes[nodeOf(m_diagram, m_walk.parentOf(device))].children.append(node);
        }
        for (DiagramNode &node : m_diagram.nodes)
            node.marked = m_findings.marked.contains(node.device);
    }

    // Trace rule 4: each wired load by the reached net it is fed from.
    void feedLoads()
    {
        QList<QStringList> twoFeeds; // the feeders of each TwoFeeds warned
        for (const PlacedLoad &l : m_project.loads()) {
            const LoadType *type = m_project.catalog().loadType(l.type);
            if (!type || type->plugsIn)
                continue;
            const int lNet = m_wiring.nets.of(terminalId(l.id, u"L"_s));
            const int nNet = m_wiring.nets.of(terminalId(l.id, u"N"_s));
            const bool lReached = m_walk.reached(lNet);
            const bool nReached = m_walk.reached(nNet) && !m_wiring.anchored.contains(nNet);
            if (lReached) {
                m_fedLoads[lNet].append(l.id);
                if (nReached && nNet != lNet) {
                    const QStringList feeders{ m_walk.feederOf(lNet), m_walk.feederOf(nNet) };
                    // once for the two nets, however many loads join them
                    if (!twoFeeds.contains(feeders)) {
                        twoFeeds << feeders;
                        m_findings.warnLine(DiagramWarning::Kind::TwoFeeds, feeders,
                                            feeders.first());
                    }
                }
            } else if (nReached) {
                m_fedLoads[nNet].append(l.id);
                m_findings.warnLine(DiagramWarning::Kind::Swapped, { l.id }, m_walk.feederOf(nNet));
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
        for (const PlacedDevice &d : m_wiring.devices) {
            if (nodeOf(m_diagram, d.id) < 0)
                m_findings.warn(DiagramWarning::Kind::NoFeed, { d.id });
        }
        for (const int net : m_unfedOrder)
            m_findings.warn(DiagramWarning::Kind::NoFeed, m_unfed.value(net));
    }

    // Trace rule 5, depth-first: the node's line, then each child's subtree.
    void addLines(int node)
    {
        const int output = m_walk.outputOf(m_diagram.nodes[node].device);
        const QStringList loads = m_fedLoads.value(output);
        const bool feedsDevice = !m_diagram.nodes[node].children.isEmpty();
        const bool spare = node > 0 && output >= 0 && loads.isEmpty() && !feedsDevice
                && !m_wiring.anchored.contains(output);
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
                if (m_walk.lPoleOf(d.id) == i)
                    continue;
                const ContactSpec &c = variant->contacts[i];
                edges.append({ m_wiring.nets.of(terminalId(d.id, c.top)),
                               m_wiring.nets.of(terminalId(d.id, c.bottom)), d.id });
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
        const int supplyN = m_wiring.nets.of(u"supply:N"_s);
        for (int line = 0; line < m_diagram.lines.size(); ++line) {
            const QStringList loads = m_diagram.lines[line].loads;
            const int output = m_walk.outputOf(m_diagram.lines[line].device);
            if (loads.isEmpty() || m_wiring.anchored.contains(output))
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
            for (const PlacedDevice &d : m_wiring.devices) {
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
            if (m_walk.lPoleOf(d.id) == i)
                continue;
            const int a = m_wiring.nets.of(terminalId(d.id, variant->contacts[i].top));
            const int b = m_wiring.nets.of(terminalId(d.id, variant->contacts[i].bottom));
            if ((reached.contains(a) && reach(edges, b, d.id).contains(supplyN))
                || (reached.contains(b) && reach(edges, a, d.id).contains(supplyN)))
                return true;
        }
        return false;
    }

    // A swapped load's neutral is on its L terminal.
    [[nodiscard]] int loadNeutralNet(const QString &loadId) const
    {
        const int lNet = m_wiring.nets.of(terminalId(loadId, u"L"_s));
        return m_wiring.nets.of(terminalId(loadId, m_walk.reached(lNet) ? u"N"_s : u"L"_s));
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
    const Wiring m_wiring;
    Findings m_findings;
    Walk m_walk;
    Diagram m_diagram;
    QHash<int, QStringList> m_fedLoads; // reached net -> its fed wired loads, in loads() order
    QHash<int, QStringList> m_unfed;    // L net -> wired loads fed by no one
    QList<int> m_unfedOrder;            // those nets, by their first load
    QSet<QString> m_cabled;             // wires already in a line's cables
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
