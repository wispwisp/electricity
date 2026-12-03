// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/simulation.h"

#include "core/nodalsolver.h"
#include "core/project.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr double Epsilon = 1e-9; // s: a surge with this much left has ended

// All holes of a bar are one conductor, so they share one key; any other terminal is its own.
QString conductorKey(const QString &terminal)
{
    const QString object = terminalObject(terminal);
    return object == u"nbar" || object == u"pebar" ? object : terminal;
}

double resistance(const Wire &wire)
{
    const double resistivity
            = wire.material == Material::Aluminium ? AluminiumResistivity : CopperResistivity;
    return resistivity * wire.length / wire.section;
}

// The supply's source at a phase terminal, of this voltage: L and L1 at 0°, L2 at −120°, L3 at
// 120°.
Complex sourceVoltage(Conductor phase, double volts)
{
    constexpr double Third = 2 * std::numbers::pi / 3;
    if (phase == Conductor::L2)
        return std::polar(volts, -Third);
    if (phase == Conductor::L3)
        return std::polar(volts, Third);
    return volts;
}

// A load is a fixed resistance U²/P.
Complex admittance(const PlacedLoad &load)
{
    const double tanPhi = std::sqrt(1 - load.powerFactor * load.powerFactor) / load.powerFactor;
    return load.power / (SupplyVoltage * SupplyVoltage) * Complex(1, -tanPhi);
}

// The object whose L, N and PE terminals a load uses: its own, or its socket's while plugged in.
// None for an unplugged appliance.
std::optional<QString> terminalSource(const Project &project, const PlacedLoad &load)
{
    const LoadType *type = project.catalog().loadType(load.type);
    if (!type)
        return std::nullopt;
    QString source = type->plugsIn ? load.socket : load.id;
    if (!project.load(source))
        return std::nullopt;
    return source;
}

using Branch = std::pair<QString, QString>; // the terminals it joins

// The branches power is drawn through at the terminals of this object, a terminalSource(), each
// starting at a phase: L–N, each phase to N, or each pair of phases. The first is also where a
// short circuit is, and its start where leakage and an earth fault are.
QList<Branch> branchesAt(const Project &project, const QString &source)
{
    const auto branch = [&](QStringView a, QStringView b) {
        return Branch(terminalId(source, a.toString()), terminalId(source, b.toString()));
    };
    switch (project.catalog().loadType(project.load(source)->type)->connection()) {
    case LoadConnection::Star:
        return { branch(u"L1", u"N"), branch(u"L2", u"N"), branch(u"L3", u"N") };
    case LoadConnection::Delta:
        return { branch(u"L1", u"L2"), branch(u"L2", u"L3"), branch(u"L3", u"L1") };
    case LoadConnection::Single:
        break;
    }
    return { branch(u"L", u"N") };
}

// The branches a load draws its power through, at its own terminals or its socket's while plugged
// in. A socket and an unplugged appliance draw through none.
QList<Branch> drawsFrom(const Project &project, const PlacedLoad &load)
{
    const std::optional<QString> source = terminalSource(project, load);
    if (!source || !project.catalog().loadType(load.type)->places.isEmpty())
        return {};
    return branchesAt(project, *source);
}

// Of each of its branches: three of them share the power, and in a delta they are at √3 · 230 V.
Complex branchAdmittance(const Project &project, const PlacedLoad &load)
{
    switch (project.catalog().loadType(load.type)->connection()) {
    case LoadConnection::Star:
        return admittance(load) / 3.0;
    case LoadConnection::Delta:
        return admittance(load) / 9.0;
    case LoadConnection::Single:
        break;
    }
    return admittance(load);
}

// IΔn in A of an RCD or RCBO; none for other devices
std::optional<double> residualLimit(const PlacedDevice &device)
{
    const QJsonValue milliamperes = device.parameters.value(u"residualCurrent");
    if (milliamperes.isUndefined())
        return std::nullopt;
    return milliamperes.toDouble() / 1000;
}

// The voltage relay settings of the device; none if it isn't a voltage relay.
std::optional<VoltageRelaySpec> relaySpec(const Project &project, const PlacedDevice &device)
{
    return project.relaySpec(device);
}

// A voltage relay's L in and N in: the tops of its first contact and its first link. None for
// other devices.
std::optional<std::pair<QString, QString>> relayInputs(const Project &project,
                                                       const PlacedDevice &device)
{
    const DeviceType *type = project.catalog().deviceType(device.type);
    const DeviceVariant *variant = type ? type->variant(device.poles) : nullptr;
    if (!variant || !type->voltageRelay || variant->contacts.isEmpty() || variant->links.isEmpty())
        return std::nullopt;
    return std::pair(terminalId(device.id, variant->contacts[0].top),
                     terminalId(device.id, variant->links[0].top));
}

