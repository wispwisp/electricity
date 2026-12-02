# F17 Three-Phase Panels Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** design, simulate and document a three-phase panel of a private house: three-phase supply, 3P/4P devices, three-phase loads, per-phase currents and a balance hint, PEN break, single-line diagram and parts list.

**Architecture:** L1, L2 and L3 become `Conductor` values beside L, and a `Project` holds a single-phase or a three-phase supply from the catalog. The nodal solver is unchanged; the supply gets one source per phase at 0°, −120° and +120°. The diagram's phase trace becomes a walk that runs once per phase and is merged into one tree; a single-phase project is one walk.

**Tech Stack:** C++20, Qt 6.12 static (Core, Gui, Widgets, Svg, PrintSupport, all linked already), Qt Test (offscreen GUI), Xvfb smoke run.

**Spec:** `docs/superpowers/specs/2026-12-02-f17-three-phase-design.md` (approved by the owner 2026-12-02). Read it before any task. "Call n" below is its numbered builder's call n.

## Global Constraints

- **Single-phase is untouched.** Solves, files, diagrams, palette, toolbar and tutorial of a single-phase project stay the same. No new dependency.
- **Spec-pinning tests** that F17 deliberately changes, extended red first and never loosened:
  - `tst_catalog`: `deviceTypesMatchSpec`, `terminalRolesMatchSpec`, `deviceContactsMatchSpec`, `loadTypesMatchSpec`, `presetsMatchSpec`, `rejectsInvalidLoads`;
  - `tst_projectfile`: the version lines 166, 229 and 567; `tst_files`: line 651 (4 becomes 5).

  Any other existing test that fails is a bug: stop and report it. Name the changed assertions in the session report (the spec requires it).
- **Products** (ADR 0009): only from the manufacturer's own domain (`kBrandDomains` in `tests/core/tst_catalog.cpp`), with an access date; an unverifiable entry is left out; brand and model text is not translated.
- **Art** (ADR 0013, 0023): every SVG is original, generic, text-free, readable on the dark theme and at 24×48, has the SPDX comment, is SVG Tiny 1.2 and is listed in the `pictures` resource of `src/app/CMakeLists.txt`.
- **Strings:** English source. Catalog strings go into `src/core/catalogstrings.cpp`. Run `cmake --build build --target update_translations` in each task that adds strings and enter the translations below exactly. Palette purposes stay within about 32 characters in every language.
- **Undo and gate:** every design edit is a `QUndoStack` command (ADR 0011); every user action asks the gate (ADR 0033).
- **Red/green TDD.** Run each new test red before writing code. Expected numbers come from the spec; never adjust one to make a test pass.
- **Commands:** build `cmake --build build`; one test `ctest --test-dir build --output-on-failure -R <name>`; suite `ctest --test-dir build --output-on-failure`; gates `scripts/quality_gates.sh` (about 10 minutes: 600000 ms timeout or background).
- **No polling or wait loops** (`until … sleep`, `pgrep -f`) in any command or subagent.
- **Commits:** on `main`, message starts with `F17: ` and ends with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never `git push`. Commit only if the owner agreed to commits for this plan; otherwise skip the commit steps.
- **GUI tests** run offscreen via `add_gui_test`, save screenshots with `tests/gui/screenshot.h`, and every screenshot is opened and checked.

### Translations

| Context | English | Russian | Kazakh |
|---|---|---|---|
| Catalog | Three-phase | Трёхфазные | Үш фазалы |
| Catalog | Breaker 3P C25 | Автомат 3P C25 | Автомат 3P C25 |
| Catalog | house main | ввод в дом | үйге кіріс |
| Catalog | Breaker 3P C16 | Автомат 3P C16 | Автомат 3P C16 |
| Catalog | three-phase cooktop | трёхфазная плита | үш фазалы плита |
| Catalog | Breaker 4P C25 | Автомат 4P C25 | Автомат 4P C25 |
| Catalog | house main, switches N too | ввод в дом, отключает и N | үйге кіріс, N-ді де ажыратады |
| Catalog | RCD 4P 40 A 30 mA | УЗО 4P 40 A 30 mA | УЗО 4P 40 A 30 mA |
| Catalog | leakage on all three phases | утечка на всех трёх фазах | үш фазадағы ток ағуы |
| Catalog | Switch-disconnector 3P 63 A | Выключатель нагрузки 3P 63 A | Жүктеме ажыратқышы 3P 63 A |
| Catalog | Switch-disconnector 4P 63 A | Выключатель нагрузки 4P 63 A | Жүктеме ажыратқышы 4P 63 A |
| Catalog | main switch | вводной выключатель | кіріс ажыратқышы |
| Catalog | Three-phase cooktop | Трёхфазная плита | Үш фазалы плита |
| Catalog | A 7 kW cooktop on three phases, about 10 A each. Wire it to a 3P breaker: L1, L2, L3, N and PE. | Плита 7 кВт на три фазы, около 10 А на каждую. Подключается к автомату 3P: L1, L2, L3, N и PE. | Үш фазаға қосылатын 7 кВт плита, әрқайсысына шамамен 10 А. 3P автоматқа қосылады: L1, L2, L3, N және PE. |
| Catalog | Pump motor | Двигатель насоса | Сорғы қозғалтқышы |
| Catalog | Pump | Насос | Сорғы |
| Catalog | A 3 kW three-phase pump. Wire it to a 3P breaker: L1, L2, L3 and PE, no N. It stops if a phase is missing. | Трёхфазный насос 3 кВт. Подключается к автомату 3P: L1, L2, L3 и PE, без N. Останавливается, если нет одной из фаз. | 3 кВт үш фазалы сорғы. 3P автоматқа қосылады: L1, L2, L3 және PE, N-сіз. Бір фаза болмаса, тоқтайды. |
| MainWindow | New three-phase panel | Новый трёхфазный щит | Жаңа үш фазалы қалқан |
| MainWindow | %1 has the most connected. Move a line to %2. | Больше всего подключено к %1. Перенесите линию на %2. | Ең көп жүктеме %1 фазасында. Бір желіні %2 фазасына ауыстырыңыз. |
| EditorScene | PEN break | Обрыв PEN | PEN үзілуі |
| EditorScene | Restore PEN | Восстановить PEN | PEN-ді қалпына келтіру |
| EventText | Breaker at the meter | Автомат у счётчика | Есептегіш жанындағы автомат |
| EventText | Metal cases carry %1 V | На металлических корпусах %1 В | Металл корпустарда %1 В |
| EventText | Metal cases are safe again | Металлические корпуса снова безопасны | Металл корпустар қайтадан қауіпсіз |
| EventText | PEN broken | Обрыв PEN | PEN үзілді |
| EventText | PEN restored | PEN восстановлен | PEN қалпына келтірілді |
| ResultsPanel | Supply %1 | Ввод %1 | Кіріс %1 |
| DiagramText | Phase | Фаза | Фаза |
| DiagramText | Feed %1 | Провод ввода %1 | Кіріс сымы %1 |
| DiagramText | Total %1 | Всего %1 | Барлығы %1 |
| DiagramText | %1 kW | %1 кВт | %1 кВт |
| DiagramText | phases %1 joined | фазы %1 соединены | %1 фазалары қосылған |
| DiagramText | between phases %1 and %2, %3 V | между фазами %1 и %2, %3 В | %1 мен %2 фазаларының арасында, %3 В |
| DiagramText | %1 skips the voltage relay, the other phases go through %2 | %1 в обход реле напряжения, другие фазы идут через %2 | %1 кернеу релесін айналып өтеді, басқа фазалар %2 арқылы өтеді |
| DiagramText | gets only %1 | приходит только %1 | тек %1 келеді |
| DiagramText | the phases come together in a way the diagram can't show | фазы сходятся так, что схема не может это показать | фазалар схема көрсете алмайтындай қосылған |

