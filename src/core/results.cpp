// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/results.h"

#include "core/catalog.h"
#include "core/project.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

ResultRow supplyRow(const Project &project, const Simulation &simulation)
{
    ResultRow row{ .group = ResultRow::Group::Supply,
                   .id = SupplyBreakerId.toString(),
                   .current = simulation.supplyBreakerCurrent(),
                   .limit = project.supplySettings().upstreamRating,
                   .voltage = simulation.voltageBetween(u"supply:L"_s, u"supply:N"_s) };
    row.cause = simulation.tripCause(SupplyBreakerId);
    if (row.cause != TripCause::None)
        row.state = ResultRow::State::Tripped;
    else
        row.state = simulation.isSurging() ? ResultRow::State::Surge : ResultRow::State::On;
    return row;
}

QList<ResultRow> supplyRows(const Project &project, const Simulation &simulation)
{
    ResultRow row = supplyRow(project, simulation);
    if (!project.threePhase())
        return { row };
    QList<ResultRow> rows;
    for (Conductor phase : Phases) {
        row.id = terminalId(SupplyBreakerId.toString(), phaseName(phase));
        row.current = simulation.supplyCurrent(phase);
        row.voltage = simulation.supplyPhaseVoltage(phase);
        rows.append(row);
    }
    rows.append({ .group = ResultRow::Group::Supply,
                  .id = u"supply:N"_s,
                  .current = simulation.supplyCurrent(Conductor::N) });
    return rows;
}

ResultRow::State deviceState(const Project &project, const Simulation &simulation,
                             const PlacedDevice &device)
{
    using State = ResultRow::State;
    if (simulation.tripCause(device.id) != TripCause::None)
        return State::Tripped;
    const bool overloaded = simulation.isOverloaded(device.id);
    if (project.catalog().deviceType(device.type)->voltageRelay) {
        switch (simulation.relayState(device.id)) {
        case RelayState::Closed:
            return overloaded ? State::Overloaded : State::On;
        case RelayState::Waiting:
            return State::Waiting;
        case RelayState::CutOff:
            return State::CutOff;
        case RelayState::NoPower:
            break;
        }
        return State::NoPower;
    }
    if (!simulation.isOn(device.id))
        return State::Off;
    return overloaded ? State::Overloaded : State::On;
}

ResultRow::State wireState(WireHeat heat)
{
    switch (heat) {
    case WireHeat::Overloaded:
        return ResultRow::State::Overloaded;
    case WireHeat::Overheating:
        return ResultRow::State::Overheating;
    case WireHeat::Normal:
        break;
    }
    return ResultRow::State::Normal;
}

ResultRow loadRow(const Project &project, const Simulation &simulation, const PlacedLoad &load)
{
    using State = ResultRow::State;
    ResultRow row{ .group = ResultRow::Group::Load, .id = load.id };
    const bool socket = !project.catalog().loadType(load.type)->places.isEmpty();
    if (socket) {
        for (const PlacedLoad &l : project.loads()) {
            if (l.socket == load.id)
                row.current += simulation.loadCurrent(l.id);
        }
        row.voltage = simulation.voltageBetween(load.id + u":L"_s, load.id + u":N"_s);
    } else {
        row.current = simulation.loadCurrent(load.id);
        row.voltage = simulation.loadVoltage(load.id);
    }
    row.fault = simulation.fault(load.id);
    if (simulation.isBurned(load.id))
        row.state = State::BurnedOut;
    else if (simulation.isDangerous(load.id))
        row.state = State::Dangerous;
    else if (row.fault != Fault::None)
        row.state = State::Faulted;
    else if (!socket)
        row.state = simulation.isOn(load.id) ? State::On : State::Off;
    return row;
}

} // namespace

std::optional<double> ResultRow::load() const
{
    if (limit == 0)
        return std::nullopt;
    return current / limit;
}

QList<ResultRow> resultRows(const Project &project, const Simulation &simulation)
{
    QList<ResultRow> rows = supplyRows(project, simulation);

    QList<PlacedDevice> devices = project.devices();
    std::ranges::stable_sort(devices, {},
                             [](const PlacedDevice &d) { return std::pair(d.row, d.module); });
    for (const PlacedDevice &d : devices) {
        rows.append({ .group = ResultRow::Group::Device,
                      .id = d.id,
                      .current = simulation.deviceCurrent(d.id),
                      .limit = d.parameters.value(u"ratedCurrent").toDouble(),
                      .state = deviceState(project, simulation, d),
                      .cause = simulation.tripCause(d.id) });
    }
    for (const Wire &w : project.wires()) {
        rows.append({ .group = ResultRow::Group::Wire,
                      .id = w.id,
                      .current = simulation.wireCurrent(w.id),
                      .limit = project.ampacity(w),
                      .state = wireState(simulation.wireHeat(w.id)) });
    }
    for (const PlacedLoad &l : project.loads())
        rows.append(loadRow(project, simulation, l));
    return rows;
}
