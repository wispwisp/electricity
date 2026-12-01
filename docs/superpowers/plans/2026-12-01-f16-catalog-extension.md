# F16 Catalog Extension Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** more of what is sold in Kazakhstan. That means:

- B and D curve presets and products;
- RCDs of type AC and 100 mA, chosen in the properties panel with engineering details on;
- a switch-disconnector (QS);
- a single-pole comb busbar that replaces jumper chains;
- nine new loads;
- an engineers-only "More" palette group;
- real products for all of it, plus enclosures, sockets and lamps in the parts list.

**Architecture:**

- **Catalog data.** Most of F16 is data in `resources/catalog/*.json`, validated by `src/core/catalog.cpp`. The loader gains:
  - busbar types;
  - busbar and engineering presets;
  - one-place sockets;
  - products for enclosures, sockets, lamps and busbars.
- **Busbar model.** The comb busbar is its own object in `Project`, beside devices, wires and loads, with its own row, first module and length. The terminals it joins become one conductor in the simulation and in the diagram's nets. It is saved in project file version 3.
- **App.** The app gains:
  - `BusbarItem`, plus the scene code to drop, move, stretch and delete a busbar through new undo commands and new `UserAction` kinds;
  - a palette group shown only with engineering details on;
  - RCD trip current and type rows in the properties panel;
  - a switch-disconnector diagram symbol;
  - new parts-list rows.

**Tech Stack:** C++20, Qt 6.12 static (Core, Gui, Widgets, Svg, PrintSupport, all linked already), Qt Test (offscreen GUI), Xvfb smoke run.

**Spec:** `docs/superpowers/specs/2026-12-01-f16-catalog-extension-design.md` (approved by the owner 2026-12-01). Read it before any task: it holds the owner's decisions, which this plan does not repeat.

## Global Constraints

- **No new dependency.** The tutorial's steps, panel and texts are unchanged.
- **Spec-pinning tests.** Some existing tests pin today's catalog, palette and file version. F16 changes those requirements, so the tasks below extend these named tests to the F16 spec, red first, and never loosen them:
  - `tst_catalog`: `deviceTypesMatchSpec`, `presetsMatchSpec`, `loadTypesMatchSpec`, `onlyElectronicsBurn`, `rejectsInvalidCatalog`;
  - `tst_palette`: `showsProtectionPresetsWithTooltips`, `showsLoadsGroup`;
  - `tst_projectfile`: lines 164 and 227;
  - `tst_files`: `openRefusesDamagedAndNewerFiles`.

  Any other existing test that fails is a bug: stop and report it. If an assertion of one of the named tests that F16 does not touch fails, also stop and report. For example, if `showsProtectionPresetsWithTooltips` "no scrolling" fails with nine Protection entries, that is the owner's decision, not the test's.
- **Products** follow ADR 0009 and the spec:
  - only from the manufacturer's own domain (`kBrandDomains` in `tests/core/tst_catalog.cpp`), with an access date;
  - never invented: an unverifiable entry is left out;
  - brand and model text is not translated.
- **Art:** every new SVG is original and generic: no logos, no text, readable on the dark theme and at 24×48 icon size (ADR 0013, 0023). It carries the SPDX header comment and is listed in `src/app/CMakeLists.txt`'s `pictures` resource.
- **Strings:** English source.
  - Every new catalog string goes into `src/core/catalogstrings.cpp`.
  - Run `cmake --build build --target update_translations` in each task that adds strings, then enter the translations below exactly into `translations/electricity_ru.ts` and `translations/electricity_kk.ts`.
  - The translation check (ADR 0022) must pass.
- **Undo:** every design edit goes through `QUndoStack` (ADR 0011). Every user edit asks the gate first (ADR 0033).
- **Red/green TDD.** Run every new or extended test red before writing code. Never weaken a test.
- **Commands:**
  - build: `cmake --build build`;
  - one test: `ctest --test-dir build --output-on-failure -R <name>`;
  - full suite: `ctest --test-dir build --output-on-failure`;
  - quality gates: `scripts/quality_gates.sh`. It takes about 10 minutes, so run it with a 600000 ms timeout or in the background.
- **No waiting loops:** no polling or wait loops (`until … sleep`, `pgrep -f` waits) in any command or subagent.
- **Commits:** every message starts with `F16: ` and ends with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Work on `main`. Never `git push`.
- **GUI tests** run offscreen through `add_gui_test` in `tests/CMakeLists.txt`.
  - Each saves screenshots with the helper in `tests/gui/screenshot.h` to `build/screenshots/<test>-<step>.png`.
  - Palette drops use `dropPreset` / `dropLoad` from `tests/gui/editorhelpers.h` (ADR 0025).
  - File dialogs follow `tst_partslist`'s temp-dir `QSettings` setup.

### Translations

Context `Catalog`:

| English | Russian | Kazakh |
|---|---|---|
| More | Ещё | Тағы |
| Breaker 1P B16 | Автомат 1P B16 | Автомат 1P B16 |
| sockets on a long or weak supply line | розетки на длинной или слабой линии питания | ұзын немесе әлсіз қорек желісіндегі розеткалар |
| Breaker 1P D16 | Автомат 1P D16 | Автомат 1P D16 |
| motors and pumps that start with a high current | двигатели и насосы с большим пусковым током | іске қосу тогы жоғары қозғалтқыштар мен сорғылар |
| RCD 63 A 100 mA | УЗО 63 A 100 mA | УЗО 63 A 100 mA |
| fire protection at the entry | противопожарная защита на вводе | кірістегі өрттен қорғау |
| RCD 40 A 30 mA type AC | УЗО 40 A 30 mA тип AC | УЗО 40 A 30 mA AC түрі |
| leakage protection for lighting and plain loads | защита от утечки для освещения и простых нагрузок | жарықтандыру мен қарапайым жүктемелерді ток ағуынан қорғау |
| Turns the power off when current leaks to earth, for example through a person. Does not protect against overload. Type A also catches leaks from washing machines and other electronics; type AC is the simpler kind. | Отключает питание при утечке тока на землю, например через человека. От перегрузки не защищает. Тип A ловит и утечки от стиральных машин и другой электроники; тип AC — более простой. | Ток жерге ағып кеткенде, мысалы адам арқылы, қуатты ажыратады. Асқын жүктемеден қорғамайды. A түрі кір жуғыш машиналар мен басқа электроникадан болатын ағуды да сезеді; AC түрі — қарапайымырақ. |
| Breaker and RCD in one device: turns off on overload, short circuit and current leakage. Type A also catches leaks from washing machines and other electronics; type AC is the simpler kind. | Автомат и УЗО в одном корпусе: отключается при перегрузке, коротком замыкании и утечке тока. Тип A ловит и утечки от стиральных машин и другой электроники; тип AC — более простой. | Бір корпустағы автомат пен УЗО: асқын жүктемеде, қысқа тұйықталуда және ток ағуында ажыратылады. A түрі кір жуғыш машиналар мен басқа электроникадан болатын ағуды да сезеді; AC түрі — қарапайымырақ. |
| Switch-disconnector | Выключатель нагрузки | Жүктеме ажыратқышы |
| Switches the panel on and off by hand. It does not protect: it never turns off by itself. | Включает и отключает щит вручную. Не защищает: сам никогда не отключается. | Қалқанды қолмен қосады және ажыратады. Қорғамайды: өздігінен ешқашан ажыратылмайды. |
| Switch-disconnector 2P 63 A | Выключатель нагрузки 2P 63 A | Жүктеме ажыратқышы 2P 63 A |
| main switch, when the breaker is in the floor panel | вводной выключатель, когда автомат стоит в этажном щите | кіріс ажыратқышы, автомат қабаттық қалқанда тұрғанда |
| Comb busbar | Гребенчатая шина | Тарақ шина |
| joins the tops of the breakers in a row instead of jumper wires | соединяет верхние клеммы автоматов в ряду вместо перемычек | қатардағы автоматтардың жоғарғы клеммаларын секіргіштердің орнына қосады |
| Joins the top terminal of every module it covers. Drop it on the first breaker of a row and stretch it over the others. | Соединяет верхние клеммы всех модулей под ней. Перетащите её на первый автомат ряда и растяните на остальные. | Астындағы әр модульдің жоғарғы клеммасын қосады. Оны қатардағы бірінші автоматқа апарып, қалғандарына дейін созыңыз. |
| Single socket | Одинарная розетка | Бір орынды розетка |
| A single wall socket for one appliance. Wire it to a socket line: L, N and PE. | Одинарная настенная розетка для одного прибора. Подключается к розеточной линии: L, N и PE. | Бір құрылғыға арналған бір орынды қабырға розеткасы. Розетка желісіне қосылады: L, N және PE. |
| Electric heater | Обогреватель | Электр жылытқыш |
| Iron | Утюг | Үтік |
| Hair dryer | Фен | Шаш кептіргіш |
| Vacuum cleaner | Пылесос | Шаңсорғыш |
| Oven | Духовой шкаф | Духовка |
| Dishwasher | Посудомоечная машина | Ыдыс жуғыш машина |
| Computer | Компьютер | Компьютер |
| Underfloor heating | Тёплый пол | Жылы еден |
| Floor heating | Тёплый пол | Жылы еден |
| Electric underfloor heating, 1.5 kW. Wire it to its own line behind an RCD: L, N and PE. | Электрический тёплый пол, 1,5 кВт. Подключается к своей линии после УЗО: L, N и PE. | Электр жылы еден, 1,5 кВт. УЗО-дан кейінгі жеке желіге қосылады: L, N және PE. |