// A section without an ampacity stays Normal.
WireHeat wireHeatFor(double heat, double ampacity)
{
    if (ampacity <= 0)
        return WireHeat::Normal;
    if (heat >= std::pow(OverheatingFactor * ampacity, 2))
        return WireHeat::Overheating;
    return heat > ampacity * ampacity ? WireHeat::Overloaded : WireHeat::Normal;
}

} // namespace

Simulation::Simulation(const Project &project, QObject *parent)
    : QObject(parent)
    , m_project(project)
{
    connect(&m_project, &Project::changed, this, &Simulation::solve);
    solve();
}

bool Simulation::isOn(QStringView id) const
{
    if (!m_on.value(id) || m_trips.contains(id))
        return false;
    // a relay has no handle, though reset() may store an "on" for it from a file
    const PlacedDevice *device = m_project.device(id);
    return !device || !relaySpec(m_project, *device);
}

QStringList Simulation::switchedOn() const
{
    QStringList ids;
    for (const PlacedDevice &d : m_project.devices()) {
        if (isOn(d.id))
            ids.append(d.id);
    }
    for (const PlacedLoad &l : m_project.loads()) {
        if (isOn(l.id))
            ids.append(l.id);
    }
    return ids;
}

void Simulation::reset(const QStringList &on)
{
    m_on.clear();
    m_trips.clear();
    m_faults.clear();
    m_faultResistances.clear();
    m_heat.clear();
    m_wireHeat.clear();
    m_overloaded.clear();
    m_relays.clear();
    m_burned.clear();
    m_surgeLeft.reset();
    m_penBroken = false;
    m_liveCases.reset();
    m_dangerous.clear();
    m_events.clear();
    m_elapsed = 0;
    for (const QString &id : on)
        m_on.insert(id, true);
}

bool Simulation::setOn(const QString &id, bool on)
{
    const PlacedDevice *device = m_project.device(id);
    const PlacedLoad *load = m_project.load(id);
    const LoadType *type = load ? m_project.catalog().loadType(load->type) : nullptr;
    if (device ? relaySpec(m_project, *device).has_value() : !(type && type->places.isEmpty()))
        return false;
    const bool wasTripped = clearTrip(id);
    const bool changes = wasTripped || isOn(id) != on;
    // a reset is logged as the Cleared event that ends the trip
    if (changes && !wasTripped)
        m_events.append({ .kind = on ? SimulationEvent::Kind::SwitchedOn
                                     : SimulationEvent::Kind::SwitchedOff,
                          .id = id,
                          .time = m_elapsed });
    m_on.insert(id, on);
    if (changes)
        solve();
    return true;
}

double Simulation::wireCurrent(QStringView wireId) const
{
    return m_wireCurrents.value(wireId);
}

double Simulation::deviceCurrent(QStringView deviceId) const
{
    return m_deviceCurrents.value(deviceId);
}

double Simulation::loadCurrent(QStringView loadId) const
{
    return m_loads.value(loadId).current;
}

double Simulation::loadVoltage(QStringView loadId) const
{
    return m_loads.value(loadId).voltage;
}

bool Simulation::isEnergized(QStringView loadId) const
{
    return m_loads.value(loadId).energized;
}

TripCause Simulation::tripCause(QStringView id) const
{
    return m_trips.value(id);
}

bool Simulation::resetSupplyBreaker()
{
    if (!clearTrip(SupplyBreakerId.toString()))
        return false;
    solve();
    return true;
}

bool Simulation::setFault(const QString &loadId, Fault fault)
{
    if (!m_project.load(loadId))
        return false;
    const bool changes = this->fault(loadId) != fault;
    m_faults.insert(loadId, fault);
    if (changes) {
        m_events.append({ .kind = SimulationEvent::Kind::FaultChanged,
                          .id = loadId,
                          .time = m_elapsed,
                          .fault = fault });
        m_faultResistances.remove(loadId);
        solve();
    }
    return true;
}

Fault Simulation::fault(QStringView loadId) const
{
    return m_faults.value(loadId);
}

double Simulation::faultResistance(QStringView loadId) const
{
    switch (fault(loadId)) {
    case Fault::None:
        return 0;
    case Fault::Leakage:
        return m_faultResistances.value(loadId, LeakageResistance);
    case Fault::ShortCircuit:
    case Fault::EarthFault:
        break;
    }
    return m_faultResistances.value(loadId, FaultResistance);
}

bool Simulation::setFaultResistance(const QString &loadId, double ohms)
{
    if (fault(loadId) == Fault::None || std::isnan(ohms) || ohms < MinFaultResistance
        || ohms > MaxFaultResistance)
        return false;
    const bool changes = faultResistance(loadId) != ohms;
    m_faultResistances.insert(loadId, ohms);
    if (changes) {
        m_events.append({ .kind = SimulationEvent::Kind::FaultResistanceSet,
                          .id = loadId,
                          .time = m_elapsed,
                          .resistance = ohms });
        solve();
    }
    return true;
}