## Review Focus

- **Opening a three-phase file over a live single-phase panel, and back.** Supply picture, letters, palette group and toolbar follow the new project each time. Task 9's `openSwitchesSupplyBothWays`.
- **Two phases joined by a wire behind their breakers.** The breakers trip, the solve ends, and the diagram warns without drawing one phase running backwards through the other. Tasks 5 (`phaseToPhaseShortTrips`) and 7 (`joinedPhases`).
- **A PEN break left running for an hour with cycling relays.** `step(3600)` returns promptly and nothing burns. Task 6's `relaysCycleForAnHour`.
- **File → New or Open during a PEN break.** The new panel has an intact PEN and no warning. Tasks 6 (`resetRestoresPen`) and 10 (`newClearsPenBreak`).
- **An empty or half-wired three-phase panel.** No NaN, no hint, and a diagram of what is there. Task 7's `emptyThreePhaseProject`; Task 10's `noHintOnHalfBuiltPanel`.

## Shared test fixture

`tests/housepanel.h/.cpp`, created in Task 4 and compiled into the core and GUI tests that use it:

```cpp
// The house panel (F17 spec). Without relays, d2–d4 are absent and QF1 is wired straight to QD1.
void addHousePanel(Project &project, bool relays = true);
// The ids the simulation should have on: devices except relays, and the plugged-in appliances.
QStringList housePanelOn();
```

- **Project:** `ThreePhaseSupplyId`, `enclosure-24`. Ids are given explicitly, so both variants share them.
- **Devices (row, module):** d1 QF1 breaker 3P C25 (0,0); d2, d3, d4 KV1–KV3 voltage relay 63 A (0,3), (0,5), (0,7); d5 QD1 RCD 4P 40 A 30 mA type A (1,0); d6 QF2 breaker 3P C16 (1,4); d7 QF3 1P C10 (1,7); d8 QF4, d9 QF5, d10 QF6, d11 QF7 1P C16 (1,8)–(1,11).
- **Panel wires, 6 mm²:** supply:L1→d1:1, L2→d1:3, L3→d1:5; supply:N→d2:N1→d3:N1→d4:N1; d1:2→d2:1, d1:4→d3:1, d1:6→d4:1; d2:2→d5:1, d3:2→d5:3, d4:2→d5:5; d4:N2→d5:N1; d5:2→d6:1→d7:1→d8:1; d5:4→d6:3→d9:1→d11:1; d5:6→d6:5→d10:1; d5:N2→nbar:1; supply:PE→pebar:1. Without relays: d1:2→d5:1, d1:4→d5:3, d1:6→d5:5, supply:N→d5:N1.
- **Loads, y = 394:** l1, l2 lamps (x 0, 45), chained, on d7; l3 double socket (94.5) on d8 with l4 kettle; l5 (175.5) on d9 with l6 TV; l7 (256.5) on d10 with l8 kettle and l9 heater; l10 (337.5) on d11, empty; l11 three-phase cooktop (418.5) on d6. N and PE of each line from bar holes 2–7. Lamp wires 1.5 mm², the rest 2.5 mm², lengths from `newWireLength()`; conductors from `conductorFor()`.

Hand-calculated values, before wire and supply impedance (spec): live 8.70, 0.52, 17.39 A, N 14.6 A; connected 18.9, 10.7, 27.5 A; PEN break without relays 264, 344, 134 V, then with the TV gone 266, 351, 133 V and 133 V on PE. Core tests use loop impedance 0.01 Ω and 0.3 m wires and allow 1 %; GUI tests use defaults and allow 8 %.

---

### Task 1: Product research (no code)

One job per brand: IEK, EKF, Schneider Electric, ABB, Chint. They may run in parallel. Read `/home/claudeuser/.claude/projects/-home-claudeuser-workspace/memory/manufacturer-catalog-fetching.md` first. Each writes `build/f17-research/<brand>.json` in `products.json`'s shape, one series per source.

Every value actually sold, in the same series as the brand's existing 1P/2P products where it has them:

1. Breakers 3P and 4P, curves B, C, D, In 6, 10, 16, 20, 25, 32, 40, 50, 63.
2. RCDs 4P, In 25, 32, 40, 63; 30 and 100 mA; type A and AC.
3. Switch-disconnectors 3P and 4P, In 32, 40, 63, 100, 125.

- [ ] **Step 1: Research each brand.** Add nothing that isn't on the source.
- [ ] **Step 2: Validate** with `build/f17-research/check.py`: schemaVersion 1; brand, series, type, https source on the brand's domain, a valid `accessed` date; every product has a model; no brand + model pair repeats, also against `resources/catalog/products.json`. Run `python3 -I build/f17-research/check.py`; expected: no errors, exit 0.
- [ ] **Step 3: Report coverage** per brand. `everyAllowedRatingHasAProduct` needs at least one product per new variant and allowed rating. If a rating has none in any brand, stop and report it: allowed ratings are per type today, so dropping one would also change the single-phase variants.

---

### Task 2: Three-phase supply in the catalog, the project and the file

**Files:**
- Modify: `src/core/catalog.h`, `src/core/catalog.cpp`, `src/core/project.h`, `src/core/project.cpp`, `src/core/projectfile.h`, `src/core/projectfile.cpp`, `src/app/theme.cpp`, `src/app/eventtext.cpp`, `src/app/partslisttext.cpp` (every `switch` on `Conductor`), `resources/catalog/devices.json`, `src/app/CMakeLists.txt`
- Create: `resources/svg/devices/supply-3p.svg`, `tests/core/data/v3-busbars.panel`
- Test: `tests/core/tst_catalog.cpp`, `tests/core/tst_project.cpp`, `tests/core/tst_projectfile.cpp`, `tests/gui/tst_files.cpp`

**Interfaces — produces:**

```cpp
enum class Conductor : std::uint8_t { L, N, PE, L1, L2, L3 };
inline constexpr std::array<Conductor, 3> Phases{ Conductor::L1, Conductor::L2, Conductor::L3 };
[[nodiscard]] bool isPhase(Conductor conductor);    // L, L1, L2 or L3
[[nodiscard]] QString phaseName(Conductor phase);   // "L1"; "L" for L
bool SupplyType::threePhase() const;                // has an L1 terminal
static constexpr char Project::ThreePhaseSupplyId[] = "supply-3p";
static constexpr char Project::ThreePhaseEnclosureId[] = "enclosure-24";
bool Project::threePhase() const;
// Takes the supply type and its default settings; false, nothing changed, if the id is unknown or
// the project has devices, loads or wires. One changed() if the type differs.
bool Project::setSupply(const QString &supplyId);
// After enclosureChanged() too: Project::replace() also copies the supply.
```

**Decisions:**
- Catalog roles gain "L1", "L2", "L3". `supply-3p`: picture `supply-3p.svg` (90×46, in the style of `supply-1p.svg`, conductor colours below), terminals L1 (9,28), L2 (27,28), L3 (45,28), N (63,28), PE (81,28) with matching roles, upstream breaker C **32** (call 1).
- `Theme::conductorColor`: L1 `#8a4b24` (as L), L2 `#1c1e21`, L3 `#8c9197`. New `QColor Theme::wireEdgeColor(Conductor)`: `#c3c7cc` for L2, today's `#1c1e21` for the rest; `WireItem::paint` uses it. The zero-argument overload stays for its other callers.
- `ProjectFileVersion` = 4; the v3→v4 step only bumps the version. The reader calls `setSupply` with the file's type before the settings; an unknown type is refused with today's message. Conductors are written "L1", "L2", "L3".

- [ ] **Step 1: Make the v3 fixture before the bump.** Copy `v2-engineering.panel` to `v3-busbars.panel`, set `"version": 3` and add a `busbars` array with one valid 2-module busbar over terminals that have room. Add `opensVersion3Fixture`, as the v2 test beside it does. It passes before and after this task.
- [ ] **Step 2: Write the failing tests**
  - `tst_catalog` `terminalRolesMatchSpec`: the `supply-3p` terminals, roles, C and 32.
  - `tst_project` `threePhaseSupply`: a new `Project` is single-phase; `setSupply(ThreePhaseSupplyId)` gives `threePhase()`, terminal ids `supply:L1` … `supply:PE` and upstream C32; it returns false for an unknown id and once a device is placed; `replace()` carries the supply both ways.
  - `tst_projectfile` `roundTripsThreePhase`: supply, a wire of each phase conductor and the settings come back equal and the file's version is 4. Update the pinned version lines.
- [ ] **Step 3: Run them red**: `ctest --test-dir build --output-on-failure -R "tst_catalog|tst_project|tst_files"`; expected FAIL.
- [ ] **Step 4: Implement.** Handle the new conductors in every `switch` on `Conductor`; text is `phaseName()`.
- [ ] **Step 5: Full suite**; expected PASS.
- [ ] **Step 6: Commit** `F17: three-phase supply in the catalog, the project and file version 4`

---

### Task 3: 3P and 4P devices with pictures, presets and products

**Files:**
- Modify: `resources/catalog/devices.json`, `presets.json`, `products.json`, `src/core/catalog.h/.cpp`, `src/core/catalogstrings.cpp`, `translations/*.ts`, `src/app/palettewidget.h/.cpp`, `src/app/CMakeLists.txt`
- Create: `resources/svg/devices/` `breaker-3p.svg`, `breaker-4p.svg`, `rcd-4p.svg`, `switch-disconnector-3p.svg`, `switch-disconnector-4p.svg`
- Test: `tests/core/tst_catalog.cpp`, `tests/core/tst_protection.cpp`, `tests/gui/tst_catalogart.cpp`, `tests/gui/tst_palette.cpp`

**Interfaces — produces:** `bool Preset::threePhase = false;` (JSON `"threePhase": true`, optional); `void PaletteWidget::setThreePhase(bool shown);`

**Data:**