The old RCD and RCBO descriptions leave `catalogstrings.cpp` and become obsolete entries.

Context `PropertiesPanel`:

| English | Russian | Kazakh |
|---|---|---|
| RCD type | Тип УЗО | УЗО түрі |

Context `EditorScene`:

| English | Russian | Kazakh |
|---|---|---|
| The comb busbar goes on a DIN rail inside the enclosure. | Гребенчатая шина ставится на DIN-рейку внутри щита. | Тарақ шина қалқан ішіндегі DIN-рейкаға орнатылады. |
| Another comb busbar is already there. | Здесь уже есть другая гребенчатая шина. | Мұнда басқа тарақ шина бар. |
| A terminal under the busbar already holds two wires. Remove the jumpers first. | Клемма под шиной уже держит два провода. Сначала уберите перемычки. | Шина астындағы клеммада екі сым бар. Алдымен секіргіштерді алып тастаңыз. |
| This terminal already holds the comb busbar and a wire. | В клемме уже гребенчатая шина и провод. | Бұл клеммада тарақ шина мен сым бар. |
| A terminal with two wires would be under a comb busbar. | Клемма с двумя проводами окажется под гребенчатой шиной. | Екі сымы бар клемма тарақ шинаның астында қалады. |

Context `PartsListText` (numerus):

| English | Russian (3 forms) | Kazakh (2 forms) |
|---|---|---|
| %1, %n modules | %1, %n модуль · %1, %n модуля · %1, %n модулей | %1, %n модуль · %1, %n модуль |

## Review Focus

- **A busbar over the tutorial's jumper chain.** Dropping it on QF2 is refused, with the "remove the jumpers" hint; the model is unchanged and no undo entry is pushed. Covered by Task 10's `busbarOverJumpersIsRefused`.
- **Deleting the device under a busbar, then undoing.** The busbar stays where it was, the device comes back joined, and both lines get power again. Covered by Task 8's `busbarSurvivesDeviceRemovalAndUndo`.
- **Shrinking the enclosure while a busbar sits on row 2.** The shrink is refused, as it is for devices. Covered by Task 8's `enclosureShrinkKeepsBusbars`.
- **Stretching a busbar onto a neighbouring busbar or past the rail end.** It stops at the neighbour and at the rail end; nothing overlaps. Covered by Task 10's `stretchStopsAtNeighboursAndRailEnd`.
- **Switching engineering details off while a More preset is placed.** The More group disappears; the placed B16 stays, and its curve still shows read-only in the properties panel. Covered by Task 5's `placedMorePresetStaysWhenDetailsTurnOff`.

---

### Task 1: Catalog loader learns busbars, engineering presets, one-place sockets and new product kinds

**Files:**
- Modify: `src/core/catalog.h`, `src/core/catalog.cpp`
- Test: `tests/core/tst_catalog.cpp`

