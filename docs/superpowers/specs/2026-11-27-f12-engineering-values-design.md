# F12 — Engineering values

Date: 2026-11-27 · Status: approved by the owner (2026-11-27)

Roadmap item: [F12](../../roadmap.md#f12-properties-and-engineering-details),
narrowed on 2026-11-27 (see Scope).
ADRs: [0007](../../adr/0007-electrical-model.md),
[0008](../../adr/0008-simulation-engine.md),
[0011](../../adr/0011-undo-redo.md),
[0012](../../adr/0012-internationalization.md),
[0014](../../adr/0014-progressive-disclosure.md),
[0016](../../adr/0016-electrical-reference-data.md),
[0023](../../adr/0023-catalog-schema.md),
[0024](../../adr/0024-placed-devices-and-designations.md),
[0029](../../adr/0029-live-simulation-state-and-contacts.md),
[0030](../../adr/0030-protection-faults-and-time.md),
[0031](../../adr/0031-project-files.md),
[0032](../../adr/0032-voltage-relay-surge-burning.md),
[0033](../../adr/0033-tutorial-steps-as-expected-actions.md).
Previous feature: [F11 design](2026-11-26-f11-tutorial-design.md).

## Intent

Today the simulation answers for a typical apartment. The supply has 0.4 Ω,
every wire is copper with the ПУЭ current rating for its section, breakers
are curve C with a 73 s thermal constant, appliances are plain resistances,
a wire inside the panel is 0.3 m long, and a short circuit has 0.001 Ω.

The owner's reason for F12, in their words: engineers "want to adjust the
precision of their model" (2026-11-27). An engineer modelling a real
installation puts in their own numbers, so the simulation answers for
*their* panel. For example: "Will QF3 trip at once on a short in the far
socket of this old building, with its long aluminium line and weak supply?"
That has a real answer only once the supply impedance, line length and
material are theirs.

So one test decides what belongs in F12: **does the value change what the
simulation computes?**

## Scope

The roadmap's F12 list was split on 2026-11-27 (owner approved):

- **F12, Engineering values (this design):** the "Show engineering details"
  setting and every value that changes the simulation's results. Files
  move to version 2.
- **F12b, Reading the results (next session):** the event log and the
  currents table. They help an engineer read results closely but change
  nothing in the model.
- **Moved to F16:** the full catalog in the palette. All four device types
  already have presets, and every rating is one click away in the
  properties panel, so it adds nothing until F16 brings new types.
- **Dropped:** editable designations. They make the model no more precise,
  and ADR 0024 decided against storing them. Labels such as "Kitchen" on a
  printout belong to F14 if wanted.

## Goals

### The setting

- **Settings → Show engineering details**: a checkable menu item, off by
  default, saved in the settings file, applied at once without a restart.
- Off: the window is exactly as it is today.
- On: the properties panel shows extra rows (below), and a click on the
  supply block selects it so its values show in the panel. Turning the
  setting off hides the rows and deselects the supply.
- **Values stay in effect while hidden.** A file made by an engineer
  behaves the same for everyone. The basic view has no marker for changed
  values (builder's call, see the list at the end).

### What becomes editable

Each value's default is today's behaviour, so a panel nobody touches
simulates exactly as before. That keeps the tutorial, its numbers and every
existing test unchanged.

**Devices** (selected device, details on)

| Value | Devices | Default | Allowed | Basic view |
|---|---|---|---|---|
| Curve | breaker, RCBO | from the preset (C) | B, C, D | read-only text, as now |
| Thermal time constant | breaker, RCBO, RCD, voltage relay (every type with `protection`) | the type's, 73 s | 1–1000 s | hidden |
| Upper limit | voltage relay | 250 V | 220–280 V | in the read-only "Limits" line, as now |
| Lower limit | voltage relay | 170 V | 120–210 V | same |
| Back-on delay | voltage relay | 15 s | 3–600 s | same |

- Curve: the catalog's breaker and RCBO types allow B, C and D (today only
  C). The simulation already has all three trip bands (B 3–5 In, C 5–10 In,
  D 10–20 In). The rating text on the device follows the curve ("B16").
- Relay limits: these three are what real relays let you set (DigiTOP,
  Welrok, EKF). The two limit ranges don't overlap, so lower < upper always
  holds. The recovery thresholds keep the type's gaps (upper − 5 V,
  lower + 3 V). Power-up delay (5 s), low-voltage delay (0.5 s) and the
  no-power threshold (50 V) stay type data.

