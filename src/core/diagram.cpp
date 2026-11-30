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

std::complex<double> apparentPower(const PlacedLoad &load)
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
    {
    }

    Diagram run()
    {
        m_diagram.nodes.append(DiagramNode{});
        addFeed();
        const int supplyNet = m_nets.of(u"supply:L"_s);
        m_output.append(supplyNet);
        // The supply's L joined to N: the diagram is the supply alone.
        if (m_anchored.contains(supplyNet))
            return m_diagram;
        m_feeder.insert(supplyNet, 0);
        tracePhase(supplyNet);
        feedLoads();
        addLines(0);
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

    // Trace rule 3, breadth-first from the supply's net.
    void tracePhase(int supplyNet)
    {
        QList<PlacedDevice> devices = m_project.devices();
        std::ranges::sort(devices, [](const PlacedDevice &a, const PlacedDevice &b) {
            return std::tie(a.row, a.module) < std::tie(b.row, b.module);
        });
        QList<int> queue{ supplyNet };
        for (qsizetype next = 0; next < queue.size(); ++next) {
            const int net = queue[next];
            for (const PlacedDevice &d : devices) {
                if (nodeOf(m_diagram, d.id) >= 0)
                    continue;
                const DeviceVariant *variant = variantOf(m_project, d);
                if (!variant)
                    continue;
                for (const ContactSpec &c : variant->contacts) {
                    const int top = m_nets.of(terminalId(d.id, c.top));
                    const int bottom = m_nets.of(terminalId(d.id, c.bottom));
                    if (top != net && bottom != net)
                        continue;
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
        // An output equal to the input (bypassed) or already reached (a loop or a second feed)
        // gets no line and no children.
        if (output == input || m_feeder.contains(output)) {
            m_output.append(-1);
            return false;
        }
        m_feeder.insert(output, node);
        m_output.append(output);
        // An output joined to N is reached, but the phase goes no further.
        return !m_anchored.contains(output);
    }

    // Trace rule 4: each wired load by the reached net it is fed from.
    void feedLoads()
    {
        for (const PlacedLoad &l : m_project.loads()) {
            const LoadType *type = m_project.catalog().loadType(l.type);
            if (!type || type->plugsIn)
                continue;
            const int lNet = m_nets.of(terminalId(l.id, u"L"_s));
            const int nNet = m_nets.of(terminalId(l.id, u"N"_s));
            if (m_feeder.contains(lNet))
                m_fedLoads[lNet].append(l.id);
            else if (m_feeder.contains(nNet) && !m_anchored.contains(nNet))
                m_fedLoads[nNet].append(l.id);
        }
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
                power += apparentPower(l);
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
    Diagram m_diagram;
    QList<int> m_output;                // by node: its output net; -1 if it has none
    QHash<int, int> m_feeder;           // reached net -> the node it is the output of
    QHash<int, QStringList> m_fedLoads; // reached net -> its fed wired loads, in loads() order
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