bool Simulation::pressTest(const QString &deviceId)
{
    const PlacedDevice *device = m_project.device(deviceId);
    const std::optional<double> limit = device ? residualLimit(*device) : std::nullopt;
    if (!limit || !isOn(deviceId))
        return false;
    const QList<ContactSpec> contacts = closedContacts(*device);
    if (contacts.size() < 2
        || std::abs(voltage(terminalId(deviceId, contacts[0].top))
                    - voltage(terminalId(deviceId, contacts[1].top)))
                <= 0.5 * SupplyVoltage)
        return false;
    trip({ .id = deviceId, .cause = TripCause::Test, .limit = *limit, .time = m_elapsed });
    solve();
    return true;
}

double Simulation::touchVoltage(QStringView loadId) const
{
    return m_touchVoltages.value(loadId);
}

bool Simulation::isDangerous(QStringView loadId) const
{
    return touchVoltage(loadId) > TouchVoltageLimit;
}

double Simulation::elapsed() const
{
    return m_elapsed;
}

void Simulation::step(double seconds)
{
    // Currents only change in a solve, and a solve only follows a trip, a relay switching or the
    // surge's end, so heat runs exactly from one such moment to the next (ADR 0030, 0032).
    bool solved = false;
    while (seconds > 0) {
        double moment = std::min({ seconds, earliestRelayDelay(),
                                   m_surgeLeft.value_or(std::numeric_limits<double>::infinity()) });
        QList<SimulationEvent> due = earliestThermalTrips(moment);
        advance(moment);
        seconds -= moment;
        const bool switched = advanceRelays(moment);
        const bool surgeEnded = advanceSurge(moment);
        if (due.isEmpty() && !switched && !surgeEnded)
            continue;
        for (SimulationEvent &event : due) {
            event.time = m_elapsed;
            trip(event);
        }
        solve();
        solved = true;
    }
    if (!solved)
        emit heated();
    emitEvents();
}

WireHeat Simulation::wireHeat(QStringView wireId) const
{
    return m_wireHeat.value(wireId);
}

double Simulation::heatLevel(QStringView deviceId) const
{
    const PlacedDevice *device = m_project.device(deviceId);
    const DeviceType *type = device ? m_project.catalog().deviceType(device->type) : nullptr;
    if (!type || !type->protection)
        return 0;
    if (!type->protection->tripFactor)
        return isOverloaded(deviceId) ? 1 : 0;
    const double rated = device->parameters.value(u"ratedCurrent").toDouble();
    const double trip = std::pow(*type->protection->tripFactor * rated, 2);
    return std::clamp((m_heat.value(deviceId) - rated * rated) / (trip - rated * rated), 0.0, 1.0);
}

bool Simulation::isOverloaded(QStringView deviceId) const
{
    return m_overloaded.contains(deviceId.toString());
}

RelayState Simulation::relayState(QStringView deviceId) const
{
    const PlacedDevice *device = m_project.device(deviceId);
    return device && relaySpec(m_project, *device) ? m_relays.value(device->id).state()
                                                   : RelayState::NoPower;
}

bool Simulation::relayWaits(QStringView deviceId) const
{
    const PlacedDevice *device = m_project.device(deviceId);
    if (!device || !relaySpec(m_project, *device))
        return false;
    const VoltageRelay relay = m_relays.value(device->id);
    return relay.state() == RelayState::Waiting
            || (relay.state() == RelayState::CutOff && std::isfinite(relay.timeLeft()));
}

double Simulation::relayVoltage(QStringView deviceId) const
{
    const PlacedDevice *device = m_project.device(deviceId);
    const auto inputs = device ? relayInputs(m_project, *device) : std::nullopt;
    return inputs ? std::abs(voltage(inputs->first) - voltage(inputs->second)) : 0;
}

bool Simulation::startSurge()
{
    if (isSurging())
        return false;
    m_surgeLeft = SurgeDuration;
    m_events.append({ .kind = SimulationEvent::Kind::Surge,
                      .id = SupplyBreakerId.toString(),
                      .voltage = SurgeVoltage,
                      .time = m_elapsed });
    solve();
    return true;
}

bool Simulation::isSurging() const
{
    return m_surgeLeft.has_value();
}

bool Simulation::setPenBroken(bool broken)
{
    if (!m_project.threePhase() || m_penBroken == broken)
        return false;
    m_penBroken = broken;
    m_events.append({ .kind = broken ? SimulationEvent::Kind::PenBroken
                                     : SimulationEvent::Kind::PenRestored,
                      .id = SupplyBreakerId.toString(),
                      .time = m_elapsed });
    solve();
    return true;
}

