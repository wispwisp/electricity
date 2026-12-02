// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/diagram.h"

#include "core/project.h"

#include <QHash>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>
#include <tuple>
#include <utility>
#include <vector>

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
        for (const PlacedLoad &l : p.loads()) {
            for (const int net : phaseNets(l))
                loadNets.insert(net);
        }
        std::ranges::sort(devices, [](const PlacedDevice &a, const PlacedDevice &b) {
            return std::tie(a.row, a.module) < std::tie(b.row, b.module);
        });
    }

    // The nets of a wired load's phase terminals.
    [[nodiscard]] QList<int> phaseNets(const PlacedLoad &load) const
    {
        QList<int> phaseNets;
        if (const LoadType *type = project.catalog().loadType(load.type)) {
            for (const TerminalSpec &t : type->terminals) {
                if (t.role && isPhase(*t.role))
                    phaseNets << nets.of(terminalId(load.id, t.name));
            }
        }
        return phaseNets;
    }

    const Project &project;
    Nets nets;
    QSet<int> anchored;
    QSet<int> neutral; // N-anchored by the supply's N or the N bar
    QSet<int> earthed;
    QSet<int> loadNets; // holding a wired load's phase terminal
    QList<PlacedDevice> devices;
};

// The warnings as found. The nodes and lines they concern are made later, so both are known by
// their device, "" for the supply.
struct Findings
{
    // Each is given once, and PhasesJoined once for two phases; whether it is new.
    bool warn(DiagramWarning::Kind kind, const QStringList &objects,
              const QList<Conductor> &phases = {})
    {
        if (std::ranges::any_of(warnings, [&](const DiagramWarning &w) {
                return w.kind == kind && w.phases == phases
                        && (w.objects == objects || kind == DiagramWarning::Kind::PhasesJoined);
            }))
            return false;
        DiagramWarning w;
        w.kind = kind;
        w.objects = objects;
        w.phases = phases;
        warnings.append(w);
        return true;
    }

    // Its line is the device's, set and marked once the lines are made.
    void warnLine(DiagramWarning::Kind kind, const QStringList &objects, const QString &device,
                  const QList<Conductor> &phases = {})
    {
        if (warn(kind, objects, phases))
            warnedLines.append({ static_cast<int>(warnings.size()) - 1, device });
    }

    QList<DiagramWarning> warnings;
    QSet<QString> marked;                       // the devices whose nodes are marked
    QList<std::pair<int, QString>> warnedLines; // warning index, device whose line it names
};

// What the walks share (Merge rule 1), so that a net and a contact belong to one phase.
struct Reached
{
    struct Feed
    {
        Conductor phase;
        QString device; // the device whose output the net is; "" for the supply
    };
    QHash<int, Feed> nets;
    QHash<QString, QSet<qsizetype>> contacts; // device -> indexes of the contacts that feed it
    QStringList devices;                      // the devices fed, as found
};

// Trace rule 3: one phase followed from the supply's net, breadth-first.
class Walk
{
public:
    // The end of a contact the phase comes in by; the catalog lists the top one first.
    enum class End : std::uint8_t { Any, Top, Bottom };
    // What a search takes: devices by that end, from the nets with or without a load's phase
    // terminal (End::Any: from every net)
    struct Step
    {
        End end;
        bool fromLoadNets;
    };

    Walk(const Wiring &wiring, Findings &findings, Reached &reached, Conductor phase)
        : m_wiring(wiring)
        , m_findings(findings)
        , m_reached(reached)
        , m_phase(phase)
        , m_start(wiring.nets.of(u"supply:"_s + phaseName(phase)))
    {
    }

    // Takes the supply terminal's net; false if it is joined to N, where nothing is traced.
    bool takeSupply()
    {
        if (m_reached.nets.contains(m_start)) {
            joinPhases(m_start, {});
            return true;
        }
        m_reached.nets.insert(m_start, { m_phase, {} });
        m_netsAt[0] = { m_start };
        if (!m_wiring.anchored.contains(m_start))
            return true;
        warnNeutral(m_start, {});
        return false;
    }

    void start()
    {
        if (m_netsAt.contains(0))
            reach(m_start, {});
    }

