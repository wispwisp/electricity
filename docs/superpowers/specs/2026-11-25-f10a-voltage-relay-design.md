# F10a — Voltage relay, voltage surge, burned appliances

Date: 2026-11-25 · Status: approved by the owner (2026-11-25)

Roadmap item: [F10a](../../roadmap.md#f10a-voltage-relay) (inserted before F11 on 2026-11-25; numbers of later
features are unchanged so older documents keep pointing at the right ones).
ADRs: [0006](../../adr/0006-core-and-app-layering.md),
[0007](../../adr/0007-electrical-model.md),
[0008](../../adr/0008-simulation-engine.md),
[0009](../../adr/0009-component-catalog.md),
[0011](../../adr/0011-undo-redo.md),
[0012](../../adr/0012-internationalization.md),
[0013](../../adr/0013-dark-theme-and-svg-art.md),
[0014](../../adr/0014-progressive-disclosure.md),
[0016](../../adr/0016-electrical-reference-data.md),
[0017](../../adr/0017-tutorial-engine.md),
[0023](../../adr/0023-catalog-schema.md),
[0024](../../adr/0024-placed-devices-and-designations.md),
[0029](../../adr/0029-live-simulation-state-and-contacts.md),
[0030](../../adr/0030-protection-faults-and-time.md),
[0031](../../adr/0031-project-files.md).
Previous feature: [F10 design](2026-11-24-f10-project-files-design.md).

## Intent

The owner wants the tutorial (F11) **to show that a voltage relay saves
appliances from surges**. Voltage relays are in most apartment panels in
Kazakhstan because of grid surges (ADR 0016), and they were planned for F16.
The relay sits in the middle of the tutorial panel's wiring
(QF1 → relay → QD1), so adding it after the tutorial would mean redoing half
the tutorial. The owner chose to build the relay first, as its own feature,
and the tutorial next (2026-11-25).

For the relay to visibly save something, three things are needed, and F10a
builds all of them:

1. **A voltage surge** the user can cause: a button in a simulation panel
   (owner's request).
2. **Appliances that burn out** in a surge when nothing protects them
   (owner's choice A).
3. **The relay**: a real device in the palette that cuts the power on a bad
   voltage and switches it back on by itself.

The lesson in one sentence: press "Voltage surge" on a panel without a relay
and the TV, lamps and microwave burn; press it on a panel with one and the
relay cuts the power for a moment, then everything carries on.

The basic flow stays as simple as F05–F10: one new device that is placed and
wired like the others, one new button, one new item in a load's menu.

## Goals

### What the user sees

```
 ↶ ↷ │ Wire [2.5 mm² ▾]  ║  Time ⏸ ×1 ×10 ×60 │ Supply 230 V │ ⚡ Voltage surge
                           during a surge:     │ Supply 350 V │ (pressed, red)

   QF1      KV1      QD1    QF2 QF3 QF4
 ┌──┬──┐ ┌─────┐ ┌──┬──┐ ┌──┐┌──┐┌──┐          ┌──────────┐
 │▀▀│▀▀│ │ L N │ │▀▀│▀▀│ │▀▀││▀▀││▀▀│          │  ▓▓▓▓▓▓  │  TV, burned:
 │  │  │ │[352]│ │  │  │ │  ││  ││  │          │  ▓ ✷  ▓  │  dark picture,
 │C40  │ │ 63 A│ │40 A │ │C10│C16│C16│          │  ▓▓▓▓▓▓  │  burn mark
 └──┴──┘ │ L N │ └──┴──┘ └──┘└──┘└──┘          └──────────┘
         └─────┘   display red: cut off for overvoltage
```

### The simulation panel

- A second toolbar, **Simulation**, to the right of the editing toolbar.
  The time controls (Time, Pause, ×1, ×10, ×60) move into it from the
  editing toolbar; it adds a **supply voltage readout** ("Supply 230 V") and
  a **Voltage surge** button with an original lightning icon.
- The readout shows the supply's voltage: 230 V normally, 350 V in red
  during a surge.
- The look is the builder's call; the owner may restyle it later.

### The voltage surge

- One click on **Voltage surge** raises the supply voltage to **350 V for
  10 s of simulated time** (1 s on screen at ×10), then it returns to 230 V
  by itself. While the surge lasts the button shows pressed, and a click on
  it does nothing.
- 350 V is what an apartment can get when the neutral breaks somewhere in
  the building, the usual cause of burned appliances here. (A broken neutral
  gives 250–380 V; research showed most electronics survive about 300 V for a
  minute, while at 350 V TV and LED power supplies really do fail, so 350 V
  keeps "burns out" true.)
- Instant effects happen at once, even while time is paused: the relay cuts
  off and unprotected appliances burn in the same moment the button is
  pressed. The surge's 10 s, like every timer, runs on simulated time, so it
  waits while paused.
- It is an experiment, like flipping a switch or a fault (ADR 0011, 0030):
  not undoable, not saved, never a "Save changes?".
- The status bar says "Voltage surge: 350 V" while it lasts, and "Voltage
  back to normal: 230 V" when it ends (wording left to the builder).
- Not a lightning impulse: an impulse of microseconds is too fast for any
  relay and is the job of a surge protector (УЗИП), a different device that
  can come later. Only the spike; no low-voltage button (owner asked for the
  spike only). Setting the supply voltage freely is for engineering details
  (F12).

### Appliances that burn out (owner's choice A)

- **Which ones**: the ceiling lamp (LED driver), TV, microwave, fridge,
  washing machine and air conditioner. The **kettle, water heater and
  cooktop survive** (plain heaters; owner agreed). Sockets draw nothing and
  never burn. Each load type in the catalog says whether it burns.
- **When**: an appliance of that kind **burns at once when it is switched on
  and gets more than 300 V** across it (its L–N, or its socket's L–N for a
  plug-in). Switched off, unplugged or without power, it doesn't burn.
- **What it looks like**: its picture goes dark with an original burn mark,
  it stops drawing current, a lamp stops glowing, and the status bar says
  "TV burned out at 350 V". The message stays as a condition until the
  appliance is replaced.
- **Replace**: right-click a burned appliance → **Replace** (shown only for
  a burned one) brings it back as new. Its on/off setting is kept, so
  replacing it during a surge while it is on burns it again. New and Open
  replace everything.
- Like faults and trips (ADR 0030): not undoable, not saved, kept by id for
  the session, so deleting a burned appliance and undoing brings it back
  burned. Unplugging or moving it doesn't repair it. A fault on a burned
  appliance still acts (the fault is in its cord or case).

### The voltage relay (KV1)

Behaviour follows the factory settings of EKF's MRVA, the common display
relay sold here, except that it cuts off at once on overvoltage, as Welrok's
and DigiTOP's display relays do.

- **In the palette**: Protection group, preset **"Voltage relay 63 A"**,
  purpose "protects appliances from surges". 63 A is above the C40 main
  breaker, so the breaker protects the relay. Designation **KV** (the CIS
  designation for a voltage relay): KV1, KV2…
- **The device**: 2 modules wide, poles label `1P+N`. Terminals: L in and
  N in on top, L out and N out at the bottom (named like the RCD's: `1`,
  `N1`, `2`, `N2`, with roles). It switches only L; N passes straight
  through, always joined, as on EKF, DigiTOP and Chint relays.
- **No handle**, like the real ones: the user can't switch it, and clicking
  it does nothing beyond selecting it. It has no switch setting, so files
  never store `on` for it (an `on` on a relay in a file is ignored).
- **It measures** the voltage between its top terminals (L in, N in).
  Below 50 V it has **no power**: its contact is open, its display is dark,
  and its timers start over.
- **When power arrives** (QF1 switched on): it waits **5 s**, then closes.
- **Overvoltage**: above **250 V** it opens **at once**, inside the same
  solve, before anything behind it can burn.
- **Low voltage**: below **170 V** for **0.5 s** it opens. A strong short
  circuit (at or above its breaker's instant-trip current, 10·In for C) pulls
  the voltage down, but the breaker trips at once, so the relay never sees it
  for 0.5 s and stays closed; every short in the tutorial panel is of this
  kind. A weaker short, between about 150 A (where the relay's input drops
  below 170 V through the 0.4 Ω supply) and the breaker's instant-trip
  current, trips the breaker only on heat, after about 1.4 s: there the relay
  opens first at 0.5 s, as real relays can (DigiTOP's cuts off in 0.02 s
  below 120 V), and closes onto the fault again 15 s later until the
  breaker's stored heat trips it. Kept as physics, without a special rule
  (builder's call). Example: the cooktop demo with C32 on 15 m of 1.5 mm²
  (≈ 302 A, relay input ≈ 108 V).
- **Switching back on**: once the voltage is normal again (at or below
  245 V and at or above 173 V: EKF's 5 V and 3 V hysteresis), it closes
  **15 s** later by itself. A new excursion during the wait starts it over.
- **The display** shows the measured voltage in whole volts. Its colour
  tells the state: passing power, waiting (power-up or back-on delay), cut
  off for voltage. Exact look left to the builder; the voltage is drawn by
  the app over the picture, like the rating label.
- **Overload**: above its rating it warms and shows "overloaded" like an RCD
  (ADR 0008, 0030), and never trips on current.
- **Properties panel**: designation and type as for other devices; **rated
  current** editable (25, 32, 40, 50, 63 A, EKF MRVA's sizes), undoable.
  Read-only lines say what it does: "Switches off above 250 V and below
  170 V; back on 15 s after the voltage is normal". Editing those numbers is
  for engineering details (F12).
- **Status bar** (wording left to the builder): "KV1 switched off: 352 V,
  above 250 V" or "…: 160 V, below 170 V" while it is cut off, and "KV1
  switched back on" when it closes.
- **Timers** (power-up, back-on, low voltage) and the surge's end land at
  their exact moment in simulated time, like thermal trips (ADR 0030), so a
  long step never makes them late.

### Products

Products for the parts list (ADR 0009), each only if its page on the
manufacturer's own site confirms it during implementation; anything that
can't be verified is left out. Candidates found 2026-11-25 (all sold in
Kazakhstan):

| Brand | Series | Ratings to add | Source |
|---|---|---|---|
| EKF | MRVA-…-v2 (2 modules, display) | 25, 32, 40, 50, 63 A | ekfgroup.com, product page and passport |
| Welrok | D2 | 32, 63 A | welrok.com/relay/welrok-d2-63-bk, manual |
| DigiTOP | V-protector VP-…A M2R | 25, 32, 40, 50, 63 A | digitop.ua, product page and instruction |
| Chint | OUVR-1 1P+N | 32, 40, 50, 63 A (articles 217446–217449) | chintglobal.com OUVR-1 catalog |
| Schneider Electric | Easy9 EZ9C1240 | 40 A | se.com/kz/ru/product/EZ9C1240/ |

Every relay in the simulation uses the one setting above, whatever the
product: the parts list names a real product of the same rating, and
fixed-limit models (Chint 270 V, Schneider 265 V) differ only in numbers a
beginner never sees. Novatek's RN-111M is left out (16 A only, needs a
contactor).

### The tutorial panel (recorded now, built in F11)

The new ADR records the tutorial panel with the relay, refining ADR 0016:

| Pos (module) | Device | Rating |
|---|---|---|
| 0–1 | QF1, breaker 2P | C40 |
| 2–3 | KV1, voltage relay | 63 A |
| 4–5 | QD1, RCD 2P | 40 A / 30 mA |
| 6, 7, 8 | QF2, QF3, QF4, breakers 1P | C10, C16, C16 |

Wiring: supply L/N → QF1 → KV1 (L and N) → QD1 → QF2, then jumpers as
before; all feed wires 10 mm². Nine modules used of twelve. F10a doesn't
change the existing tutorial test fixtures (`editorhelpers`,
`v1-tutorial.panel`); F11 builds its own panel with the relay.

### Roadmap changes made with this design

- Insert **F10a. Voltage relay** before F11 (goal, bullets and scenario
  from this document).
- **F11**: the tutorial panel has KV1; a step demonstrates the surge (how it
  shows what the relay saved is F11's design); in step 8 the learner places
  and wires the lighting line by hand, then the tutorial fills in both socket
  lines and the learner plugs the four appliances in (owner's choice B); the
  tutorial ends with Save, and F13 adds the parts-list step (owner's
  choice); the allow filter also covers the surge button and Replace.
- **F12**: relay limits and delays editable (a file version step per ADR
  0031, because they become device parameters), and the supply voltage
  control.
- **F16**: the voltage relay and its scenario leave F16. New scenario: a B16
  trips on a short at a lower current than a C16 would; a 50 mA leakage trips
  a 30 mA RCD and not a 100 mA one.

## Non-goals

- A surge protector (УЗИП) or lightning impulses.
- A low-voltage button, a free supply-voltage control, editable relay
  settings (F12).
- Relays that break N too (EKF's 3-module v3), three-phase relays (F17),
  relays with their own current limit.
- The relay's event log, lock-out after repeated trips, power-up delays that
  differ from the back-on delay per product.
- Damage to anything other than the listed appliance kinds: wires, devices,
  sockets.
- The tutorial itself (F11).

## Anti-goals

- A relay that lets an appliance behind it burn in a surge it should catch.
- A surge or a burned appliance that marks the project as changed, enters
  the undo history or is saved.
- A strong short circuit (at or above the breaker's instant-trip current)
  that makes the relay cut off instead of the breaker tripping.
- A kettle that "burns" at 350 V: the lesson must stay true.

## Constraints

- Relay behaviour, surge and burning in `panelcore` beside the existing
  simulation state (ADR 0006, 0029, 0030); toolbar, menus, pictures in the
  app.
- File format stays version 1: the relay is a new device type with only
  `ratedCurrent`, which ADR 0031's rules don't count as a version change, and
  no released app exists that would meet it.
- Original SVGs for the relay and the burn mark, readable dark and light at
  small sizes (ADR 0013).
- Every new string in ru/kk/en, catalog strings registered (ADR 0012, 0023).
- Red/green TDD; a GUI scenario test by real clicks with screenshots; full
  suite and quality gates green (CLAUDE.md, ADR 0018).

## Approaches

**What the feature is** (owner's choices, 2026-11-25):
- Relay before the tutorial, as its own feature (**chosen**), rather than
  adding it to the tutorial later in F16, which would redo the panel half of
  the tutorial.
- Unprotected appliances burn out (**chosen**, A) rather than only showing a
  warning mark (B): the lesson must leave something to repair.
- A surge button in a simulation panel (owner's request), its look left to
  the builder.

**How it is built** (builder's call; one sensible way):
- *Relay, surge and burning as live simulation state* — **chosen**: the
  surge raises the supply's source voltage in the nodal solve, the relay is a
  contact that opens and closes on the solved voltage at its terminals, and a
  burned appliance loses its branch. Everything follows the drawn wiring
  (ADR 0008), and lives beside switch settings, trips and faults: not saved,
  not undoable, cleared by New and Open.
- *A surge button that opens relays and burns appliances by tracing the
  wiring* — ADR 0008 rejects path tracing; a relay wired after the loads, or
  an appliance on a line that bypasses it, would get the wrong answer.
- *Supply voltage as part of the design* — every surge would become an
  unsaved change and an undo step.

## Decided by the owner

- Relay first (F10a), tutorial next (2026-11-25).
- Purpose: show that the relay saves appliances from surges.
- A "Voltage surge" button in a simulation panel; the relay reacts to it.
- Unprotected appliances burn out (choice A).
- Look of the panel left to the builder ("just choose your best").
- Everything in the playback of 2026-11-25 ("looks right"): 350 V for 10 s;
  which appliances burn and which survive; Replace; the relay's behaviour,
  numbers, terminals, preset, properties; products; KV designation; the
  tutorial panel with KV1.
- For F11: one line by hand, the socket lines filled in (choice B); the
  tutorial ends with Save.
- The time controls move into the Simulation toolbar, and the two existing
  GUI tests that click them on the editing toolbar look them up there
  instead (approved 2026-11-25).

## Builder's calls

- Burn threshold 300 V across the appliance, instant; heaters survive.
- Relay settings from EKF MRVA's factory values, overvoltage cut-off made
  instant; no-power threshold 50 V (EKF's working range starts there);
  hysteresis 5 V / 3 V.
- Relay settings are catalog data of the device type, not device parameters,
  until F12 makes them editable.
- One setting for every relay product.
- Rated currents 25–63 A; the 63 A preset.
- A click on the surge button during a surge does nothing.
- A weak short circuit that only trips its breaker on heat lets the relay
  cut off first on low voltage, as real relays can; no special rule.
- Replace keeps the appliance's on/off setting.
- File format stays version 1.
- One new ADR for F10a's decisions, refining 0008, 0014, 0016 and 0030.

## Left to the builder

The SVG drawings, the display's colours, toolbar look and object names,
message wording and translations, the burn mark, how the catalog marks the
switched contact and the burning load types, the order of the new preset in
the palette, product details as found on the verified pages.

## Tests

Core (additions to `tst_simulation`/`tst_protection`, `tst_catalog`):
- Relay: no power → open and dark; power arrives → closes exactly 5 s later;
  above 250 V → opens in the same solve; below 170 V → opens after exactly
  0.5 s; a strong short circuit behind it trips the breaker without opening
  the relay, and a weak one (C32 on 15 m of 1.5 mm²) opens the relay first;
  back to normal → closes exactly 15 s later; an excursion during the
  wait restarts it; hysteresis at 245 V / 173 V; N always joined; overload
  heats without a trip; `setOn` on a relay is refused.
- Surge: 350 V at once, back to 230 V exactly 10 s later; a second press
  during a surge changes nothing; pause holds it.
- Burning: each listed kind burns when on and above 300 V, heaters don't;
  off, unplugged or unpowered appliances don't; a burned one draws nothing;
  appliances behind a relay don't burn in a surge, ones on a line without it
  do; Replace restores it; state kept by id across remove and undo; `reset`
  clears surge, relay timers and burns.
- Catalog: the relay type, variant, preset and products load; every load
  type says whether it burns.
- Files: a panel with a relay saves and opens to the same model, with no
  `on` for the relay.

GUI scenario (`tst_relay`), by real clicks, screenshots at each step:
1. Place "Voltage relay 63 A" from the palette between QF1 and QD1: it is
   KV1; the properties panel shows 63 A and the read-only limits; change to
   40 A and undo.
2. The tutorial panel with KV1 wired in (fixture), devices and loads
   switched on by clicks: KV1 closes after 5 s of simulated time, the lamps
   glow, the display shows about 230 V.
3. Voltage surge: the readout shows 350 V, KV1 cuts off (display red, about
   350 V), everything behind it is dark, nothing burns, the status bar says
   so.
4. Time runs past the surge: back to 230 V; 15 s later KV1 closes, and the
   lamps glow again.
5. The same panel without KV1: Voltage surge burns both lamps, the TV, the
   air conditioner and the microwave; the kettle keeps working. Right-click
   the TV → Replace: it works again.
6. Russian and Kazakh screenshots of the toolbar, a burned appliance and the
   relay's properties.

Smoke test of the real binary under Xvfb with the Simulation toolbar visible.

### Existing tests this feature changes on purpose (approved 2026-11-25)

Moving the time controls changes where two existing GUI tests find them:
`tst_protecting` (`clickToolButton`) and `tst_files` (`clickPause`) look up
the Pause and speed buttons on `editToolBar`; they look them up on the
Simulation toolbar instead, as an explicit step of the plan. What they check
stays the same.
