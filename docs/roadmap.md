# Roadmap

Features are implemented **one per session, in this order**. Each session
starts by reading `docs/adr/README.md` and the ADRs the feature lists, writes
a plan, works red/green TDD, and ends only when the feature's scenario test
and the full suite pass, quality gates are green
([0018](adr/0018-testing-and-quality-gates.md)), and the screenshots have
been inspected. New architectural decisions get an ADR in the same session.

Product design: [docs/superpowers/specs/2026-11-19-panel-designer-design.md](superpowers/specs/2026-11-19-panel-designer-design.md).

Status legend: ☐ not started · ◐ in progress · ☑ done

| # | Feature | Status |
|---|---------|--------|
| F01 | Project skeleton, test infrastructure, dark main window | ☑ |
| F02 | CI for Linux and Windows | ☑ |
| F03 | Languages and settings | ☑ |
| F04 | Component catalog and device pictures | ☑ |
| F05 | Panel editor: enclosure, rails, placing devices | ☑ |
| F06 | Wiring | ☑ |
| F07 | Loads | ☑ |
| F08 | Live simulation: supply, switching, currents | ☑ |
| F09 | Protection and faults | ☑ |
| F10 | Project files | ☑ |
| F10a | Voltage relay | ☑ |
| F11 | Tutorial: single-phase apartment panel | ☑ |
| F12 | Engineering values | ☑ |
| F12b | Reading the results | ☑ |
| F13 | Parts list | ☑ |
| F14 | Panel printout | ☑ |
| F15 | Single-line diagram | ☑ |
| F16 | Catalog extension | ☑ |
| F17 | Three-phase panels | ☑ |
| F18 | Release: About, licenses, packaging | ☑ |
| F19 | Clearer wire routes | ☑ |
| F20 | Drawing wires by hand | ☑ |
| F21 | Wires on the back of the panel | ☑ |
| F22 | Folding component groups | ☑ |

---

## F01. Project skeleton, test infrastructure, dark main window

**Goal:** an empty, dark main window built as a static binary, with every
test layer and quality gate working.

- CMake project per [0003](adr/0003-toolchain.md): `panelcore`,
  `electricity_lib`, `electricity`, `cmake/QtVersion.cmake` (fails on a
  Qt version other than the pinned 6.12.x), `CMakePresets.json` (`dev`,
  `asan`, `release`).
- Main window with empty canvas (`QGraphicsView`), empty palette dock,
  status bar; Fusion style with the dark palette
  ([0013](adr/0013-dark-theme-and-svg-art.md)); embedded DejaVu Sans
  ([0004](adr/0004-dependencies.md)).
- Test infrastructure: one trivial core test, one GUI test with the
  offscreen plugin and the `saveScreenshot` helper.
- `scripts/quality_gates.sh`, `.clang-format`, `.clang-tidy`.
- SPDX headers ([0002](adr/0002-license-gplv3.md)).

**Scenario test:** launch the main window offscreen; assert window title,
dark palette window color, presence of `canvasView`, `paletteDock`;
screenshot `f01-main-window`.
**Done also when:** release preset produces a binary whose `ldd` shows no
Qt libraries; Xvfb smoke screenshot shows the dark window.

## F02. CI for Linux and Windows

**Goal:** every push builds and tests on Linux and Windows and produces both
binaries ([0019](adr/0019-build-ci-distribution.md)).

- GitHub Actions workflow with cached static Qt builds, release preset, CTest
  offscreen, artifacts, Linux quality gates.
- Requires the user to push and confirm the run; the session prepares the
  workflow and verifies Linux parts locally.
- `scripts/build_linux_executable.sh` builds `dist/electricity-linux-x86_64`
  locally; the CI Linux job uses it.

**Done when:** both jobs are green on the user's push and the Windows
artifact is a single `.exe` (checked with `dumpbin /dependents` in CI: only
system DLLs).

## F03. Languages and settings

**Goal:** the UI switches between Русский / Қазақша / English at runtime;
theme switches dark/light; choices persist
([0012](adr/0012-internationalization.md),
[0013](adr/0013-dark-theme-and-svg-art.md)).