**Wires** (selected wire, details on)

| Value | Wires | Default | Allowed | Basic view |
|---|---|---|---|---|
| Length | every wire | 0.3 m in the panel, 15 m to a load (as now) | 0.1–500 m | shown only for wires to a load, as now |
| Material | every wire | copper | copper, aluminium | hidden |
| Current rating (Iz) | every wire | the ПУЭ value for its section and material | 1–200 A | hidden |
| Heating time constant | every wire | 120 s | 10–1000 s | hidden |

- Length applies to **the whole cable** for wires to a load, as it does
  today. Material, section, current rating and heating constant are **per
  wire**, as section is today. A new wire is always copper, so the wire
  tool and the basic flow never meet a material rule; a cable may hold
  wires of different materials, as it may already hold different sections.
  For an old aluminium line the engineer sets each of its wires.
- Aluminium: resistivity 0.028 Ω·mm²/m (copper stays 0.0175). Current
  ratings from ПУЭ РК annex 1 table 5, "two single-core wires in one pipe"
  column, the same column the copper table uses (ADR 0016, 0023):

  | Section, mm² | 2.5 | 4 | 6 | 10 | 16 |
  |---|---|---|---|---|---|
  | Iz aluminium, A | 20 | 28 | 36 | 50 | 60 |

  Checked 2026-11-27 at <https://old.adilet.zan.kz/rus/docs/V1500010851>.
- **Aluminium 1.5 mm² is refused**, both ways (aluminium on a 1.5 mm² wire,
  or 1.5 mm² on an aluminium wire), with a hint like "Aluminium wire starts
  at 2.5 mm²." Table 5 has no 1.5 mm², and a wire without a current rating
  never heats, which is the "says all fine for a wire that overheats"
  anti-goal.
- The current rating shows the table value until the engineer types their
  own (for an installation method other than "in a pipe"). Changing the
  section or the material puts it back to the table value for the new
  wire.
- Heating time constant: ADR 0030 keeps wires at 120 s, never below the
  breakers' 73 s. With per-object values that can no longer be guaranteed,
  so **any value is allowed**. When a wire's constant is below the largest
  thermal constant among the panel's devices that trip on heat (breakers
  and RCBOs; an RCD or relay only warns), a note under the field says
  what that means: "Shorter than a breaker's (73 s): this wire can overheat
  before an overload trips the breaker."
- New wires drawn with the wire tool are copper with default values.

**Loads** (selected load, details on)