bool Simulation::isPenBroken() const
{
    return m_penBroken;
}

double Simulation::supplyVoltage() const
{
    return isSurging() ? SurgeVoltage : m_project.supplySettings().voltage;
}

bool Simulation::isBurned(QStringView loadId) const
{
    return m_burned.contains(loadId.toString());
}

bool Simulation::replace(const QString &loadId)
{
    if (!m_burned.remove(loadId))
        return false;
    m_events.append({ .kind = SimulationEvent::Kind::Cleared,
                      .ends = SimulationEvent::Kind::BurnedOut,
                      .id = loadId,
                      .time = m_elapsed });
    solve();
    return true;
}

void Simulation::solve()
{
    // Instant trips go first, so a relay never sees what a breaker clears at once, and loads burn
    // last, once every relay that opens has opened (ADR 0032).
    solveNetwork();
    for (int round = 0; round < MaxTripRounds; ++round) {
        if (!(tripInstantly() || seeRelays() || burnLoads()))
            break;
        solveNetwork();
    }
    storeResults();
    emit solved();
    emitEvents();
}

void Simulation::solveNetwork()
{
    m_nodes.clear();
    for (const QString &terminal : m_project.terminalIds()) {
        const QString key = conductorKey(terminal);
        if (!m_nodes.contains(key))
            m_nodes.insert(key, static_cast<int>(m_nodes.size()));
    }
    const auto node
            = [this](const QString &terminal) { return m_nodes.value(conductorKey(terminal)); };

    QList<Admittance> branches;
    QList<Complex> injected(m_nodes.size());
    for (const TerminalSpec &t : m_project.supply().terminals) {
        const int n = node(terminalId(u"supply"_s, t.name));
        if (t.role && isPhase(*t.role)) {
            // a Norton source: E/Zs injected, with 1/Zs to the reference; the stairwell breaker
            // disconnects it
            if (!m_trips.contains(SupplyBreakerId)) {
                const double impedance = m_project.supplySettings().impedance;
                branches.append({ n, ReferenceNode, 1 / impedance });
                injected[n] = sourceVoltage(*t.role, supplyVoltage()) / impedance;
            }
        } else if (!m_penBroken) {
            // N and PE are bonded to the reference at the source (TN-C-S)
            branches.append({ n, ReferenceNode, 1 / ContactResistance });
        }
    }
    // upstream of the split, so N and PE stay joined to each other
    if (m_penBroken)
        branches.append({ node(u"supply:N"_s), node(u"supply:PE"_s), 1 / ContactResistance });
    for (const Wire &w : m_project.wires())
        branches.append({ node(w.from), node(w.to), 1 / resistance(w) });
    for (const Busbar &b : m_project.busbars()) {
        const QStringList terminals = m_project.busbarTerminals(b);
        for (qsizetype i = 1; i < terminals.size(); ++i)
            branches.append(
                    { node(terminals.first()), node(terminals.at(i)), 1 / ContactResistance });
    }
    for (const PlacedDevice &d : m_project.devices()) {
        for (const ContactSpec &c : closedContacts(d))
            branches.append({ node(terminalId(d.id, c.top)), node(terminalId(d.id, c.bottom)),
                              1 / ContactResistance });
        // A relay powers itself from its inputs, so an unwired N in follows L in and reads no
        // voltage, rather than floating at the supply N's 0 V.
        if (const auto inputs = relayInputs(m_project, d))
            branches.append(
                    { node(inputs->first), node(inputs->second), 1 / RelayInputResistance });
    }
    for (const PlacedLoad &l : m_project.loads()) {
        if (!runs(l.id))
            continue;
        for (const auto &[a, b] : drawsFrom(m_project, l))
            branches.append({ node(a), node(b), branchAdmittance(m_project, l) });
    }
    for (const PlacedLoad &l : m_project.loads()) {
        const std::optional<QString> source = terminalSource(m_project, l);
        if (!source)
            continue;
        const Branch first = branchesAt(m_project, *source).first();
        const int line = node(first.first);
        switch (fault(l.id)) {
        case Fault::None:
            break;
        case Fault::ShortCircuit:
            branches.append({ line, node(first.second), 1 / faultResistance(l.id) });
            break;
        case Fault::Leakage:
            branches.append({ line, ReferenceNode, 1 / faultResistance(l.id) });
            break;
        case Fault::EarthFault:
            branches.append(
                    { line, node(terminalId(*source, u"PE"_s)), 1 / faultResistance(l.id) });
            break;
        }
    }

    m_voltages = solveNodeVoltages(branches, injected);
}

