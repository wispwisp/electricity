# F12b Reading the Results Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** With "Show engineering details" on, a bottom **Results** dock shows a **Log** of everything that happened in the running circuit and a **Currents** table of each object's current against its limit, plus voltages.

**Architecture:**
- `panelcore`:
  - `Simulation` gains a second signal, `logged`. It carries every event of `occurred` plus **log-only** entries. These are the user's actions on the running circuit (switching, faults, fault resistance) and a voltage relay's own close and loss of power.
  - Log-only entries go into the same `m_events` queue as other events, so an action always comes before what it causes.
  - `occurred` is unchanged, so the status bar and the tutorial don't change.
  - A reset is the existing Cleared-Tripped event and a Replace is the Cleared-BurnedOut one. The surge and test buttons already have their events.
  - `resultRows()` builds the table's rows: current, limit, voltage and state.
- App:
  - `eventtext.cpp` gains `logEntry()` and `logText()`. They reuse the status bar's wording and keep the object as it was at that moment.
  - `ResultsPanel` holds the two tabs.
  - `MainWindow` owns the dock, the View item and the clearing.
  - `EditorScene::select()` selects by id.

**Tech Stack:** C++20, Qt 6.12 static (Core, Gui, Widgets), Qt Test (core and offscreen GUI), Xvfb smoke run.

**Spec:** `docs/superpowers/specs/2026-11-27-f12b-reading-results-design.md`

## Global Constraints

- No new Qt modules or libraries. No catalog or project-file change; nothing new is saved in files.
- **Every existing test passes unchanged.** A new test goes in a new function or file.
  - With details on, the new dock takes canvas height. If an existing GUI test fails because of that, stop and report; don't edit the test.