- Translation build, `retranslateUi` pattern, Language and Settings menus,
  first-run language chooser dialog, `QSettings` (INI), test for unfinished
  translations.

**Scenario test:** open the language menu, pick Қазақша, assert menu texts
change without restart; pick light theme; restart the window and assert both
persisted. Screenshots per language.

## F04. Component catalog and device pictures

**Goal:** the catalog is loaded from embedded JSON and the palette shows
device presets with their pictures
([0009](adr/0009-component-catalog.md),
[0016](adr/0016-electrical-reference-data.md)).

- Catalog loader and validation test; device types `breaker` 1P/2P, `rcd`
  2P, `rcbo`, enclosures 12×1, 24×2, 36×3 with N/PE bars; products for at
  least IEK, EKF, Schneider Easy9, ABB, Chint.
- Original SVGs for breaker, RCD, RCBO, enclosure, N/PE bars.
- Palette dock with presets (e.g. "Breaker 1P C16"), grouped, translated.
- Products only with a verified `source` ([0009](adr/0009-component-catalog.md)).
- Check the ampacity table against the ПУЭ РК text via web search; supersede
  0016 if values differ. If the official text cannot be found, keep the
  ПУЭ 7 values and say so in the session report.

**Scenario test:** palette shows the expected groups and presets; hover
tooltip shows description. Screenshot of the palette and of every SVG at
32 px (dark and light).

## F05. Panel editor: enclosure, rails, placing devices

**Goal:** the user drags devices from the palette into the enclosure, they
snap onto DIN rails, can be moved and deleted, with undo/redo
([0005](adr/0005-ui-qt-widgets-graphics-view.md),
[0007](adr/0007-electrical-model.md), [0011](adr/0011-undo-redo.md)).

- New project = supply block + default enclosure (12×1).
- Drag-and-drop with snap and overlap rejection; move by drag; Delete key and
  context menu; automatic designations (QF1, QD1…); zoom/pan, fit.
- Compact properties panel (basic only, per [0014](adr/0014-progressive-disclosure.md)):
  rating and poles, curve read-only, for the selected device; change
  enclosure size.

**Scenario test:** drag "Breaker 2P C40" and "RCD 40/30" into the enclosure,
assert positions and designations in the model; try overlapping drop →
rejected; undo/redo; delete. Screenshots at each step.

## F06. Wiring

**Goal:** the user draws wires terminal to terminal with a chosen
cross-section ([0007](adr/0007-electrical-model.md)).

- Wire tool (toolbar), section selector 1.5–16 mm² with pairing hints
  ([0016](adr/0016-electrical-reference-data.md)), click terminal → click
  terminal, automatic orthogonal route, color by terminal role, highlight of
  terminals under the cursor, select/delete wire, change section, undo.
- Wires follow devices when moved. A terminal accepts at most two wires
  ([0007](adr/0007-electrical-model.md)); a third is refused with a hint.
- Supply block: draw the letters L, N, PE next to its terminals; since F05 they are told apart by colour only, which a beginner can't map to "supply L → QF1".

**Scenario test:** wire supply L → QF1 terminal 1 with 10 mm², QF1 → QD1,
assert wires in model with sections and colors; delete one; undo.
Screenshots.

## F07. Loads

**Goal:** the user places load pictures around the panel and wires them
([0009](adr/0009-component-catalog.md)).

- Load SVGs: lamp, socket, kettle, washing machine, refrigerator, TV,
  microwave, air conditioner, water heater, cooktop.
- Loads palette group; place on canvas outside the enclosure; drop an
  appliance onto a socket to plug it in (two per socket), drag away to
  unplug; wires to loads default to 15 m, length editable in the basic
  properties panel.

**Scenario test:** place a lamp and a socket, plug a kettle into the
socket, wire L/N/PE to them; assert model. Screenshots.

## F08. Live simulation: supply, switching, currents

**Goal:** the circuit is live: flipping handles and switching loads changes
currents, lamps light up ([0008](adr/0008-simulation-engine.md)).

- Core: nodal phasor solver, supply with Norton source, element currents,
  energized flags; extensive unit tests (series, parallel, shared neutral,
  open contact, floating parts).
- App: click device handle to switch; click a lamp's or appliance's on/off button to switch it;
  current labels on devices and wires (toggle); lamps glow when energized.