**Interfaces:**
- Produces:
  - `struct BusbarType { QString id, name, description, picture; };` (the picture is one module's cell, tiled along the busbar);
  - `Catalog::busbars` (a `QList<BusbarType>`) and `[[nodiscard]] const BusbarType *Catalog::busbar(QStringView id) const;` (nullptr if absent);
  - `Preset::busbar` (`QString`, a busbar type id; empty for a device preset);
  - `Preset::engineering` (`bool`, default `false`: shown only with engineering details on).

**Rules (loader):**

- **Busbar types.** `devices.json` gains an optional top-level `"busbars"` array of `{id, name, description, picture}`. Each must have a unique id, and every field is required.
- **Presets.** A preset has either `type` + `poles` + `parameters`, as today, or `"busbar"` with none of those and no `wireSection`. A busbar preset names a known busbar type. `"engineering": true` is optional.
- **Sockets.** A socket (a load with `places`) has one or two places. The error text becomes `"%1: a socket needs one or two places"`. `Project::loadPlacement` and `pluggedInto` accept `place` from 1 to `places.size()` (`src/core/project.cpp:742`, `:759-760`). Change those in this task, with `tst_loads` `plugsIntoOnePlaceSocket`.
- **Loading order.** Loads load before products.
- **Product types.** A product's series `type` is one of:
  - a device type (checked as today);
  - an enclosure id: no poles, no parameters;
  - a socket load type with `partsList`: no poles, no parameters;
  - a lamp load type with `partsList` and no places: no poles, and parameters exactly `{"power": <integer 1..MaxLoadPower>}`;
  - a busbar type id: no poles, and parameters exactly `{"modules": <integer ≥ 2>}`.

  Anything else is `"%1: unknown product type %2"`.

- [ ] **Step 1: Write the failing tests**

Extend the inline `fixture()` with:

- a busbar type `comb-1p`;
- a busbar preset `comb-busbar-1p` and an engineering device preset;
- a one-place socket;
- one product of each new kind.

Then add:

```cpp
void loadsBusbarsAndBusbarPresets();   // catalog.busbar(u"comb-1p")->picture == "comb-1p.svg"; the preset's busbar == "comb-1p", type empty
void loadsEngineeringPresets();        // engineering true on the flagged preset, false elsewhere
void loadsOnePlaceSocket();            // places.size() == 1, no error
void loadsProductsOfEveryKind();       // enclosure, socket, lamp {"power":12}, busbar {"modules":12} products present
```

Add rows to `rejectsInvalidCatalog`, each expecting its exact error:

- a busbar preset that also has a `type`;
- a busbar preset naming an unknown busbar;
- a busbar type without a picture;
- a socket with three places;
- a lamp product without power;
- a busbar product with 1 module;
- an enclosure product with parameters;
- an unknown product type.

Change the existing "socket needs two places" row's expected text to the new wording.

In `tst_loads`, add `plugsIntoOnePlaceSocket`:

- place 1 fits;
- place 2 is `Invalid`;
- `pluggedInto` lists the appliance.

- [ ] **Step 2: Run them to verify they fail**

Run: `cmake --build build && ctest --test-dir build --output-on-failure -R "tst_catalog|tst_loads"`
Expected: FAIL. The new rows report missing errors, and the new loaders find nothing.

- [ ] **Step 3: Implement the rules above in `catalog.h`/`catalog.cpp` and the place checks in `project.cpp`**

- [ ] **Step 4: Run the tests and the full suite**

Run: `ctest --test-dir build --output-on-failure`
Expected: PASS.

- [ ] **Step 5: Commit** `F16: catalog loader for busbars, engineering presets, one-place sockets and new product kinds`

---

### Task 2: Product research (no code)

Five independent jobs, one per brand: IEK, EKF, Schneider Electric, ABB and Chint. They may run in parallel.

Each job writes `build/f16-research/<brand>.json`, which `build/` keeps untracked. The file is in `products.json`'s shape: `{"schemaVersion":1,"series":[…]}`, one series per source, as the existing file does. Read `/home/claudeuser/.claude/projects/-home-claudeuser-workspace/memory/manufacturer-catalog-fetching.md` first: most of these sites need its curl tricks.

For each brand, find **one commonly sold series per kind** and list **every value it actually sells** within the allowed values:

1. **Breakers, curves B and D**, 1P and 2P, In 6, 10, 16, 20, 25, 32, 40, 50, 63. Use the same series as the brand's C products in `products.json`.
2. **RCBOs, 1P+N, 30 mA**, In 6–32:
   - curves B and D, type A;
   - curves B, C and D, type AC.
3. **RCDs, 2P**, In 25, 32, 40, 63:
   - type AC 30 mA;
   - type A 100 mA;
   - type AC 100 mA.
4. **Fill today's gaps:**
   - Schneider Electric RCDs and RCBOs (Easy9), type A 30 mA;
   - Chint RCBOs, type A 30 mA.
5. **Switch-disconnectors**, 1P and 2P, every rating sold from 16 to 125 A. Record all of them: Task 6 picks the allowed set.
6. **Comb busbars:** single-pole PIN type, with every sold length in modules. Use `"type": "comb-1p"`, `"poles": ""` and `{"modules": n}`.
7. **Enclosures** of 12, 24 and 36 modules, one plastic series. Use the type `enclosure-12`, `enclosure-24` or `enclosure-36`, `"poles": ""` and no parameters.
8. **Sockets with earth**, white, one flush-mounted series. Use `"socket"` for the double socket and `"single-socket"` for the single one, `"poles": ""` and no parameters. Leave this out if the brand makes none.
9. **LED ceiling lamps**, one series, every wattage sold. Use `"ceiling-lamp"`, `"poles": ""` and `{"power": W}`. Leave this out if the brand makes none.

**Rules:**

- Use parameter names and values exactly as `products.json` does (`curve`, `ratedCurrent`, `residualCurrent`, `rcdType` "A"/"AC").
- Write the model text as the brand writes it, with the article number where the source shows it.
- Each series has a `source` with `url` (https, on the brand's own domain) and `accessed` (the day fetched, YYYY-MM-DD).
- Add nothing that you didn't see on the source.

- [ ] **Step 1: Research each brand into its file**

- [ ] **Step 2: Validate the files**

Write `build/f16-research/check.py`. It loads each file and checks that:

- `schemaVersion` is 1;
- every series has brand, series, type and `source.url` starting with `https://` on that brand's domain (the domains of `kBrandDomains`);
- `accessed` parses as a date;
- every product has a model;
- no brand + model pair repeats, in the file or against `resources/catalog/products.json`.

Run: `python3 -I build/f16-research/check.py`
Expected: no errors printed, then exit 0.

- [ ] **Step 3: Report coverage** in a few lines per brand, saying what was found and what was left out and why. Nothing is committed in this task.

---

### Task 3: Curves and RCDs in the catalog

**Files:**
- Modify: `resources/catalog/devices.json`, `resources/catalog/presets.json`, `resources/catalog/products.json`, `src/core/catalogstrings.cpp`, `translations/electricity_ru.ts`, `translations/electricity_kk.ts`
- Test: `tests/core/tst_catalog.cpp`, `tests/core/tst_protection.cpp`

**Interfaces:**
- Consumes: Task 1's `Preset::engineering`; Task 2's research files.

**Data:**

- **RCD** `allowedValues`: `residualCurrent` [30, 100] and `rcdType` ["A", "AC"].
- **RCBO** `rcdType`: ["A", "AC"].
- **Descriptions:** the new RCD and RCBO descriptions from the table.
- **Presets.** Append these four after `rcbo-c16-30`, each with `"group": "More"` and `"engineering": true`:

| id | name | purpose | type | poles | parameters | wireSection |
|---|---|---|---|---|---|---|
| `breaker-1p-b16` | Breaker 1P B16 | sockets on a long or weak supply line | breaker | 1P | B, 16 | 2.5 |
| `breaker-1p-d16` | Breaker 1P D16 | motors and pumps that start with a high current | breaker | 1P | D, 16 | 2.5 |
| `rcd-2p-63-100-ac` | RCD 63 A 100 mA | fire protection at the entry | rcd | 2P | 63, 100, AC | — |
| `rcd-2p-40-30-ac` | RCD 40 A 30 mA type AC | leakage protection for lighting and plain loads | rcd | 2P | 40, 30, AC | — |

- **Products.** Merge Task 2's series of kinds 1–4 into `products.json`, grouped by brand in the existing brand order.

- [ ] **Step 1: Extend the spec tests (red)**
  - `deviceTypesMatchSpec`: the RCD and RCBO `allowedValues` above.
  - `presetsMatchSpec`: 11 presets. The first 7 are unchanged with group "Protection" and `engineering` false; the 4 above follow with group "More" and `engineering` true. Assert `p.engineering` for all of them.
  - `everyPresetHasAProduct` needs no change: it now covers the 4 new presets, so it goes red until the products are merged.
  - New `rcdProductsCoverTypesAndTripCurrents`: at least one product each for rcd {30, AC}, {100, AC} and {100, A}, and for rcbo {30, AC}.
  - `tst_protection`, new `bCurveTripsAtLowerShortCurrent`:
    - two 1P breakers, B16 and C16, each feeding a socket line;
    - supply loop impedance set so that a short on either socket draws between 80 and 160 A (assert the solved current is in that band);
    - shorting the C16 line leaves it on at once;
    - shorting the B16 line trips it at once, with cause `ShortCircuit`.
  - `tst_protection`, new `leakTripsThirtyNotHundredMilliamperes`:
    - an RCD feeding a socket with a leakage fault whose resistance gives about 50 mA (≈ 4600 Ω);
    - with `residualCurrent` 30 it trips with cause `Leakage`;
    - with 100 it stays on.

- [ ] **Step 2: Run them to verify they fail**

Run: `ctest --test-dir build --output-on-failure -R "tst_catalog|tst_protection"`
Expected: FAIL. The spec tests see the old values; the 100 mA placement is `Invalid`.

- [ ] **Step 3: Edit the data, register the strings, and update and translate the .ts files**

- [ ] **Step 4: Run the tests, the translation check and the full suite**

Run: `ctest --test-dir build --output-on-failure`
Expected: PASS.

- [ ] **Step 5: Commit** `F16: B and D presets, RCD type AC and 100 mA, their products`

---

### Task 4: RCD trip current and type in the properties panel, trip current on the picture

**Files:**
- Modify:
  - `src/core/project.h`, `src/core/project.cpp` (`residualText`);
  - `src/app/propertiespanel.h`, `src/app/propertiespanel.cpp`;
  - `src/app/sceneitems.cpp` (`DeviceItem`);
  - `resources/svg/devices/rcd-2p.svg`, `resources/svg/devices/rcbo-1pn.svg`;
  - the `.ts` files.
- Test: `tests/core/tst_project.cpp`, `tests/gui/tst_properties.cpp`, `tests/gui/tst_catalogart.cpp`

**Interfaces:**
- Produces: `[[nodiscard]] QString residualText(const PlacedDevice &device);` in `project.h`, beside `ratingText`. It returns "30 mA" or "100 mA", or "" without `residualCurrent`.
- **Object names:**
  - `residualValueLabel` (exists);
  - `residualCombo`, with items "30 mA" and "100 mA" and data 30 and 100;
  - `rcdTypeValueLabel`;
  - `rcdTypeCombo`, with items "A" and "AC";
  - the row caption is `tr("RCD type")`.

**Behaviour:**

- Both rows show for any device whose parameters contain them.
- With details off: labels. With details on: combos. This is the pattern of `m_curveField` (`propertiespanel.cpp:108-115, 507-515`).
- A combo change goes through `editDevice(...)`, which is undoable and gated.
- **Picture.** The RCD and RCBO pictures gain a white rect `id="residual-label"` with the same x and width as `label`, 7 high, directly under it (y 33). Adjust the drawing if it doesn't fit there. `DeviceItem` draws `residualText(device)` in it, as it draws `m_rating` in `label` (`sceneitems.cpp:523-525`).

- [ ] **Step 1: Write the failing tests**
  - `tst_project` `residualTextOfDevices`:
    - "30 mA" for the RCD preset;
    - "100 mA" after setting 100;
    - "" for a breaker.
  - `tst_properties` `rcdTripCurrentAndTypeRows`:
    - select QD1 (tutorial devices);
    - details off: `residualValueLabel` "30 mA" and `rcdTypeValueLabel` "A" are visible, and the combos are hidden;
    - details on: pick "100 mA" in `residualCombo` with `chooseComboItem`; the model has 100;
    - pick "AC" in `rcdTypeCombo`; the model has "AC";
    - Ctrl+Z twice restores 30 and "A";
    - a breaker selected: both rows hidden;
    - screenshots `tst_properties-rcd-off.png` and `tst_properties-rcd-on.png`.
  - `tst_catalogart` `residualLabelOnRcdPictures`: `rcd-2p.svg` and `rcbo-1pn.svg` have an element `residual-label` that lies inside `body` and doesn't overlap `label`.

- [ ] **Step 2: Run them to verify they fail**

Run: `ctest --test-dir build --output-on-failure -R "tst_project|tst_properties|tst_catalogart"`
Expected: FAIL.

- [ ] **Step 3: Implement `residualText`, the two rows and the picture label; add and translate "RCD type"**

- [ ] **Step 4: Run the tests and the full suite; open both screenshots and check the rows**

- [ ] **Step 5: Commit** `F16: RCD trip current and type in the properties panel and on the picture`

---

### Task 5: The More palette group

**Files:**
- Modify: `src/app/palettewidget.h`, `src/app/palettewidget.cpp`, `src/app/mainwindow.cpp:430-436` and the toggle's slot
- Test: `tests/gui/tst_palette.cpp`

**Interfaces:**
- Produces: `void PaletteWidget::setEngineeringDetails(bool shown);`. It inserts the group of `engineering` presets as top-level item 1 (after Protection) when shown, and takes it out when not. With details off, `topLevelItemCount()` stays 2.
- `MainWindow` calls it with the setting at start and on every toggle of `engineeringDetailsAction`.

- [ ] **Step 1: Write the failing tests**
  - `moreGroupOnlyWithEngineeringDetails`:
    - details off: groups "Protection" and "Loads" only, and none of the four More ids is in the tree;
    - details on: groups "Protection", "More" and "Loads", with More listing the four in catalog order and each with an icon and the tooltip format of the others;
    - off again: More is gone;
    - screenshot `tst_palette-more.png`.
  - `placedMorePresetStaysWhenDetailsTurnOff`:
    - details on, drop `breaker-1p-b16` on an empty panel;
    - details off: the device stays;
    - selecting it shows `curveValueLabel` "B".

- [ ] **Step 2: Run them to verify they fail**

Run: `ctest --test-dir build --output-on-failure -R tst_palette`
Expected: FAIL.

- [ ] **Step 3: Implement `setEngineeringDetails` and the calls in `MainWindow`**

- [ ] **Step 4: Run the tests and the full suite; open the screenshot**

- [ ] **Step 5: Commit** `F16: More palette group with engineering details`

---

### Task 6: Switch-disconnector

**Files:**
- Create: `resources/svg/devices/switch-disconnector-1p.svg`, `resources/svg/devices/switch-disconnector-2p.svg`
- Modify:
  - `resources/catalog/devices.json`, `resources/catalog/presets.json`, `resources/catalog/products.json`;
  - `src/app/CMakeLists.txt`, `src/core/catalogstrings.cpp`;
  - `src/app/diagramdrawing.h`, `src/app/diagramdrawing.cpp`;
  - the `.ts` files.
- Test: `tests/core/tst_catalog.cpp`, `tests/core/tst_simulation.cpp`, `tests/gui/tst_catalogart.cpp`, `tests/gui/tst_palette.cpp`, `tests/gui/tst_diagram.cpp`

**Data:**

- **Device type** `switch-disconnector`:
  - designation `QS`; name and description from the table; no `protection`, no `voltageRelay`;
  - `allowedValues.ratedCurrent`: [32, 40, 63, 100]. If Task 2 shows that the five brands commonly sell another set, use that instead; 63 always stays. Record the set used in Task 13's ADR.
- **Variants:**
  - `1P`: 1 module, `switch-disconnector-1p.svg`, terminals `1` (9, 8, L) and `2` (9, 82, L), contacts [["1", "2"]];
  - `2P`: 2 modules, `switch-disconnector-2p.svg`, terminals `1` (9, 8), `3` (27, 8), `2` (9, 82) and `4` (27, 82), with no roles, and contacts [["1", "2"], ["3", "4"]].
- **Pictures:** elements `body`, `handle` and `label`, with no `test-button`. The handle is clearly unlike a breaker's: a wide lever. It must pass `switchedOffPicturesMoveOnlyTheHandle`.
- **Preset** `switch-disconnector-2p-63`: "Switch-disconnector 2P 63 A", purpose "main switch, when the breaker is in the floor panel", group "Protection", parameters {ratedCurrent 63}, no wireSection. It sits right after `breaker-2p-c40`.
- **Products:** Task 2's kind 5, every rating in the allowed set.
- **Diagram.** `Symbol` gains `bool disconnector`, true when the device's type has neither `protection` nor `voltageRelay`. At the fixed contact it draws the qualifying mark "функция выключателя-разъединителя" of ГОСТ 2.755-87 table 1 (= IEC 60617 switch-disconnector), in place of the breaker's ×. Take the exact geometry from the standard's drawing, at the scale of the existing marks.

- [ ] **Step 1: Write the failing tests**
  - `deviceTypesMatchSpec`: ids `{breaker, rcd, rcbo, voltage-relay, switch-disconnector}`, plus QS, the variants, terminals, contacts and allowed values above, and `!protection`.
  - `presetsMatchSpec`: 12 presets, with the switch-disconnector second.
  - `tst_palette` `showsProtectionPresetsWithTooltips`: the expected list gains `{ "switch-disconnector-2p-63", "Switch-disconnector 2P 63 A\nmain switch, when the breaker is in the floor panel" }` second. The no-scrolling check stays.
  - `tst_simulation` `switchDisconnectorSwitchesAndNeverTrips`:
    - supply → QS (2P 63) → C16 → socket with a kettle;
    - QS off: no current;
    - QS on: kettle current, and `resultRows()` has a QS row with limit 63;
    - a short on the socket trips the C16, and `tripCause(QS)` stays `None`;
    - with the kettle on for 1 h of simulated time, QS never trips.
  - `tst_catalogart`: `devicePicturesMatchCatalog` and the art-rule tests pick the new pictures up from the catalog. Assert by name that both are checked.
  - `tst_diagram` (GUI) `switchDisconnectorSymbol`: QS1 → QF1 → line. The drawing's symbol for QS1 has `disconnector` true, and no ×. Screenshot `tst_diagramgui-qs.png`.

- [ ] **Step 2: Run them to verify they fail**

- [ ] **Step 3: Add the data, pictures, strings, translations and symbol**

- [ ] **Step 4: Run the tests and the full suite; open the screenshots (palette, canvas, diagram)**

- [ ] **Step 5: Commit** `F16: switch-disconnector QS with its picture, preset, products and diagram symbol`

---

### Task 7: Nine new loads

**Files:**
- Create: `resources/svg/loads/{single-socket,heater,iron,hair-dryer,vacuum-cleaner,oven,dishwasher,computer,floor-heating}.svg`
- Modify: `resources/catalog/loads.json`, `src/app/CMakeLists.txt`, `src/core/catalogstrings.cpp`, `src/core/project.cpp` (`loadNumber`), the `.ts` files
- Test: `tests/core/tst_catalog.cpp`, `tests/core/tst_loads.cpp`, `tests/gui/tst_palette.cpp`, `tests/gui/tst_catalogart.cpp`, `tests/gui/tst_loading.cpp`

**Data.** The final `loads.json` order and values (new entries in bold):

| id | name | caption | size | power | flags | terminals / places |
|---|---|---|---|---|---|---|
| ceiling-lamp | (unchanged) | | | | | |
| socket | (unchanged) | | | | | |
| **single-socket** | Single socket | Socket | 36×27 | — | partsList | L (9, 4.5), N (18, 4.5), PE (27, 4.5); place (18, 40.5) |
| kettle … water-heater | (unchanged) | | | | | |
| **heater** | Electric heater | — | 36×36 | 2000 | plugsIn | — |
| **iron** | Iron | — | 36×36 | 2000 | plugsIn | — |
| **hair-dryer** | Hair dryer | — | 36×36 | 1800 | plugsIn, burnsOnSurge | — |
| **vacuum-cleaner** | Vacuum cleaner | — | 36×36 | 1400 | plugsIn, burnsOnSurge | — |
| **oven** | Oven | — | 36×36 | 3500 | plugsIn, burnsOnSurge | — |
| **dishwasher** | Dishwasher | — | 36×36 | 2000 | plugsIn, burnsOnSurge | — |
| **computer** | Computer | — | 36×36 | 300 | plugsIn, burnsOnSurge | — |
| cooktop | (unchanged) | | | | | |
| **floor-heating** | Underfloor heating | Floor heating | 54×36 | 1500 | — | L (18, 4.5), N (27, 4.5), PE (36, 4.5) |

- **Descriptions:** plug-ins use the existing "An appliance. Drop it onto a socket to plug it in."; the single socket and the underfloor heating use theirs from the table.
- **Numbering.** `Project::loadNumber` counts the loads whose type has the same non-empty caption, and the same type when the caption is empty. Single and double sockets are then numbered together ("Socket 1", "Socket 2", …), so no two loads share a name. Existing types share no caption, so their numbers are unchanged.

- [ ] **Step 1: Extend the tests (red)**
  - `loadTypesMatchSpec`: the 19 entries above (`std::array<Expected, 19>`).
  - `onlyElectronicsBurn`: the existing six, plus hair-dryer, vacuum-cleaner, oven, dishwasher and computer, in catalog order.
  - `tst_loads` `socketsNumberedTogether`: a double, a single and a double socket give numbers 1, 2 and 3; two lamps still give 1 and 2.
  - `tst_palette` `showsLoadsGroup`: the 19 entries, in order, with "%1 W" lines for those with power ("Single socket" has none).
  - `tst_catalogart`: `loadPicturesFollowArtRulesAndMatchCatalog` checks the nine (assert their ids are in the checked set).
  - `tst_loading` `plugsIntoSingleSocket`:
    - drop a single socket, then an iron on it: plugged into place 1;
    - a second appliance dropped on it is refused with the existing "place taken" hint;
    - screenshot `tst_loading-new-loads.png` with every new load on the canvas.

- [ ] **Step 2: Run them to verify they fail**

- [ ] **Step 3: Add the data, pictures, strings and translations; change `loadNumber`**

- [ ] **Step 4: Run the tests and the full suite; open the screenshot at 100 % and check every picture at palette size**

- [ ] **Step 5: Commit** `F16: nine new loads`

---

### Task 8: Comb busbar in the catalog, the model, the simulation and the diagram

**Files:**
- Create: `resources/svg/devices/comb-1p.svg`
- Modify:
  - `resources/catalog/devices.json`, `src/app/CMakeLists.txt`, `src/core/catalogstrings.cpp`, the `.ts` files;
  - `src/core/project.h`, `src/core/project.cpp`;
  - `src/core/simulation.cpp` (`solveNetwork`);
  - `src/core/diagram.cpp` (`Nets`).
- Test: new `tests/core/tst_busbars.cpp` (target `tst_busbars`, registered after `tst_wires`); `tests/core/tst_catalog.cpp`; `tests/core/tst_diagram.cpp`; `tests/gui/tst_catalogart.cpp`

**Data:** `devices.json` `"busbars": [{"id": "comb-1p", "name": "Comb busbar", "description": <the table's>, "picture": "comb-1p.svg"}]`. The picture is 18 wide: one module's cell with one tooth centred at x 9, reaching y 8, where the top terminals are.

**Interfaces (project.h):**

```cpp
inline constexpr int MinBusbarModules = 2;

struct Busbar
{
    QString id;   // stable "b<n>"; empty until added
    QString type; // catalog busbar type id
    int row = 0;
    int module = 0; // the first module it covers
    int modules = MinBusbarModules;
    friend bool operator==(const Busbar &, const Busbar &) = default;
};

enum class BusbarPlacement : std::uint8_t {
    Fits,
    NoRail,       // row outside the enclosure
    PastRailEnd,  // module < 0 or module + modules > modulesPerRow()
    Overlaps,     // another busbar on the row shares a module
    TerminalFull, // a top terminal under it already holds two wires
    Invalid       // unknown type, or modules < MinBusbarModules
};
```

`enum class Placement` gains `UnderBusbar`: a stored device's top terminal that holds two wires would lie under a busbar.

```cpp
// Project
[[nodiscard]] const QList<Busbar> &busbars() const;                   // insertion order
[[nodiscard]] const Busbar *busbar(QStringView id) const;             // nullptr if absent
[[nodiscard]] BusbarPlacement busbarPlacement(const Busbar &busbar) const; // same id ignored
// the device top terminals under it, by module; a top terminal is one with y < 45 in its
// 90-unit picture, under the busbar when its module (device.module + int(x / 18)) is covered
[[nodiscard]] QStringList busbarTerminals(const Busbar &busbar) const;
[[nodiscard]] const Busbar *busbarAt(const QString &terminalId) const; // covering busbar or nullptr
[[nodiscard]] int placesUsed(const QString &terminalId) const; // wireCount + 1 under a busbar
QString addBusbar(Busbar busbar, qsizetype index = -1); // same id and index rules as addDevice; "b<n>"
bool removeBusbar(QStringView id);
bool updateBusbar(const Busbar &busbar);
```

**Rules:**

- **Wires.** `wireCheck` counts a covered terminal's busbar as one of its places (`TerminalFull` at `placesUsed`). `wireCapacity` is unchanged.
- **Devices.** `placement()` returns `UnderBusbar` as defined above. Device removal leaves busbars alone.
- **Enclosure.** `fitsEnclosure` refuses an enclosure where a busbar would be off its rail.
- **Replace.** `replace()` copies the busbars and their id counter.
- **Simulation.** `Simulation::solveNetwork` joins each busbar's terminals with `1 / ContactResistance` branches from its first terminal to each of the others.
- **Diagram.** `diagram.cpp`'s `Nets` joins them the same way.

- [ ] **Step 1: Write the failing tests** (`tst_busbars`, on the embedded catalog and `addTutorialDevices`-style data built in the test)
  - `catalogHasCombBusbar` (in `tst_catalog`): `busbars` is exactly `comb-1p` with its picture, name and description; it is registered for translation.
  - `joinsTopTerminalsUnderIt`: a busbar over QF2–QF4 (row 0, module 4, modules 3) gives `{d3:1, d4:1, d5:1}`.
  - `joinsLAndNOverAnRcd`: over QD1 (module 2, modules 2) it gives `{d2:1, d2:N1}`. With the tutorial wires and QF1 switched on, the solve trips QF1 at once with cause `ShortCircuit` (230 V / 0.4 Ω ≈ 575 A, above C40's 400 A).
  - `takesOnePlace`:
    - covered `d4:1` has `placesUsed` 1;
    - one wire to it is `Ok`; a second is `TerminalFull`;
    - an uncovered terminal still takes two.
  - `placementRules`, data-driven: each of `NoRail`, `PastRailEnd`, `Overlaps`, `TerminalFull` (QF2's top with feed and jumper) and `Invalid` (modules 1, unknown type).
  - `deviceUnderBusbarRules`:
    - a new device dropped under a busbar fits and is joined;
    - moving a device whose top holds two wires under it gives `UnderBusbar`.
  - `busbarSurvivesDeviceRemovalAndUndo`:
    - remove d4: the busbar keeps its place;
    - re-add d4 under its id: `busbarTerminals` includes `d4:1` again.
  - `enclosureShrinkKeepsBusbars`: in a 24-module enclosure, a busbar on row 1 makes `fitsEnclosure("enclosure-12")` false.
  - `replaceCopiesBusbars`: busbars and the next id carry over (the next added is `b2` after `b1`).
  - `linesFedThroughBusbar`:
    - tutorial devices and loads, with the two jumpers replaced by a busbar over QF2–QF4;
    - all switched on: every load draws its tutorial current within 1 %.
  - `tst_diagram` (core) `busbarGivesSameTreeAsJumpers`: `traceDiagram` with jumpers and with a busbar yields equal trees and no warnings.
  - `tst_catalogart` `busbarPictureMatchesCatalog`: `comb-1p.svg` is 18 wide and follows the art rules.

- [ ] **Step 2: Run them to verify they fail**

Run: `cmake --build build && ctest --test-dir build --output-on-failure -R "tst_busbars|tst_catalog|tst_diagram|tst_catalogart"`
Expected: FAIL (`tst_busbars` doesn't build until the interfaces exist; that is the red).

- [ ] **Step 3: Implement the data, picture and strings; then the `Project` API and rules, the simulation join and the diagram join**

- [ ] **Step 4: Run the tests and the full suite**

- [ ] **Step 5: Commit** `F16: comb busbar in the catalog, the model, the simulation and the diagram`

---

### Task 9: Project file version 3 with busbars

**Files:**
- Modify: `src/core/projectfile.h` (`ProjectFileVersion = 3`), `src/core/projectfile.cpp`
- Test: `tests/core/tst_projectfile.cpp`, `tests/gui/tst_files.cpp`

**Rules:**

- **Writing.** `writeProject` writes `"busbars": [{"id", "type", "row", "module", "modules"}]`, always present and possibly empty, in `busbars()` order.
- **Reading.** `readDesign` reads busbars after devices and before loads and wires. A missing `busbars` key means none.
  - A bad id (not `b` + digits) is refused with `"busbars[i]"` / `"bad id"`.
  - A missing or non-integer field is refused with `"missing or malformed field"`.
  - A failed `addBusbar` is refused with `"busbar is not valid here"`.
- **Upgrade.** `UpgradeSteps` gains a step 2 → 3 that only bumps the version.

- [ ] **Step 1: Write the failing tests and extend the version pins**
  - `roundTripKeepsBusbars`: a busbar plus wires on its covered terminals round-trip exactly.
  - Line 164: the written version is 3.
  - Line 227: the "newer" row uses version 4.
  - `refuses` gains rows for the three busbar refusals.
  - `opensVersion2Unchanged`: `tests/core/data/v2-engineering.panel` opens with no busbars and the same design as before.
  - `tst_files` `openRefusesDamagedAndNewerFiles`: the "newer" file is written with version 4.

- [ ] **Step 2: Run them to verify they fail**

- [ ] **Step 3: Implement writing, reading and the upgrade step**

- [ ] **Step 4: Run the tests and the full suite**

- [ ] **Step 5: Commit** `F16: project file version 3 with busbars`

---

### Task 10: Comb busbar in the editor

**Files:**
- Modify:
  - `resources/catalog/presets.json`, `resources/catalog/products.json`;
  - `src/core/useraction.h`;
  - `src/app/sceneitems.h`, `src/app/sceneitems.cpp` (`BusbarItem`);
  - `src/app/editorscene.h`, `src/app/editorscene.cpp`;
  - `src/app/editcommands.h`, `src/app/editcommands.cpp`;
  - `src/app/palettewidget.cpp` (icon and tooltip of a busbar preset);
  - `src/app/mainwindow.cpp` (Delete);
  - the `.ts` files.
- Test: `tests/core/tst_catalog.cpp`, `tests/core/tst_tutorial.cpp`, `tests/gui/tst_palette.cpp`, new `tests/gui/tst_busbarediting.cpp` (target `tst_busbarediting`), `tests/gui/tst_printout.cpp`

**Data:**

- Preset `{"id": "comb-busbar-1p", "group": "Protection", "name": "Comb busbar", "purpose": "joins the tops of the breakers in a row instead of jumper wires", "busbar": "comb-1p"}`, last in Protection, after `rcbo-c16-30` and before the More presets.
- Merge Task 2's kind 6 (comb busbars) into `resources/catalog/products.json`, so the preset has products.

**Interfaces:**

- **`UserAction::Kind`** gains:
  - `PlaceBusbar` (preset, row, module);
  - `MoveBusbar` (id, row, module);
  - `EditBusbar` (id);
  - `DeleteBusbar` (id).

  `Tutorial::check` already refuses unknown kinds with `NotNow` (its `default:`); a test pins it.
- **Commands:**
  - `AddBusbarCommand(Project &, Busbar)` with `[[nodiscard]] QString busbarId() const;`;
  - `RemoveBusbarCommand(Project &, const QString &id)`, whose undo restores id and index;
  - `UpdateBusbarCommand(Project &, Busbar after)`, used for a move and a stretch.

  Each mirrors its device command.
- **`BusbarItem`** (a `QGraphicsItem` in `sceneitems.h`):
  - `data(IdKey)` is the busbar id;
  - selectable;
  - draws the type's cell picture `modules` times from `slotRect(row, module, modules).topLeft()`;
  - `setRefused(bool)` tints it like `DeviceItem`;
  - `PlacedZ = 1.5`, between devices and designations, and `LiftedZ = 2`;
  - `[[nodiscard]] QRectF endRect(bool right) const;`, the 4-unit-wide grab zone at each end.
- **`EditorScene`:**
  - `[[nodiscard]] QString selectedBusbarId() const;`
  - `select(id)` and `itemSceneRect(id)` accept busbar ids;
  - a right-click on a busbar opens the same context actions as a device.

**Behaviour:**

- **Drop.**
  - A dragged busbar preset previews a `BusbarItem` at `slotAt(cursor, 2)` with 2 modules. It is tinted when `busbarPlacement` isn't `Fits` or the gate refuses.
  - On drop the scene asks the gate (`PlaceBusbar`) and pushes `AddBusbarCommand`, and the new busbar is selected.
  - A refusal shows its hint:
    - outside the interior: "The comb busbar goes on a DIN rail inside the enclosure.";
    - `Overlaps`: "Another comb busbar is already there.";
    - `TerminalFull`: "A terminal under the busbar already holds two wires. Remove the jumpers first."
- **Move.** A press on the body, away from the ends, moves it, snapped like a device. The release asks `MoveBusbar` and pushes `UpdateBusbarCommand`. A refused release returns it with the hint.
- **Stretch.** A press in `endRect(left|right)` drags that end to the module boundary nearest the cursor. The busbar is kept at `MinBusbarModules` or more, inside the rail, and short of the neighbouring busbar. The release asks `EditBusbar` and pushes `UpdateBusbarCommand`; `TerminalFull` is refused with the hint.
- **Esc** cancels a move or a stretch, as it does for devices.
- **Delete.** `MainWindow`'s Delete removes a selected busbar (`DeleteBusbar` gate, `RemoveBusbarCommand`).
- **Wire tool.** It is unchanged: `terminalAt` is geometric, so covered terminals stay clickable. `fullTerminalHint` returns "This terminal already holds the comb busbar and a wire." for a covered full terminal.
- **Device moves.** A device move refused with `Placement::UnderBusbar` shows "A terminal with two wires would be under a comb busbar."
- **Print look.** The print look draws busbars as on screen (ADR 0037).

- [ ] **Step 1: Write the failing tests**
  - `presetsMatchSpec`: 13 presets, with `comb-busbar-1p` after `rcbo-c16-30`, `busbar` "comb-1p", type and poles empty, and `engineering` false.
  - `everyPresetHasAProduct`: a busbar preset matches a product by `p.type == preset.busbar`.
  - `tst_palette` `showsProtectionPresetsWithTooltips`: `{ "comb-busbar-1p", "Comb busbar\njoins the tops of the breakers in a row instead of jumper wires" }` is last, with an icon.
  - `tst_tutorial` `refusesBusbarActions`: at every step, `check()` refuses all four busbar kinds with `NotNow`.
  - `tst_busbarediting`, on `MainWindow` with the tutorial panel (`addTutorialDevices` + `addTutorialWires` + `addTutorialLoads`):
    - `busbarOverJumpersIsRefused`: drop `comb-busbar-1p` on QF2. No busbar is added, the undo stack is unchanged, and the status bar shows the "Remove the jumpers first." hint. Screenshot `tst_busbarediting-refused.png`.
    - `placeStretchAndFeed`, the scenario of spec step 4:
      1. delete the wires QF2→QF3 and QF3→QF4 by selecting each and pressing Delete;
      2. drop on QF2: busbar row 0, module 4, modules 2;
      3. drag its right end over QF4: modules 3;
      4. switch everything on: QF2, QF3 and QF4 each feed their loads (`simulation().deviceCurrent` > 0);
      5. drop a spare `breaker-1p-c16` at module 9; the wire tool clicks QF3's top, then the spare's top. The wire is added, since QF3's top holds the busbar and had one place left;
      6. Ctrl+Z ×3 undoes wire, stretch and place, and Ctrl+Shift+Z ×3 redoes them;
      7. screenshot `tst_busbarediting-placed.png`.
    - `moveAndDelete`:
      - drag the busbar's body one module right: module 5;
      - Delete removes it, and Ctrl+Z restores it under its id.
    - `stretchStopsAtNeighboursAndRailEnd`:
      - two busbars, at modules 4–5 and 8–9;
      - stretching the first's right end past module 9 stops at module 7 (modules 4);
      - stretching the second past the rail end stops at module 11.
    - `coveredFullTerminalHint`: with the busbar and one wire on QF3's top, the wire tool's click there shows "This terminal already holds the comb busbar and a wire."
    - `deviceMoveUnderBusbarRefused`: a breaker whose top holds two wires, dragged under the busbar, goes back with "A terminal with two wires would be under a comb busbar."
    - `busbarHasNoDesignationAndNoProperties`:
      - selecting it changes no designation;
      - the properties panel shows its "nothing selected" state;
      - the Results table has no busbar row.
  - `tst_printout` `printoutDrawsBusbar`: the print scene has a `BusbarItem` for each busbar. Screenshot of the printout PNG.

- [ ] **Step 2: Run them to verify they fail**

- [ ] **Step 3: Implement the preset, the action kinds, the commands, `BusbarItem`, the scene's drop, move, stretch, select and context menu, Delete, the hints and their translations**

- [ ] **Step 4: Run the tests and the full suite; open every screenshot**

- [ ] **Step 5: Commit** `F16: comb busbar in the editor: drop, stretch, move, delete, undo`

---

### Task 11: Busbars, enclosures, sockets and lamps in the parts list

**Files:**
- Modify:
  - `resources/catalog/products.json`;
  - `src/core/partslist.h`, `src/core/partslist.cpp`;
  - `src/app/partslisttext.cpp`;
  - the `.ts` files.
- Test: `tests/core/tst_partslist.cpp`, `tests/core/tst_catalog.cpp`, `tests/gui/tst_partslist.cpp`

**Interfaces:**

- `PartsRow::Kind` gains `Busbar`: `type` (busbar type id), `modules` (its length), `quantity` and `product`.
- The `product` comment becomes "Enclosure, Device, Busbar, Load: the brand's matching product".
- **Row order:** Enclosure, Devices, Busbars, Loads, Cables, Wires.

**Matching (brand chosen; "Any brand" gives no products, as today):**

- **Enclosure row:** the first product whose `type` is the enclosure id.
- **Busbar rows:** busbars of the same type and length share a row. The product is the brand's product of that type with the smallest `modules` that is at least the row's; ties go to catalog order.
- **Load rows:** the first product whose `type` is the load type and whose `power`, if it has one, equals the row's power.

**Text:**

- A busbar row's item is `PartsListText::tr("%1, %n modules", nullptr, row.modules).arg(catalogText(busbar->name))`, with the quantity in pieces.
- Enclosure, busbar and load rows fill the model and article cells from `product`.

**Products:** merge Task 2's kinds 7–9. Kind 6 (busbars) was merged in Task 10.

- [ ] **Step 1: Write the failing tests**
  - `tst_partslist` (core):
    - `busbarRowsGroupedByLength`: two 3-module busbars and one 4-module busbar give two rows, with quantities 2 and 1.
    - `busbarProductIsShortestLongEnough`: with fixture products of 12 and 57 modules, a 3-module busbar gets the 12, and a 13-module busbar gets the 57.
    - `enclosureSocketAndLampProducts`:
      - with a fixture brand, the enclosure, double socket and single socket rows get their products;
      - a lamp at a power the brand sells gets one, and a lamp at 10 W without a 10 W product gets none.
    - `rowOrderWithBusbars`: the kinds come in the order above.
  - `tst_catalog` `everyPresetHasAProduct`: passes now, including `comb-busbar-1p`.
  - New `tst_catalog` `enclosuresHaveProducts`: each enclosure id has at least one product.
  - `tst_partslist` (GUI) `showsBusbarAndNewProductRows`:
    - the tutorial panel with the busbar of Task 10's scenario, EKF picked;
    - the busbar row reads "Comb busbar, 3 modules" with EKF's comb model where EKF has one;
    - the enclosure row shows EKF's 12-module enclosure model where it exists;
    - screenshots in English, Russian and Kazakh.

- [ ] **Step 2: Run them to verify they fail**

- [ ] **Step 3: Merge the products and implement the rows, the matching and the text**

- [ ] **Step 4: Run the tests and the full suite; open the screenshots**

- [ ] **Step 5: Commit** `F16: busbars, enclosures, sockets and lamps in the parts list with products`

---

### Task 12: F16 scenario test

**Files:**
- Create: `tests/gui/tst_catalogextension.cpp` (target `tst_catalogextension`, registered last in `tests/CMakeLists.txt`)

The spec's scenario, steps 1–8, as GUI test functions driving the real `MainWindow` the way a user would. They use palette drops, clicks, `chooseComboItem`, menu clicks through `tests/gui/menuclicks.h`, and the File → Save/Open dialogs as `tst_files` does.

- Each function starts from File → New and sets its fixture on `window->project()` with the `editorhelpers.h` helpers: the tutorial panel = `addTutorialDevices`, `addTutorialWires` and `addTutorialLoads`.
- Each function saves `build/screenshots/tst_catalogextension-<step>.png`.

1. `curves`:
   - the tutorial panel, details on;
   - in the supply properties, set the loop impedance so that a socket short draws 80–160 A (assert the solved short current is in that band, as in Task 3);
   - drop `breaker-1p-b16` from More at module 9, and wire a jumper from QF4's top to its top (6 mm²);
   - drop a double socket below the panel, and wire it from the B16's bottom with a free N bar hole and a free PE bar hole (2.5 mm²);
   - short that socket from its context menu: the B16 trips at once;
   - remove the fault, switch the B16 back on, and short Socket 1 (QF3, C16): QF3 doesn't trip at once.
2. `tripCurrent`:
   - set a socket's leakage fault resistance to 4600 Ω;
   - QD1 at 30 mA trips;
   - reset QD1, pick "100 mA" in `residualCombo`: the same leak leaves it on, and the picture reads "100 mA";
   - Ctrl+Z restores 30 mA.
3. `palette`:
   - details off: no More group; the switch-disconnector and the comb busbar are present;
   - details on: More is present;
   - screenshots in English, Russian and Kazakh (language switched through Settings, as `tst_palette` does).
4. `busbar`: on the tutorial panel, repeat Task 10's steps through user input: the refused drop on QF2 with its hint, then deleting the two jumpers, dropping on QF2 and stretching over QF4, after which all three lines carry their loads. Then:
   - File → Save, File → New, File → Open: the busbar is back, and the saved file's `version` is 3;
   - View → Single-line diagram shows QF2, QF3 and QF4 under QD1 with no warnings;
   - File → Export panel picture… writes a PNG; open it.
5. `switchDisconnector`:
   - on a new project, drop `switch-disconnector-2p-63` at module 0 and a C16 at module 2, wire supply → QS1 → QF1 → a socket with a kettle;
   - QS1 off: no current; on: the kettle current;
   - the diagram shows QS1.
6. `loads`:
   - an oven and an electric heater plugged into one double socket on a C16 line;
   - run simulated time: the C16 trips on overload (cause `Overload`).
7. `partsList`: View → Parts list, pick EKF. QS1, the busbar, the enclosure and the sockets show EKF models where EKF makes them (compare with the catalog, not hard-coded models).
8. `olderFile`: open `tests/core/data/v2-engineering.panel` through the dialog. It opens, with the same devices as before and no busbars.

- [ ] **Step 1: Write the test.** It goes red only where F16 behaviour is missing. If every earlier task is done, it should pass at once. That is acceptable for a scenario test written last, but run it and confirm it executes every step.

- [ ] **Step 2: Run it**

Run: `ctest --test-dir build --output-on-failure -R tst_catalogextension`
Expected: PASS. Open every screenshot and check it: pictures, labels, hints, palette groups, the More group in Kazakh and Russian, and the diagram.

- [ ] **Step 3: Commit** `F16: scenario test`

---

### Task 13: ADR, roadmap, smoke run, quality gates

**Files:**
- Create: `docs/adr/0039-catalog-extension.md`
- Modify: `docs/adr/README.md`, `docs/roadmap.md`

- [ ] **Step 1: Write ADR 0039** from `docs/adr/0000-template.md`. It records:
  - the comb busbar as its own object (spec approaches), with `Busbar` stored by row, module and length and ids `b<n>`;
  - top terminals as y < 45;
  - one of a terminal's two places taken by a busbar;
  - the refusal over full terminals and over `UnderBusbar` moves;
  - the simulation and diagram joins;
  - project file v3 with `busbars`, and v2 → v3 bumping the version only;
  - busbar types, busbar and engineering presets in the catalog, and "full catalog in the palette" read as the More group (refines ADR 0014);
  - one-place sockets, and loads numbered by caption;
  - product kinds for enclosures, sockets, lamps and busbars, with their matching rules (refines ADR 0036);
  - the `residual-label` picture element (refines ADR 0023);
  - the switch-disconnector's ratings as chosen in Task 6, and its diagram symbol rule (refines ADR 0038).

  Add its row to `docs/adr/README.md`.
- [ ] **Step 2: Roadmap.** Mark F16 ☑. Under `## F16`, add `Design: [docs/superpowers/specs/2026-12-01-f16-catalog-extension-design.md](…); decisions in [0039](adr/0039-catalog-extension.md).`, as F15's section does.
- [ ] **Step 3: Smoke-test the real binary**

Run: `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/src/app/electricity & sleep 3; import -window root build/screenshots/app.png; kill $!'`

Open `build/screenshots/app.png` and check that the palette shows the switch-disconnector and the comb busbar.
- [ ] **Step 4: Run the full suite**

Run: `ctest --test-dir build --output-on-failure`
Expected: all pass.
- [ ] **Step 5: Run the quality gates** (`scripts/quality_gates.sh`, 600000 ms timeout or in the background). Fix every finding in its own commit, `F16: quality gate findings`.
- [ ] **Step 6: Commit** `F16: ADR 0039, roadmap done`