bool Simulation::tripInstantly()
{
    // Every residual-triggered RCD or RCBO trips; of the current-triggered breakers only the one
    // with the smallest In (ties: the largest current), so the closest one clears a short
    // (ADR 0008).
    QList<SimulationEvent> trips;
    std::optional<SimulationEvent> smallest;
    const auto triggered = [&](const QString &id, double current, double rated) {
        if (!smallest || rated < smallest->limit
            || (rated == smallest->limit && current > smallest->current))
            smallest = SimulationEvent{ .id = id,
                                        .cause = TripCause::ShortCircuit,
                                        .current = current,
                                        .limit = rated,
                                        .time = m_elapsed };
    };

    const SupplySettings &supply = m_project.supplySettings();
    const DeviceType *breaker = m_project.catalog().deviceType(u"breaker");
    if (!m_trips.contains(SupplyBreakerId) && breaker && breaker->protection
        && breaker->protection->curves.contains(supply.upstreamCurve)) {
        const double current = supplyBreakerCurrent();
        if (current >= breaker->protection->curves.value(supply.upstreamCurve).upper
                    * supply.upstreamRating)
            triggered(SupplyBreakerId.toString(), current, supply.upstreamRating);
    }

    for (const PlacedDevice &d : m_project.devices()) {
        const DeviceType *type = m_project.catalog().deviceType(d.type);
        if (!type || !type->protection || !isOn(d.id))
            continue;
        const QMap<QString, InstantTripBand> &curves = type->protection->curves;
        double largest = 0;
        Complex sum;
        for (const Complex &current : poleCurrents(d)) {
            largest = std::max(largest, std::abs(current));
            sum += current;
        }
        const double rated = d.parameters.value(u"ratedCurrent").toDouble();
        const QString curve = d.parameters.value(u"curve").toString();
        const bool byCurrent
                = curves.contains(curve) && largest >= curves.value(curve).upper * rated;
        if (byCurrent)
            triggered(d.id, largest, rated);
        const std::optional<double> limit = residualLimit(d);
        if (limit && std::abs(sum) >= *limit) {
            // an RCBO triggered both ways reports the short circuit
            trips.append(byCurrent ? SimulationEvent{ .id = d.id,
                                                      .cause = TripCause::ShortCircuit,
                                                      .current = largest,
                                                      .limit = rated,
                                                      .time = m_elapsed }
                                   : SimulationEvent{ .id = d.id,
                                                      .cause = TripCause::Leakage,
                                                      .current = std::abs(sum),
                                                      .limit = *limit,
                                                      .time = m_elapsed });
        }
    }
    if (smallest
        && std::ranges::none_of(trips, [&](const auto &t) { return t.id == smallest->id; }))
        trips.append(*smallest);

    for (const SimulationEvent &t : std::as_const(trips))
        trip(t);
    return !trips.isEmpty();
}

bool Simulation::seeRelays()
{
    bool opened = false;
    for (const PlacedDevice &d : m_project.devices()) {
        const std::optional<VoltageRelaySpec> spec = relaySpec(m_project, d);
        if (!spec)
            continue;
        auto relay = m_relays.find(d.id);
        if (relay == m_relays.end())
            relay = m_relays.insert(d.id, VoltageRelay(*spec));
        relay->setSpec(*spec);
        const RelayState before = relay->state();
        const RelayChange change = relay->see(relayVoltage(d.id));
        if (before == RelayState::Closed && relay->state() != RelayState::Closed)
            opened = true;
        relayEvent(d.id, *spec, *relay, before, change);
    }
    return opened;
}

bool Simulation::burnLoads()
{
    bool burned = false;
    for (const PlacedLoad &l : m_project.loads()) {
        if (!runs(l.id) || !m_project.catalog().loadType(l.type)->burnsOnSurge)
            continue;
        double volts = 0;
        for (const auto &[a, b] : drawsFrom(m_project, l))
            volts = std::max(volts, voltageBetween(a, b));
        if (volts <= BurnVoltage)
            continue;
        m_burned.insert(l.id);
        m_events.append({ .kind = SimulationEvent::Kind::BurnedOut,
                          .id = l.id,
                          .voltage = volts,
                          .time = m_elapsed });
        burned = true;
    }
    return burned;
}

bool Simulation::runs(const QString &loadId) const
{
    return isOn(loadId) && !m_burned.contains(loadId);
}

bool Simulation::advanceRelays(double seconds)
{
    bool switched = false;
    for (const PlacedDevice &d : m_project.devices()) {
        const std::optional<VoltageRelaySpec> spec = relaySpec(m_project, d);
        const auto relay = m_relays.find(d.id);
        if (!spec || relay == m_relays.end())
            continue;
        const RelayState before = relay->state();
        const RelayChange change = relay->advance(seconds);
        if (change == RelayChange::None)
            continue;
        switched = true;
        relayEvent(d.id, *spec, *relay, before, change);
    }
    return switched;
}