    // Searches the nets at this depth; whether a device was entered.
    bool advance(Step step, int depth)
    {
        m_depth = depth + 1;
        const qsizetype before = m_parent.size();
        for (const int net : m_netsAt.value(depth)) {
            if (step.end == End::Any || m_wiring.loadNets.contains(net) == step.fromLoadNets)
                search(net, step.end);
        }
        return m_parent.size() > before;
    }

    [[nodiscard]] Conductor phase() const { return m_phase; }
    [[nodiscard]] bool hasNetsAt(int depth) const { return m_netsAt.contains(depth); }
    [[nodiscard]] bool feeds(const QString &deviceId) const { return m_parent.contains(deviceId); }
    [[nodiscard]] bool feedsFrom(const QString &deviceId) const // any device
    {
        return std::ranges::any_of(m_parent,
                                   [&](const QString &parent) { return parent == deviceId; });
    }
    [[nodiscard]] bool bypassed(const QString &deviceId) const
    {
        return m_bypassed.contains(deviceId);
    }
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

private:
    void search(int net, End end)
    {
        for (const PlacedDevice &d : m_wiring.devices) {
            if (feeds(d.id))
                continue;
            const DeviceVariant *variant = variantOf(m_wiring.project, d);
            if (!variant)
                continue;
            for (qsizetype i = 0; i < variant->contacts.size(); ++i) {
                const ContactSpec &c = variant->contacts[i];
                const int top = m_wiring.nets.of(terminalId(d.id, c.top));
                const int bottom = m_wiring.nets.of(terminalId(d.id, c.bottom));
                const bool fromAbove = top == net && end != End::Bottom;
                const bool fromBelow = bottom == net && end != End::Top;
                if ((!fromAbove && !fromBelow) || m_reached.contacts.value(d.id).contains(i))
                    continue;
                m_reached.contacts[d.id].insert(i);
                feed(d.id, net, top == net ? bottom : top);
                break;
            }
        }
    }

    void reach(int net, const QString &deviceId)
    {
        m_reached.nets.insert(net, { m_phase, deviceId });
        m_output.insert(deviceId, net);
        warnEarth(net, deviceId);
    }

