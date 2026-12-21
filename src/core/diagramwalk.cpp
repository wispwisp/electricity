// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/diagramwalk.h"

#include <algorithm>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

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

} // namespace

const DeviceVariant *variantOf(const Project &project, const PlacedDevice &device)
{
    const DeviceType *type = project.catalog().deviceType(device.type);
    return type ? type->variant(device.poles) : nullptr;
}

Nets::Nets(const Project &project)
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

int Nets::of(const QString &terminal) const
{
    int i = m_index.value(conductorKey(terminal), -1);
    while (i >= 0 && m_parent[i] != i)
        i = m_parent[i];
    return i;
}

QString Nets::conductorKey(const QString &terminal)
{
    const QString object = terminalObject(terminal);
    return object == u"nbar" || object == u"pebar" ? object : terminal;
}

void Nets::join(const QString &a, const QString &b)
{
    const int rootA = of(a);
    const int rootB = of(b);
    if (rootA >= 0 && rootB >= 0)
        m_parent[rootA] = rootB;
}

Wiring::Wiring(const Project &p)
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

QList<int> Wiring::phaseNets(const PlacedLoad &load) const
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

bool Findings::warn(DiagramWarning::Kind kind, const QStringList &objects,
                    const QList<Conductor> &phases)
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

void Findings::warnLine(DiagramWarning::Kind kind, const QStringList &objects,
                        const QString &device, const QList<Conductor> &phases, int net)
{
    if (warn(kind, objects, phases))
        warnedLines.append({ static_cast<int>(warnings.size()) - 1, device, net });
}

Walk::Walk(const Wiring &wiring, Findings &findings, Reached &reached, Conductor phase)
    : m_wiring(wiring)
    , m_findings(findings)
    , m_reached(reached)
    , m_phase(phase)
    , m_start(wiring.nets.of(u"supply:"_s + phaseName(phase)))
{
}

bool Walk::takeSupply()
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

void Walk::start()
{
    if (m_netsAt.contains(0))
        reach(m_start, {});
}

bool Walk::advance(Step step, int depth)
{
    m_depth = depth + 1;
    const qsizetype before = m_parent.size();
    for (const int net : m_netsAt.value(depth)) {
        if (step.end == End::Any || m_wiring.loadNets.contains(net) == step.fromLoadNets)
            search(net, step.end);
    }
    return m_parent.size() > before;
}

void Walk::checkFreePole(const QString &deviceId, int net, int other)
{
    const auto own = m_reached.nets.constFind(net);
    if (own == m_reached.nets.constEnd() || own->phase != m_phase)
        return;
    const auto joined = m_reached.nets.constFind(other);
    if (joined != m_reached.nets.constEnd()) {
        if (joined->phase == m_phase)
            return;
        m_findings.warn(DiagramWarning::Kind::PhasesJoined, { deviceId },
                        phasesWith(joined->phase));
    } else {
        // A net of the phase that is itself joined to N has its warning already.
        if (!m_wiring.anchored.contains(other) || m_wiring.anchored.contains(net))
            return;
        warnNeutral(other, deviceId);
    }
    m_findings.marked.insert(deviceId);
}

bool Walk::feedsFrom(const QString &deviceId) const
{
    return std::ranges::any_of(m_parent, [&](const QString &parent) { return parent == deviceId; });
}

bool Walk::bypassed(const QString &deviceId) const
{
    return m_bypassed.contains(deviceId);
}

QString Walk::parentOf(const QString &deviceId) const
{
    return m_parent.value(deviceId);
}

int Walk::outputOf(const QString &deviceId) const
{
    return m_output.value(deviceId, -1);
}

void Walk::search(int net, End end)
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

void Walk::reach(int net, const QString &deviceId)
{
    m_reached.nets.insert(net, { m_phase, deviceId });
    m_output.insert(deviceId, net);
    warnEarth(net, deviceId);
}

void Walk::feed(const QString &deviceId, int input, int output)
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
            m_findings.warnLine(DiagramWarning::Kind::TwoFeeds, { other, deviceId }, other, {},
                                output);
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

QList<Conductor> Walk::phasesWith(Conductor other) const
{
    return { std::min(other, m_phase), std::max(other, m_phase) };
}

void Walk::joinPhases(int net, const QString &deviceId)
{
    const auto [phase, other] = m_reached.nets.value(net);
    const QList<Conductor> phases = phasesWith(phase);
    QStringList objects;
    if (!deviceId.isEmpty())
        objects = other == deviceId ? QStringList{ deviceId } : QStringList{ other, deviceId };
    if (!deviceId.isEmpty() && m_wiring.loadNets.contains(net))
        m_findings.warnLine(DiagramWarning::Kind::PhasesJoined, objects, other, phases, net);
    else
        m_findings.warn(DiagramWarning::Kind::PhasesJoined, objects, phases);
    m_findings.marked.insert(other);
    m_findings.marked.insert(deviceId);
}

void Walk::warnNeutral(int net, const QString &deviceId)
{
    if (m_wiring.neutral.contains(net)) {
        m_findings.warn(DiagramWarning::Kind::LineToNeutral,
                        deviceId.isEmpty() ? QStringList() : QStringList{ deviceId });
    } else {
        m_findings.warn(DiagramWarning::Kind::PhaseOnNeutral, { deviceId, neutralDevice(net) });
    }
}

QString Walk::neutralDevice(int net) const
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

void Walk::warnEarth(int net, const QString &deviceId)
{
    if (!m_wiring.earthed.contains(net))
        return;
    m_findings.warn(DiagramWarning::Kind::LineToEarth,
                    deviceId.isEmpty() ? QStringList() : QStringList{ deviceId });
    m_findings.marked.insert(deviceId);
}
