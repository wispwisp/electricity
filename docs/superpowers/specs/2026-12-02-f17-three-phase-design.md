# F17 — Three-phase panels

Date: 2026-12-02 · Status: approved by the owner (2026-12-02)

Roadmap item: [F17](../../roadmap.md#f17-three-phase-panels).
ADRs: [0007](../../adr/0007-electrical-model.md),
[0008](../../adr/0008-simulation-engine.md),
[0013](../../adr/0013-dark-theme-and-svg-art.md),
[0014](../../adr/0014-progressive-disclosure.md),
[0016](../../adr/0016-electrical-reference-data.md),
[0023](../../adr/0023-catalog-schema.md),
[0027](../../adr/0027-wires-roles-colours-routes.md),
[0028](../../adr/0028-loads-plugging-cables.md),
[0030](../../adr/0030-protection-faults-and-time.md),
[0031](../../adr/0031-project-files.md),
[0032](../../adr/0032-voltage-relay-surge-burning.md),
[0033](../../adr/0033-tutorial-steps-as-expected-actions.md),
[0034](../../adr/0034-engineering-values.md),
[0035](../../adr/0035-reading-the-results.md),
[0036](../../adr/0036-parts-list.md),
[0037](../../adr/0037-panel-printout.md),
[0038](../../adr/0038-single-line-diagram.md),
[0039](../../adr/0039-catalog-extension.md).
Previous feature: [F16 design](2026-12-01-f16-catalog-extension-design.md).

## Intent

**Who it is for (owner, 2026-12-02): owners of private houses with a
three-phase 15 kW feed.** They are not electricians. The product's purposes
(learn, design a real installation, get a parts list, check the protection)
apply to them unchanged.

What is different for them, as read by the builder and confirmed in the
playback: 15 kW is about 22 A per phase, so the main breaker is taken as C25
and each phase carries only about 5.7 kW. They have to **spread the loads
over the phases**, and a **PEN break** can put up to 400 V into their sockets
and a dangerous voltage on metal cases. The app should make both visible.

## Goals

### A three-phase project

- **File → New three-phase panel** starts a project with the supply
  `L1 L2 L3 N PE` and the 24-module enclosure. It asks about unsaved changes
  as New does and is locked during the tutorial as New is (ADR 0033).
- Plain **New, the first launch and the tutorial stay single-phase.** A
  single-phase project looks and behaves exactly as before F17.
- A project is single-phase or three-phase for life; it can't be converted.
- Saved and opened with its supply (project file version 4).

The house panel the feature is designed around, 21 of 24 modules:

```
Supply L1 L2 L3 N PE
Row 1  QF1 3P C25 │ KV1 (L1) │ KV2 (L2) │ KV3 (L3)
Row 2  QD1 4P 40 A 30 mA │ QF2 3P C16 cooktop
       QF3 lights L1 │ QF4 sockets L1 │ QF5 sockets L2
       QF6 kitchen L3 │ QF7 water heater L2
```

It is the test fixture, not a template in the app. One existing voltage relay
per phase, so only the bad phase goes off. One 4P RCD, because enclosures have
a single N bar; the accepted cost is that one leak turns off the whole house.

### Devices, loads and palette

- Devices: **breaker 3P and 4P**, **RCD 4P**, **switch-disconnector 3P and
  4P**. One module per pole. All poles switch and trip together; an overload
  on one phase trips the whole device.
- Loads, wired, each with an original picture (ADR 0013):
  - **three-phase cooktop**, 7000 W, terminals L1 L2 L3 N PE, a third of its
    power between each phase and N (about 10 A per phase);
  - **pump motor**, 3000 W, cos φ 0.8, terminals L1 L2 L3 PE, no N, a third
    of its power between each pair of phases (about 5.4 A). It **stops if a
    phase is missing**.
- A single-phase load is on the phase of the breaker that feeds it.
- The palette has a **Three-phase group only in three-phase projects**, with
  the five device kinds and the two loads. The existing groups stay.

### Wires

- **L1 brown, L2 black, L3 grey** (ADR 0013), N blue, PE yellow-green. Black
  has a light edge so that it shows on the dark theme.
- A **jumper takes the colour of the phase wire already at its terminal**.
- **Cables to single-phase loads stay brown**, like real 3-core cable.

### Watching it

```
Simulation  ▶ ×10   L1 17 A  L2 12 A  L3 24 A   N 10 A
Hint: L3 has the most connected. Move a line to L2.
```

- The Simulation toolbar shows the **live current of each phase and of N**. A
  phase turns orange above the main breaker's rating.
- The **balance hint** counts everything connected, switched on or not, so it
  doesn't flicker with the kettle. It shows when the busiest and the quietest
  phase differ by more than 30 %, and names the busiest and the quietest.
  - Source of the limit: СП 256.1325800.2016 (10.5), earlier СП 31-110 (9.5),
    "no more than 30 % within one panel", as quoted by secondary sources
    ([220blog.ru](https://220blog.ru/pro-raschet/raspredelenie-odnofaznyx-ep-po-fazam.html),
    [rostokelectro.ru](https://rostokelectro.ru/perekos-faz-asimmetriya-faz/)).
    These are Russian codes. The text of СП РК 4.04-106 wasn't found; the ADR
    says so.
- The existing **surge button raises all three phases** to 350 V.
- The **Currents table** has one supply row per phase, plus N.

### PEN break

- With engineering details on, right-click the supply → **PEN break**, then
  **Restore PEN**. Live simulation state, like faults: not saved, not
  undoable, cleared by New and Open. Three-phase projects only: in an
  apartment the result depends on the neighbours' loads, which the app
  doesn't know.
- The break is upstream of the TN-C-S split. N and PE stay joined to each
  other and lose the star point, so N and PE shift by the imbalance.
- The house has no earth rod of its own, the worst case.
- Expected, and shown by the simulation rather than by special rules:
  - the lightly loaded phases rise (about 375 V with 24 A on L3 and 1 A each
    on L1 and L2), the heavily loaded one falls (27 V), and metal cases carry
    the shift (203 V);
  - appliances above 300 V burn (ADR 0032);
  - voltage relays cut off first and nothing behind them burns;
  - the RCD doesn't trip, because the voltage reaches the cases through PE.
- The status bar **warns that metal cases carry N V** while the PE is above
  50 V (ADR 0030).

### Single-line diagram

```
Supply 400 V · feed 5×6 mm²
L1 3.9 kW · L2 2.8 kW · L3 5.5 kW
     QF1 C25 3P
     KV1–KV3 63 A
     QD1 40 A 30 mA 4P
  ┌─────┴──┬───────┐
 QF2 C16  QF3 C10  QF4 C16
 L1 L2 L3   L1       L1
```

- A **Phase row** in the line table. The header gives each phase's power and
  calculated current, and the total power. There is no total current: a sum of
  three phase currents can't be compared with the main breaker.
- **Single-phase devices of one type on separate phases are drawn as one
  symbol**, "KV1–KV3 63 A", when they share a feeder and at least one device
  or load after them takes more than one of their phases. They may feed
  several such devices. If some differ in rating, the symbol lists each
  designation with its rating. Otherwise they are drawn as separate branches.
- **If a phase skips its relay**, a warning names the phase and the relays
  the others pass through (exact rule: builder's call 14).
- New warnings: **two phases joined**; **a single-phase load between two
  phases** (400 V).
- The neutral checks stay (ADR 0038), and existing warnings apply per phase,
  each shown once. **A 3P device has no N pole, so a line's N isn't expected
  to pass through it**; today's rule "two or more contacts means it has an N
  pole" must not be applied to it. A 4P device has one.
- Wiring the merge can't place gets a warning, never a guessed drawing.
- In a single-phase project the diagram is unchanged.

### Other outputs

- **Parts list:** 3P and 4P devices with real products of IEK, EKF, Schneider
  Electric, ABB and Chint, under F16's rule: one commonly sold series per kind
  and brand, every value it sells, a source on the manufacturer's own domain
  and an access date; what can't be verified stays out, and its model cell is
  empty. Cables show as 5×2.5 and so on (ADR 0028's cable rule).
- **Printout:** the phase colours.

### Unchanged

The tutorial, the single-phase basic flow, the solving method, the voltage
relay type and its settings.

## Non-goals

- Converting a panel between single-phase and three-phase.
- 3-pole comb busbars, 4P RCBOs, a three-phase voltage relay.
- A three-phase tutorial or template panel.
- A PEN break in single-phase projects; a house earth electrode.
- Motor rotation direction, starting current, a stalled motor overheating.
- Several N bars, so one RCD per phase with separate N bars isn't possible.
- Judging the design beyond the balance hint (product non-goal).

## Anti-goals

- Any visible change for someone making a single-phase panel.
- A diagram that looks right while the wiring is wrong: a phase missing, two
  phases joined, or a phase that skips a relay, with no warning.
- An invented product, article number or source.
- A hint that flickers as appliances are switched.

## Constraints

- Core and app layering (ADR 0006). Catalog data in `resources/catalog/*.json`
  validated by the loader; today it demands L, N, PE on every wired load, and
  one supply is fixed in code (`Project::DefaultSupplyId`).
- The results of single-phase solves, files and diagrams stay the same; the
  existing tests guard that and are not changed to make them pass. A test that
  pins something F17 deliberately changes (such as the file version number) is
  reported to the owner.
- File version 4; v3→v4 only bumps the version; v1–v3 open as before.
- New user actions go through the gate (ADR 0033) and are refused in the
  tutorial.
- Texts in ru/kk/en; the translation check passes (ADR 0012, 0022).
- Red/green TDD, offscreen scenario tests with screenshots, the full suite and
  the quality gates (ADR 0018). New decisions go to ADR 0040; the roadmap is
  updated.

## Approaches considered

All use the existing simulation with the phases at 0°, −120° and +120°,
because only that gets the N current and the PEN break right.

- **A. Extend what exists and trace each phase in turn — chosen by the
  owner.** L1, L2 and L3 become conductors beside L; a project has a
  single-phase or a three-phase supply. The diagram runs today's trace once per
  phase and merges the three. A single-phase panel is one run. Cost: new
  merging code, and a warning for wiring too strange to merge.
- **B. Extend what exists, but rewrite the trace to follow all phases at
  once.** Cleaner in the end and better with strange wiring, but it replaces
  the whole F15 trace and could break diagrams that work today.
- **C. A separate three-phase mode beside the single-phase one.** Safest for
  today's panels, but every later fix is made twice.

## Decided by the owner (2026-12-02)

- The audience: owners of private houses with a three-phase 15 kW feed.
- One session, not split; the owner was offered a split into F17 and F17b.
- The house panel, the building and watching part, and the PEN break and
  outputs part, each confirmed as played back.
- Approach A.
- Earlier, in the roadmap and ADRs: the phase colours; the PEN break in the
  supply's context menu with engineering details on, not saved in the file.

Order of work, as told to the owner: the diagram comes right after the
simulation, so that it isn't squeezed in last.

## Builder's calls (for the owner to check)

These weren't in the conversation.

1. **Upstream breaker:** the hidden breaker before the panel is 3-pole and
   defaults to **C32**, one step above the C25 main, so the user's own main
   trips first (single-phase: C50 over C40). In three-phase projects its
   texts say "breaker at the meter" instead of "stairwell breaker".
2. **Toolbar during a PEN break:** the supply readout, normally "Supply
   230 V", shows the three phase voltages to N.
3. **"The main breaker's rating"** for the orange phase is that of the
   breaker nearest the supply that all three phases pass through; without one,
   the upstream breaker's.
4. **The hint** appears in the status bar in place of "Ready", after any
   active condition. It compares calculated currents, (largest − smallest) /
   largest, and stays hidden until the busiest phase has at least 10 A
   connected, so a half-built panel isn't nagged.
5. **Colour rule, three-phase projects only**, fixed at creation and stored
   (ADR 0027): a wire whose other end is a single-phase load's L is brown L.
   Otherwise the first clicked end decides: by its own L1, L2, L3, N or PE
   role, else by the phase or N wire already on it, else by the one on the
   other end of the same pole. If it gives nothing, the second end is asked
   the same way, then today's rule applies. So wires drawn from the supply
   onwards get the right colour through QF1, KV1–KV3 and QD1.
6. **3P and 4P in the properties panel's poles list** appear only in
   three-phase projects.
7. **A stopped pump** shows as not running but still draws the current of its
   remaining phases. It runs when all three voltages between phases are above
   70 % of 400 V.
8. **Faults on three-phase loads** use L1. A short circuit is L1–N for the
   cooktop and L1–L2 for the pump; leakage and earth fault are from L1.
9. **Neither new load burns** on a surge, like the existing cooktop.
10. **One more warning:** a three-phase device or load that doesn't get all
    three phases, or gets one twice.
11. **"400 V"** on the diagram is the phase voltage setting × √3, rounded to
    10 V (230 → 400, 220 → 380).
12. **Relays cycling during a PEN break:** with the PEN still broken, relays
    reconnect after their delays and cut off again. That is what real ones do;
    there is no special rule.
13. **Presets** (three-phase group): breaker 3P C25 "house main", breaker 3P C16 "three-phase
    cooktop", breaker 4P C25, RCD 4P 40 A 30 mA type A, switch-disconnector 3P
    and 4P 63 A. The RCD 4P keeps the RCD type's allowed ratings unless the
    research shows brands don't sell them.
14. **When a phase "skips its relay":** (a) a device or load that takes several
    phases gets some through a voltage relay and some not; or (b) a phase feeds
    loads and has no relay anywhere, while another phase has one. A single line
    taken off before complete relays gives no warning, as in single-phase
    panels today.
15. **A wire in parallel with a relay** keeps today's "bypassed" warning and
    adds no second one; the relay stays in the merged symbol, marked. A relay
    with no feed, its phase wired past it, gives today's "no feed" warning and
    the skipped relay warning.

## Left to the builder

The SVG drawings; wording and translations; the exact look of the toolbar
readouts; terminal names and catalog schema details; the merge algorithm and
the data it produces; how the supply rows are identified in the results; which
series to pick per brand and how the research is split; how the scenario below
is split across GUI tests; ADR 0040 and the roadmap update.

## Scenario test

**Fixture:** the house panel above. QF3 has two lamps (L1), QF4 a double socket
with a kettle (L1), QF5 one with a TV (L2), QF6 one with a kettle and a heater
(L3), QF7 one with nothing plugged in (L2; the water heater is left out so that
the hint's result is clear), QF2 the three-phase cooktop. The variant "without
relays" has QF1 wired straight to QD1. Unless a step says otherwise, QF1, QD1
and the line breakers are on, and so are the plugged-in appliances; the lamps
and the cooktop are off. Voltages and currents below are worked out by hand
before wire and supply impedance.

1. **New project.** File → New three-phase panel: supply L1 L2 L3 N PE, 24
   modules, the Three-phase group in the palette. Plain New: no group, as
   before. Screenshots, also in Russian and Kazakh.
2. **Building.** Drag Breaker 3P C25 and RCD 4P in and wire L1, L2, L3 from
   the supply through QF1 by clicks: stored colours L1, L2, L3 on both sides
   of QF1; a cable to a lamp is brown. Screenshot with the black wire on the
   dark theme.
3. **Unbalanced loads.** Fixture without relays: 2000 W on L1, 120 W on L2,
   4000 W on L3. Expected live: 8.7, 0.5 and 17.4 A, N 14.6 A. The toolbar and
   the Currents table agree. Connected, with the cooktop and lamps counted:
   18.9, 10.7 and 27.5 A, so the hint names L3 as the busiest and L2 as the
   quietest. Screenshot.
4. **PEN break without relays.** Details on, supply menu → PEN break: the TV
   burns, its event giving about 344 V. Settled, with the TV gone: about 266 V
   on L1, 351 V on L2, 133 V on L3 on the toolbar; metal cases carry about
   133 V and the status bar says so; QD1 stays on. Restore PEN clears the
   warning. Screenshot.
5. **PEN break with KV1–KV3** closed (after their power-up delay): nothing
   burns. Screenshot.
6. **Overload on one phase** trips all poles of QF1.
7. **Pump:** runs on three phases; with one phase's wire deleted it stops.
8. **Diagram** of the fixture: QF1, KV1–KV3 as one symbol, QD1, the lines with
   their Phase row, no warnings. A wire in parallel with KV3 gives only the
   bypassed warning; KV3's phase wires deleted and L3 wired from QF1 to QD1
   gives "KV3: no feed" and the skipped relay warning; L1 joined to L2 gives
   the joined phases warning; a lamp between L1 and L2 gives its warning;
   Ctrl+Z clears each. Screenshots of the tab and the exported page.
9. **Parts list** with EKF: 3P and 4P rows with models where EKF makes them,
   and a 5-core cable for the cooktop.
10. **Files:** save, New, open: equal (version 4); the v1, v2 and v3 fixtures
    open unchanged.

Core unit tests cover: phase angles and the N current of balanced and
unbalanced loads; a short between phases; 3P and 4P trips opening all poles;
4P RCD residual current with unbalanced loads (no trip) and with leakage
(trip); the upstream breaker; the PEN break's voltages, its touch voltage and
its clearing; the merge rules and every new warning; the colour rule; the
catalog entries; the file round trip and upgrade.
