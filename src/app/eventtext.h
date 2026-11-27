// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"
#include "core/simulation.h"

#include <QString>

#include <optional>

// The status bar text of an event that starts a condition, in the current language:
// "QF4 tripped: overload, 22.0 A on C16"; "" for Cleared.
[[nodiscard]] QString eventText(const Project &project, const SimulationEvent &event);
// The hint for a Cleared event, in the current language: "Voltage back to normal: 230 V"; "" if
// there is none.
[[nodiscard]] QString clearedText(const Project &project, const SimulationEvent &event);

// A log line's event, with its object as it was at that moment, so the line keeps that moment's
// rating and section, and its name for when the object is gone (ADR 0035).
struct LogEntry
{
    SimulationEvent event;
    std::optional<PlacedDevice> device{};
    std::optional<Wire> wire{};
    QString name{}; // the object's name when last seen; "" when the event has none (a surge)
    QString upstreamCurve{}; // a stairwell breaker event's, as it was
};
// The event with copies of its device or wire from the project as it is now.
[[nodiscard]] LogEntry logEntry(const Project &project, const SimulationEvent &event);
// In the current language: the status bar's text for an event that starts a condition, else the
// log's own ("QF4 reset", "Lamp 1 switched on"). Names the object as the project names it now,
// else by entry.name, which it updates; a wire with its conductor, "QF4 → Socket 3 L".
[[nodiscard]] QString logText(const Project &project, LogEntry &entry);
// "QF4", "Kettle", "Lamp 1", "Supply", "N bar"; the device's designation, else ""
[[nodiscard]] QString objectName(const Project &project, const QString &object);
// "QF4 → Socket 3", from the names of its ends
[[nodiscard]] QString wireName(const Project &project, const Wire &wire);
// "L", "N", "PE"
[[nodiscard]] QString conductorLetter(Conductor conductor);