- `occurred` keeps emitting exactly what it emits today. The status bar's texts don't change: the existing status-bar assertions in `tst_protecting`, `tst_relaying` and `tst_engineeringgui` guard this.
- Object names: `resultsDock`, `resultsAction` (the dock's `toggleViewAction()`, in the View menu), `resultsPanel`, `resultsTabs`, `logTable`, `clearLogButton`, `currentsTable`.
- Table cells keep the object's id in `Qt::UserRole` on column 0; group header rows have none.
- `currentsTable` columns: 0 Object, 1 Current, 2 Limit, 3 Load, 4 Voltage, 5 State. `logTable` columns: 0 Time, 1 Event.
- Cell formats:

  | Cell | Format |
  |---|---|
  | Current | `currentText()` |
  | Limit | `CurrentText` "%1 A" of the whole number; the supply's is curve + rating, "C50" |
  | Load | `"%1 %"` of the rounded percentage |
  | Voltage | "%1 V" of the rounded volts |
  | Time | "%1 s" with one decimal in the current language's number format |

- Colours:
  - The Load cell's text is `Theme::overloadedColor()` above 100 %.
  - The State cell's text is `Theme::overloadedColor()` for Overloaded and `Theme::trippedColor()` for Tripped, Overheating and Dangerous.
- Strings, English source. Enter these translations exactly and run `cmake --build build --target update_translations` in each task that adds strings.

  Context `EventText`:

  | English | Russian | Kazakh |
  |---|---|---|
  | %1 switched on | %1: включение | %1: қосылды |
  | %1 switched off | %1: отключение | %1: ажыратылды |
  | %1 reset | %1: повторное включение | %1: қайта қосылды |
  | %1 replaced | %1: прибор заменён | %1: құрылғы ауыстырылды |
  | %1: short circuit | %1: короткое замыкание | %1: қысқа тұйықталу |
  | %1: leakage | %1: утечка тока | %1: ток ағуы |
  | %1: earth fault | %1: замыкание на корпус | %1: корпусқа тұйықталу |
  | %1: fault removed | %1: неисправность убрана | %1: ақау жойылды |
  | %1: fault resistance %2 | %1: сопротивление в месте повреждения %2 | %1: зақымдану орнындағы кедергі %2 |
  | %1 Ω | %1 Ом | %1 Ом |
  | %1 switched on: %2 V | %1: включение, %2 В | %1: қосылды, %2 В |
  | %1 lost power | %1: пропало питание | %1: қуат жоғалды |
  | Wire %1 back to normal | Провод %1 снова в норме | %1 сымы қалыпқа келді |
  | %1 no longer overloaded | %1: перегрузки больше нет | %1: асқын жүктеме жойылды |
  | %1 no longer dangerous | %1: опасности больше нет | %1: қауіп жойылды |

  Context `MainWindow`: Results | Результаты | Нәтижелер.

  Context `ResultsPanel`:

  | English | Russian | Kazakh |
  |---|---|---|
  | Log | Журнал | Журнал |
  | Currents | Токи | Токтар |
  | Clear | Очистить | Тазарту |
  | Time | Время | Уақыт |
  | Event | Событие | Оқиға |
  | Object | Объект | Нысан |
  | Current | Ток | Ток |
  | Limit | Предел | Шек |
  | Load | Загрузка | Жүктелу |
  | Voltage | Напряжение | Кернеу |
  | State | Состояние | Күйі |
  | Supply | Ввод | Кіріс |
  | Devices | Аппараты | Аппараттар |
  | Wires | Провода | Сымдар |
  | Loads | Нагрузки | Жүктемелер |
  | on | вкл. | қосулы |
  | off | выкл. | ажыратулы |
  | tripped: overload | срабатывание: перегрузка | ажыратылды: асқын жүктеме |
  | tripped: short circuit | срабатывание: короткое замыкание | ажыратылды: қысқа тұйықталу |
  | tripped: leakage | срабатывание: утечка тока | ажыратылды: ток ағуы |
  | tripped: test button | срабатывание: кнопка «Тест» | ажыратылды: «Тест» батырмасы |
  | overloaded | перегрузка | асқын жүктеме |
  | overheating | перегрев | қызып барады |
  | normal | норма | қалыпты |
  | waiting | ожидание | күту |
  | cut off | отключено по напряжению | кернеу бойынша ажыратылды |
  | no power | нет питания | қуат жоқ |
  | surge | скачок напряжения | кернеу секірісі |
  | burned out | прибор сгорел | күйіп кетті |
  | short circuit | короткое замыкание | қысқа тұйықталу |
  | leakage | утечка тока | ток ағуы |
  | earth fault | замыкание на корпус | корпусқа тұйықталу |
  | dangerous: %1 | опасно: %1 | қауіпті: %1 |
  | %1 s | %1 с | %1 с |
  | %1 V | %1 В | %1 В |

  Conductor letters (L, N, PE), material symbols (Cu, Al), "%1 %" and the socket form "%1 (%2)" are untranslated literals.
- Red/green TDD: run every new test red before writing code. Never weaken a test.
- Build: `cmake --build build`. One test: `ctest --test-dir build --output-on-failure -R <name>`. Full suite: `ctest --test-dir build --output-on-failure`.
- Every commit message starts with `F12b: ` and ends with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never `git push`.

## Review Focus

- **The table updates every 50 ms tick while the user has a row selected and the table scrolled:** the selection stays on the same object and the scroll position stays. Task 4 `tableKeepsSelectionAndScroll`.
- **A log line about an object that is then deleted, then the language switched:** the line stays, with the name it last had and the rest translated. Task 3 `deletedObjectKeepsItsLastName`.
- **Tutorial start or Back with details on:** the log starts empty, with no lines from the replay that rebuilds the step. Task 4 `tutorialStepStartsAnEmptyLog`.
- **A click on a log line whose object is gone:** nothing is selected, and nothing crashes. Task 4 `clickOnGoneObjectSelectsNothing`.
- **The user switches a handle:** the status bar still reads "Ready", never "QF1 switched on". Task 4 `statusBarIgnoresActions`.

---

### Task 1: ADR 0035, roadmap and the `logged` signal

**Files:**
- Create: `docs/adr/0035-reading-the-results.md`. Modify: `docs/adr/README.md` (row), `docs/roadmap.md`
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`, `src/app/eventtext.cpp` (switch cases only)
- Create: `tests/core/tst_results.cpp`; register `add_core_test(tst_results core/tst_results.cpp)` in `tests/CMakeLists.txt`

**Interfaces:**
- Produces (simulation.h):
  ```cpp
  // SimulationEvent::Kind, appended after BurnedOut: the log-only kinds, emitted by logged() only
  SwitchedOn,         // id: a device or load the user switched on (not a reset)
  SwitchedOff,        // id
  FaultChanged,       // id: a load; fault: the new one, None removes it
  FaultResistanceSet, // id; resistance
  RelayClosed,        // id: a voltage relay closing after its power-up delay; voltage: its input
  RelayLostPower      // id: a waiting or closed relay losing power (a cut-off one: Cleared CutOff, as today)
  // SimulationEvent, appended after `time` (keeps designated initializers valid):
  Fault fault = Fault::None; // FaultChanged
  double resistance = 0;     // Ω, FaultResistanceSet
  // Simulation, signals:
  // every event of occurred() and the log-only kinds, in the order they happened; for an event of
  // occurred(), right after it
  void logged(const SimulationEvent &event);
  ```

- [ ] **Step 1: Write the ADR, the README row and the roadmap edit.**
  - ADR 0035, "Reading the results". It refines 0014, 0030 and 0032 and records:
    - `logged` carries `occurred`'s events plus the log-only kinds through one queue, so an action comes before its effects.
    - `occurred` is unchanged.
    - A reset is the Cleared Tripped and a Replace is the Cleared BurnedOut. The surge and test buttons have no action entries of their own.
    - Table rows come from core `resultRows()`.
    - A log line keeps copies of its device or wire from that moment. It names the object as it is named now, else by the name it last had.
    - The bottom dock sits under the canvas only, since the bottom corners belong to the side docks. It exists only with details on, and its open or closed state isn't saved.
    - The log lives in the app and is cleared on New, Open and each tutorial step.
  - Rejected alternatives: logging at the action gate (it sees attempts, not outcomes); new kinds on `occurred` (existing tests count its events, and the status bar would need filtering).
  - Roadmap F12b section: add "Design: [docs/superpowers/specs/2026-11-27-f12b-reading-results-design.md](...); decisions in [0035](adr/0035-reading-the-results.md)." and set status ◐.

- [ ] **Step 2: Write the failing tests** in `tst_results.cpp`.
  - Copy these from `tst_engineering.cpp`: `addDevice`, `addLoad`, `addWire`, `addBaseCircuit`, `addCooktopCircuit`, `events(spy)`, `init`/`cleanup`.
  - Copy `relayCircuit` and its helpers from `tst_surge.cpp`.
  - A helper `kinds(spy)` lists the kinds in order.
  - `switchingIsLogged`: `addBaseCircuit()`, then spy `logged` and `occurred`.
    - `setOn("d1", true)` → logged `[SwitchedOn d1]`.
    - `setOn("l1", true)` → `[SwitchedOn l1]`; again → nothing new.
    - `setOn("l1", false)` → `[SwitchedOff l1]`.
    - Each entry's `time == elapsed()`; `occurred` stays empty.
  - `faultIsLoggedBeforeItsTrip`: `addBaseCircuit()`, d1 and l1 on, spies cleared.
    - `setFault("l1", ShortCircuit)` → logged kinds `[FaultChanged, Tripped]`: the first with `fault == ShortCircuit`, the second d1's short-circuit trip (≈ 300 A, above C10's 100 A). `occurred` holds only the Tripped.
    - The same fault again → nothing.
    - `setFault("l1", None)` → `[FaultChanged]` with `fault == None`.
  - `resetIsOnlyTheClearedTrip`: continuing the above, `setOn("d1", true)` → logged exactly `[Cleared]` with `ends == Tripped`, id d1, and no SwitchedOn.
  - `faultResistanceIsLogged`: `addBaseCircuit()`, d1 off, `setFault("l1", ShortCircuit)`.
    - `setFaultResistance("l1", 5)` → `[FaultResistanceSet]` with `resistance == 5`; 5 again → nothing.
    - On l1 with its fault removed, `setFaultResistance` returns false and logs nothing.
  - `relayCloseAndLossOfPowerAreLogged`: `relayCircuit(project)`.
    - d1 on → `[SwitchedOn d1]`.
    - `step(5)` → `[RelayClosed d2]` with `voltage == relayVoltage(u"d2")`.
    - d1 off → `[SwitchedOff d1, RelayLostPower d2]`.
    - d1 on, `step(2)`, d1 off (still waiting) → the last entry is `RelayLostPower d2`.
    - `occurred` holds none of these.
  - `lossOfPowerWhileCutOffStaysTheClearedCutOff`: `relayCircuit`, d1 on, `step(5)`, `startSurge()` (d2 cuts off), d1 off → the last logged entry is `Cleared` with `ends == CutOff` and `voltage == 0`, with no `RelayLostPower`.
  - `loggedCarriesEveryEventInOrder`: `addCooktopCircuit(32, 9000)` (≈ 34.6 A), d1 and l1 on, `step(400)`. The 1.5 mm² wire overloads at about 43 s and overheats at about 121 s; C32 never trips.
    - `logged` with the log-only kinds removed equals `occurred`, element by element: kind, id, current and time.

- [ ] **Step 3: Run, expect FAIL** (compile errors count). `-R tst_results`

- [ ] **Step 4: Implement.**
  - Append the log-only entries to `m_events` before the `solve()` that follows the change:
    - In `setOn`, only when `changes && !wasTripped`.
    - In `setFault` and `setFaultResistance`, only when the value changes.
    - In `relayEvent`: `Closed` gives `RelayClosed`, and `LostPower` with `before != CutOff` gives `RelayLostPower`.
  - `emitEvents()`: for each event, `occurred()` unless it is log-only, then `logged()`.
  - `eventText`'s switch gains the six kinds, returning `{}`.

- [ ] **Step 5: Run, expect PASS**, then the full suite: everything else passes unchanged.

- [ ] **Step 6: Commit** `F12b: ADR 0035, roadmap, logged signal with the user's actions and relay changes`.

### Task 2: Result rows

**Files:**
- Create: `src/core/results.h`, `src/core/results.cpp` (add both to `src/core/CMakeLists.txt`)
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_results.cpp`

**Interfaces:**
- Produces:
  ```cpp
  // simulation.h, Simulation (supplyBreakerCurrent moves from private to public, unchanged)
  [[nodiscard]] double supplyBreakerCurrent() const; // A, |E − V(supply L)| / Zs; 0 if tripped
  // V, |V(a) − V(b)| at the latest solve; an unknown terminal reads 0 V
  [[nodiscard]] double voltageBetween(const QString &a, const QString &b) const;

  // results.h
  struct ResultRow
  {
      enum class Group : std::uint8_t { Supply, Device, Wire, Load };
      enum class State : std::uint8_t {
          None, On, Off, Tripped, Overloaded, Overheating, Normal, Waiting, CutOff, NoPower,
          Surge, BurnedOut, Faulted, Dangerous
      };
      Group group = Group::Supply;
      QString id;                    // SupplyBreakerId, a device, wire or load
      double current = 0;            // A
      double limit = 0;              // A: the stairwell breaker's rating, In or Iz; 0 for a load
      std::optional<double> voltage; // V: supply L–N at the panel input, or across a load
      State state = State::None;
      TripCause cause = TripCause::None; // Tripped
      Fault fault = Fault::None;         // Faulted, Dangerous
      [[nodiscard]] std::optional<double> load() const; // current / limit; none when limit is 0
  };
  // The supply, the devices by (row, module), the wires and the loads in project order.
  [[nodiscard]] QList<ResultRow> resultRows(const Project &project, const Simulation &simulation);
  ```
- Row rules:

  | Group | current | limit | voltage | state, first that holds |
  |---|---|---|---|---|
  | Supply | `supplyBreakerCurrent()` | `supplySettings().upstreamRating` | `voltageBetween("supply:L", "supply:N")` | Tripped (`tripCause(SupplyBreakerId)`), Surge, On |
  | Device | `deviceCurrent` | `ratedCurrent` | none | Tripped; for a voltage relay: Closed → Overloaded if `isOverloaded` else On, Waiting, CutOff, NoPower; for others: `isOn` → Overloaded if `isOverloaded` else On, Off |
  | Wire | `wireCurrent` | `project.ampacity(wire)` | none | from `wireHeat`: Normal, Overloaded, Overheating |
  | Load | a socket: the sum of `loadCurrent` of the appliances plugged into it; others `loadCurrent` | 0 | a socket: `voltageBetween("<id>:L", "<id>:N")`; others `loadVoltage` | BurnedOut, Dangerous (with its fault), Faulted (with its fault); a socket: None; others On or Off |

- [ ] **Step 1: Write the failing tests** in `tst_results.cpp`. Expected values are worked out by hand, or compared with the simulation's own getter where the table only passes a value through.
  - `rowsInGroupsAndOrder`:
    - Add a C16 at (0, 4) first (d1), then a C10 at (0, 0) (d2), a lamp and two wires.
    - Groups in order: Supply, Device, Device, Wire, Wire, Load. Device ids `d2, d1`. Supply id `"supply"`.
  - `supplyRow`: `addBaseCircuit()`, d1 and l1 on.
    - The current equals `seriesCurrent(baseResistance() + loadResistance(10))` within `near`.
    - The limit is 50.
    - The voltage is near `230 − I·(0.4 + 0.001)`; the 0.001 Ω is the supply N tie.
    - The state is On. Through `startSurge()` it becomes Surge.
  - `stairwellTripInSupplyRow`: a bare 0.3 m 2.5 mm² wire supply:L → supply:N, as in `tst_protection::shortWithNoBreakerTripsTheStairwellBreaker` (≈ 571 A over the C50's 500 A). The supply row is Tripped with cause ShortCircuit and current 0.
  - `breakerRow`: `addCooktopCircuit(16, 7000)` (≈ 27.6 A), both on.
    - d1: current equals `deviceCurrent(u"d1")`, limit 16, `load()` equals current / 16 and is above 1, state On.
    - `step(1000)` → Tripped with cause Overload (at about 61 s), current 0.
    - Off (fresh circuit, never on) → Off.
  - `rcdRowOverloaded`: an RCD 40/30 at (0, 0) feeding a 12 kW cooktop by 1 m of 10 mm² wires, wired like `addRcdCircuit`.
    - Both on, `step(600)` → state Overloaded and `load()` above 1. The current is about 47.7 A: 230 / (0.4 + 4.408 + wires and contacts).
  - `relayRowStates`: `relayCircuit`.
    - Before d1 is on: NoPower. d1 on: Waiting. `step(5)`: On.
    - `startSurge()`: CutOff. Its limit is 63.
  - `wireRowHeats`: `addCooktopCircuit(32, 9000)` (≈ 34.6 A), both on. The load wire w2 has limit 19 and is Normal.
    - `step(60)` → Overloaded, since heat passes 19² at about 43 s.
    - `step(100)` more → Overheating, since (1.45·19)² is reached at about 121 s.
    - `load()` equals the current / 19.
  - `loadRowStates`: `addBaseCircuit()`.
    - l1 on with d1 on: On, current `loadCurrent`, voltage `loadVoltage`, limit 0, no `load()`.
    - l1 off: Off.
    - d1 off and a short on l1: Faulted with ShortCircuit.
    - d1 on and leakage on l1 (no RCD): Dangerous with Leakage.
  - `burnedLoadRow`: `relayCircuit(project, false)` with everything on, as `tst_surge`'s `poweredRelayCircuit(false)` does. After `startSurge()`, the TV's row is BurnedOut.
  - `socketRow`: `relayCircuit(project, false)` with everything on.
    - The socket l3 row's current equals its TV's `loadCurrent`.
    - Its voltage equals `voltageBetween("l3:L", "l3:N")` and is near the TV's `loadVoltage`.
    - Its state is None.

- [ ] **Step 2: Run, expect FAIL.** `-R tst_results`

- [ ] **Step 3: Implement** `voltageBetween`, the public `supplyBreakerCurrent`, `ResultRow::load()` and `resultRows()` per the table.

- [ ] **Step 4: Run, expect PASS**, then the full suite.

- [ ] **Step 5: Commit** `F12b: result rows for the currents table`.

### Task 3: Log text

**Files:**
- Modify: `src/app/eventtext.h`, `src/app/eventtext.cpp`, `translations/electricity_{ru,kk,en}.ts`
- Create: `tests/gui/tst_results.cpp`; register `add_gui_test(tst_resultsgui gui/tst_results.cpp)` in `tests/CMakeLists.txt` (the core test is `tst_results`)

**Interfaces:**
- Consumes: Task 1's log-only kinds and `logged`.
- Produces (eventtext.h):
  ```cpp
  // A log line's event, with its object as it was at that moment, so the line keeps that
  // moment's rating and section, and its name for when the object is gone.
  struct LogEntry
  {
      SimulationEvent event;
      std::optional<PlacedDevice> device;
      std::optional<Wire> wire;
      QString name; // the object's name when last seen; "" when the event has none (a surge)
  };
  // The event with copies of its device or wire from the project as it is now.
  [[nodiscard]] LogEntry logEntry(const Project &project, const SimulationEvent &event);
  // In the current language: the status bar's text for an event that starts a condition, else
  // the log's own. Names the object as the project names it now, else by entry.name, which it
  // updates; a wire with its conductor, "QF4 → Socket 3 L".
  [[nodiscard]] QString logText(const Project &project, LogEntry &entry);
  // "QF4", "Kettle", "Lamp 1", "Supply", "N bar"; the device's designation, else ""
  [[nodiscard]] QString objectName(const Project &project, const QString &object);
  // "QF4 → Socket 3", from the names of its ends
  [[nodiscard]] QString wireName(const Project &project, const Wire &wire);
  ```
- The log's own texts (EventText strings above):

  | Entry | Text |
  |---|---|
  | SwitchedOn / SwitchedOff | "%1 switched on" / "%1 switched off" |
  | FaultChanged | "%1: short circuit" / "%1: leakage" / "%1: earth fault" / "%1: fault removed" |
  | FaultResistanceSet | "%1: fault resistance %2", %2 = "%1 Ω" of `QLocale(current language).toString(resistance)` |
  | RelayClosed | "%1 switched on: %2 V" |
  | RelayLostPower, and Cleared CutOff with voltage 0 | "%1 lost power" |
  | Cleared Tripped | "%1 reset"; the stairwell breaker's %1 is "Stairwell breaker" |
  | Cleared BurnedOut | "%1 replaced" |
  | Cleared Overloaded | a wire: "Wire %1 back to normal"; a device: "%1 no longer overloaded" |
  | Cleared Dangerous | "%1 no longer dangerous" |
  | Cleared CutOff with voltage > 0, Cleared Surge | `clearedText()`'s existing strings |

- [ ] **Step 1: Write the failing tests** in `tst_results.cpp` (GUI target).
  - Init: `useTemporarySettings()`, English, `setupApplication`.
  - These functions build a `Project(embeddedCatalog())` and a `Simulation` with no window.
  - A helper collects `logged` into `LogEntry`s with `logEntry()` at the moment each arrives.
  - Restore `installLanguage(Language::English)` in `cleanup()`.
  - `actionTexts`: tutorial panel (`addTutorialDevices`, `addTutorialWires`, `addTutorialLoads`).
    - d1 on → "QF1 switched on". l1 on → "Lamp 1 switched on". l1 off → "Lamp 1 switched off".
    - d2 and d4 on, then a short on l3 → "Socket 1: short circuit". Then the trip, whose text equals `eventText(project, event)`: the status bar's wording.
    - Fault None → "Socket 1: fault removed". d4 on → "QF3 reset".
    - Leakage on l1 → "Lamp 1: leakage". Earth fault on l1 → "Lamp 1: earth fault".
    - Fault resistance 5 → "Lamp 1: fault resistance 5 Ω".
  - `surgeAndReplaceTexts`: the same panel, everything on.
    - `startSurge()` → "Voltage surge: 350 V", and "TV burned out at 350 V" among the lines.
    - `step(10)` → "Voltage back to normal: 230 V".
    - `replace(tv)` → "TV replaced".
  - `stairwellResetText`: on an empty project, a bare 0.3 m 2.5 mm² wire supply:L → supply:N trips the stairwell breaker. Remove the wire, then `resetSupplyBreaker()` → "Stairwell breaker reset".
  - `relayTexts`: `addRelayTutorialPanel` plus `addTutorialLoads`, all loads off.
    - d1 on → "QF1 switched on".
    - `step(5)` → "KV1 switched on: 230 V".
    - d1 off → "QF1 switched off", "KV1 lost power".
  - `wireTextsNameTheConductor`: the panel without the relay, plus the cooktop circuit of `tst_protecting::addCooktopCircuit` (d6 C32 fed from d5:1, l11 a 9 kW cooktop on 15 m of 1.5 mm²). QF1, QD1, d6 and the cooktop on, then `step(400)`.
    - The overheating line equals `eventText(project, event)` with `wireName(project, wire)` replaced by `wireName(project, wire) + " L"`.
    - Cooktop off, `step(2000)` → `QStringLiteral("Wire %1 L back to normal").arg(wireName(project, wire))`.
  - `linesKeepTheMomentsNumbers`: after the overheating line, `updateWire` the cooktop L wire to 2.5 mm². After QF3's C16 short trip, set d4's rating to 25. Both lines read as before: "1.5 mm²" and "on C16".
  - `linesNameObjectsAsNow`: QF3 (d4) trips. Remove d3 (its wires go too) and call `logText` → "QF2 tripped: …". Its designation now follows position.
  - `deletedObjectKeepsItsLastName`:
    - Lamp 1 switched on, then `logText`. Remove l1, then `logText` → still "Lamp 1 switched on".
    - `installLanguage(Language::Russian)` → "Lamp 1: включение". The name was last seen in English; the rest is Russian.
  - `russianTexts`: Russian, d1 on → "QF1: включение"; RelayClosed → "KV1: включение, 230 В".

- [ ] **Step 2: Run, expect FAIL.** `-R tst_resultsgui`

- [ ] **Step 3: Implement.**
  - Refactor the private helpers in `eventtext.cpp` (`trippedText`, `wireText`, the RCD and relay overload texts) to take the object's name and its `PlacedDevice` or `Wire` instead of looking them up by id.
  - `eventText(project, event)` resolves these from the project and calls them, so its output doesn't change.
  - `logText` resolves the name as the project has it now, falls back to `entry.name` and stores what it used. It calls the same helpers with `entry.device` and `entry.wire`, and the log's own texts for the rest.
  - Make `objectName` and `wireName` public.
  - Add the strings, run `update_translations`, and enter the translations.

- [ ] **Step 4: Run, expect PASS**, then the full suite: the status-bar tests pass unchanged and `translations_complete` passes.

- [ ] **Step 5: Commit** `F12b: log texts with the moment's numbers and last names`.

### Task 4: Results dock, Log and Currents tabs

**Files:**
- Create: `src/app/resultspanel.h`, `src/app/resultspanel.cpp` (add to `src/app/CMakeLists.txt`)
- Modify: `src/app/mainwindow.h`, `src/app/mainwindow.cpp`, `src/app/editorscene.h`, `src/app/editorscene.cpp`, `translations/*.ts`
- Test: `tests/gui/tst_results.cpp`

**Interfaces:**
- Consumes: `Simulation::logged`, `solved`, `heated`; `resultRows()`; `logEntry()`, `logText()`, `objectName()`, `wireName()`.
- Produces:
  ```cpp
  // editorscene.h
  // Selects the device, wire, load or (while selectable) the supply with this id, alone; clears
  // the selection for any other id.
  void select(const QString &id);

  // resultspanel.h
  // The Log and Currents tabs of the Results dock. The log records every logged() entry, also
  // while hidden; the table follows every solve and step.
  class ResultsPanel : public QWidget
  {
      Q_OBJECT
  public:
      ResultsPanel(const Project &project, Simulation &simulation, QWidget *parent = nullptr);
      void clearLog();
  signals:
      void objectClicked(const QString &id); // a row or line with an object
  };
  ```
- Layout and behaviour:
  - `resultsTabs` holds tab 0 "Log" (`logTable` and `clearLogButton`) and tab 1 "Currents" (`currentsTable`).
  - Both tables are read-only, select whole rows (one at a time) and have no sorting.
  - The log scrolls to its newest line. It re-renders its texts on `Project::changed` and on `LanguageChange`.
  - `currentsTable` has a Supply row, then spanning bold headers "Devices", "Wires" and "Loads", each followed by its rows. With an unchanged id sequence, cells update in place (selection and scroll stay); otherwise the table is rebuilt and the selected id re-selected.
  - Object cells:

    | Row | Object cell |
    |---|---|
    | Supply | "Supply" |
    | Device | designation + " " + `ratingText` |
    | Wire | `wireName` + " " + conductor + " " + `sectionText` + " " + Cu/Al |
    | Load | `objectName`; a plugged appliance "%1 (%2)" with its socket's name |

  - State texts are the `ResultsPanel` strings. A trip is "tripped: <cause>", and Dangerous is "dangerous: <fault>".
  - `MainWindow`:
    - Creates `resultsDock` with features Closable | Movable in the bottom area and calls `resizeDocks({dock}, {180}, Qt::Vertical)`.
    - `setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea)` and the same for the right corner.
    - The dock and `resultsAction` follow the setting at start and on toggle.
    - `resultsAction` is the dock's `toggleViewAction()`, in the View menu.
    - The dock title is "Results".
    - Calls `clearLog()` in `clearTransientState()` and on `TutorialController::stepChanged`.
    - `objectClicked` → `m_scene->select(id)`, then `ensureVisible` of `itemSceneRect(id)` when it isn't empty.

- [ ] **Step 1: Write the failing tests** in `tst_results.cpp`. These are window tests; reuse `turnDetailsOn` and `clickHandle` as in `tst_engineering.cpp`.
  - `panelFollowsTheSetting`:
    - Details off: `resultsDock` hidden and `resultsAction` invisible.
    - On: the dock is visible, the action visible and checked, and the tab texts are "Log" and "Currents".
    - Off: hidden again.
    - Screenshot `f12b-panel`.
  - `panelClosesAndReopens`:
    - Details on; click the dock's `qt_dockwidget_closebutton` → hidden, action unchecked.
    - View → Results by menu clicks → visible.
  - `currentsTableRows`: details on, tutorial panel. d1, d2 and d5 by `clickHandle`, the kettle (l9) by `setOn`.
    - The d5 row: Current `currentText(deviceCurrent(d5))`, Limit "16 A", Load `"%1 %"` of the rounded percentage, State "on".
    - The `d5:2→l5:L` wire row's Object is "QF4 → Socket 3 L 2.5 mm² Cu".
    - The l9 row's Object is "Kettle (Socket 3)", with Voltage "%1 V" of `lround(loadVoltage(l9))`.
    - The supply row comes first, with Limit "C50".
  - `overLimitColours`: the washing machine overload of `tst_protecting::overloadQf4`.
    - The d5 Load cell foreground is `overloadedColor()`.
    - After `step(400)`, d5's State reads "tripped: overload" in `trippedColor()`.
  - `tableKeepsSelectionAndScroll`:
    - Details on, tutorial panel. Make the window 1280×800 so the table scrolls.
    - Select the l9 row and scroll to its bottom.
    - `step(1)` 5 times (heated): the selected row's id is still l9 and the vertical scroll value is unchanged.
  - `rowClickSelects`: clicks on the d5, the wire, the l9 and the supply rows select them on the canvas: `selectedDeviceId`, `selectedWireId`, `selectedLoadId`, `isSupplySelected`.
  - `logRowsAndClear`:
    - Details on, d1 by `clickHandle` → one row: "0.0 s" | "QF1 switched on".
    - A click on it selects d1.
    - `clearLogButton` → 0 rows.
  - `clickOnGoneObjectSelectsNothing`: log a line for l1, delete l1, then click the line → no selection.
  - `logRecordsWhileHidden`: details off, `setOn("d1", true)`, then details on → the row is there.
  - `logClearsOnNew`: a row, then New → 0 rows.
  - `tutorialStepStartsAnEmptyLog`: details on, `startTutorial(11)` ("Overload"; its replay switches QF1–QF4 on in step 10, "Power on") → `logTable` has 0 rows.
  - `statusBarIgnoresActions`: details on, d1 by `clickHandle` → the status bar's current message is "Ready".
  - `logAndTableTranslate`: Russian → the tab texts are "Журнал" and "Токи", the log row reads "QF1: включение", and the dock title is "Результаты".

- [ ] **Step 2: Run, expect FAIL.** `-R tst_resultsgui`

- [ ] **Step 3: Implement** `EditorScene::select`, `ResultsPanel` and the `MainWindow` wiring as above. Add the strings, run `update_translations`, and enter the translations.

- [ ] **Step 4: Run, expect PASS**, then the full suite. If an existing GUI test now fails, stop and report (see Global Constraints).

- [ ] **Step 5: Look at** `build/screenshots/f12b-panel.png`. Check the dock sits under the canvas only, the columns are readable, and the dark theme is kept.

- [ ] **Step 6: Commit** `F12b: Results dock with the log and the currents table`.

### Task 5: Scenario, screenshots, smoke run, roadmap done

**Files:**
- Test: `tests/gui/tst_results.cpp`
- Modify: `docs/roadmap.md`

- [ ] **Step 1: Write the scenario test** `scenarioOverloadAndShort`, following the spec's scenario.
  - Relay tutorial panel (`addRelayTutorialPanel`, `addTutorialLoads`). Zoom 0.6, centred on (140, 300), time paused.
  - Screenshots go to `f12b-scenario-<n>`.
  1. Details off: `resultsDock` hidden; the View menu has no visible `resultsAction`. Screenshot `1-off`.
  2. Details on: the dock is visible with both tabs. Screenshot `2-on`.
  3. Drop a washing machine into Socket 4 and switch on QF1, QD1 and QF4, the kettle, the microwave and the machine by clicks.
     - `step(5)`: KV1 closes.
     - Currents tab: the d5 Load above 100 % in orange; each load row has a Voltage. Screenshot `3-currents`.
  4. `step()` in 1 s steps until `tripCause(u"d5") == Overload`, at most 400.
     - Log tab: the switch-on lines in click order, then "KV1 switched on: … V", then "QF4 tripped: overload, … on C16". The last line's time cell equals the trip event's time with one decimal.
     - The d5 row reads "tripped: overload". Screenshot `4-overload`.
  5. QF3 on by click, then a short circuit on Socket 1 by its context menu. The last two log lines are "Socket 1: short circuit" and "QF3 tripped: short circuit, … on C16", with equal time cells. Screenshot `5-short`.
  6. A click on the QF3 trip line selects d4. Clear empties the log. The close button hides the dock, and View → Results shows it again.
  7. Russian: screenshot `7-ru` of the Log tab and `7-ru-currents`. Kazakh: `7-kk` and `7-kk-currents`. Then New → the log has 0 rows.

- [ ] **Step 2: Run it.** It should pass, since Tasks 1–4 implement it. If it fails, find the cause in the code or the test's own steps. Never relax an assertion.

- [ ] **Step 3: Look at every `f12b-*` screenshot:**
  - The dock sits under the canvas.
  - Russian and Kazakh texts fit their columns, or the column can be widened.
  - The orange and red cells are readable on the dark theme.
  - No clipped headers.

- [ ] **Step 4: Smoke-test the real binary.**
  - Run `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/src/app/electricity & sleep 3; import -window root build/screenshots/f12b-smoke.png; kill $!'` with details on. Set the `engineeringDetails` key to true in a temporary settings file, as the F12 smoke run did, or toggle it by `xdotool`.
  - Inspect the screenshot. On a crash, run `gdb -batch -ex run -ex bt --args <binary>`.

- [ ] **Step 5: Roadmap.** Set F12b to ☑, with the scenario as in the spec.

- [ ] **Step 6: Run the quality gates** `scripts/quality_gates.sh` (about 10 minutes: run it in the background or with a 600000 ms timeout). Fix every finding; re-run until green.

- [ ] **Step 7: Commit** `F12b: scenario test, roadmap done`, plus separate commits for any quality-gate fixes.
