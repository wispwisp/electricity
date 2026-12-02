// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/simulation.h"

#include <QList>
#include <QString>

#include <cstdint>
#include <optional>

class Project;

// A row of the currents table: an object's current against its limit, a voltage and a state, at
// the simulation's latest solve or step (ADR 0035).
struct ResultRow
{
    enum class Group : std::uint8_t { Supply, Device, Wire, Load };
    enum class State : std::uint8_t {
        None,
        On,
        Off,
        Tripped,
        Overloaded,
        Overheating,
        Normal,
        Waiting,
        CutOff,
        NoPower,
        Surge,
        BurnedOut,
        Faulted,
        Dangerous
    };
    Group group = Group::Supply;
    QString id{};       // SupplyBreakerId, a three-phase supply's terminal, a device, wire or load
    double current = 0; // A
    double limit = 0;   // A: the stairwell breaker's rating, In or Iz; 0 for a load and supply:N
    std::optional<double> voltage{}; // V: supply L–N at the panel input, or across a load
    State state = State::None;
    TripCause cause = TripCause::None;                // Tripped
    Fault fault = Fault::None;                        // Faulted, Dangerous
    [[nodiscard]] std::optional<double> load() const; // current / limit; none when limit is 0
};

// The supply, the devices by (row, module), the wires and the loads in project order. A three-phase
// supply has four rows, supply:L1 to supply:L3 and supply:N, which has only its current.
[[nodiscard]] QList<ResultRow> resultRows(const Project &project, const Simulation &simulation);