- Loads: a plugged appliance draws its power between its socket's L and N; an unplugged one draws nothing.

**Scenario test:** build the tutorial panel from a fixture, flip QF1, QD1,
QF2, switch on a lamp; assert current ≈ 10 W / 230 V on QF2 and the lamp
energized; flip QF2 off → lamp de-energized. Screenshots.

## F09. Protection and faults

**Goal:** breakers trip on overload and short circuit, RCDs on leakage, wires
overheat ([0008](adr/0008-simulation-engine.md)).

- Core: thermal and magnetic models, RCD residual current, RCBO, upstream
  supply breaker, wire heating states, trip order, events; unit tests for
  each case including neutral bypassing the RCD and an oversized breaker on
  a thin wire.
- App: context menu faults on loads (short, leakage, earth fault, remove);
  tripped handle animation; glow for heating; wire orange/red; status bar
  events; reset by clicking the handle.
- App: simulation timer and time-speed control (paused, ×1, ×10, ×60), moved from F08.
- Solved values: the washing-machine overload on QF4 is ≈ 22.0 A and trips after ≈ 163 s of simulated time; the 9 kW cooktop draws ≈ 34.6 A.

**Scenario test:** on the tutorial fixture, overload QF4 by plugging a
washing machine and stepping time → QF4 trips with cause overload; short a
socket → QF3 trips instantly; leakage on kettle → QD1 trips; a 9 kW cooktop
(≈34.6 A) on a C32 breaker with 1.5 mm² wire (Iz 19 A) → wire reaches
"overheating" (threshold 1.45·Iz ≈ 27.6 A) while C32 never trips (its
thermal threshold is 1.3·32 ≈ 41.6 A). Screenshots per case.

## F10. Project files

**Goal:** New / Open / Save / Save As, recent files, unsaved-changes prompt
([0010](adr/0010-project-file-format.md)).