| Variant | Modules | Top terminals (x, y 8) | Bottom (x, y 82) | Roles |
|---|---|---|---|---|
| breaker 3P, switch-disconnector 3P | 3 | 1 (9), 3 (27), 5 (45) | 2, 4, 6 | none |
| breaker 4P, switch-disconnector 4P | 4 | 1, 3, 5, 7 (63) | 2, 4, 6, 8 | none |
| rcd 4P | 4 | 1, 3, 5, N1 (63) | 2, 4, 6, N2 | N1, N2: N; others none |

Contacts join each top terminal to the one below it. Terminal order in JSON: all tops, then all bottoms, as in breaker 2P.

Presets, appended in this order, group "Three-phase", `threePhase` true, `wireSection` only where given: `breaker-3p-c25` (C, 25; 6 mm²; "house main"), `rcd-4p-40-30` (40, 30, A; "leakage on all three phases"), `breaker-3p-c16` (C, 16; 2.5 mm²; "three-phase cooktop"), `breaker-4p-c25` (C, 25; 6 mm²; "house main, switches N too"), `switch-disconnector-3p-63` and `switch-disconnector-4p-63` (63; "main switch").

**Palette:** presets and load types with `threePhase` are left out of the existing groups. `setThreePhase(true)` adds the group "Three-phase" right after Protection, presets first, then load types; More, when shown, comes after it. `setThreePhase(false)` removes it.