    // Adds the device under the input's feeder, and its output to the nets to search if the phase
    // goes on from it.
    void feed(const QString &deviceId, int input, int output)
    {
        if (!m_reached.devices.contains(deviceId))
            m_reached.devices.append(deviceId);
        m_parent.insert(deviceId, m_reached.nets.value(input).device);
        if (output == input) {
            m_bypassed.insert(deviceId);
            m_findings.warn(DiagramWarning::Kind::Bypassed, { deviceId });
            m_findings.marked.insert(deviceId);
            return;
        }
        if (m_reached.nets.contains(output)) {
            const auto [phase, other] = m_reached.nets.value(output);
            if (phase != m_phase) {
                joinPhases(output, deviceId);
            } else if (m_wiring.loadNets.contains(output)) {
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
        m_netsAt[m_depth].append(output);
    }

    // Merge rule 2: the device's output (the supply's terminal for "") is another phase's net.
    void joinPhases(int net, const QString &deviceId)
    {
        const auto [phase, other] = m_reached.nets.value(net);
        const QList<Conductor> phases{ std::min(phase, m_phase), std::max(phase, m_phase) };
        QStringList objects;
        if (!deviceId.isEmpty())
            objects = other == deviceId ? QStringList{ deviceId } : QStringList{ other, deviceId };
        if (!deviceId.isEmpty() && m_wiring.loadNets.contains(net))
            m_findings.warnLine(DiagramWarning::Kind::PhasesJoined, objects, other, phases);
        else
            m_findings.warn(DiagramWarning::Kind::PhasesJoined, objects, phases);
        m_findings.marked.insert(other);
        m_findings.marked.insert(deviceId);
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

    const Wiring &m_wiring;
    Findings &m_findings;
    Reached &m_reached;
    Conductor m_phase;
    int m_start;                     // the supply terminal's net
    int m_depth = 0;                 // of the nets reached by the current search
    QHash<int, QList<int>> m_netsAt; // depth -> the nets reached there that the phase goes on from
    QHash<QString, QString> m_parent;
    QHash<QString, int> m_output;
    QSet<QString> m_bypassed;
};

// Trace rules 4-9: the diagram of what the walks found, merged by the Merge rules of
// docs/superpowers/plans/2026-12-02-f17-three-phase.md. With one walk these change nothing.
class Trace
{
public:
    explicit Trace(const Project &project)
        : m_project(project)
        , m_wiring(project)
    {
        m_diagram.threePhase = project.threePhase();
        const QList<Conductor> phases = m_diagram.threePhase
                ? QList<Conductor>(Phases.begin(), Phases.end())
                : QList<Conductor>{ Conductor::L };
        for (const Conductor phase : phases)
            m_walks.emplace_back(m_wiring, m_findings, m_reached, phase);
    }

    Diagram run()
    {
        addFeed();
        bool onNeutral = false;
        for (Walk &w : m_walks)
            onNeutral = !w.takeSupply() || onNeutral;
        if (!onNeutral) {
            tracePhases();
            mergePhases();
        }
        addNodes();
        // A supply phase joined to N: the diagram is the supply alone.
        if (!onNeutral) {
            feedLoads();
            warnNoFeed();
            addLines(0);
        }
        // A warning's line is known only once the lines are made.
        for (const auto &[warning, device] : m_findings.warnedLines) {
            const int line = m_diagram.nodes[nodeOf(m_diagram, device)].line;
            m_findings.warnings[warning].line = line;
            if (line >= 0)
                m_diagram.lines[line].marked = true;
        }
        m_diagram.warnings = m_findings.warnings;
        checkNeutral();
        addTotals();
        return m_diagram;
    }

private:
    // Merge rule 1.
    void tracePhases()
    {
        for (Walk &w : m_walks)
            w.start();
        while (advance()) { }
    }

    // Takes one level further by the first step that gets any phase further, at the least depth, L1
    // first. Going on from a load's net comes last and into a bottom end after a top one, so that
    // where two phases are joined each gets there by its own breaker, not back through the other's.
    bool advance()
    {
        using End = Walk::End;
        const QList<Walk::Step> steps = m_diagram.threePhase
                ? QList<Walk::Step>{ { End::Top, false },
                                     { End::Bottom, false },
                                     { End::Top, true },
                                     { End::Bottom, true } }
                : QList<Walk::Step>{ { End::Any, false } };
        for (const Walk::Step step : steps) {
            for (int depth = 0; std::ranges::any_of(
                         m_walks, [depth](const Walk &w) { return w.hasNetsAt(depth); });
                 ++depth) {
                bool entered = false;
                for (Walk &w : m_walks)
                    entered = w.advance(step, depth) || entered;
                if (entered)
                    return true;
            }
        }
        return false;
    }

    void addFeed()
    {
        const auto wireAt = [this](const QString &terminal) {
            const auto wire = std::ranges::find_if(m_project.wires(), [&terminal](const Wire &w) {
                return w.from == terminal || w.to == terminal;
            });
            return wire == m_project.wires().end() ? nullptr : &*wire;
        };
        if (!m_diagram.threePhase) {
            if (const Wire *feed = wireAt(u"supply:L"_s)) {
                m_diagram.feedSection = feed->section;
                m_diagram.feedMaterial = feed->material;
            }
            return;
        }
        for (const TerminalSpec &t : m_project.supply().terminals) {
            if (const Wire *wire = wireAt(u"supply:"_s + t.name))
                addCore(m_diagram.feed, *wire);
        }
        std::ranges::sort(m_diagram.feed.sections, std::greater<>());
    }

    static void addCore(DiagramCable &cable, const Wire &wire)
    {
        cable.sections << wire.section;
        if (wire.material == Material::Aluminium)
            cable.material = Material::Aluminium;
    }

    // A device or a three-phase load with the devices that feed it, by phase.
    struct Fed
    {
        QString id;
        QList<std::pair<Conductor, QString>> feeders;
    };

    // Merge rules 3-5: what each device and three-phase load hangs under.
    void mergePhases()
    {
        QList<Fed> open;
        for (const PlacedDevice &d : m_wiring.devices) {
            Fed fed{ d.id, {} };
            for (const Walk &w : m_walks) {
                if (w.feeds(d.id))
                    fed.feeders.append({ w.phase(), w.parentOf(d.id) });
            }
            open << fed;
        }
        for (const PlacedLoad &l : m_project.loads()) {
            if (!isThreePhase(l))
                continue;
            Fed fed{ l.id, {} };
            for (const int net : feedNets(l))
                fed.feeders.append({ m_reached.nets[net].phase, m_reached.nets[net].device });
            std::ranges::stable_sort(fed.feeders, {}, &std::pair<Conductor, QString>::first);
            open << fed;
        }
        open.removeIf([](const Fed &fed) { return fed.feeders.isEmpty(); });
        for (const Fed &fed : std::as_const(open))
            m_under.insert(fed.id, fed.feeders.first().second);
        // A new symbol can be the one parent that other feeders have to share.
        qsizetype before = 0;
        do {
            before = open.size();
            open.removeIf([this](const Fed &fed) { return place(fed); });
        } while (open.size() < before);
        for (const Fed &fed : std::as_const(open)) {
            if (m_project.load(fed.id)) {
                m_findings.warnLine(DiagramWarning::Kind::CannotMerge, { fed.id },
                                    m_under.value(fed.id));
            } else {
                m_findings.warn(DiagramWarning::Kind::CannotMerge, { fed.id });
                m_findings.marked.insert(fed.id);
            }
        }
    }

    // Whether it has one parent node, after making a symbol of its feeders if they can be one.
    bool place(const Fed &fed)
    {
        const QString first = nodeKey(fed.feeders.first().second);
        if (std::ranges::all_of(fed.feeders,
                                [&](const auto &f) { return nodeKey(f.second) == first; }))
            return true;
        QStringList members;
        QList<std::pair<Conductor, QString>> skipping;
        for (const auto &f : fed.feeders) {
            if (!f.second.isEmpty() && phasesThrough({ f.second }).size() == 1)
                members << f.second;
            else
                skipping << f;
        }
        if (members.isEmpty())
            return false;
        const QString parent = nodeKey(m_under.value(members.first()));
        const PlacedDevice &model = *m_project.device(members.first());
        const auto fits = [&](const QString &id) {
            return m_project.device(id)->type == model.type && nodeKey(m_under.value(id)) == parent;
        };
        if (!std::ranges::all_of(members, fits))
            return false;
        // A phase may skip voltage relays, which has its own warning, but nothing else.
        if (!skipping.isEmpty() && !m_project.relaySpec(model))
            return false;
        for (const auto &[phase, feeder] : std::as_const(skipping)) {
            if (nodeKey(feeder) != parent)
                return false;
            const auto walk = std::ranges::find(m_walks, phase, &Walk::phase);
            for (const QString &id : std::as_const(m_reached.devices)) {
                if (walk->bypassed(id) && fits(id))
                    members << id;
            }
        }
        // The whole symbol: with those the members are already in one with.
        QSet<QString> keys;
        for (const QString &id : std::as_const(members))
            keys.insert(nodeKey(id));
        QStringList symbol;
        for (const QString &id : std::as_const(m_reached.devices)) {
            if (keys.contains(nodeKey(id)))
                symbol << id;
        }
        if (phasesThrough(symbol).size() < symbol.size()) // two devices of one phase
            return false;
        for (const QString &id : std::as_const(symbol))
            m_symbol.insert(id, symbol.first());
        m_under.insert(fed.id, symbol.first());
        return true;
    }

    // The device that stands for the device's node: one of its symbol's, else itself.
    [[nodiscard]] QString nodeKey(const QString &deviceId) const
    {
        return m_symbol.value(deviceId, deviceId);
    }

    // The phases that go through any of the devices, in order.
    [[nodiscard]] QList<Conductor> phasesThrough(const QStringList &devices) const
    {
        QList<Conductor> phases;
        for (const Walk &w : m_walks) {
            if (std::ranges::any_of(devices, [&w](const QString &id) { return w.feeds(id); }))
                phases << w.phase();
        }
        return phases;
    }

    // The phases that reach any of the nets, in order.
    [[nodiscard]] QList<Conductor> phasesReaching(const QList<int> &nets) const
    {
        QList<Conductor> phases;
        for (const Walk &w : m_walks) {
            if (std::ranges::any_of(
                        nets, [&](int net) { return m_reached.nets[net].phase == w.phase(); }))
                phases << w.phase();
        }
        return phases;
    }

    [[nodiscard]] bool isThreePhase(const PlacedLoad &load) const
    {
        const LoadType *type = m_project.catalog().loadType(load.type);
        return type && !type->plugsIn && type->threePhase();
    }

    // Trace rule 4: the reached nets that feed the wired load.
    [[nodiscard]] QList<int> feedNets(const PlacedLoad &load) const
    {
        QList<int> nets = m_wiring.phaseNets(load);
        nets.removeIf([this](int net) { return !m_reached.nets.contains(net); });
        const int nNet = m_wiring.nets.of(terminalId(load.id, u"N"_s));
        if (nets.isEmpty() && !isThreePhase(load) && m_reached.nets.contains(nNet)
            && !m_wiring.anchored.contains(nNet))
            nets << nNet;
        return nets;
    }

    // The supply's node, then one for each device or symbol, under its parent.
    void addNodes()
    {
        m_diagram.nodes.append(DiagramNode{});
        if (m_diagram.threePhase)
            m_diagram.nodes[0].phases = QList<Conductor>(Phases.begin(), Phases.end());
        m_diagram.nodes[0].marked = m_findings.marked.contains(QString());
        for (const QString &id : std::as_const(m_reached.devices)) {
            if (nodeOf(m_diagram, id) >= 0)
                continue;
            QStringList devices;
            for (const PlacedDevice &d : m_wiring.devices) {
                if (nodeKey(d.id) == nodeKey(id))
                    devices << d.id;
            }
            DiagramNode node;
            node.marked = std::ranges::any_of(
                    devices, [this](const QString &d) { return m_findings.marked.contains(d); });
            if (m_diagram.threePhase)
                node.phases = phasesThrough(devices);
            node.device = devices.takeFirst();
            node.others = devices;
            m_diagram.nodes.append(node);
        }
        for (const PlacedDevice &d : m_wiring.devices) {
            const int node = nodeOf(m_diagram, d.id);
            if (node > 0 && m_diagram.nodes[node].device == d.id)
                m_diagram.nodes[nodeOf(m_diagram, m_under.value(d.id))].children.append(node);
        }
    }

    // Trace rule 4: each wired load by the node whose line it is in.
    void feedLoads()
    {
        for (const PlacedLoad &l : m_project.loads()) {
            const LoadType *type = m_project.catalog().loadType(l.type);
            if (!type || type->plugsIn)
                continue;
            const QList<int> nets = feedNets(l);
            if (nets.isEmpty()) {
                const int lNet = m_wiring.phaseNets(l).value(0, -1);
                if (!m_unfed.contains(lNet))
                    m_unfedOrder.append(lNet);
                m_unfed[lNet].append(l.id);
                continue;
            }
            for (const int net : nets)
                m_feedingNets.insert(net);
            const QString feeder = m_reached.nets[nets.first()].device;
            if (isThreePhase(l)) {
                m_fedLoads[nodeOf(m_diagram, m_under.value(l.id))].append(l.id);
                continue;
            }
            m_fedLoads[nodeOf(m_diagram, feeder)].append(l.id);
            const int lNet = m_wiring.nets.of(terminalId(l.id, u"L"_s));
            const int nNet = m_wiring.nets.of(terminalId(l.id, u"N"_s));
            if (!m_reached.nets.contains(lNet)) {
                m_findings.warnLine(DiagramWarning::Kind::Swapped, { l.id }, feeder);
            } else if (nNet != lNet && m_reached.nets.contains(nNet)
                       && !m_wiring.anchored.contains(nNet)) {
                // given once for the two nets, however many loads join them
                m_findings.warnLine(DiagramWarning::Kind::TwoFeeds,
                                    { feeder, m_reached.nets[nNet].device }, feeder);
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
        const QStringList devices = devicesOf(m_diagram.nodes[node]);
        const QStringList loads = m_fedLoads.value(node);
        QList<int> outputs; // where the phase goes on: a spare line's nets
        bool feedsDevice = false;
        for (const Walk &w : m_walks) {
            for (const QString &id : devices) {
                const int output = w.outputOf(id);
                if (output >= 0 && !m_wiring.anchored.contains(output))
                    outputs << output;
                // Asked of the walks, as a device CannotMerge names is drawn under one feeder only.
                feedsDevice = feedsDevice || w.feedsFrom(id);
            }
        }
        const bool feedsLoad = std::ranges::any_of(
                outputs, [this](int net) { return m_feedingNets.contains(net); });
        const bool spare
                = node > 0 && loads.isEmpty() && !outputs.isEmpty() && !feedsDevice && !feedsLoad;
        if (!loads.isEmpty() || spare) {
            m_diagram.nodes[node].line = static_cast<int>(m_diagram.lines.size());
            m_diagram.lines.append(
                    lineFor(devices.first(), !feedsDevice, loads, spare ? outputs : netsOf(loads)));
        }
        for (const int child : m_diagram.nodes[node].children)
            addLines(child);
    }

    [[nodiscard]] static QStringList devicesOf(const DiagramNode &node)
    {
        return QStringList{ node.device } + node.others;
    }

    // The nets that feed the loads.
    [[nodiscard]] QList<int> netsOf(const QStringList &loads) const
    {
        QList<int> nets;
        for (const QString &id : loads)
            nets << feedNets(*m_project.load(id));
        return nets;
    }

    struct Edge
    {
        int a, b;
        QString device;
    };

    // Trace rule 7's N graph: every device contact that no phase has taken (Merge rule 10).
    [[nodiscard]] QList<Edge> neutralEdges() const
    {
        QList<Edge> edges;
        for (const PlacedDevice &d : m_project.devices()) {
            const DeviceVariant *variant = variantOf(m_project, d);
            if (!variant)
                continue;
            for (qsizetype i = 0; i < variant->contacts.size(); ++i) {
                if (m_reached.contacts.value(d.id).contains(i))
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
            QStringList withoutN;
            QList<int> nNets;
            for (const QString &id : std::as_const(m_diagram.lines[line].loads)) {
                if (!hasNeutral(id))
                    continue;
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
                if (!hasNeutralPole(d))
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

    // Whether the load's N is checked: a Delta load has none, and an N-anchored feed has its own
    // warning.
    [[nodiscard]] bool hasNeutral(const QString &loadId) const
    {
        const PlacedLoad &load = *m_project.load(loadId);
        return m_project.catalog().loadType(load.type)->connection() != LoadConnection::Delta
                && std::ranges::none_of(feedNets(load), [this](int net) {
                       return m_wiring.anchored.contains(net);
                   });
    }

    // Merge rule 10: a 3P device has no N pole, and a 2P or 4P one only beside its phases' poles.
    [[nodiscard]] bool hasNeutralPole(const PlacedDevice &d) const
    {
        const DeviceVariant *variant = variantOf(m_project, d);
        return variant && nodeOf(m_diagram, d.id) >= 0
                && (variant->contacts.size() == 2 || variant->contacts.size() == 4)
                && m_reached.contacts.value(d.id).size() < variant->contacts.size();
    }

    // Whether the N net reaches one end of an N pole of the device without it, and the other
    // end reaches the supply's N.
    [[nodiscard]] bool neutralThrough(const QList<Edge> &edges, int net, const PlacedDevice &d,
                                      int supplyN) const
    {
        const QSet<int> reached = reach(edges, net, d.id);
        const DeviceVariant *variant = variantOf(m_project, d);
        for (qsizetype i = 0; i < variant->contacts.size(); ++i) {
            if (m_reached.contacts.value(d.id).contains(i))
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
        const bool swapped = lNet >= 0 && !m_reached.nets.contains(lNet);
        return m_wiring.nets.of(terminalId(loadId, swapped ? u"L"_s : u"N"_s));
    }

    // The devices on the way from the supply to the line's loads, in each of their phases.
    [[nodiscard]] QStringList pathOf(int line) const
    {
        QStringList path;
        for (const int net : netsOf(m_diagram.lines[line].loads)) {
            const auto [phase, feeder] = m_reached.nets[net];
            const auto walk = std::ranges::find(m_walks, phase, &Walk::phase);
            for (QString id = feeder; !id.isEmpty(); id = walk->parentOf(id))
                path.append(id);
        }
        return path;
    }

    // The phases the load counts on: a three-phase one a third on each (Merge rule 9), an appliance
    // on its socket's.
    [[nodiscard]] QList<Conductor> phasesCounted(const PlacedLoad &load) const
    {
        const PlacedLoad &wired = load.socket.isEmpty() ? load : *m_project.load(load.socket);
        if (m_diagram.threePhase && isThreePhase(wired))
            return { Phases.begin(), Phases.end() };
        return { m_reached.nets[feedNets(wired).first()].phase };
    }

    // The nets are those of the loads, or of a spare output.
    DiagramLine lineFor(const QString &deviceId, bool ownBreaker, const QStringList &loads,
                        const QList<int> &nets)
    {
        DiagramLine line;
        line.device = deviceId;
        line.ownBreaker = !deviceId.isEmpty() && ownBreaker;
        line.loads = loads;
        if (m_diagram.threePhase)
            line.phases = phasesReaching(nets);
        QMap<Conductor, std::complex<double>> power;
        for (const PlacedLoad &l : m_project.loads()) {
            const bool appliance = !l.socket.isEmpty() && loads.contains(l.socket);
            if (appliance)
                line.appliances << l.id;
            if (appliance || loads.contains(l.id)) {
                line.power += l.power;
                const QList<Conductor> phases = phasesCounted(l);
                for (const Conductor phase : phases)
                    power[phase] += complexPower(l) / static_cast<double>(phases.size());
            }
        }
        for (const auto &[phase, p] : power.asKeyValueRange()) {
            line.current = std::max(line.current, std::abs(p) / m_project.supplySettings().voltage);
            m_totalPower[phase] += p;
        }
        addCables(line);
        return line;
    }

    void addTotals()
    {
        for (const DiagramLine &l : std::as_const(m_diagram.lines))
            m_diagram.power += l.power;
        for (const Walk &w : m_walks) {
            const std::complex<double> power = m_totalPower.value(w.phase());
            const double current = std::abs(power) / m_project.supplySettings().voltage;
            if (m_diagram.threePhase) {
                m_diagram.phasePower << power.real();
                m_diagram.phaseCurrent << current;
            } else {
                m_diagram.current = current;
            }
        }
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
                addCore(cable, *m_project.wire(id));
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
    Reached m_reached;
    std::vector<Walk> m_walks; // by phase
    Diagram m_diagram;
    // What a device or three-phase load hangs under, and a symbol's devices by the one that stands
    // for them (Merge rules 3 and 4)
    QHash<QString, QString> m_under;
    QHash<QString, QString> m_symbol;
    QHash<int, QStringList> m_fedLoads; // node -> its line's wired loads, in loads() order
    QSet<int> m_feedingNets;            // the nets that feed a load
    QHash<int, QStringList> m_unfed;    // L net -> wired loads fed by no one
    QList<int> m_unfedOrder;            // those nets, by their first load
    QSet<QString> m_cabled;             // wires already in a line's cables
    QMap<Conductor, std::complex<double>> m_totalPower;
};

} // namespace

Diagram traceDiagram(const Project &project)
{
    return Trace(project).run();
}

int nodeOf(const Diagram &diagram, const QString &deviceId)
{
    const auto it = std::ranges::find_if(diagram.nodes, [&](const DiagramNode &node) {
        return node.device == deviceId || node.others.contains(deviceId);
    });
    return it == diagram.nodes.end() ? -1 : static_cast<int>(it - diagram.nodes.begin());
}

std::optional<std::pair<Conductor, Conductor>> phaseImbalance(const Diagram &diagram)
{
    const QList<double> &currents = diagram.phaseCurrent;
    if (currents.isEmpty())
        return {};
    const auto [least, most] = std::ranges::minmax_element(currents);
    if (*most < 10 || (*most - *least) / *most <= 0.30)
        return {};
    return std::pair{ Phases.at(most - currents.begin()), Phases.at(least - currents.begin()) };
}

double mainRating(const Project &project, const Diagram &diagram)
{
    int node = 0;
    while (diagram.nodes[node].line < 0 && diagram.nodes[node].children.size() == 1) {
        node = diagram.nodes[node].children.first();
        const DiagramNode &n = diagram.nodes[node];
        const QJsonObject &parameters = project.device(n.device)->parameters;
        if (n.others.isEmpty() && n.phases.size() == static_cast<qsizetype>(Phases.size())
            && parameters.contains(u"curve"_s))
            return parameters.value(u"ratedCurrent"_s).toDouble();
    }
    return project.supplySettings().upstreamRating;
}
