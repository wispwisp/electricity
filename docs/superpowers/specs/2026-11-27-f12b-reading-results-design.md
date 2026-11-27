# F12b — Reading the results

Date: 2026-11-27 · Status: draft for the owner

Roadmap item: [F12b](../../roadmap.md#f12b-reading-the-results).
ADRs: [0006](../../adr/0006-core-and-app-layering.md),
[0008](../../adr/0008-simulation-engine.md),
[0012](../../adr/0012-internationalization.md),
[0014](../../adr/0014-progressive-disclosure.md),
[0024](../../adr/0024-placed-devices-and-designations.md),
[0029](../../adr/0029-live-simulation-state-and-contacts.md),
[0030](../../adr/0030-protection-faults-and-time.md),
[0032](../../adr/0032-voltage-relay-surge-burning.md),
[0033](../../adr/0033-tutorial-steps-as-expected-actions.md),
[0034](../../adr/0034-engineering-values.md).
Previous feature: [F12 design](2026-11-27-f12-engineering-values-design.md).

## Intent

F12 let an engineer put their own numbers into the model ("engineers want to
adjust the precision of their model", owner, 2026-11-27). F12b lets them
**read what the model then computes**, closely and after the fact. It was
split from F12 on 2026-11-27 because it changes nothing in the model.

Today the results are scattered and short-lived: current labels on the
canvas (devices and wires only, small, overlapping on a busy panel), wire
and glow colours, and a status bar that shows only the newest event. An
engineer asking F12's question, "Will QF3 trip at once on a short in the far
socket of this old building, with its long aluminium line and weak supply?",
needs to see how loaded each part is, what voltage reaches the far socket,
and the order in which things happened.

ADR 0014 already places both tools behind **Settings → Show engineering
details**: a beginner never sees them.

## Goals

### The Results panel

- A dock along the bottom of the window titled **Results**, with two tabs:
  **Log** and **Currents**.
- It exists only while "Show engineering details" is on. Turning the setting
  on shows it; turning it off hides it.
- It can be closed with its ✕ to give the canvas its space back, and
  reopened from **View → Results** (a checkable item, shown only while the
  setting is on).

### Currents tab (owner chose B: current against its limit, plus voltage)

One row per object, grouped and in panel order, updated live after every
solve and every time step, as the canvas labels are.

```
 Log | Currents
 Object                              Current  Limit   Load   Voltage  State
 Supply                              22.3 A   C50     45 %   221 V    on
 Devices
 QF1  C40                            22.3 A   40 A    56 %            on
 QD1  40 A 30 mA                     22.3 A   40 A    56 %            on
 QF4  C16                            22.0 A   16 A   138 %            on        ← orange
 Wires
 Supply → QF1   L  10 mm² Cu         22.3 A   57 A    39 %            normal
 QF4 → Socket 3 L  2.5 mm² Cu        22.0 A   27 A    81 %            normal
 Loads
 Washing machine (Socket 3)           9.6 A                   219 V   on
 Lamp 2                               0.04 A                  226 V   on
```

(Numbers illustrative.)

| Group | Current | Limit | Load | Voltage | State |
|---|---|---|---|---|---|
| Supply (one row) | through the stairwell breaker | its curve and rating, e.g. C50 | current ÷ rating | at the panel input, L to N of the supply terminals | on; tripped and why; surge |
| Devices | the device's current as its canvas label shows it | rating In | current ÷ In | — | on, off, tripped and why; an RCD or relay overloaded; a relay's on, off, waiting |
| Wires | the wire's current | its current rating Iz (own or table, F12) | current ÷ Iz | — | normal, overloaded, overheating |
| Loads | what it draws | — | — | across its terminals | on, off, burned out, its fault, dangerous |

- **The supply row** shows the stairwell breaker's rating. With details on
  it is already shown in the supply's properties (F12), so this reveals
  nothing ADR 0030 hides from a beginner.
- **A wire row is named** by its two ends, its conductor (L, N, PE), its
  section and its material, because several wires can join the same two
  objects ("Lamp 1 → Lamp 2" is three wires).
- **Colours follow the canvas:** a Load above 100 % is orange; the State of
  an overloaded wire or RCD is orange, of an overheating wire or a tripped
  device red (theme colours, ADR 0013).
- **Clicking a row selects that object** on the canvas and in Properties
  (the supply row selects the supply, which is selectable with details on).
- Not included: sorting, filtering, exporting the table.

### Log tab (owner chose B: simulation events plus the user's actions on the running circuit)

A running list, oldest at the top, each line stamped with **simulated
seconds** (the clock trips run on, so a trip time can be compared with a
breaker's curve).

```
 Log | Currents                                              [Clear]
   0.0 s  QF4 switched on
   0.0 s  Washing machine switched on
 163.2 s  QF4 tripped: overload, 22.0 A on C16
 170.5 s  QF4 reset
 171.0 s  Kettle: short circuit
 171.0 s  QF3 tripped: short circuit, 371 A on C16
 175.0 s  Kettle: fault removed
 180.0 s  Voltage surge: 350 V
 180.0 s  KV1 switched off: 350 V, above 250 V
 190.0 s  Voltage back to normal: 230 V
```

What gets a line:

- **Every simulation event**, with the status bar's existing wording:
  trips, wire and RCD overloads, overheating, danger, relay cut-offs,
  surges, burned appliances.
- **The end of each condition**, with new wording where none exists today:
  e.g. "Wire QF4 → Socket 3 L back to normal", "QD1 no longer overloaded",
  "Lamp 1 no longer dangerous", "KV1 switched back on", "Voltage back to
  normal: 230 V".
- **A voltage relay switching by itself** outside a cut-off, which the
  simulation doesn't report today: its first close 5 s after power arrives
  ("KV1 switched on: 230 V") and its drop-out when it loses supply, e.g.
  because QF1 was switched off or tripped ("KV1 lost power"). Without them
  the log can't explain why the loads got power 5 s after QF1. These are
  log-only: the status bar stays as it is.
- **The user's actions on the running circuit:** a device handle or a load
  switched on or off; a fault set or removed; a fault resistance set; the
  surge button; an RCD's test button; the stairwell breaker reset; Replace.
- **Each thing once.** Resetting a tripped device reads "QF4 reset", not a
  switch-on plus a cleared trip; Replace reads "TV replaced", not a replace
  plus a cleared burn.
- **An action that changes nothing gets no line** (e.g. a click the
  simulation ignores, or a refused action).
- **An action comes before what it causes**, even at the same simulated
  moment: the short, then QF3's trip.

What doesn't get a line: design edits (placing, moving, wiring, changing
values), including **plugging or unplugging an appliance**, which is a design
edit and is in the undo history.

Behaviour:

- **Starts over** on New and Open (simulated time restarts at 0 and ids are
  reused per file, ADR 0031) and at **each tutorial step** (the step's
  replay of earlier actions doesn't appear). **Clear** empties it by hand.
- **Clicking a line** selects its object, as in the table; nothing happens
  for an object that no longer exists.
- **Switching language rewrites the log** in the new language. A line about
  a deleted object is rewritten too, with the name the object last had.
- **Numbers in a line are those at the moment it happened** (current,
  rating, section, voltage), as the status bar's trip text already keeps
  the rating at the trip.
- **A wire's lines name its conductor**, as its table row does ("Wire
  QF4 → Socket 3 L overheating: …"); the status bar's wording stays as it
  is.
- **The log always records**, also while the panel is closed or the setting
  is off, so turning details on mid-experiment shows the history.
- **Actions the tutorial carries out for the learner** during the current
  step get lines, as they happen in the circuit; the replay of earlier steps
  when a step is rebuilt doesn't.
- Not included: copying, exporting or saving the log, filtering it, a limit
  on its length.

### Unchanged

- The status bar keeps showing exactly what it shows today; the user's
  actions never appear there.
- The tutorial behaves as today.
- Nothing new is saved in project files; no file version change.

## Non-goals

- Exporting or saving the log or the table; sorting or filtering.
- Design edits in the log.
- Heat build-up %, touch voltage, relay input voltage or other solved
  values in the table (owner chose B over C).
- A simulated clock in the toolbar (F09 non-goal stands).
- Voltage-drop percentages or design-rule judgements (product design:
  "only what the simulation shows").

## Anti-goals

- Anything a beginner sees changing: with details off, the window is
  exactly today's.
- A log or table that disagrees with the simulation: a line for something
  that didn't happen, a missing line for something that did, or a cause
  logged after its effect.

## Constraints

- Core and app layering (ADR 0006): the log's contents and the table's
  values come from `panelcore`; the app only shows them.
- Texts in ru/kk/en; the translation check must pass (ADR 0012, 0022).
- Red/green TDD; an offscreen GUI scenario test with screenshots; the full
  suite and the quality gates (ADR 0018).
- New architectural decisions get an ADR (next number 0035).

## Approaches considered

How it is built (the owner left the how to the builder):

- **A. The simulation reports the user's actions as it carries them out —
  chosen.** Alongside its events, `Simulation` reports switching, faults,
  fault resistance, surge, test, stairwell reset and Replace at the moment
  each one takes effect. A core log keeps them in order; a core function
  builds the table's rows (current, limit, load %, voltage, state). The app
  only displays them. The core knows the real outcome (a reset is a reset;
  a no-op gets no line), the order is right by construction, and all of it
  is covered by fast core tests.
- **B. The app logs at the action gate.** No change to `Simulation`, but the
  gate sees attempts, not outcomes: a click that changes nothing would get
  a line, a reset would have to be guessed, and the rules would be
  testable only through the window.
- **C. The app builds the table straight from the simulation's getters.**
  Fewer types, but load %, limits and the over-limit rules would be tested
  only through the GUI.

## Decided by the owner

- Table rows show current against its limit, plus voltage at loads (B),
  2026-11-27.
- The log holds simulation events plus the user's actions on the running
  circuit (B), 2026-11-27.
- Played back and confirmed ("all ok", 2026-11-27): the table's grouping,
  supply row, wire naming, colours, row click selects, no sorting, filtering
  or export; the log's lines, "QF4 reset" once, plugging not logged,
  simulated seconds, clearing on New, Open and each tutorial step, the Clear
  button, line click selects, language switch rewrites, no copy or export;
  the panel appearing with the setting, closable, reopened from View →
  Results.

## Builder's calls (for the owner to check)

1. Approach A.
2. The State cell carries the canvas colours; the Load cell turns orange
   above 100 %.
3. Lines name objects as they are named now (designations follow position,
   ADR 0024); a line about a deleted object keeps the name it last had.
4. Closing the panel isn't remembered: each launch with details on shows it.
5. A voltage relay's own close and loss of power get log lines (raised by
   the design review; follows from "every simulation event").
6. The log records while hidden; numbers stay as at the moment; a wire's
   lines name its conductor in the log only; the tutorial's own actions in
   the current step get lines.

## Left to the builder

Column widths and headers, the panel's default height, exact wording and
translations, how a socket's row reads, how values below 0.005 A read, how
actions are carried from `Simulation` (a new signal or new event kinds), how
the log keeps text for deleted objects, the scenario test's exact numbers
(computed from the solver), the new ADR, and the roadmap update.

## Scenario test

The roadmap's scenario, made concrete:

1. Fresh window, details off: no Results panel, no View → Results.
   Screenshot.
2. Settings → Show engineering details: the panel appears with Log and
   Currents. Screenshot.
3. Tutorial fixture, everything switched on by clicks, a washing machine on
   QF4's socket line: the Currents tab shows QF4 above its 16 A with Load
   above 100 % in orange, and each load's voltage. Screenshot.
4. Step simulated time until QF4 trips (≈ 163 s, F09): the Log shows the
   switch-ons, "KV1 switched on" 5 s after power reached it, then "QF4
   tripped: overload, … on C16" at that time; the table shows QF4 tripped.
   Screenshot.
5. Short circuit on an appliance on QF3's line: the Log shows the fault line
   and then QF3's short-circuit trip at the same time. Screenshot.
6. Click a table row and a log line: the object is selected. Clear empties
   the log; ✕ closes the panel and View → Results brings it back.
7. Russian and Kazakh screenshots of both tabs; New empties the log.

Core unit tests cover: each user action's line and its order before its
effects; reset and Replace logged once; no line for an action that changes
nothing; the end of each condition; the table's rows, limits, load %,
voltages and states for the supply, each device type, wires and loads.