double Simulation::earliestRelayDelay() const
{
    double earliest = std::numeric_limits<double>::infinity();
    for (const PlacedDevice &d : m_project.devices()) {
        const auto relay = m_relays.constFind(d.id);
        if (relay != m_relays.cend() && relaySpec(m_project, d))
            earliest = std::min(earliest, relay->timeLeft());
    }
    return earliest;
}

bool Simulation::advanceSurge(double seconds)
{
    if (!m_surgeLeft)
        return false;
    *m_surgeLeft -= seconds;
    if (*m_surgeLeft > Epsilon)
        return false;
    m_surgeLeft.reset();
    m_events.append({ .kind = SimulationEvent::Kind::Cleared,
                      .ends = SimulationEvent::Kind::Surge,
                      .id = SupplyBreakerId.toString(),
                      .voltage = m_project.supplySettings().voltage,
                      .time = m_elapsed });
    return true;
}

void Simulation::relayEvent(const QString &id, const VoltageRelaySpec &spec,
                            const VoltageRelay &relay, RelayState before, RelayChange change)
{
    using Kind = SimulationEvent::Kind;
    switch (change) {
    case RelayChange::CutOffAbove:
    case RelayChange::CutOffBelow:
        m_events.append({ .kind = Kind::CutOff,
                          .id = id,
                          .voltage = relay.voltage(),
                          .limit = change == RelayChange::CutOffAbove ? spec.upper : spec.lower,
                          .time = m_elapsed });
        break;
    case RelayChange::Reclosed:
        m_events.append({ .kind = Kind::Cleared,
                          .ends = Kind::CutOff,
                          .id = id,
                          .voltage = relay.voltage(),
                          .time = m_elapsed });
        break;
    case RelayChange::LostPower:
        if (before == RelayState::CutOff)
            m_events.append(
                    { .kind = Kind::Cleared, .ends = Kind::CutOff, .id = id, .time = m_elapsed });
        else
            m_events.append({ .kind = Kind::RelayLostPower, .id = id, .time = m_elapsed });
        break;
    case RelayChange::Closed:
        m_events.append({ .kind = Kind::RelayClosed,
                          .id = id,
                          .voltage = relay.voltage(),
                          .time = m_elapsed });
        break;
    case RelayChange::None:
        break;
    }
}

void Simulation::trip(const SimulationEvent &event)
{
    m_trips.insert(event.id, event.cause);
    m_events.append(event);
}

bool Simulation::clearTrip(const QString &id)
{
    if (!m_trips.remove(id))
        return false;
    m_events.append({ .kind = SimulationEvent::Kind::Cleared,
                      .ends = SimulationEvent::Kind::Tripped,
                      .id = id,
                      .time = m_elapsed });
    return true;
}

void Simulation::storeResults()
{
    const auto across = [this](const QString &a, const QString &b) {
        return std::abs(voltage(a) - voltage(b));
    };

    m_wireCurrents.clear();
    for (const Wire &w : m_project.wires())
        m_wireCurrents.insert(w.id, across(w.from, w.to) / resistance(w));
    m_deviceCurrents.clear();
    for (const PlacedDevice &d : m_project.devices()) {
        double largest = 0;
        for (const Complex &current : poleCurrents(d))
            largest = std::max(largest, std::abs(current));
        m_deviceCurrents.insert(d.id, largest);
    }
    m_loads.clear();
    for (const PlacedLoad &l : m_project.loads()) {
        const QList<Branch> branches = drawsFrom(m_project, l);
        if (branches.isEmpty())
            continue;
        LoadResult result;
        double lowest = std::numeric_limits<double>::infinity();
        for (const auto &[a, b] : branches) {
            result.voltage = std::max(result.voltage, across(a, b));
            lowest = std::min(lowest, across(a, b));
        }
        if (runs(l.id)) {
            // a line's current is the phasor sum over the branches that meet at its phase
            for (const Branch &line : branches) {
                Complex volts;
                for (const auto &[a, b] : branches) {
                    if (a == line.first)
                        volts += voltage(a) - voltage(b);
                    else if (b == line.first)
                        volts -= voltage(a) - voltage(b);
                }
                result.current = std::max(
                        result.current, std::abs(volts) * std::abs(branchAdmittance(m_project, l)));
            }
            // a motor stops if a phase is missing, anything else runs on one
            const bool motor
                    = m_project.catalog().loadType(l.type)->connection() == LoadConnection::Delta;
            result.energized = motor ? lowest > 0.7 * std::numbers::sqrt3 * SupplyVoltage
                                     : result.voltage > 0.5 * SupplyVoltage;
        }
        m_loads.insert(l.id, result);
    }

    // Danger is judged once the trips have settled, against the previous solve's.
    m_touchVoltages.clear();
    QMap<QString, Fault> dangerous;
    for (const PlacedLoad &l : m_project.loads()) {
        const std::optional<QString> source = terminalSource(m_project, l);
        const Fault f = fault(l.id);
        if (!source || (f != Fault::Leakage && f != Fault::EarthFault))
            continue;
        // a person touches L (L1) for leakage, the case (PE) for an earth fault
        const QString touched = f == Fault::Leakage ? branchesAt(m_project, *source).first().first
                                                    : terminalId(*source, u"PE"_s);
        const double touch = std::abs(voltage(touched));
        m_touchVoltages.insert(l.id, touch);
        if (touch <= TouchVoltageLimit)
            continue;
        dangerous.insert(l.id, f);
        // None if it wasn't dangerous; a changed fault kind is a new danger to describe
        if (m_dangerous.value(l.id) != f)
            m_events.append({ .kind = SimulationEvent::Kind::Dangerous,
                              .id = l.id,
                              .current = f == Fault::Leakage ? touch / faultResistance(l.id) : 0,
                              .voltage = touch,
                              .time = m_elapsed });
    }
    for (const QString &id : m_dangerous.keys()) {
        if (!dangerous.contains(id))
            m_events.append({ .kind = SimulationEvent::Kind::Cleared,
                              .ends = SimulationEvent::Kind::Dangerous,
                              .id = id,
                              .time = m_elapsed });
    }
    m_dangerous = dangerous;
    judgeLiveCases();
}