| Value | Loads | Default | Allowed | Basic view |
|---|---|---|---|---|
| cos φ | every load but the socket | 1.00 | 0.50–1.00 | hidden |
| Fault resistance | a load while it has a fault | 0.001 Ω for short circuit and earth fault, 1000 Ω for leakage (today's values) | 0.001–100 000 Ω | hidden |

- cos φ: power stays the real power P at 230 V. The load becomes an
  inductive impedance drawing P/(230·cos φ) at 230 V. The appliance's
  nominal 230 V is used whatever the supply voltage is set to, so at 210 V
  a kettle draws less, as a real one does. Defaults stay 1.00 for every
  type, so no basic result changes.
- Fault resistance belongs to the fault, so it follows ADR 0030's rules for
  faults: **live, not saved, not undoable**. It shows only while the load
  has a fault, and goes back to that fault's default when the fault changes
  or is removed. It lets an engineer try a high-resistance short that a
  breaker doesn't see magnetically, or a 10 mA leakage (23 kΩ) that a 30 mA
  RCD should not trip on.

**Supply** (click the supply block, details on)

| Value | Default | Allowed |
|---|---|---|
| Voltage | 230 V | 100–300 V |
| Loop impedance | 0.4 Ω | 0.01–10 Ω |
| Upstream (stairwell) breaker | C 50 A | curve B, C, D; rating from the breaker list (6–63 A) |

- Loop impedance is what an electrician measures with a phase–zero loop
  tester. The model keeps it on supply L only (ADR 0007), which gives the
  same short-circuit current.
- Voltage is the building's steady voltage, saved with the panel. The
  toolbar readout shows it. The surge still raises the source to 350 V for
  10 s and then returns to the set voltage. Setting 160 V lets an engineer
  see the relay's low-voltage cut-off.
- A click on a *tripped* supply still resets the stairwell breaker, as
  today, and doesn't select it.

### What the user sees

Properties panel with details on. Engineering rows sit under a small
"Engineering" heading so the basic rows above keep their place:

```
 QF3                          Wire                          Supply
 Circuit breaker              QF3 2 → Socket 1 L
 Rating   [16 A      ▾]       Section  [2.5 mm²  ▾]         Voltage         [230 V   ]
 Poles    1P                  Length   [15.0 m    ]         Loop impedance  [0.40 Ω  ]
 Curve    [C         ▾]       Applies to the whole cable…   Upstream breaker
 ── Engineering ──            ── Engineering ──               [C ▾]  [50 A ▾]
 Thermal time constant        Material [Copper    ▾]
          [73 s      ]        Current rating  [27 A  ]
                              Heating time constant [120 s]

 Kettle                       KV1
 Power    [2000 W   ]         Voltage relay
 Plugged into Socket 1        Rating [63 A ▾]   Poles 1P+N
 ── Engineering ──            Limits: off above 250 V and below 170 V; back on 15 s after…
 cos φ    [1.00     ]         ── Engineering ──
 Fault resistance             Upper limit [250 V]  Lower limit [170 V]  Back-on delay [15 s]
          [0.001 Ω  ]  ← only while it has a fault
```

With details off, the panel is today's: Rating, Poles, read-only Curve;
Section and, for a cable, Length; Power.

### Behaviour

- Every edit, fault resistance included, goes through the tutorial's gate.
  Every edit except fault resistance is one undo step and marks the file
  unsaved. Length on a cable is one step for the whole cable.
- An edit solves the circuit at once, like every design change. Heat
  already built up stays; a new time constant changes only how heat moves
  from then on. A relay delay already counting down keeps its remaining
  time; new relay settings apply from the next change of state.
- The "energized" check and the RCD test button's power check stay at half
  of the nominal 230 V, whatever the supply voltage is set to.
- Changing the supply's upstream breaker changes when the stairwell breaker
  trips. It stays hidden until it trips (ADR 0030).
- A consequence of today's rules that a weak supply makes reachable: a
  short that no breaker clears at once pulls the panel's voltage below
  50 V, so a voltage relay loses power and opens, then closes again 5 s
  after power returns and drops out again while the short lasts. Real
  relays brown out the same way. F12 adds no rule for it.
- Tutorial: the setting stays as the user left it. Engineering edits are
  never an expected step, so the step gate refuses them with its usual
  hint. The tutorial replays from an empty project, so it always runs on
  default values.
- Earth fault stays in everyone's load menu (builder's call, see the list
  at the end).

### Files: version 2

- Saving writes version 2 with the new saved values: device curve (already
  a parameter), thermal constant and relay settings, wire material, current
  rating and heating constant, load cos φ, and supply voltage, impedance
  and upstream breaker.
- A version 1 file opens through an upgrade step and simulates exactly as
  before (all defaults). The v1 fixtures keep opening.
- A saved file reopens with every value equal.
- A value outside its allowed range, or aluminium 1.5 mm², refuses the
  file, as every other editor rule does (ADR 0031).
- An older build opening a version 2 file says it is from a newer version,
  as it already does.
- Fault resistance, faults, trips, heat and the surge are still not saved.

### Scenario test

The roadmap's scenario, made concrete (the plan computes exact currents
from the solver):

1. Fresh window, details off. Select QF2: no thermal-constant row, curve is
   text. Select a socket cable: no material, current rating or heating
   rows. Click the supply: nothing is selected. Screenshot.
2. Settings → Show engineering details. The rows appear for a breaker, a
   wire, a load, the relay and the supply. Screenshots.