- [ ] **Step 1: Failing tests**
  - `tst_catalog`: extend `deviceTypesMatchSpec`, `deviceContactsMatchSpec`, `terminalRolesMatchSpec`, `presetsMatchSpec`. `everyPresetHasAProduct` and `everyAllowedRatingHasAProduct` go red by themselves.
  - `tst_protection` `threePoleBreakerTripsWhole`, on a single-phase project (phase sources come in Task 5): supply:L feeds d1:1 and d1:3 of a 3P C16; pole 1 feeds a socket with a kettle, pole 2 another; a short on the first socket trips d1 with cause ShortCircuit and the second kettle's current is 0.
  - `tst_palette` `threePhaseGroupOnlyWhenAsked`: absent by default; after `setThreePhase(true)` top-level order is Protection, Three-phase, More (details on), Loads, with the six presets; gone after `false`; texts fit in ru, kk and en (reuse `textFitsInEveryLanguage`'s check).
- [ ] **Step 2: Run red** (`-R "tst_catalog|tst_protection|tst_palette"`); expected FAIL.
- [ ] **Step 3: Implement**: the data, the five SVGs (extend the 2P pictures by one and two poles; same element ids), products merged from `build/f17-research/` grouped by brand, strings and translations, and the palette group.
- [ ] **Step 4: Full suite**; open the 32 px screenshots of the new pictures on both themes.
- [ ] **Step 5: Commit** `F17: 3P and 4P devices, pictures, presets and products`

---

### Task 4: Three-phase cooktop and pump, the colour rule, the house panel fixture

**Files:**
- Modify: `src/core/catalog.h/.cpp`, `resources/catalog/loads.json`, `src/core/catalogstrings.cpp`, `translations/*.ts`, `src/core/project.h/.cpp`, `src/app/editorscene.cpp:853`, `src/app/CMakeLists.txt`, `tests/CMakeLists.txt`
- Create: `resources/svg/loads/cooktop-3p.svg`, `resources/svg/loads/pump.svg`, `tests/housepanel.h`, `tests/housepanel.cpp`
- Test: `tests/core/tst_catalog.cpp`, `tests/core/tst_wires.cpp`, `tests/gui/tst_catalogart.cpp`

**Interfaces — consumes:** Tasks 2 and 3. **Produces:**

```cpp
enum class LoadConnection : std::uint8_t { Single, Star, Delta };
LoadConnection LoadType::connection() const; // L N PE | L1 L2 L3 N PE | L1 L2 L3 PE
bool LoadType::threePhase() const;           // connection() != Single
double LoadType::powerFactor = 1;            // default cos φ of a new load; JSON "powerFactor", optional, 0.5–1
// What a wire end tells about its conductor (call 5): its own L1, L2, L3, N or PE role, else the
// phase or N of a wire on it, else of a wire on the other end of the same pole; none otherwise.
std::optional<Conductor> Project::endConductor(const QString &terminalId) const;
```

**Data:** `cooktop-3p`: name "Three-phase cooktop", caption "Cooktop", 90×36, 7000 W, terminals L1 (18), L2 (31.5), L3 (45), N (58.5), PE (72) at y 4.5. `pump`: name "Pump motor", caption "Pump", 54×36, 3000 W, `powerFactor` 0.8, terminals L1 (9), L2 (21), L3 (33), PE (45) at y 4.5. Neither burns, plugs in or joins the parts list. `loadFromType` copies `powerFactor`. The loader accepts exactly the three terminal sets with matching roles; its error text becomes "terminals must be L, N and PE, or L1, L2, L3, (N) and PE, with matching roles".

**Colour rule** in `Project::conductorFor(from, to)`, only when `threePhase()`:
1. either end is a load terminal with role L: `Conductor::L`;
2. `endConductor(from)`, else `endConductor(to)`;
3. today's rule.

A generic L wire or an L role gives nothing in step 2. The scene's wire preview uses `endConductor(start)`, else the role, else L, when three-phase.

- [ ] **Step 1: Failing tests**
  - `tst_catalog`: `loadTypesMatchSpec` for both loads; a `rejectsInvalidLoads` row with terminals L1, L2, PE.
  - `tst_wires` `phaseColoursFollowThePanel`, three-phase: supply:L2→QF1:3 is L2; QF1:4→KV2:1 is L2 (other end of the pole); KV2:2→QD1:3 is L2; jumper QF3:1→QF4:1 with an L1 wire on QF3:1 is L1; QF3:2→lamp:L is L; QD1:N2→nbar is N; a wire between two unwired 3P terminals is L. `singlePhaseColoursUnchanged`: the same jumper cases in a single-phase project give today's results.
  - `tst_wires` `housePanelIsValid`: `addHousePanel` in both variants places 11 and 8 devices, all 11 loads and every wire, with designations QF1–QF7, KV1–KV3 and QD1; the cooktop's `cableWires` has 5 wires.
- [ ] **Step 2: Run red**; expected FAIL.
- [ ] **Step 3: Implement**, with the two SVGs.
- [ ] **Step 4: Full suite**; check the load pictures at 32 px.
- [ ] **Step 5: Commit** `F17: three-phase cooktop and pump, phase colours, house panel fixture`

---

### Task 5: Three phases in the simulation and the Currents rows

**Files:**
- Modify: `src/core/simulation.h/.cpp`, `src/core/results.h/.cpp`
- Test: `tests/core/tst_simulation.cpp`, `tests/core/tst_protection.cpp`, `tests/core/tst_results.cpp`

**Interfaces — consumes:** `addHousePanel`, `LoadType::connection()`. **Produces:**

```cpp
double Simulation::supplyCurrent(Conductor terminal) const; // A through supply:<L, L1, L2, L3 or N>:
                                                            // |phasor sum of its wires' currents|
double Simulation::supplyPhaseVoltage(Conductor phase) const; // V, |V(supply:phase) − V(supply:N)|
```

`resultRows()` of a three-phase project starts with four `Group::Supply` rows, ids `supply:L1`, `supply:L2`, `supply:L3`, `supply:N`. The phase rows have `supplyCurrent`, the upstream rating as limit, the phase voltage and today's state; the N row has only its current (limit 0, state None). Single-phase: today's one row with id `supply`.

**Decisions:**
- Source EMF of a phase terminal: `supplyVoltage()` × e^(jθ), θ = 0 for L and L1, −120° for L2, +120° for L3. `supplyBreakerCurrent()` uses the same EMF and stays the largest phase.
- A load is a list of branches: Single as today; Star: each Lk–N with a third of `admittance(load)`; Delta: each pair of phases with a ninth of it (P/3 at √3 · 230 V).
- `loadCurrent` is the largest line current, `loadVoltage` the largest branch voltage. Energized: Star when any phase is above 0.5 · 230 V; Delta when all three line voltages are above 0.7 · √3 · 230 V (call 7). A stopped pump still draws its branches' current.
- Faults use L1 (call 8): short circuit L1–N for Star, L1–L2 for Delta; leakage and earth fault from L1; touch voltage of a leakage at L1.

- [ ] **Step 1: Failing tests**
  - `tst_simulation`: `balancedStarHasNoNeutralCurrent` (cooktop alone: 10.1 A per phase, N below 0.05 A); `unbalancedNeutralIsPhasorSum` (house panel without relays, `housePanelOn()`: 8.70, 0.52, 17.39, N 14.6 A, 1 %); `lineVoltage` (|L1 − L2| = 398 V, 1 %); `pumpRunsAndStops` (5.4 A and energized; with the L3 wire removed not energized, current above 0); `surgeRaisesAllPhases` (each phase voltage 350 V during the surge, within 1 % with no loads on); `faultsOnThreePhaseLoads` (short circuit on the cooktop draws from L1 and N, on the pump from L1 and L2; leakage on either from L1 only); `singlePhaseLoadBetweenPhasesBurns` (a TV on a socket wired L1–L2 burns, at about 398 V).
  - `tst_protection`: `threePhaseTripOpensAllPoles` (overload on L3 only, 8 kW of heaters fed from QF1: QF1 trips with cause Overload, all phases dead); `phaseToPhaseShortTrips` (a wire from QF4:2 to QF5:2, L1 to L2: a breaker trips with cause ShortCircuit and the solve ends); `fourPoleRcd` (unbalanced loads: no trip; 4600 Ω leakage: trips); `upstreamTripKillsAllPhases`.
  - `tst_results` `threePhaseSupplyRows`: the four ids, currents as above, limit 32 on the phase rows.
- [ ] **Step 2: Run red** (`-R "tst_simulation|tst_protection|tst_results"`); expected FAIL.
- [ ] **Step 3: Implement.** Keep the single-phase branch order as it is, so today's results stay bit-equal.
- [ ] **Step 4: Full suite**; expected PASS with no existing test changed.
- [ ] **Step 5: Commit** `F17: three phases in the simulation, per-phase supply rows`

---

### Task 6: PEN break in the simulation

**Files:** Modify `src/core/simulation.h/.cpp`; test `tests/core/tst_surge.cpp`

**Interfaces — produces:**

```cpp
bool Simulation::setPenBroken(bool broken); // false if single-phase or unchanged; solves, logs
bool Simulation::isPenBroken() const;       // reset() makes it false
// SimulationEvent::Kind: LiveCases after BurnedOut, so occurred() emits it (id SupplyBreakerId,
// voltage: PE to earth); PenBroken and PenRestored, log-only, appended last.
```

**Decisions:**
- Broken: supply N and PE are joined by `ContactResistance` and lose both ties to the reference node. Leakage still goes to the reference (earth). Intact: today's branches, unchanged.
- `LiveCases` is judged in `storeResults()`: PEN broken and |V(supply:PE)| > `TouchVoltageLimit`. It is emitted when it starts and again when the rounded voltage changes, and ends with `Cleared` (`ends` = LiveCases) once the voltage is at or below the limit or the PEN is restored.
- Relays and burning follow the existing solve order (ADR 0032). No special rule.
- `PenBroken` and `PenRestored` are queued before the solve their change causes.

- [ ] **Step 1: Failing tests** in `tst_surge`
  - `penBreakShiftsTheNeutral`: house panel without relays, 1 %: the TV's BurnedOut event has 344 V; settled phase voltages 266, 351, 133 V; LiveCases has 133 V; QD1 stays on.
  - `relaysSaveFromPenBreak`: with relays, after `step(5)` all three are closed; break, then `step(1)`: no BurnedOut event, TV not burned, KV1 and KV2 have opened.
  - `relaysCycleForAnHour`: `step(3600)` after the break, returns within 20 s of wall time by `QElapsedTimer` (a guard against an endless loop, not a benchmark), nothing burned.
  - `restorePenClearsLiveCases`; `resetRestoresPen`; `penBreakIsThreePhaseOnly`; `balancedLoadsKeepCasesSafe` (cooktop alone: no LiveCases).
- [ ] **Step 2: Run red** (`-R tst_surge`); expected FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Full suite**; expected PASS.
- [ ] **Step 5: Commit** `F17: PEN break`

---

## Merge rules

They extend the Trace rules 1–9 of `docs/superpowers/plans/2026-11-30-f15-single-line-diagram.md`; rule numbers below refer to those.

1. **Walks.** One walk per phase: from net(supply:L) in a single-phase project, from net(supply:L1), L2 and L3 in a three-phase one. A walk is rule 3 with its own queue, feeders, outputs and L poles. The walks share the set of reached nets with their owning phase and the set of taken contacts, and advance **one level of the breadth-first search at a time, in the order L1, L2, L3**. So a joined net can't send one phase backwards through another's devices. A walk takes the first contact in catalog order that isn't taken and has an end in the net, and enters each device once.
2. **PhasesJoined.** An output of walk b that another walk a owns gives `PhasesJoined{phases a, b; the devices feeding the net}` in place of TwoFeeds or Loop; walk b stops there. Two supply terminals in one net give it with no objects. One warning per pair of phases.
3. **Tree.** One node per device taken by any walk; `phases` are its walks, in order. If its feeder nodes are the same in all its walks, that is its parent.
4. **Symbol.** If they differ, take the feeders that carry a single phase. If they are of one device type, share one parent G, and every other feeder is G, they become one node: `device` is the first by (row, module), `others` the rest, `phases` the union, and it is the parent. A relay of that type bypassed under G in one of the node's other phases joins the symbol and marks it. A three-phase load fed from different nodes is treated the same way, and its line hangs on the symbol. Children of a member become children of the symbol.
5. **CannotMerge.** Any other difference gives `CannotMerge{device or load}`, marks the node and puts it under its first phase's feeder.
6. **RelaySkipped** `{phases that skip; objects: the relays the other phases pass}` (calls 14 and 15): (a) a multi-phase device or load reached by some walks through a voltage relay and by others not, a bypassed relay of the walk counting as passed; (b) a phase that feeds loads and has no relay in its walk, while another walk has one. One warning per set of skipping phases.
7. **MissingPhase** `{device or load; phases it gets}`: a 3P or 4P device, or a three-phase load, reached by at least one walk but not by all three, unless its parent lacks the same phases.
8. **BetweenPhases** `{load; phases of its L and its N}`: rule 4's TwoFeeds case when the two nets belong to different phases. The load stays in its L's line.
9. **Lines** (rule 5) belong to a node: the loads fed from any of its outputs, in `loads()` order. `phases` are those of their nets. A three-phase load counts a third of its power on each phase. `power` is the whole; `current` is the largest phase's. `Diagram::phasePower` and `phaseCurrent` sum every line per phase; `current` is 0 in a three-phase diagram.
10. **Neutral** (rule 7), on the merged tree: the N graph uses every contact no walk has taken. A device has an N pole when its variant has exactly 2 or 4 contacts and at least one isn't taken. A line's path is the union of its phases' paths. A Delta load has no N and is skipped by NoNeutral and NeutralMismatch.
11. **Feed** of a three-phase project: `feed`, a `DiagramCable` of the first wire at each supply terminal.
12. **Order:** walk warnings as found, with PhasesJoined among them; CannotMerge; RelaySkipped; MissingPhase; then rule 9's order from the loads' warnings on, BetweenPhases with the loads'.

With one walk, every rule is today's.

### Task 7: Walks, merge and three-phase diagram data

**Files:** Modify `src/core/diagram.h/.cpp`; test `tests/core/tst_diagram.cpp`

**Interfaces — produces:**

```cpp
// DiagramNode, appended:    QStringList others{}; QList<Conductor> phases{}; // both empty if single-phase
// DiagramLine, appended:    QList<Conductor> phases{};
// DiagramWarning::Kind, appended: PhasesJoined, BetweenPhases, RelaySkipped, MissingPhase, CannotMerge
// DiagramWarning, appended: QList<Conductor> phases{};
// Diagram, appended:        bool threePhase = false; DiagramCable feed{};
//                           QList<double> phasePower{}, phaseCurrent{}; // L1, L2, L3; empty if single-phase
// Busiest and quietest when (max − min) / max of phaseCurrent > 0.30 and max ≥ 10 A (call 4)
[[nodiscard]] std::optional<std::pair<Conductor, Conductor>> phaseImbalance(const Diagram &diagram);
// Rating of the breaker nearest the supply carrying all three phases, else the upstream rating (call 3)
[[nodiscard]] double mainRating(const Project &project, const Diagram &diagram);
```

- [ ] **Step 1: Refactor with no behaviour change.** Split `Trace` into a `Walk` (rule 3's state and functions for one phase) and the assembly (rules 4–9), run with one walk. Run `ctest --test-dir build --output-on-failure -R "tst_diagram"`; expected: every existing core and GUI diagram test passes unmodified. Commit `F17: the diagram's phase trace as a walk`.
- [ ] **Step 2: Failing tests** for Merge rules 1–5, 9, 11
  - `housePanelTree`: supply → QF1 (L1 L2 L3) → the symbol KV1, others KV2 and KV3 → QD1 → QF2 … QF7; no warnings; QF2's line has phases L1 L2 L3, QF3's L1, QF5's L2, QF6's L3; QF7's line holds its empty socket.
  - `housePanelSums`: phase currents 18.9, 10.7, 27.5 A within 0.1; phase power 4353, 2453, 6333 W within 1; total 13 140 W; feed five sections of 6.
  - `relaysFeedTwoDevices`: a second 3P breaker on KV1–KV3's outputs stays under the same symbol.
  - `relaysWithDifferentRatings`: KV2 at 40 A is still one symbol.
  - `relaysWithOwnLines`: each relay feeding only its own 1P breaker gives three separate nodes and no warning.
  - `strangeMerge`: QD1's L1 from a relay and L2 from an unrelated 1P breaker includes CannotMerge, and QD1 is one node.
  - `joinedPhases`: QF4:2 wired to QF5:2 gives exactly one PhasesJoined{L1, L2}, QF4 and QF5 both still under QD1; `joinedAtSupply`.
  - `emptyThreePhaseProject`: the supply node alone, no warnings, zero sums, no imbalance.
  - `imbalance`: house panel gives {L3, L2}; 10.0, 7.1, 8 A gives none (29 %); 9.9, 1, 1 A gives none; `mainRatingOfHousePanel` is 25 and without QF1 is 32.
- [ ] **Step 3: Run red**; expected FAIL.
- [ ] **Step 4: Implement** Merge rules 1–5, 9 and 11, `phaseImbalance` and `mainRating`.
- [ ] **Step 5: Full suite**; existing diagram tests unmodified and green.
- [ ] **Step 6: Commit** `F17: the diagram merges the three phases`

---

### Task 8: Three-phase warnings, neutral checks and the drawing

**Files:**
- Modify: `src/core/diagram.cpp`, `src/app/diagramtext.h/.cpp`, `src/app/diagramdrawing.cpp`, `translations/*.ts`
- Test: `tests/core/tst_diagram.cpp`, `tests/gui/tst_diagram.cpp`

**Interfaces — consumes:** Task 7's data. **Produces:** `QStringList rowHeaders(bool threePhase = false);` with "Phase" second when true; `lineCells` adds the cell at the same place when the project is three-phase ("L1 L2 L3").

**Text:**
- Supply lines: "Supply 400 V" (phase voltage × √3 rounded to 10, call 11), "Feed 5×6 mm²" from `cableText(feed)` plus " mm²", one line per phase "L1 4.4 kW, 18.9 A" (kW with one decimal), "Total 13.1 kW". The line table keeps W, as today.
- A symbol's label: designations as a run ("KV1–KV3") when consecutive, else with commas; one rating line if they are equal, else one line per device, "KV2 40 A 1P+N".
- The new warnings use the strings above. MissingPhase and CannotMerge start with the object's name, as NoFeed does; BetweenPhases starts with the load's name and gives the voltage of call 11.

- [ ] **Step 1: Failing core tests** for Merge rules 6, 7, 8, 10: `relaySkippedAtDevice` (KV3's wires removed, QF1:6→QD1:5: exactly NoFeed{KV3} and RelaySkipped{L3; KV1, KV2}); `relaySkippedByLoadsOnly` (call 14 b); `lineBeforeRelaysIsFine` (a 1P line off QF1 before complete relays: no RelaySkipped); `parallelWireIsOnlyBypassed` (call 15: exactly one Bypassed{KV3}, KV3 in the marked symbol); `missingPhaseWarnsOnce` (supply:L2 wire removed: exactly one MissingPhase, for QF1); `cooktopGetsL1Twice`; `lampBetweenPhases`; `threePoleHasNoNeutralPole` (house panel without relays: no NeutralMismatch naming QF1 or QF2); `neutralBypassesFourPoleRcd` (QF3's lamp N moved to supply:N: "bypassed" names QD1); `pumpHasNoNeutralWarning`.
- [ ] **Step 2: Failing GUI test** in `tst_diagram` `threePhaseDiagram`: open a saved house panel; the labels include "KV1–KV3", "63 A 1P+N", "Supply 400 V", "Feed 5×6 mm²", "Phase" and "L1 L2 L3"; export PDF and PNG as the existing test does; screenshots in en, ru and kk.
- [ ] **Step 3: Run red**; expected FAIL.
- [ ] **Step 4: Implement.**
- [ ] **Step 5: Full suite**; open the screenshots: the symbol, the Phase row and the header are readable on the tab and on the page.
- [ ] **Step 6: Commit** `F17: three-phase diagram warnings and drawing`

---

### Task 9: The three-phase project in the editor

**Files:**
- Modify: `src/app/mainwindow.h/.cpp`, `src/app/editorscene.h/.cpp`, `src/app/sceneitems.cpp`, `src/app/propertiespanel.cpp`, `translations/*.ts`
- Create: `tests/gui/tst_threephase.cpp` (added in `tests/CMakeLists.txt` with `housepanel.cpp`)

**Interfaces — consumes:** `setSupply`, `PaletteWidget::setThreePhase`, `endConductor`. **Produces:** action `newThreePhaseAction` in the File menu right after `newAction`, no shortcut; `void MainWindow::newProject(bool threePhase = false)`.

**Decisions:**
- The action asks the gate with `UserAction::Kind::New`, then `maybeSave()`, then takes over a project with `ThreePhaseSupplyId` and `ThreePhaseEnclosureId`.
- `EditorScene` rebuilds the supply picture, letters and trip mark on `enclosureChanged` when the supply type differs; the trip badge is centred 5 units left of the picture's right edge, as today. `MainWindow::takeOver` calls `setThreePhase`.
- The properties panel's poles list leaves out 3P and 4P unless the project is three-phase or the device already has them (call 6).
- The wire tool needs no change beyond Task 4. The print scene uses the same colours.

- [ ] **Step 1: Failing GUI tests**
  - `newThreePhasePanel`: through the menu: supply letters L1 L2 L3 N PE, 24 modules, the Three-phase group; plain New: no group, 12 modules; with unsaved changes the save box appears. Screenshots en, ru, kk.
  - `openSwitchesSupplyBothWays`: open a three-phase file, then a v1 file, then the three-phase file again; picture, letters and group follow each time.
  - `buildingByHand`: drop `breaker-3p-c25` and `rcd-4p-40-30`, wire L1–L3 through QF1 to QD1 by terminal clicks: stored colours L1, L2, L3 on both sides; a cable to a lamp is L. Undo and redo restore wires and colours. Screenshot with the black wire on the dark theme; check that its edge shows.
  - `polesListFollowsTheProject`; `tutorialLocksNewThreePhase`: the action is refused while the tutorial runs, as New is.
- [ ] **Step 2: Run red** (`-R tst_threephase`); expected FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Full suite**; open the screenshots, including `tst_printout`'s.
- [ ] **Step 5: Commit** `F17: three-phase panels in the editor`

---

### Task 10: Phase currents, balance hint, PEN break menu, event texts

**Files:**
- Modify: `src/app/mainwindow.h/.cpp`, `src/app/editorscene.h/.cpp`, `src/core/useraction.h`, `src/app/eventtext.cpp`, `src/app/resultspanel.cpp`, `translations/*.ts`
- Test: `tests/gui/tst_threephase.cpp`, `tests/gui/tst_gate.cpp`, `tests/gui/tst_results.cpp`

**Interfaces — consumes:** Tasks 5–7. **Produces:** `UserAction::Kind::SetPenBreak` (`on`), appended; labels `phaseCurrentL1`, `phaseCurrentL2`, `phaseCurrentL3`, `neutralCurrent` in the Simulation toolbar after the supply label, hidden in single-phase projects.

**Decisions:**
- Text "L1 17.4 A" via `currentText()`. A phase is `Theme::overloadedColor()` above `mainRating()`.
- The supply label stays "Supply 230 V"; with the PEN broken it reads "L1 266 V  L2 351 V  L3 133 V" from `supplyPhaseVoltage` (call 2).
- The hint is the idle text in place of "Ready" when there is no active condition (call 4). `traceDiagram()` runs for it once per `Project::changed()`, only in three-phase projects; the result is kept for `mainRating()`.
- Right-clicking the supply opens the context menu with only "PEN break", or "Restore PEN" when broken, when engineering details are on and the project is three-phase. Otherwise the click does what it does today.
- Event texts: LiveCases and its Cleared, PenBroken and PenRestored in the log. "Stairwell breaker" becomes "Breaker at the meter" in three-phase projects, in both places of `eventtext.cpp`.
- `ResultsPanel::objectText` of the new supply rows is "Supply L1" and so on. The limit column of the N row is empty.

- [ ] **Step 1: Failing GUI tests**
  - `phaseCurrentsInToolbar`: the house panel without relays, `housePanelOn()`: L1 8.7, L2 0.5, L3 17.4, N 14.6 A within 8 %; the Currents table agrees; labels hidden after File → New. With time paused, a further 4000 W on L3 turns its label orange.
  - `balanceHint`: the hint names L3 and L2; switching the kettles off doesn't change it; a tripped breaker's condition replaces it. `noHintOnHalfBuiltPanel`: one kettle on a new three-phase panel shows "Ready".
  - `penBreakFromSupplyMenu`: details off: no menu; on: PEN break burns the TV, shows the three voltages and "Metal cases carry … V"; Restore PEN clears the condition; screenshots. `newClearsPenBreak`.
  - `tst_gate`: SetPenBreak is refused by a refusing gate and nothing changes.
- [ ] **Step 2: Run red**; expected FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Full suite**; open the screenshots; the toolbar fits a 1280 px window in all three languages.
- [ ] **Step 5: Commit** `F17: phase currents, balance hint and PEN break in the app`

---

### Task 11: Scenario test

**Files:** Create `tests/gui/tst_threephasescenario.cpp`; modify `tests/CMakeLists.txt`

One test function per step of the spec's "Scenario test", in its order and with its values, driven by menu clicks, drops, terminal clicks and dialogs as `tst_catalogextension` does, each with a screenshot `f17-<step>`. Steps already fully covered in Tasks 8–10 are repeated here only through the UI path, not by calling the model. Not covered elsewhere and required here:

- step 5, PEN break with KV1–KV3 through the menu, after 5 s of simulated time: nothing burns;
- step 6, an overload on one phase trips QF1 whole (all three supply labels read 0 A);
- step 7, the pump stops when its L3 wire is deleted with Delete;
- step 8, the four wiring mistakes, each cleared with Ctrl+Z;
- step 9, parts list with EKF: 3P and 4P rows equal to the catalog's EKF products, and a row for 5×2.5;
- step 10, Save, New, Open gives an equal project, version 4; the v1, v2 and v3 fixtures open.

- [ ] **Step 1: Write it and run it** (`-R tst_threephasescenario`). Being last, it may pass at once; confirm that every step executes.
- [ ] **Step 2: Open every screenshot and check it.**
- [ ] **Step 3: Commit** `F17: scenario test`

---

### Task 12: ADR, roadmap, smoke run, quality gates

**Files:** Create `docs/adr/0040-three-phase-panels.md`; modify `docs/adr/README.md`, `docs/roadmap.md`

- [ ] **Step 1: ADR 0040** from the template. It records: the conductors and the supply type held by the project; File → New only, no conversion; the stored colour rule; load connections; PEN break as live state and its node model; the walks and Merge rules in short, refining 0038; "an N pole means 2 or 4 contacts"; the balance hint with its source (СП 256.1325800.2016 10.5 via secondary sources, СП РК 4.04-106 text not found); C32 upstream; file v4; the rejected approaches B and C. Add its row to the index.
- [ ] **Step 2: Roadmap**: F17 ☑, and a "Design: …; decisions in [0040]" line as in F16's section.
- [ ] **Step 3: Smoke-run the real binary** (`./build/electricity`, not `build/src/app/electricity`): `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/electricity & sleep 3; import -window root build/screenshots/app.png; kill $!'`; open the picture.
- [ ] **Step 4: Full suite, then `scripts/quality_gates.sh`.** Fix every finding in its own commit `F17: quality gate findings`.
- [ ] **Step 5: Commit** `F17: ADR 0040, roadmap done`