void Simulation::judgeLiveCases()
{
    // at the loads, as the supply's PE need not reach them
    double volts = 0;
    for (const PlacedLoad &l : m_project.loads())
        volts = std::max(volts, std::abs(voltage(terminalId(l.id, u"PE"_s))));
    const bool live = m_penBroken && volts > TouchVoltageLimit;
    const std::optional<long> before
            = std::exchange(m_liveCases, live ? std::optional(std::lround(volts)) : std::nullopt);
    if (m_liveCases == before)
        return;
    if (live)
        m_events.append({ .kind = SimulationEvent::Kind::LiveCases,
                          .id = SupplyBreakerId.toString(),
                          .voltage = volts,
                          .time = m_elapsed });
    else
        m_events.append({ .kind = SimulationEvent::Kind::Cleared,
                          .ends = SimulationEvent::Kind::LiveCases,
                          .id = SupplyBreakerId.toString(),
                          .time = m_elapsed });
}

void Simulation::emitEvents()
{
    const QList<SimulationEvent> events = std::exchange(m_events, {});
    for (const SimulationEvent &event : events) {
        // the log-only kinds come last in the enum
        if (event.kind < SimulationEvent::Kind::SwitchedOn)
            emit occurred(event);
        emit logged(event);
    }
}

QList<SimulationEvent> Simulation::earliestThermalTrips(double &seconds) const
{
    QList<SimulationEvent> due;
    const auto consider = [&](const QString &id, double current, double rated,
                              const ProtectionSpec &protection, double timeConstant,
                              const QString &curve) {
        if (!protection.tripFactor)
            return;
        const double limit = std::pow(*protection.tripFactor * rated, 2);
        const double squared = current * current;
        // heat that settles at I² at or under the limit never trips, however hot it is now
        if (squared <= limit)
            return;
        const double heat = m_heat.value(id);
        const double t
                = heat >= limit ? 0 : timeConstant * std::log((squared - heat) / (squared - limit));
        if (t > seconds)
            return;
        if (t < seconds)
            due.clear();
        seconds = t;
        const bool shortCircuit = protection.curves.contains(curve)
                && current >= protection.curves.value(curve).lower * rated;
        due.append({ .id = id,
                     .cause = shortCircuit ? TripCause::ShortCircuit : TripCause::Overload,
                     .current = current,
                     .limit = rated });
    };

    const SupplySettings &supply = m_project.supplySettings();
    if (const ProtectionSpec *protection = supplyBreakerProtection();
        protection && !m_trips.contains(SupplyBreakerId))
        consider(SupplyBreakerId.toString(), supplyBreakerCurrent(), supply.upstreamRating,
                 *protection, protection->timeConstant, supply.upstreamCurve);
    for (const PlacedDevice &d : m_project.devices()) {
        const DeviceType *type = m_project.catalog().deviceType(d.type);
        if (type && type->protection && isOn(d.id))
            consider(d.id, m_deviceCurrents.value(d.id),
                     d.parameters.value(u"ratedCurrent").toDouble(), *type->protection,
                     m_project.timeConstant(d), d.parameters.value(u"curve").toString());
    }
    return due;
}