3. Tutorial fixture without KV1 (as in F10a's scenario, so the relay's
   brown-out doesn't hide the breaker), everything switched on, time
   paused. Supply loop impedance 2 Ω (typed). Short circuit in a socket:
   QF3 (C16) does **not** trip at once, because the short-circuit current
   (about 100 A) is under C's 160 A. Remove the fault.
4. Change QF3's curve to B. Short again: QF3 trips at once (B's 80 A is
   under the current). Assert model values and trip causes. Screenshots.
5. Undo: QF3 is C again. Save, open: every engineering value is equal.
6. Restart the window: the setting is still on.
7. Spot-check Russian and Kazakh screenshots of the panel with details on.

Unit tests in the core cover each value's effect: cos φ current, aluminium
resistance and rating, the 1.5 mm² refusal, rating reset on
section/material change, wire and device time constants, relay limits per
device, supply voltage and impedance, upstream breaker, fault resistance
per kind and its reset, and the v1→v2 upgrade.

## Non-goals

- Event log and currents table (F12b), full catalog in the palette (F16),
  editable designations (dropped).
- Presets and products for B and D curves (F16; F12 only allows the
  values).
- Project-wide defaults or bulk editing (approach C, rejected).
- Entering a datasheet time–current curve. The thermal constant is the
  model's own knob, and the engineer adjusts it to match.
- Editable surge voltage or duration, burn voltage, the 1.45 overheating
  factor, contact resistance, RCD residual current (10/100 mA come with
  F16), more cable materials or insulation types.
- Three-phase (F17).

## Anti-goals

- Anything in the basic flow that changes: with details off, a beginner
  sees and gets exactly what they get today.
- A combination of values that makes the simulation say "all fine" for a
  wire that would overheat (hence the aluminium 1.5 mm² refusal).
- Engineering values that undo, redo, save or open inconsistently.

## Constraints

- Core and app layering (ADR 0006): values, their effects and the file live
  in `panelcore`. The app only shows and edits them.
- Files: ADR 0031's upgrade rules. A device parameter the type doesn't list
  is refused by `Project::placement()` today, so how new device values are
  stored must keep the v1 fixtures opening.
- Every edit goes through the action gate (ADR 0033), including the new
  supply edit.
- Texts in ru/kk/en; the translation check must pass (ADR 0012, 0022).
- Red/green TDD, an offscreen GUI scenario test with screenshots, the full
  suite and the quality gates (ADR 0018).

## Approaches considered

Where the engineer edits (the owner left the how to the builder):

- **A. In the properties panel, per object** — **chosen.** Extra rows for
  the selected device, wire or load; the supply becomes selectable. One
  place to edit, as today, and what ADR 0014 already describes. Cost: an
  all-aluminium apartment means clicking each cable.
- **B. A separate engineering table** (tabs for supply, devices, wires,
  loads; every value in a grid). Fast bulk edits, but a second editing
  surface beside the properties panel, and it overlaps F12b's currents
  table.
- **C. A plus project defaults** (default material, cos φ and so on for new
  objects). Fewer clicks for an all-aluminium apartment, but a second layer
  of values to explain.

## Decided by the owner

- Why: engineers adjust the precision of their model (2026-11-27).
- The split into F12 / F12b, the catalog moving to F16, designations
  dropped (2026-11-27).

## Builder's calls (for the owner to check)

1. Values stay in effect when the setting is off, with no marker in the
   basic view.
2. Earth fault stays in the basic load menu (ADR 0030 put it there; it is
   the plainest demonstration of why PE matters).
3. Fault resistance is live with the fault: not saved, not undoable.
4. Aluminium 1.5 mm² is refused.
5. Any wire heating constant is allowed, with a note when it is below a
   device's.
6. A custom current rating goes back to the table value when section or
   material changes.
7. Material is per wire, like section; new wires are copper. Length stays
   cable-wide.
8. cos φ defaults to 1.00 for every type; nominal 230 V for load power.
9. The three relay settings and their ranges; recovery gaps fixed.
10. The supply is selectable only with details on.
11. Value ranges as in the tables.

## Left to the builder

How values are stored in the model and the file (overrides of catalog
defaults or full values, recorded in a new ADR), widget types and steps,
row order, the heading's look, wording and translations, the gate's action
kinds, and the roadmap update (F12 narrowed, F12b inserted, the full
catalog added to F16, B/D in F16 becoming presets and products).
