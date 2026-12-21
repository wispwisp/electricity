// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/diagram.h"

#include "core/diagramwalk.h"
#include "core/project.h"

#include <QHash>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>
#include <utility>
#include <vector>

using namespace Qt::StringLiterals;

namespace {

std::complex<double> complexPower(const PlacedLoad &load)
{
    const double tanPhi = std::sqrt(1 - load.powerFactor * load.powerFactor) / load.powerFactor;
    return { static_cast<double>(load.power), load.power * tanPhi };
}

// Trace rules 4-9: the diagram of what the walks found, merged by the Merge rules of ADR 0040. With
// one walk these change nothing.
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
            if (m_diagram.threePhase) {
                checkFreePoles();
                checkShorts();
            }
            mergePhases();
            if (m_diagram.threePhase) {
                checkRelays();
                checkMissingPhases();
            }
        }
        addNodes();
        // A supply phase joined to N: the diagram is the supply alone.
        if (!onNeutral) {
            feedLoads();
            warnNoFeed();
            addLines(0);
        }
        // A warning's line is known only once the lines are made.
        for (const Findings::WarnedLine &warned : std::as_const(m_findings.warnedLines)) {
            const int line = lineOf(warned);
            m_findings.warnings[warned.warning].line = line;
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

    // Merge rule 2 for the poles no phase took: a phase can also be wired to a second pole.
    void checkFreePoles()
    {
        for (const Edge &pole : freePoles()) {
            for (Walk &w : m_walks) {
                w.checkFreePole(pole.device, pole.a, pole.b);
                w.checkFreePole(pole.device, pole.b, pole.a);
            }
        }
    }

    // Merge rule 2's safety net: a short the walks can't name, as it goes through poles and nets no
    // phase took. Every contact counts as closed, and loads join nothing.
    void checkShorts()
    {
        const QList<Edge> edges = poles();
        const int supplyN = m_wiring.nets.of(u"supply:N"_s);
        const bool neutralKnown
                = std::ranges::any_of(m_findings.warnings, [](const DiagramWarning &w) {
                      return w.kind == DiagramWarning::Kind::LineToNeutral
                              || w.kind == DiagramWarning::Kind::PhaseOnNeutral;
                  });
        for (const Conductor phase : Phases) {
            const QSet<int> joined = reach(edges, supplyNet(phase));
            for (const Conductor other : Phases) {
                // given once for the two phases, so not again if a device is named for them
                if (phase < other && joined.contains(supplyNet(other)))
                    m_findings.warn(DiagramWarning::Kind::PhasesJoined, {}, { phase, other });
            }
            if (joined.contains(supplyN) && !neutralKnown)
                m_findings.warn(DiagramWarning::Kind::LineToNeutral, {});
        }
    }

    [[nodiscard]] int supplyNet(Conductor phase) const
    {
        return m_wiring.nets.of(u"supply:"_s + phaseName(phase));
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
        m_fed = open;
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
            if (isSinglePhase(f.second))
                members << f.second;
            else
                skipping << f;
        }
        if (members.isEmpty())
            return false;
        const QString parent = nodeKey(m_under.value(members.first()));
        const PlacedDevice &model = *m_project.device(members.first());
        const auto fits = [&](const QString &id) {
            return isSameModel(*m_project.device(id), model)
                    && nodeKey(m_under.value(id)) == parent;
        };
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
        if (!makeSymbol(members))
            return false;
        m_under.insert(fed.id, nodeKey(members.first()));
        return true;
    }

    // Makes the single-phase devices one node. If they don't share a parent, what they hang under
    // has to become one first, and so on upwards; nothing changes if it can't.
    bool makeSymbol(const QStringList &members)
    {
        const PlacedDevice &model = *m_project.device(members.first());
        QSet<QString> keys;
        QStringList parents;
        QSet<QString> parentKeys;
        for (const QString &id : members) {
            if (!isSameModel(*m_project.device(id), model))
                return false;
            keys.insert(nodeKey(id));
            parents << m_under.value(id);
            parentKeys.insert(nodeKey(parents.last()));
        }
        // The whole symbol: with those the members are already in one with.
        QStringList symbol;
        for (const QString &id : std::as_const(m_reached.devices)) {
            if (keys.contains(nodeKey(id)))
                symbol << id;
        }
        if (phasesThrough(symbol).size() < symbol.size()) // two devices of one phase
            return false;
        const bool parentsFit = std::ranges::all_of(
                parents, [this](const QString &id) { return isSinglePhase(id); });
        if (parentKeys.size() > 1 && !(parentsFit && makeSymbol(parents)))
            return false;
        for (const QString &id : std::as_const(symbol))
            m_symbol.insert(id, symbol.first());
        return true;
    }

    static bool isSameModel(const PlacedDevice &a, const PlacedDevice &b)
    {
        return a.type == b.type && a.poles == b.poles;
    }

    // Whether it is a device, not the supply, that carries one phase.
    [[nodiscard]] bool isSinglePhase(const QString &deviceId) const
    {
        return !deviceId.isEmpty() && phasesThrough({ deviceId }).size() == 1;
    }

    // Merge rule 6: one warning for each set of phases that go past the voltage relays of others.
    void checkRelays()
    {
        QMap<QList<Conductor>, QSet<QString>> skipped; // the phases -> the others' relays
        QHash<QString, QList<Conductor>> skippedAt;    // where they come together -> the phases
        const auto compare = [&](const QList<std::pair<Conductor, QStringList>> &passed,
                                 const QString &id = {}) {
            QList<Conductor> skipping;
            QSet<QString> relays;
            for (const auto &[phase, ids] : passed) {
                if (ids.isEmpty() && !skipping.contains(phase))
                    skipping << phase;
                relays.unite(QSet<QString>(ids.begin(), ids.end()));
            }
            if (skipping.isEmpty() || relays.isEmpty())
                return;
            skipped[skipping].unite(relays);
            skippedAt.insert(id, skipping);
        };
        // a: where phases come together
        for (const Fed &fed : std::as_const(m_fed)) {
            QList<std::pair<Conductor, QStringList>> passed;
            for (const auto &[phase, feeder] : fed.feeders)
                passed.append({ phase, relaysTo(phase, feeder) });
            compare(passed, fed.id);
        }
        // b: a phase with loads and no relay anywhere
        QSet<Conductor> feedsLoads;
        for (const PlacedLoad &l : m_project.loads()) {
            for (const int net : feedNets(l))
                feedsLoads.insert(m_reached.nets[net].phase);
        }
        QList<std::pair<Conductor, QStringList>> passed;
        for (const Walk &w : m_walks) {
            QStringList relays;
            for (const PlacedDevice &d : m_wiring.devices) {
                if (w.feeds(d.id) && m_project.relaySpec(d))
                    relays << d.id;
            }
            if (!relays.isEmpty() || feedsLoads.contains(w.phase()))
                passed.append({ w.phase(), relays });
        }
        compare(passed);
        for (const auto &[phases, ids] : skipped.asKeyValueRange()) {
            QStringList relays;
            QStringList own; // of the phases that skip, where one also comes in through its relay
            for (const PlacedDevice &d : m_wiring.devices) {
                if (ids.contains(d.id))
                    (phases.contains(phasesThrough({ d.id }).value(0)) ? own : relays) << d.id;
            }
            m_findings.warn(DiagramWarning::Kind::RelaySkipped, relays.isEmpty() ? own : relays,
                            phases);
            const int warning = static_cast<int>(m_findings.warnings.size()) - 1;
            // Marks the first on each branch, not what comes after it.
            for (const Fed &fed : std::as_const(m_fed)) {
                const QString parent = m_under.value(fed.id);
                QString above = parent;
                while (!above.isEmpty() && skippedAt.value(above) != phases)
                    above = m_under.value(above);
                if (skippedAt.value(fed.id) != phases || !above.isEmpty())
                    continue;
                if (m_project.device(fed.id))
                    m_findings.marked.insert(fed.id);
                else
                    m_findings.warnedLines.append({ warning, parent });
            }
        }
    }

    // The voltage relays on the phase's way to what the feeder feeds. One with a wire around it on
    // that way counts, as it has its own warning.
    [[nodiscard]] QStringList relaysTo(Conductor phase, const QString &feeder) const
    {
        const auto walk = std::ranges::find(m_walks, phase, &Walk::phase);
        const QStringList way = wayTo(phase, feeder) + QStringList{ QString() };
        QStringList relays;
        for (const PlacedDevice &d : m_wiring.devices) {
            if (m_project.relaySpec(d)
                && (way.contains(d.id)
                    || (walk->bypassed(d.id) && way.contains(walk->parentOf(d.id)))))
                relays << d.id;
        }
        return relays;
    }

    // Merge rule 7. 1P devices and symbols are looked through: no one of them has all the phases.
    void checkMissingPhases()
    {
        for (const Fed &fed : std::as_const(m_fed)) {
            const PlacedDevice *device = m_project.device(fed.id);
            if (device && !isThreePhase(*device))
                continue;
            QList<Conductor> phases;
            for (const auto &[phase, feeder] : fed.feeders) {
                if (!phases.contains(phase))
                    phases << phase;
            }
            const QString parent = m_under.value(fed.id);
            QString above = parent;
            while (!above.isEmpty()
                   && (m_symbol.contains(above) || !isThreePhase(*m_project.device(above))))
                above = m_under.value(above);
            const QList<Conductor> fromAbove = above.isEmpty()
                    ? QList<Conductor>(Phases.begin(), Phases.end())
                    : phasesThrough({ above });
            if (std::ranges::all_of(fromAbove,
                                    [&phases](Conductor phase) { return phases.contains(phase); }))
                continue;
            if (device) {
                m_findings.warn(DiagramWarning::Kind::MissingPhase, { fed.id }, phases);
                m_findings.marked.insert(fed.id);
            } else {
                m_findings.warnLine(DiagramWarning::Kind::MissingPhase, { fed.id }, parent, phases);
            }
        }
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

    // 3P or 4P
    [[nodiscard]] bool isThreePhase(const PlacedDevice &device) const
    {
        return variantOf(m_project, device)->contacts.size() >= std::ssize(Phases);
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
                const Conductor phase = m_reached.nets[lNet].phase;
                const auto [other, otherFeeder] = m_reached.nets[nNet];
                if (other != phase) { // Merge rule 8
                    m_findings.warnLine(DiagramWarning::Kind::BetweenPhases, { l.id }, feeder,
                                        { phase, other });
                } else {
                    // given once for the two nets, however many loads join them
                    m_findings.warnLine(DiagramWarning::Kind::TwoFeeds, { feeder, otherFeeder },
                                        feeder);
                }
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
            m_diagram.lines.last().others = devices.mid(1);
        }
        for (const int child : m_diagram.nodes[node].children)
            addLines(child);
    }

    // The device's line; for a net, only if it has a load on it, else the first line that does.
    [[nodiscard]] int lineOf(const Findings::WarnedLine &warned) const
    {
        const int own = m_diagram.nodes[nodeOf(m_diagram, warned.device)].line;
        const auto feeds
                = [&](const DiagramLine &line) { return netsOf(line.loads).contains(warned.net); };
        if (warned.net < 0 || (own >= 0 && feeds(m_diagram.lines[own])))
            return own;
        const auto line = std::ranges::find_if(m_diagram.lines, feeds);
        return line == m_diagram.lines.end() ? -1
                                             : static_cast<int>(line - m_diagram.lines.begin());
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
        bool taken; // by a phase
    };

    // Every device contact that no phase has taken: Trace rule 7's N graph (Merge rule 10).
    [[nodiscard]] QList<Edge> freePoles() const
    {
        QList<Edge> edges = poles();
        edges.removeIf([](const Edge &e) { return e.taken; });
        return edges;
    }

    // Every device contact.
    [[nodiscard]] QList<Edge> poles() const
    {
        QList<Edge> edges;
        for (const PlacedDevice &d : m_wiring.devices) {
            const DeviceVariant *variant = variantOf(m_project, d);
            if (!variant)
                continue;
            for (qsizetype i = 0; i < variant->contacts.size(); ++i) {
                const ContactSpec &c = variant->contacts[i];
                edges.append({ m_wiring.nets.of(terminalId(d.id, c.top)),
                               m_wiring.nets.of(terminalId(d.id, c.bottom)), d.id,
                               m_reached.contacts.value(d.id).contains(i) });
            }
        }
        return edges;
    }

    // The nets reached from start over the edges, with those of the removed device cut.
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
        const QList<Edge> edges = freePoles();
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
            path += wayTo(phase, feeder);
        }
        return path;
    }

    // The device and those the phase goes through before it.
    [[nodiscard]] QStringList wayTo(Conductor phase, const QString &deviceId) const
    {
        const auto walk = std::ranges::find(m_walks, phase, &Walk::phase);
        QStringList way;
        for (QString id = deviceId; !id.isEmpty(); id = walk->parentOf(id))
            way.append(id);
        return way;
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
    QList<Fed> m_fed; // every device a phase reaches, then every such three-phase load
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