void Simulation::advance(double seconds)
{
    if (seconds <= 0)
        return;
    m_elapsed += seconds;
    // exact for a steady current: H ← I² + (H − I²)·e^(−t/τ)
    const auto heat = [&](const QString &id, double current, double tau) {
        const double squared = current * current;
        const double h = squared + (m_heat.value(id) - squared) * std::exp(-seconds / tau);
        m_heat.insert(id, h);
        return h;
    };

    if (const ProtectionSpec *protection = supplyBreakerProtection())
        heat(SupplyBreakerId.toString(), supplyBreakerCurrent(), protection->timeConstant);
    for (const PlacedDevice &d : m_project.devices()) {
        const DeviceType *type = m_project.catalog().deviceType(d.type);
        if (!type || !type->protection)
            continue;
        const double current = m_deviceCurrents.value(d.id);
        const double h = heat(d.id, current, m_project.timeConstant(d));
        if (type->protection->tripFactor)
            continue;
        // an RCD never trips on heat; it only warns
        const double rated = d.parameters.value(u"ratedCurrent").toDouble();
        const bool overloaded = h > rated * rated;
        if (overloaded == m_overloaded.contains(d.id))
            continue;
        if (overloaded)
            m_overloaded.insert(d.id);
        else
            m_overloaded.remove(d.id);
        m_events.append({ .kind = overloaded ? SimulationEvent::Kind::Overloaded
                                             : SimulationEvent::Kind::Cleared,
                          .ends = SimulationEvent::Kind::Overloaded,
                          .id = d.id,
                          .current = current,
                          .limit = rated,
                          .time = m_elapsed });
    }
    for (const Wire &w : m_project.wires()) {
        const double current = m_wireCurrents.value(w.id);
        const double ampacity = m_project.ampacity(w);
        const WireHeat state
                = wireHeatFor(heat(w.id, current, m_project.timeConstant(w)), ampacity);
        if (state == m_wireHeat.value(w.id))
            continue;
        m_wireHeat.insert(w.id, state);
        const SimulationEvent::Kind kind = state == WireHeat::Normal
                ? SimulationEvent::Kind::Cleared
                : (state == WireHeat::Overloaded ? SimulationEvent::Kind::Overloaded
                                                 : SimulationEvent::Kind::Overheating);
        m_events.append({ .kind = kind,
                          .ends = SimulationEvent::Kind::Overloaded,
                          .id = w.id,
                          .current = current,
                          .limit = ampacity,
                          .time = m_elapsed });
    }
}

const ProtectionSpec *Simulation::supplyBreakerProtection() const
{
    const DeviceType *breaker = m_project.catalog().deviceType(u"breaker");
    if (!breaker || !breaker->protection
        || !breaker->protection->curves.contains(m_project.supplySettings().upstreamCurve))
        return nullptr;
    return &*breaker->protection;
}

QList<ContactSpec> Simulation::closedContacts(const PlacedDevice &device) const
{
    const DeviceType *type = m_project.catalog().deviceType(device.type);
    const DeviceVariant *variant = type ? type->variant(device.poles) : nullptr;
    if (!variant)
        return {};
    const bool closed = type->voltageRelay ? m_relays.value(device.id).state() == RelayState::Closed
                                           : isOn(device.id);
    return closed ? variant->contacts + variant->links : variant->links;
}

Complex Simulation::voltage(const QString &terminal) const
{
    return m_voltages.value(m_nodes.value(conductorKey(terminal), -1));
}

QList<Complex> Simulation::poleCurrents(const PlacedDevice &device) const
{
    QList<Complex> currents;
    for (const ContactSpec &c : closedContacts(device))
        currents << (voltage(terminalId(device.id, c.top))
                     - voltage(terminalId(device.id, c.bottom)))
                        / ContactResistance;
    return currents;
}

double Simulation::voltageBetween(const QString &a, const QString &b) const
{
    return std::abs(voltage(a) - voltage(b));
}

double Simulation::supplyBreakerCurrent() const
{
    // the source is gone, so V(supply L) = 0 would read as E / Zs
    if (m_trips.contains(SupplyBreakerId))
        return 0;
    double largest = 0;
    for (const TerminalSpec &t : m_project.supply().terminals) {
        if (t.role && isPhase(*t.role))
            largest = std::max(largest,
                               std::abs(sourceVoltage(*t.role, supplyVoltage())
                                        - voltage(terminalId(u"supply"_s, t.name)))
                                       / m_project.supplySettings().impedance);
    }
    return largest;
}

double Simulation::supplyCurrent(Conductor terminal) const
{
    Complex sum;
    for (const TerminalSpec &t : m_project.supply().terminals) {
        if (t.role != terminal)
            continue;
        const QString id = terminalId(u"supply"_s, t.name);
        for (const Wire &w : m_project.wires()) {
            if (w.from == id || w.to == id)
                sum += (voltage(id) - voltage(w.from == id ? w.to : w.from)) / resistance(w);
        }
    }
    return std::abs(sum);
}

double Simulation::supplyPhaseVoltage(Conductor phase) const
{
    return voltageBetween(terminalId(u"supply"_s, phaseName(phase)), u"supply:N"_s);
}
