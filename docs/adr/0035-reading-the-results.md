# 0035. Reading the results

- **Status:** Accepted
- **Date:** 2026-11-27

## Context

F12b adds, behind "Show engineering details", an event log and a currents
table, so an engineer can read what the simulation computed closely and
after the fact. The log must hold the user's actions on the running circuit
as well as the simulation's events, in the order they happened, and never
disagree with the simulation. The status bar and the tutorial must not
change. Design:
`docs/superpowers/specs/2026-11-27-f12b-reading-results-design.md`.

## Decision

This refines 0014, 0030 and 0032.

- `Simulation` gets a second signal, `logged`. It carries every event of
  `occurred` plus log-only kinds: a device or load switched on or off, a
  fault set or removed, a fault resistance set, a voltage relay closing after
  its power-up delay, and a waiting or closed relay losing power.
- Log-only entries go into the same queue as the other events, before the
  solve their change causes, so an action always comes before its effects.
  `occurred` emits exactly what it emitted before.
- Each thing is logged once. A reset is the existing Cleared event that ends
  the trip, and a Replace the one that ends the burn, so neither gets an
  action entry. The surge button and the RCD test button already have their
  Surge and Tripped (test) events. A relay losing power while cut off stays
  the existing Cleared CutOff with 0 V.
- The table's rows come from the core `resultRows()`: current, limit, load,
  voltage and state for the supply, the devices by position, the wires and
  the loads.
- The log itself lives in the app. A line keeps copies of its device or wire
  from the moment it happened, so its rating and section stay as they were.
  It names its object as the project names it now (designations follow
  position, 0024), else by the name it last had.
- The Results dock sits at the bottom, under the canvas only, since the
  bottom corners belong to the side docks. It exists only while engineering
  details are on, and whether it was closed isn't saved.
- The log is cleared on New, Open and each tutorial step, so the replay that
  rebuilds a step leaves no lines.

## Rejected alternatives

- **Logging at the app's action gate** — the gate sees attempts, not
  outcomes: a click the simulation ignores would get a line and a reset
  would have to be guessed.
- **New kinds on `occurred`** — existing tests count its events, and the
  status bar would need to filter them.
- **Table values computed in the app** — the load, limit and state rules
  would then be tested only through the window.

## Consequences

- A new kind of simulation change that the user should be able to read
  needs a log-only kind or an `occurred` event, and a log text.
- The log grows without limit during a session; it is cleared only by the
  user, New, Open and the tutorial.