- Quality gates first: on `main`, `scripts/quality_gates.sh` runs clang-tidy only on uncommitted files (`git merge-base HEAD main` is `HEAD` there), while CI checks every file, so committed code passes locally and fails CI (F09 hit 10 such errors). Make the local run check what CI checks, e.g. the files changed since `origin/main`, or every file ([0018](adr/0018-testing-and-quality-gates.md)).
- Loading: add a load/replace call to `Project` that sets the device-id counter past every `d<n>` in the file, so ids are never reused ([0024](adr/0024-placed-devices-and-designations.md)).
- Loading: refuse a wire length ≤ 0 (`Project::addWire` accepts it today, and the simulation's `1/R` would turn the whole solve into NaN).
- `Project::placement()` accepts only parameters that exactly match the type's allowed keys, so a parameter added to the catalog later (F12, F16) needs a per-version migration that fills it in for older files.
- Save each device's handle position from the simulation state ([0010](adr/0010-project-file-format.md)); decide whether load on/off is saved.
- New/Open resets the simulation's switch settings (ids restart per file, so `d1` of an opened file would otherwise inherit the old `d1` setting — a switch flipping on its own).
- Loads: save `loads` with type, position, power, socket and place; set the load id counter past every `l<n>` in the file; migrate power when a load type's default changes.

**Scenario test:** build a small panel, save to a temp file, New, Open it
back, assert model equality; modify and close → prompt shown. Fixture-based
migration test scaffold for version 1.

## F10a. Voltage relay

Inserted before F11 on 2026-11-25, so that the tutorial has the relay in its
panel from the start; later numbers are unchanged. Design:
[docs/superpowers/specs/2026-11-25-f10a-voltage-relay-design.md](superpowers/specs/2026-11-25-f10a-voltage-relay-design.md).

**Goal:** show that a voltage relay saves appliances from surges: a voltage
surge button, appliances that burn out without protection, and the relay
that cuts the power and switches it back on by itself
([0008](adr/0008-simulation-engine.md),
[0030](adr/0030-protection-faults-and-time.md)).

- Simulation toolbar: the time controls move into it; supply voltage
  readout; "Voltage surge" button (350 V for 10 s of simulated time).
- Appliances burn out when on and above 300 V (lamp, TV, microwave, fridge,
  washing machine, air conditioner; heaters survive); right-click → Replace.
- Voltage relay KV (catalog type, 2 modules, 1P+N, 25–63 A, preset 63 A,
  original SVG with a voltage display): opens at once above 250 V, after
  0.5 s below 170 V, closes 5 s after power arrives and 15 s after the
  voltage is normal; no handle; read-only limits in the properties panel.
- Products from verified manufacturer pages (EKF, Welrok, DigiTOP, Chint,
  Schneider candidates).
- New ADR: relay, surge and burning as live simulation state; the tutorial
  panel becomes QF1 → KV1 → QD1 → QF2–QF4 (refines
  [0016](adr/0016-electrical-reference-data.md)).

**Scenario test:** place the relay from the palette (KV1, properties show
63 A); on the tutorial panel with KV1 wired in, switch everything on → KV1
closes after 5 s; surge → KV1 cuts off and nothing burns; after the surge
KV1 closes 15 s later; on the panel without KV1 a surge burns the lamps, TV,
air conditioner and microwave while the kettle works; Replace the TV.
Screenshots per step, ru and kk.

## F11. Tutorial: single-phase apartment panel

**Goal:** first run opens the language chooser, then the tutorial that walks
through the panel in [0016](adr/0016-electrical-reference-data.md) step by
step ([0017](adr/0017-tutorial-engine.md)). Design:
[docs/superpowers/specs/2026-11-26-f11-tutorial-design.md](superpowers/specs/2026-11-26-f11-tutorial-design.md).

- Tutorial engine (steps JSON, conditions, allow filter, highlight overlay,
  setup fixtures), all 18 steps, texts translated to ru/kk/en.
- The panel has the voltage relay KV1 between QF1 and QD1 (F10a's ADR), and
  a step demonstrates the voltage surge: the learner bypasses the relay with
  one wire and a surge burns the appliances; then the bypass goes, the
  appliances are replaced, and a second surge burns nothing (owner's choice,
  2026-11-26).
- Steps 9–10 (owner's choice, 2026-11-25): the learner places and wires the
  lighting line by hand (two lamps, the second chained from the first); the
  tutorial then fills in both socket lines with a short explanation, and the
  learner plugs in the kettle, microwave, TV and air conditioner.
- The tutorial ends with Save; F13 adds the parts-list step before it.
- Allow filter: the surge button and the load menu's Replace also go
  through the filter.
- Help → Tutorial to restart; Skip.
- Allow filter: since F05, edits enter from four places (palette drop and device move in `EditorScene`, delete in `MainWindow`, edits in `PropertiesPanel`); put one gate in front of all of them.
- Allow filter: handle clicks and load buttons also go through the filter.
- Allow filter: load drops and moves in `EditorScene` and load edits in `PropertiesPanel` also go through the filter.
- Allow filter: the load menu's fault actions, the RCD test button and a click on the tripped supply block also go through the filter.
- Allow filter: File → New, Open…, Open Recent and Quit during the tutorial also go through the filter.

**Scenario test:** walk the whole tutorial by real clicks and drags, asserting
each step's completion; screenshot every step in Russian; spot-check
Kazakh and English screenshots.

## F12. Engineering values

Narrowed on 2026-11-27 (owner approved). Design:
[docs/superpowers/specs/2026-11-27-f12-engineering-values-design.md](superpowers/specs/2026-11-27-f12-engineering-values-design.md);
decisions in [0034](adr/0034-engineering-values.md).

**Goal:** the "Show engineering details" setting reveals every value that
changes the simulation's results ([0014](adr/0014-progressive-disclosure.md)).

- Curve (B, C, D), thermal time constant, voltage relay limits and delays,
  wire length, material, current rating and heating constant, cos φ, fault
  resistance, supply voltage, loop impedance and upstream breaker.
- Edits are undoable (fault resistance is live, like faults) and affect the
  simulation. Files move to version 2 ([0031](adr/0031-project-files.md)).

**Scenario test:** with the setting off, assert advanced fields hidden; turn
on, set the supply loop impedance, short a socket and assert a C16 does not
trip at once; change the curve to B, short again and assert it trips at once;
undo, save and open and assert every value is equal. Screenshots both states
and in Russian and Kazakh.

## F12b. Reading the results

Split from F12 on 2026-11-27.
Design:
[docs/superpowers/specs/2026-11-27-f12b-reading-results-design.md](superpowers/specs/2026-11-27-f12b-reading-results-design.md);
decisions in [0035](adr/0035-reading-the-results.md).

**Goal:** the event log dock and the currents table, to read results closely.

- With "Show engineering details" on, a bottom Results dock with a Log of
  simulation events and the user's actions on the running circuit, and a
  Currents table of each object's current against its limit, plus voltages.

**Scenario test:** on the tutorial panel with KV1, details off hides the
dock and on shows it; a washing machine overloads QF4 (Load above 100 % in
orange); the log lists the switch-ons, KV1 switching on at 5 s and QF4's
overload trip at its time; a short on Socket 1 logs the fault before QF3's
trip at the same time; a line click selects QF3; the dock closes and View →
Results brings it back; Russian and Kazakh screenshots; New empties the log.

## F13. Parts list

**Goal:** a parts list table generated from the design, exported to PDF and
CSV, no prices ([0015](adr/0015-exports.md)).

Design: [docs/superpowers/specs/2026-11-28-f13-parts-list-design.md](superpowers/specs/2026-11-28-f13-parts-list-design.md); decisions in [0036](adr/0036-parts-list.md).

**Scenario test:** open the parts list for the tutorial fixture, assert rows and
wire totals; pick EKF and IEK; delete a socket and see the table follow;
export CSV and PDF to temp, assert files exist, the CSV content and the A4 page;
the brand survives a restart. Screenshots in English, Russian and Kazakh.

## F14. Panel printout

**Goal:** export the panel picture to PNG and PDF with a title block; print
dialog ([0015](adr/0015-exports.md)).

Design: [docs/superpowers/specs/2026-11-28-f14-panel-printout-design.md](superpowers/specs/2026-11-28-f14-panel-printout-design.md); decisions in [0037](adr/0037-panel-printout.md).

**Scenario test:** the relay tutorial panel with loads, everything on and QF3
selected; File → Export panel picture… writes a PNG (A4 at 200 dpi, white
corner) and a PDF (A4 media box) by the dialog, File → Print… to a file writes
a PDF, and the canvas stays as it was; a write into a missing folder shows the
error box; the Russian and Kazakh PNGs are exported; during the tutorial export
and print work and the step label is unchanged. Screenshots of the live window
and of the printout in English, Russian and Kazakh.

## F15. Single-line diagram

**Goal:** generate the single-line diagram from the wiring, show it, export
to PDF/PNG ([0015](adr/0015-exports.md)).

- Core trace with tests (tree, meshes, unconnected devices); app drawing with
  ГОСТ-style symbols and the line table; warnings for untraceable parts.

Design: [docs/superpowers/specs/2026-11-30-f15-single-line-diagram-design.md](superpowers/specs/2026-11-30-f15-single-line-diagram-design.md); decisions in [0038](adr/0038-single-line-diagram.md).

**Scenario test:** the relay tutorial panel with loads; View → Single-line
diagram opens the tab with QF1 → KV1 → QD1 → QF2/QF3/QF4, the lines' cells,
"Total 4340 W, 18.9 A" and no warnings. Moving Socket 1's N to QD1's N by
clicks shows "Socket 1–2: N bypasses QD1" with QF3's line marked; Ctrl+Z
clears it; a wire around KV1 shows its bypass warning; deleting QF4's load
wire makes it a Spare line with "Socket 3–4: no feed"; Ctrl+Z restores. The
PDF (A4 media box) and PNG (A4 at 200 dpi, white corner) export by the buttons
and dialogs, and the canvas selection is unchanged. The Russian and Kazakh
tabs and PNGs are exported; during the tutorial export works and the step label
is unchanged; File → New (after skipping the tutorial, which locks New) leaves
the supply alone in the diagram. Screenshots of the tab and the page in
English, Russian and Kazakh.

## F16. Catalog extension

**Goal:** more devices and presets used in Kazakhstan: switch-
disconnector, comb busbar, B/D presets and products (curves allowed since
F12), RCD type AC/A and 100 mA, more loads, more products, full catalog in the
palette (moved from F12). New SVGs. (The voltage relay moved to F10a.)

Design: [docs/superpowers/specs/2026-12-01-f16-catalog-extension-design.md](superpowers/specs/2026-12-01-f16-catalog-extension-design.md); decisions in [0039](adr/0039-catalog-extension.md).

**Scenario test:** a B16 trips on a short at a lower current than a C16
would; a 50 mA leakage trips a 30 mA RCD and not a 100 mA one.

## F17. Three-phase panels

**Goal:** design and simulate three-phase panels
([0007](adr/0007-electrical-model.md), [0008](adr/0008-simulation-engine.md)).

- Three-phase supply, 3P/4P breakers, 4P RCD, three-phase loads (cooktop
  3-phase, motor), phase colors, per-phase current and neutral current
  display, phase balance hint, diagram and parts list support.
- Supply fault "PEN break" (upstream of the TN-C-S split, so N and PE both
  lose the star point), triggered from the supply block's context menu in
  engineer details; stored as simulation state, not in the file.

Design: [docs/superpowers/specs/2026-12-02-f17-three-phase-design.md](superpowers/specs/2026-12-02-f17-three-phase-design.md); decisions in [0040](adr/0040-three-phase-panels.md).

**Scenario test:** build a three-phase panel from a fixture with unbalanced
single-phase loads, assert per-phase and neutral currents; trigger the
supply fault "PEN break" → assert overvoltage on the lightly loaded phase
and touch voltage on PE; screenshots.

## F18. Release: About, licenses, packaging

**Goal:** a releasable build ([0002](adr/0002-license-gplv3.md),
[0019](adr/0019-build-ci-distribution.md)).

- About dialog (version, GPL notice, Qt LGPL notice and source link, DejaVu
  license), app icon (original SVG), Windows version resource, README in
  English with build instructions (owner, 2026-12-04), release workflow on tags.

**Scenario test:** open About, assert license texts and version are present;
screenshot. CI release dry run.

## F19. Clearer wire routes

Added 2026-12-17 after F18. Design:
[docs/superpowers/specs/2026-12-17-f19-clearer-wire-routes-design.md](superpowers/specs/2026-12-17-f19-clearer-wire-routes-design.md);
decisions in [0043](adr/0043-wire-routes-laid-out-together.md).

**Goal:** anyone can follow each wire by eye from one end to the other. Wires
keep their own lanes, run outside the enclosure where that is clearer, and
give the same picture whatever order they were drawn in.

**Scenario test:** `tst_routing`.

## F20. Drawing wires by hand

Added 2026-12-18 after F19. Design:
[docs/superpowers/specs/2026-12-18-f20-drawing-wires-by-hand-design.md](superpowers/specs/2026-12-18-f20-drawing-wires-by-hand-design.md);
decisions in [0044](adr/0044-wires-drawn-by-hand.md).

**Goal:** the user draws a wire point by point in a "Draw by hand" regime and
moves, removes or adds the points of any wire; automatic wires make way and
only those in the way move.

**Scenario test:** `tst_handwires::drawsAndCorrectsWiresByHand`.

## F21. Wires on the back of the panel

Added 2026-12-24 after F20. Design:
[docs/superpowers/specs/2026-12-24-f21-back-of-the-panel-design.md](superpowers/specs/2026-12-24-f21-back-of-the-panel-design.md);
decisions in [0045](adr/0045-back-of-the-panel.md).

**Goal:** Tab turns the panel around, wires are drawn by hand on its back, and
on the front those wires pass behind the devices, so that the faces stay clear.

**Scenario test:** `tst_backside::wiresThePanelFromBehind`.

## F22. Folding component groups

Added 2026-12-25 after F21. Design:
[docs/superpowers/specs/2026-12-25-f22-folding-component-groups-design.md](superpowers/specs/2026-12-25-f22-folding-component-groups-design.md);
decisions in [0046](adr/0046-folding-component-groups.md).

**Goal:** each group of the Components menu folds to its heading and opens
again, and the app remembers it.

**Scenario test:** `tst_palette::headingClickFoldsAndOpens`.
