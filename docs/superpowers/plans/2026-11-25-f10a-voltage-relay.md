# F10a Voltage Relay Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A "Voltage surge" button raises the supply to 350 V for 10 s of simulated time; unprotected electronics burn out and can be replaced; a voltage relay (KV) placed and wired like any device cuts the power at once and switches it back on by itself, so the appliances behind it survive.

**Architecture:**
- `panelcore`:
  - The catalog gains a `voltageRelay` spec on device types, always-joined `links` on variants and a `burnsOnSurge` flag on load types.
  - A small pure class `VoltageRelay` is one relay's state machine (voltage in, time in, state out).
  - `Simulation` holds one per relay beside switch settings, trips and faults. It feeds them the solved voltage and the time, and opens or closes their contacts in the nodal solve. It also holds the surge (the supply's source voltage) and the burned loads.
- App:
  - A new Simulation toolbar holds the time controls, the supply readout and the surge button.
  - `DeviceItem` draws the relay's display, `LoadItem` the burned look, and the load menu gets Replace.
  - `eventtext` gets the new status messages.

**Tech Stack:** C++20, Qt 6.12 static (Core, Gui, Widgets, Svg), Qt Test (core and offscreen GUI), Xvfb for the smoke run.

**Spec:** `docs/superpowers/specs/2026-11-25-f10a-voltage-relay-design.md`

## Global Constraints

- No new Qt modules, plugins or libraries. File format stays version 1; catalog schema stays version 1.
- Numbers (spec, exact):
  - **Surge:** `SurgeVoltage` 350 V for `SurgeDuration` 10 simulated s. `BurnVoltage` 300 V: an appliance burns when it is above that.
  - **Relay:** upper 250 V (opens at once when above it); lower 170 V (opens after `lowDelay` 0.5 s when below it). Normal again from `lowerRecover` 173 V up to `upperRecover` 245 V, inclusive. `powerUpDelay` 5 s, `reconnectDelay` 15 s, `noPower` below 50 V.
  - **Relay ratings:** 25, 32, 40, 50, 63 A. Preset 63 A. Designation prefix `KV`. Variant `1P+N`, 2 modules, terminals `1` (L), `N1` (N) on top at y 8 and `2` (L), `N2` (N) at the bottom at y 82, x 9 and 27. Contact `["1","2"]` switched; link `["N1","N2"]` always joined. Protection `{"timeConstant": 73}` (heats, never trips).
- These loads burn: `ceiling-lamp`, `tv`, `microwave`, `refrigerator`, `washing-machine`, `air-conditioner`. These never do: `kettle`, `water-heater`, `cooktop`, and the `socket`.
- Surge, relay states and burns are live simulation state (ADR 0011, 0030): not undoable, never on the undo stack or setting `*`, not saved. They are kept by id across remove and undo, and cleared by `Simulation::reset` (New, Open).
- Object names: `simulationToolBar`, `supplyVoltageLabel`, `surgeAction`, `relayLimitsLabel`, `replaceAction`. The existing `timeLabel`, `pauseAction`, `speed1Action`, `speed10Action` and `speed60Action` keep their names and move to `simulationToolBar`.
- Strings (English source; enter these translations exactly). `%1 V`-style units follow the existing `%1 В` translations; catalog names keep the Latin `A` like "УЗО 40 A 30 mA".

  | Context | English | Russian | Kazakh |
  |---|---|---|---|
  | Catalog | Voltage relay | Реле напряжения | Кернеу релесі |
  | Catalog | Voltage relay 63 A | Реле напряжения 63 A | Кернеу релесі 63 A |
  | Catalog | protects appliances from surges | защита техники от скачков напряжения | техниканы кернеу секірісінен қорғау |
  | Catalog | Turns the power off when the voltage is too high or too low, and back on by itself when it is normal again. Protects appliances from surges. | Отключает питание, когда напряжение слишком высокое или слишком низкое, и сам включает его снова, когда напряжение в норме. Защищает технику от скачков. | Кернеу тым жоғары немесе тым төмен болғанда қуатты ажыратады, ал кернеу қалыпқа келгенде өзі қайта қосады. Техниканы секірістерден қорғайды. |
  | MainWindow | Simulation | Симуляция | Симуляция |
  | MainWindow | Supply %1 V | Ввод %1 В | Кіріс %1 В |
  | MainWindow | Voltage surge | Скачок напряжения | Кернеу секірісі |
  | MainWindow | Raises the supply to 350 V for 10 s, as when the neutral breaks in the building. | Поднимает напряжение на вводе до 350 В на 10 с, как при обрыве нуля в доме. | Кірістегі кернеуді 10 с бойы 350 В-қа көтереді, үйде нөл үзілгендегідей. |
  | EventText | Voltage surge: %1 V | Скачок напряжения: %1 В | Кернеу секірісі: %1 В |
  | EventText | Voltage back to normal: %1 V | Напряжение снова в норме: %1 В | Кернеу қалыпқа келді: %1 В |
  | EventText | %1 switched off: %2 V, above %3 V | %1: отключение, %2 В — выше %3 В | %1: ажыратылды, %2 В — %3 В-тан жоғары |
  | EventText | %1 switched off: %2 V, below %3 V | %1: отключение, %2 В — ниже %3 В | %1: ажыратылды, %2 В — %3 В-тан төмен |
  | EventText | %1 switched back on | %1: питание снова включено | %1: қуат қайта қосылды |
  | EventText | %1 overloaded: %2 on %3, a voltage relay doesn't protect against overload | %1: перегрузка %2 при номинале %3, реле напряжения не защищает от перегрузки | %1: асқын жүктеме %2, номиналы %3, кернеу релесі асқын жүктемеден қорғамайды |
  | EventText | %1 burned out at %2 V | %1: прибор сгорел при %2 В | %1: құрылғы %2 В кезінде күйіп кетті |
  | PropertiesPanel | Limits | Пределы | Шектер |
  | PropertiesPanel | Off above %1 V and below %2 V; back on %3 s after the voltage is normal | Отключает выше %1 В и ниже %2 В; включает через %3 с после возврата напряжения в норму | %1 В-тан жоғары және %2 В-тан төмен болса ажыратады; кернеу қалыпқа келгеннен кейін %3 с өткен соң қосады |
  | EditorScene | Replace | Заменить | Ауыстыру |

- Every task that adds strings runs `cmake --build build --target update_translations` and enters its rows. That way `translations_complete` passes after every task.
- **Red/green TDD.** Never weaken a test. Existing tests change only in these ways:
  - **Two toolbar lookups** (approved by the owner on 2026-11-25): `tst_protecting::clickToolButton` and `tst_files::clickPause` look for the buttons on `simulationToolBar`.
  - **Four expected lists extended with the relay** (Task 3): `tst_catalog::deviceTypesMatchSpec`, `presetsMatchSpec` and `kBrandDomains`, and `tst_palette::showsProtectionPresetsWithTooltips`. Nothing already in them changes.
  - **New kinds added to `tst_protecting::eventTextForEveryKind_data`**.
- Original SVGs only (CLAUDE.md, ADR 0013), readable on dark and light at 32 px. Register every new picture in `src/app/CMakeLists.txt`'s `pictures` resource list.

## Review Focus

- **A relay wired upside down** (supply into `2`/`N2`): it measures its top terminals, which have no power, so it never closes and the line stays dark. This is consistent and real. Task 4 `relayWiredUpsideDownNeverCloses`.
- **Surge with QF1 off, then QF1 switched on during it:** nothing burns while off. On switching on, the relay goes straight to cut-off and appliances on unprotected lines burn. Task 5 `switchingOnDuringASurge`.
- **File → New during a surge (time paused):** the readout goes back to "Supply 230 V" and the button unpressed. Task 6 `newDuringSurgeResetsTheToolbar`.
- **Language switch during a surge:** the readout stays "350" in the new language. Task 6 `readoutFollowsLanguageDuringSurge`.
- **Two relays in series:** the second gets power only when the first closes, then waits its own 5 s (10 s in all). Task 4 `relaysInSeriesWaitInTurn`.

---

### Task 1: ADR 0032 and catalog schema (relay spec, links, burning loads)

**Files:**
- Create: `docs/adr/0032-voltage-relay-surge-burning.md`; add its row to `docs/adr/README.md`
- Modify: `src/core/catalog.h`, `src/core/catalog.cpp`
- Test: `tests/core/tst_catalog.cpp`

**Interfaces:**
- Produces:
  ```cpp
  struct VoltageRelaySpec
  {
      double upper = 0;          // V: opens at once above
      double lower = 0;          // V: opens below, after lowDelay
      double upperRecover = 0;   // V: normal again at or below
      double lowerRecover = 0;   // V: normal again at or above
      double lowDelay = 0;       // s
      double powerUpDelay = 0;   // s, from power arriving to closing
      double reconnectDelay = 0; // s, from the voltage being normal again to closing
      double noPower = 0;        // V: below it the relay has no power
      friend bool operator==(const VoltageRelaySpec &, const VoltageRelaySpec &) = default;
  };
  // DeviceType:   std::optional<VoltageRelaySpec> voltageRelay; // none: not a voltage relay
  // DeviceVariant: QList<ContactSpec> links; // always joined, whatever the switch (a relay's N)
  // LoadType:     bool burnsOnSurge = false; // burns when on and above BurnVoltage
  ```
  JSON keys are `"voltageRelay"` (an object with the eight members above), `"links"` (pairs, like `"contacts"`) and `"burnsOnSurge"` (bool).

- [ ] **Step 1: Write ADR 0032** (status Accepted, refines 0008, 0014, 0016, 0030). Record:
  - the relay as a catalog device type, with its settings as type data rather than device parameters (F12 makes them parameters with a file version step, ADR 0031);
  - links;
  - `VoltageRelay` as a pure state machine;
  - relays, surge and burns as live state, kept by id;
  - the solve order: instant trips, then relays opening, then burns, each round re-solving;
  - delays landing at exact moments, like thermal trips;
  - a weak short may let the relay cut off first;
  - the surge raises only the source voltage; load resistances stay at 230 V nominal;
  - the burn rule, and which loads burn;
  - the Simulation toolbar refining 0014's basic surface;
  - the tutorial panel QF1 (0–1), KV1 (2–3), QD1 (4–5), QF2–QF4 (6–8) refining 0016;
  - one setting for every relay product;
  - file format staying version 1;
  - rejected: tracing the wiring, supply voltage in the design.
- [ ] **Step 2: Write the failing tests.**
  - `loadsVoltageRelayAndLinks`: a fixture device type with `"voltageRelay"` holding the spec's eight values and a variant with `"contacts": [["1","2"]], "links": [["N1","N2"]]` loads without errors, with those values in `voltageRelay` and `links == {{"N1","N2"}}`. A type without the key has no `voltageRelay`.
  - `rejectsInvalidCatalog_data` rows:
    - `"voltage relay order"`: `lower` 260 → error containing `voltage relay needs 0 < noPower < lower < lowerRecover < upperRecover < upper`.
    - `"voltage relay delay"`: `powerUpDelay` 0 → `voltage relay delays must be positive`.
    - `"link unknown terminal"` → `link terminal X9 unknown`.
    - `"terminal in contact and link"`: link `["1","N2"]` → `terminal 1 is in two contacts`.
    - `"voltage relay without contact"`: `"contacts": []` → `a voltage relay switches at least one contact`.
  - `loadsValidLoads` gains: a fixture load with `"burnsOnSurge": true` loads it as true; one without it is false.
- [ ] **Step 3: Run them; they fail.**
  Run: `cmake --build build && ctest --test-dir build -R tst_catalog --output-on-failure`
  Expected: build errors for the missing members.
- [ ] **Step 4: Implement** the parsing and checks in `catalog.cpp`. Links reuse the contacts' checks and share their "in two contacts" set.
- [ ] **Step 5: Run them; they pass.** `ctest --test-dir build -L core --output-on-failure`
- [ ] **Step 6: Commit** `F10a: catalog voltage relay spec, links, burning loads (ADR 0032)`.

### Task 2: `VoltageRelay` state machine

**Files:**
- Create: `src/core/voltagerelay.h`, `src/core/voltagerelay.cpp` (add to `panelcore` in `src/core/CMakeLists.txt`)
- Test: `tests/core/tst_voltagerelay.cpp`; add `add_core_test(tst_voltagerelay core/tst_voltagerelay.cpp)`

**Interfaces:**
- Consumes: `VoltageRelaySpec` (Task 1).
- Produces:
  ```cpp
  enum class RelayState : std::uint8_t { NoPower, Waiting, Closed, CutOff };
  enum class RelayChange : std::uint8_t { None, CutOffAbove, CutOffBelow, Closed, Reclosed, LostPower };

  // One voltage relay (ADR 0032): what it does with the voltage across its input and with time.
  // Knows nothing of the network. Starts with no power.
  class VoltageRelay
  {
  public:
      explicit VoltageRelay(const VoltageRelaySpec &spec = {});
      RelayChange see(double volts);          // the input voltage now; acts at once where due
      RelayChange advance(double seconds);    // runs the running delay; seconds <= timeLeft()
      [[nodiscard]] double timeLeft() const;  // s until the running delay ends; infinity if none
      [[nodiscard]] RelayState state() const;
      [[nodiscard]] double voltage() const;   // the last seen
  };
  ```
  `see(v)` rules. `advance` returns `None` until the delay ends, and changes state only at its end:

  | State | Voltage | Result |
  |---|---|---|
  | any but NoPower | `v < noPower` | NoPower, delay stops, `LostPower` |
  | NoPower | `v < noPower` | unchanged, `None` |
  | NoPower | `lower <= v <= upper` | Waiting, delay `powerUpDelay`, `None` |
  | NoPower or Waiting | `v > upper` / `v < lower` | CutOff, delay stops, `CutOffAbove` / `CutOffBelow` |
  | Waiting | within limits | unchanged, delay keeps running |
  | Closed | `v > upper` | CutOff, `CutOffAbove` |
  | Closed | `v < lower` | low delay `lowDelay` starts unless one runs, `None` |
  | Closed | `lower <= v <= upper` | low delay stops, `None` |
  | CutOff | `lowerRecover <= v <= upperRecover` | delay `reconnectDelay` starts unless one runs, `None` |
  | CutOff | outside that band | delay stops, `None` |
  | **delay ends:** Waiting | | Closed, `Closed` |
  | **delay ends:** Closed (low delay) | | CutOff, `CutOffBelow` |
  | **delay ends:** CutOff | | Closed, `Reclosed` |

- [ ] **Step 1: Write the failing tests**, each with the spec's numbers in a local `spec()`:
  - `startsWithNoPower`: state NoPower, `timeLeft()` is infinity, and `see(49.9)` is `None`.
  - `powerUpWaitsThenCloses`:
    - `see(230)` → Waiting with `timeLeft()` 5;
    - `advance(4.9)` → `None`, still Waiting;
    - `advance(0.1)` → `Closed`.
  - `overvoltageCutsOffAtOnce`: closed, `see(250)` → `None`, still Closed; `see(250.1)` → `CutOffAbove`.
  - `reconnectsAfterTheVoltageIsNormal`, from cut off above:
    - `see(246)` keeps `timeLeft()` infinite;
    - `see(245)` → 15;
    - `advance(10)` → 5 left;
    - `see(246)` → infinite;
    - `see(240)` → 15;
    - `advance(15)` → `Reclosed`.
  - `lowVoltageWaitsHalfASecond`, closed:
    - `see(169.9)` → 0.5 left;
    - `see(171)` → infinite;
    - `see(169)`, then `advance(0.5)` → `CutOffBelow`;
    - `see(172.9)` → infinite;
    - `see(173)` → 15.
  - `waitingCutsOffOnEitherLimit`: from Waiting, `see(260)` → `CutOffAbove`; from a fresh Waiting, `see(160)` → `CutOffBelow`.
  - `powerArrivingOutsideTheLimitsCutsOff`: NoPower `see(350)` → `CutOffAbove`; NoPower `see(150)` → `CutOffBelow`.
  - `losingPowerFromAnyState_data/…`: Waiting, Closed and CutOff, each with `see(40)` → `LostPower` and NoPower.
  - `runningDelayIsNotRestarted`: Waiting `see(230)`, `advance(2)`, `see(231)` → 3 left.
- [ ] **Step 2: Run them; they fail.** `cmake --build build && ctest --test-dir build -R tst_voltagerelay --output-on-failure`. Expected: build errors (no `voltagerelay.h`).
- [ ] **Step 3: Implement** `VoltageRelay`. Treat a delay with ≤ 1e-9 s left as ended.
- [ ] **Step 4: Run them; they pass.**
- [ ] **Step 5: Commit** `F10a: VoltageRelay state machine`.

### Task 3: The relay and burning loads in the embedded catalog

**Files:**
- Modify: `resources/catalog/devices.json`, `presets.json`, `products.json`, `loads.json`; `src/core/catalogstrings.cpp`; `translations/*.ts`
- Create: `resources/svg/devices/voltage-relay-1pn.svg`; add it to `src/app/CMakeLists.txt`
- Test: `tests/core/tst_catalog.cpp`, `tests/gui/tst_palette.cpp`, `tests/gui/tst_catalogart.cpp` (picks the variant picture up by itself)

**Interfaces:**
- Consumes: Task 1's keys.
- Produces:
  - **Device type `voltage-relay`**, appended to `deviceTypes`: name "Voltage relay", the description from the strings table, designation `KV`, `allowedValues` `{"ratedCurrent": [25, 32, 40, 50, 63]}`.
    - Its `voltageRelay` holds the Global Constraints numbers: upper 250, lower 170, upperRecover 245, lowerRecover 173, lowDelay 0.5, powerUpDelay 5, reconnectDelay 15, noPower 50.
    - Protection `{"timeConstant": 73}`. Variant as in Global Constraints, picture `voltage-relay-1pn.svg`.
  - **Preset `voltage-relay-63`**, second in `presets.json`, after `breaker-2p-c40`: group Protection, name "Voltage relay 63 A", purpose "protects appliances from surges", type `voltage-relay`, poles `1P+N`, parameters `{"ratedCurrent": 63}`, no wire section.
  - **`"burnsOnSurge": true`** on the six burning loads.
  - **Products** of type `voltage-relay`, poles `1P+N`, each series with `source.url` on the brand's own domain and `accessed` set to the day you checked it.
- [ ] **Step 1: Verify the products.** Fetch each candidate page from the spec's Products table, using the tips in the `manufacturer-catalog-fetching` memory: iek/se.com need curl with browser headers; ekfgroup.com fetches directly. Keep only models and articles the page itself shows.
  - EKF MRVA-25A…63A-v2: ekfgroup.com product page / passport.
  - Welrok D2-32, D2-63: welrok.com.
  - DigiTOP VP-25A…63A (M2R): digitop.ua.
  - Chint OUVR-1 32–63 A, articles 217446–217449: chintglobal.com.
  - Schneider EZ9C1240 (40 A): se.com/kz/ru.

  If a rating ends up with no verified product, stop and report it before removing it from `allowedValues`: the owner approved 25–63 A.
- [ ] **Step 2: Extend the expected lists (failing).**
  - `deviceTypesMatchSpec`: ids become `{"breaker","rcd","rcbo","voltage-relay"}`. Add the relay's checks: designation `KV`, name, `allowedValues`, one variant `1P+N` of 2 modules with picture `voltage-relay-1pn.svg` and `withNeutral` terminals.
  - `deviceContactsMatchSpec`: the relay has contacts `{{"1","2"}}` and links `{{"N1","N2"}}`; every other variant has no links.
  - `protectionMatchesSpec`: the relay has time constant 73, no trip factor and no curves. Its `voltageRelay` equals the eight numbers.
  - `presetsMatchSpec`: the array grows to 7, with the relay preset second.
  - New `onlyElectronicsBurn`: the load ids with `burnsOnSurge` are exactly the six.
  - `kBrandDomains` gains `{"Welrok", {"welrok.com"}}` and `{"DigiTOP", {"digitop.ua"}}`, for whichever of them have verified products.
  - `tst_palette::showsProtectionPresetsWithTooltips`: insert `{"voltage-relay-63", "Voltage relay 63 A\nprotects appliances from surges"}` second.
- [ ] **Step 3: Run them; they fail.** `cmake --build build && ctest --test-dir build -R "tst_catalog|tst_palette" --output-on-failure`
- [ ] **Step 4: Add the data, strings and picture.**
  - The JSON as in Interfaces, and the four Catalog strings in `catalogstrings.cpp`. Update translations and enter the rows.
  - **The SVG:** view box 36×90 with elements `body`, `label` (the rating), `display` (a dark window the app writes the voltage into) and `terminal-1`, `terminal-N1`, `terminal-2`, `terminal-N2`. No `handle` and no `test-button`. Generic, with no brand or text.
- [ ] **Step 5: Run them; they pass.** `ctest --test-dir build -R "tst_catalog|tst_palette|tst_catalogart|translations" --output-on-failure`. Open `build/screenshots/` catalog art at 32 px, dark and light, and check the relay reads well.
- [ ] **Step 6: Commit** `F10a: voltage relay type, preset, products and picture; burning loads`.

### Task 4: Relays in the simulation

**Files:**
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: create `tests/core/tst_surge.cpp` (`add_core_test(tst_surge core/tst_surge.cpp)`); `tests/core/tst_projectfile.cpp`

**Interfaces:**
- Consumes: `VoltageRelay`, `RelayState`, `RelayChange` (Task 2); the embedded `voltage-relay` (Task 3).
- Produces:
  - `SimulationEvent::Kind` gains `CutOff`, `Surge` and `BurnedOut`, appended after `Cleared`. Task 4 emits `CutOff`; Task 5 emits the other two.
    - `CutOff`: `id` is the relay, `voltage` is the measured voltage, `limit` is the limit crossed (250 or 170).
    - `Cleared` with `ends = CutOff`: `voltage` is the measured voltage when the relay closes again, and 0 when it lost power while cut off.
  - `[[nodiscard]] RelayState relayState(QStringView deviceId) const;` NoPower unless it's a relay of the project.
  - `[[nodiscard]] double relayVoltage(QStringView deviceId) const;` V between the top of its first contact (L in) and the top of its first link (N in), at the latest solve; 0 unless it's a relay.
  - **Behaviour:**
    - A relay's contacts are closed only while `Closed`. Every variant's links are always closed.
    - `setOn` on a relay returns false and stores nothing. `switchedOn()` never lists a relay.
    - Relays are kept by id after removal, like the other live state. `reset` forgets them.
    - **The solve loop:**
      ```
      solveNetwork();
      for (round < MaxTripRounds) {
          if (!(tripInstantly() || seeRelays() || burnLoads())) break;
          solveNetwork();
      }
      ```
      `seeRelays()` calls `see(relayVoltage)` on every relay of the project. It returns true when a relay left `Closed`, and turns changes into events. `burnLoads()` returns false until Task 5.
    - **`step`:** each pass's moment is `min(seconds left, the earliest relay timeLeft())`, which `earliestThermalTrips` may shorten further. `advance` runs heat; then every relay's `advance(moment)` runs, and if a trip is due or any relay changed, `solve()` follows. A `Closed` change solves without an event; `Reclosed` emits `Cleared` (`ends = CutOff`, the measured voltage) and solves; `CutOffBelow` emits `CutOff` (`limit` 170) and solves.
    - Adding the three kinds makes `eventText`'s `switch` in `src/app/eventtext.cpp` incomplete, which `-Wall -Werror` refuses. Give them a `case` that returns `{}` until Tasks 6–8 fill them.

- [ ] **Step 1: Write the failing tests** in `tst_surge`. The helper `relayCircuit(Project &, bool withRelay = true)` builds, from the embedded catalog:
  - **Devices:** `d1` breaker 2P C40 at (0,0); with a relay, `d2` voltage relay 63 A at (0,2); `d3` breaker 1P C32 at (0,4).
  - **Feed:** `supply:L→d1:1`, `supply:N→d1:3`.
    - With a relay: `d1:2→d2:1`, `d1:4→d2:N1`, `d2:2→d3:1`, `d2:N2→nbar:1`.
    - Without: `d1:2→d3:1`, `d1:4→nbar:1`.
    - All feed wires 0.3 m, 10 mm² except the 6 mm² into `d3`.
  - **Lamp `l1`** at (0,270): `d3:2→l1:L`, `nbar:2→l1:N`, 1.5 mm², 15 m.
  - **Lamp `l2`** at (45,270), before the relay: `d1:2→l2:L`, `d1:4→l2:N`, 1.5 mm², 15 m.
  - **Socket `l3`** at (94.5,270): `d3:2→l3:L`, `nbar:3→l3:N`, 2.5 mm², 15 m, with TV `l4` in place 1 and kettle `l5` in place 2.

  No terminal carries more than two wires. Tests that need another layout build their own small circuit, as noted.

  Tests:
  - `relayWaitsFiveSecondsAfterPower`: everything set on. `relayState("d2")` is Waiting and `l1` is not energized. After `step(4.999)` still Waiting; after `step(0.001)` Closed, `l1` energized, `relayVoltage` between 220 and 230.
  - `sameClosingAtAnyStep`: one `step(5)` and 500 × `step(0.01)` both end Closed.
  - `relayHasNoSwitch`: `setOn("d2", true)` is false; `switchedOn()` lacks `d2`.
  - `nPassesThroughWithoutPower`, with its own circuit: `supply:L→d1:1`, `supply:N→d1:3` (breaker 2P), `d1:2→lA:L` (lamp at (0,270)), `d1:4→d2:N1`, `d2:N2→lA:N`. The relay's L in is unwired, so it has NoPower, yet `lA` is energized and `deviceCurrent("d2")` ≈ `loadCurrent("lA")`.
  - `strongShortTripsTheBreakerNotTheRelay`: relay Closed, `l1`'s two wires rebuilt at 1 m, short on `l1` (≈ 540 A, at least C32's 320 A). `d3` trips ShortCircuit in the same solve, `relayState` stays Closed, and no `CutOff` event follows `step(2)`.
  - `weakShortCutsTheRelayOffFirst`: relay Closed, short on `l1` at 15 m 1.5 mm² (≈ 302 A, relay input ≈ 108 V). After `step(0.5)` comes one `CutOff` event, with `limit` 170 and `time` = start + 0.5. `d3` is not tripped. After `step(15)` the relay has reclosed (`Cleared` CutOff with voltage > 0).
  - `cutOffEndsWhenPowerGoes`: cut off (via the weak short), then `setOn("d1", false)` emits `Cleared` CutOff with voltage 0 and state NoPower.
  - `relayOverloadHeatsWithoutTrip`, with its own circuit: `supply:L/N → d1:1/N1` (relay, 25 A), then `d1:2/N2` → a 7 kW cooktop at (0,270) on 6 mm², 15 m (≈ 30 A; the stairwell C50 doesn't trip). After `step(5)` Closed. After `step(600)`: `isOverloaded("d1")`, `tripCause` None, `heatLevel` 1.
  - `relayStateSurvivesRemoveAndUndo`: Closed, remove `d2` (its wires go too), then re-add the same device and wires: Closed at once.
  - `resetForgetsRelays`: after `reset({})` and replace with the same contents, state NoPower.
  - `relaysInSeriesWaitInTurn`, with its own circuit: supply → relay `d1` (0,0) → relay `d2` (0,2) → a lamp. `d1` closes at 5 s and `d2` at 10 s (`step(9.999)` Waiting, `step(0.001)` Closed).
  - `relayWiredUpsideDownNeverCloses`, with its own circuit: `supply:L→d1:2`, `supply:N→d1:N2` (relay), lamp from `d1:1`/`d1:N1`. After `step(60)` NoPower, and the lamp is not energized.
  - `tst_projectfile::relayIsNeverSavedOn`:
    - Writing a project with the relay and everything on gives no `"on"` on `d2`. Reopened, the model equals the saved one.
    - Reading a file whose relay has `"on": true` is `Opened`, and its `on` list contains `d2`.
    - After `reset(on)` and replace, `switchedOn()` lacks `d2`.
- [ ] **Step 2: Run them; they fail.** `cmake --build build && ctest --test-dir build -R "tst_surge|tst_projectfile" --output-on-failure`
- [ ] **Step 3: Implement** the interfaces in `Simulation`. Keep a `QHash<QString, VoltageRelay>` created on first sight of a relay with its type's spec. `closedContacts` serves both the relay and the links.
- [ ] **Step 4: Run them; they pass,** with all core tests: `ctest --test-dir build -L core --output-on-failure`.
- [ ] **Step 5: Commit** `F10a: voltage relays in the simulation`.

### Task 5: Surge and burning in the simulation

**Files:**
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_surge.cpp`

**Interfaces:**
- Consumes: Task 4's loop, `LoadType::burnsOnSurge` (Task 3).
- Produces:
  ```cpp
  inline constexpr double SurgeVoltage = 350; // V, the supply's source during a surge
  inline constexpr double SurgeDuration = 10; // simulated s
  inline constexpr double BurnVoltage = 300;  // V across an appliance that burns

  bool startSurge();                          // false (nothing changes) during a surge
  [[nodiscard]] bool isSurging() const;
  [[nodiscard]] double supplyVoltage() const; // SurgeVoltage during a surge, else SupplyVoltage
  [[nodiscard]] bool isBurned(QStringView loadId) const;
  bool replace(const QString &loadId);        // repairs a burned load and solves; false if not burned
  ```
  - **Surge:**
    - `solveNetwork` injects `supplyVoltage() / SupplyImpedance`, and `supplyBreakerCurrent` uses `supplyVoltage()`. Load admittances stay `P / SupplyVoltage²`.
    - `startSurge` emits `Surge` (`id` = `SupplyBreakerId`, the supply's id "supply"; `voltage` 350), then solves.
    - The surge's end is one more delay in `step`'s moment. It emits `Cleared` with `ends = Surge`, then solves.
  - **Burns:** `burnLoads()` burns every load whose type `burnsOnSurge`, that is on, not burned, draws from terminals, and has more than `BurnVoltage` across them. It emits `BurnedOut` (`voltage` across it) and returns true if any burned.
    - A burned load has no branch. `loadCurrent` is 0 and `isEnergized` is false; `loadVoltage` still reads.
    - `replace` emits `Cleared` with `ends = BurnedOut`, then solves.
    - Faults still act on a burned load.
  - **`reset`** also ends the surge (no event) and forgets burns.

- [ ] **Step 1: Write the failing tests** (`relayCircuit` from Task 4, relay closed first):
  - `surgeLastsTenSeconds`:
    - `startSurge()` is true; `supplyVoltage()` 350; a second `startSurge()` is false and emits nothing.
    - `step(9.999)` still surging; `step(0.001)` not surging, 230.
  - `relayCutsOffAndSavesWhatIsBehindIt`: on surge, one `CutOff` (`limit` 250, `voltage` > 330). `l1` and the TV `l4` are not burned. The lamp `l2` before the relay is burned (`BurnedOut`, voltage > 300). The kettle `l5` is not burned.
  - `oneLongStepRunsSurgeAndReconnect`: `startSurge()` at t0, then `step(30)`. Events in order: `Cleared` Surge at t0+10, then `Cleared` CutOff (voltage > 0) at t0+25. Closed at the end; `l4` energized.
  - `withoutRelayElectronicsBurn`: `relayCircuit(project, false)`. On surge, `l1`, `l2` and `l4` burn; `l5` is energized and not burned.
  - `faultOnBurnedLoadStillActs`: burned `l2`, then `setFault("l2", Leakage)` → `isDangerous("l2")` (no RCD before it).
  - `switchedOffAppliancesDontBurn`: TV off, surge without a relay → `l4` not burned.
  - `switchingOnDuringASurge`: QF1 off, `startSurge()`: nothing burns, relay NoPower. `setOn("d1", true)`: relay CutOffAbove at once, `l2` burns, `l1` and `l4` don't.
  - `replaceRepairs`:
    - burned `l2`, then `replace("l2")` during the surge (still on) → burned again, with a second `BurnedOut`;
    - after the surge ends, `replace("l2")` → not burned and energized;
    - `replace("l1")` (not burned) is false.
  - `burnSurvivesRemoveAndUndo`: burned `l2` removed and re-added with its wires: still burned.
  - `pauseHoldsTheSurge`: no `step`, surge stays on; instant effects happened at `startSurge`.
  - `resetEndsSurgeAndBurns`: `reset({})` → not surging, nothing burned, `supplyVoltage()` 230.
- [ ] **Step 2: Run them; they fail.** `cmake --build build && ctest --test-dir build -R tst_surge --output-on-failure`
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run them; they pass,** with all core tests.
- [ ] **Step 5: Commit** `F10a: voltage surge and burning appliances in the simulation`.

### Task 6: Simulation toolbar and the surge button

**Files:**
- Modify: `src/app/mainwindow.h`, `src/app/mainwindow.cpp`, `src/app/eventtext.h`, `src/app/eventtext.cpp`; `translations/*.ts`
- Create: `resources/svg/ui/surge.svg` (a lightning bolt, 24 px); register in `src/app/CMakeLists.txt`; add to `tst_catalogart`'s UI picture list
- Test: create `tests/gui/tst_relaying.cpp` (`add_gui_test(tst_relaying gui/tst_relaying.cpp)`); modify `tests/gui/tst_protecting.cpp`, `tests/gui/tst_files.cpp`

**Interfaces:**
- Consumes: `startSurge`, `isSurging`, `supplyVoltage`, `Kind::Surge` (Task 5).
- Produces:
  - **The toolbar:** `QToolBar *m_simulationToolBar` (`simulationToolBar`, not movable, title `tr("Simulation")`), added after `editToolBar`. It holds `timeLabel`, Pause, ×1, ×10 and ×60, moved from `editToolBar` (remove the separator before them). Then a separator, `QLabel *m_supplyLabel` (`supplyVoltageLabel`) and `QAction *m_surgeAction` (`surgeAction`).
    - The surge action is checkable, with icon `:/svg/ui/surge.svg`, text `tr("Voltage surge")`, the tooltip from the strings table, and text beside the icon.
  - **Keeping them in step:** `void MainWindow::updateSupply();` sets the label to `tr("Supply %1 V").arg(std::lround(simulation().supplyVoltage()))`, coloured red while surging (palette `WindowText`), and `m_surgeAction->setChecked(simulation().isSurging())`.
    - It is called on `Simulation::solved`, after `takeOver`, and in `retranslateUi`.
    - `triggered` calls `startSurge()`, then `updateSupply()`. So a click during a surge leaves the action checked and changes nothing.
  - **Status texts:**
    - `eventText` for `Kind::Surge`: `tr("Voltage surge: %1 V")`.
    - `[[nodiscard]] QString clearedText(const Project &, const SimulationEvent &);` in `eventtext.h` gives the hint for a `Cleared` event: `tr("Voltage back to normal: %1 V")` (230) for `ends = Surge`, "" for others until Task 7.
    - `MainWindow::onEvent` shows a non-empty `clearedText` with `statusBar()->showMessage(text, kHintTimeout)` after `showIdleText()`.

- [ ] **Step 1: Change the two approved lookups.** `tst_protecting::clickToolButton` and `tst_files::clickPause` use `named<QToolBar>("simulationToolBar")`. Run `ctest --test-dir build -R "tst_protecting|tst_files"`: they now fail (red), as the buttons are still on `editToolBar`.
- [ ] **Step 2: Write the failing tests** in `tst_relaying` (offscreen, English, the `init` pattern of `tst_protecting`, with the tutorial panel only where noted):
  - `simulationToolBarHoldsTimeAndSurge`:
    - `widgetForAction` of `pauseAction`, `speed1Action`, `speed10Action`, `speed60Action` and `surgeAction` is non-null on `simulationToolBar` and null on `editToolBar`;
    - `supplyVoltageLabel` reads "Supply 230 V";
    - `surgeAction` is unchecked, with text "Voltage surge";
    - screenshot `f10a-toolbar`.
  - `surgeButtonRaisesSupplyForTenSeconds`:
    - Click Pause, then the surge button: `isSurging()`, the label reads "Supply 350 V", the action is checked, and the status bar reads "Voltage surge: 350 V". Screenshot `f10a-surge`.
    - Click it again: still checked, `elapsed()` unchanged, `undoStack().count()` 0, `!isWindowModified()`.
    - `simulation().step(10)`: label "Supply 230 V", unchecked, status bar "Voltage back to normal: 230 V".
  - `newDuringSurgeResetsTheToolbar`: paused surge, then File → New via `menuclicks` (no unsaved changes): label "Supply 230 V", unchecked.
  - `readoutFollowsLanguageDuringSurge`: paused surge, Language → Русский: label "Ввод 350 В", action "Скачок напряжения". Back to English.
  - `tst_protecting::eventTextForEveryKind_data`: a `Surge` row expecting "Voltage surge: 350 V".
- [ ] **Step 3: Run them; they fail.** `cmake --build build && ctest --test-dir build -R "tst_relaying|tst_protecting|tst_files" --output-on-failure`
- [ ] **Step 4: Implement**; update translations with the MainWindow and EventText rows for this task.
- [ ] **Step 5: Run them; they pass;** look at `f10a-toolbar.png` and `f10a-surge.png`.
- [ ] **Step 6: Commit** `F10a: Simulation toolbar with the supply readout and the surge button`.

### Task 7: The relay on the canvas, in properties and in the status bar

**Files:**
- Modify: `src/app/sceneitems.h/.cpp` (`DeviceItem`), `src/app/editorscene.cpp` (`syncLive`), `src/app/propertiespanel.h/.cpp`, `src/app/eventtext.cpp`; `translations/*.ts`
- Modify: `tests/gui/editorhelpers.h/.cpp` (new helper)
- Test: `tests/gui/tst_relaying.cpp`, `tests/gui/tst_protecting.cpp` (event rows)

**Interfaces:**
- Consumes: `relayState`, `relayVoltage`, `Kind::CutOff` (Task 4); `DeviceType::voltageRelay` (Task 1).
- Produces:
  - `DeviceItem`:
    ```cpp
    enum class DisplayLook : std::uint8_t { Dark, Passing, Waiting, CutOff };
    void setDisplay(const QString &text, DisplayLook look); // repaints; "" with Dark leaves it dark
    [[nodiscard]] QString displayText() const;
    [[nodiscard]] DisplayLook displayLook() const;
    [[nodiscard]] QRectF displayRect() const; // item coordinates: the picture's "display"; empty without one
    ```
    The text is drawn in the display rect, in green for Passing, amber for Waiting and red for CutOff. A device without a `display` element ignores it.
  - **`EditorScene::syncLive`**, for devices whose type has `voltageRelay`: text "" when NoPower, else `QString::number(std::lround(relayVoltage))`. Look by state: NoPower → Dark, Waiting → Waiting, Closed → Passing, CutOff → CutOff.
  - **`PropertiesPanel`**: a row captioned `tr("Limits")` with the value label `relayLimitsLabel`, visible only for a relay. Its text is `tr("Off above %1 V and below %2 V; back on %3 s after the voltage is normal")` with upper, lower and reconnectDelay from the type's spec. The curve and residual rows stay hidden (no such parameters).
  - **`eventText`**:
    - `Kind::CutOff`: `tr("%1 switched off: %2 V, above %3 V")` when `voltage > limit`, else the "below" text, with the designation and whole volts.
    - `Kind::Overloaded` of a relay device: `tr("%1 overloaded: %2 on %3, a voltage relay doesn't protect against overload")`.
    - `clearedText` for `ends = CutOff` with `voltage > 0`: `tr("%1 switched back on")`.
  - **`editorhelpers`:** `void addRelayTutorialPanel(Project &project);`
    - Devices: `addTutorialDevices`' five devices at modules 0, 4, 6, 7, 8 (`d1` QF1, `d2` QD1, `d3` QF2, `d4` QF3, `d5` QF4), then `d6` voltage relay 63 A at module 2.
    - Wires: `supply:L→d1:1`, `supply:N→d1:3`, `d1:2→d6:1`, `d1:4→d6:N1`, `d6:2→d2:1`, `d6:N2→d2:N1` (10 mm²); `d2:2→d3:1`, `d3:1→d4:1`, `d4:1→d5:1` (6 mm²); `d2:N2→nbar:1`, `supply:PE→pebar:1` (10 mm²).
    - `addTutorialLoads` works after it unchanged.

- [ ] **Step 1: Write the failing tests** in `tst_relaying`:
  - `relayFromPalette`: QF1 dropped at module 0, then `voltage-relay-63` dropped at module 2 (`dropPreset`).
    - The model has a `voltage-relay` with designation "KV1".
    - Selected, `ratingCombo` reads "63 A" and `relayLimitsLabel` reads "Off above 250 V and below 170 V; back on 15 s after the voltage is normal". `curveValueLabel` and `residualValueLabel` are hidden.
    - `chooseComboItem(rating, "40 A")` → `ratedCurrent` 40; undo → 63. Screenshot `f10a-properties`.
  - `relayHasNoHandle`: the item's `switchRect()` is empty. A click on its body changes no switch and leaves `relayState` as it was.
  - `displayFollowsTheRelay` (`addRelayTutorialPanel`, zoomed out, Pause):
    - The display is Dark with "".
    - Click QF1's handle: Waiting, with text between 220 and 231.
    - Click ×10: `QTRY` Passing.
    - Pause, surge: CutOff, text ≥ 340, status bar matches `^KV1 switched off: \d+ V, above 250 V$`. Screenshot `f10a-relay-cut-off`.
    - Click ×60: `QTRY` (timeout 5000) the status bar shows "KV1 switched back on" and Passing.
  - `tst_protecting::eventTextForEveryKind_data` rows: CutOff above ("KV1 switched off: 352 V, above 250 V"), CutOff below ("KV1 switched off: 108 V, below 170 V") and relay overload ("KV1 overloaded: 70.0 A on 63 A, a voltage relay doesn't protect against overload"), using the relay panel.
- [ ] **Step 2: Run them; they fail.** `cmake --build build && ctest --test-dir build -R "tst_relaying|tst_protecting" --output-on-failure`
- [ ] **Step 3: Implement**; update translations with the PropertiesPanel and remaining EventText rows except "burned out".
- [ ] **Step 4: Run them; they pass;** look at the screenshots: the display is legible and the window doesn't overlap the terminals.
- [ ] **Step 5: Commit** `F10a: relay display, limits in properties, relay status messages`.

### Task 8: Burned appliances and Replace

**Files:**
- Modify: `src/app/sceneitems.h/.cpp` (`LoadItem`), `src/app/editorscene.h/.cpp`, `src/app/eventtext.cpp`; `translations/*.ts`
- Create: `resources/svg/ui/burned.svg` (an original burn mark); register it and add it to `tst_catalogart`'s UI list
- Test: `tests/gui/tst_relaying.cpp`, `tests/gui/tst_protecting.cpp` (event row)

**Interfaces:**
- Consumes: `isBurned`, `replace`, `Kind::BurnedOut` (Task 5).
- Produces:
  - `LoadItem`:
    ```cpp
    void setBurned(bool burned); // darkens the picture and shows the burn mark; repaints
    [[nodiscard]] bool isBurned() const;
    [[nodiscard]] QRectF burnMarkRect() const; // item coordinates; empty unless burned
    ```
    The burn mark must not cover the on/off button or the fault mark.
  - **`EditorScene`:**
    - `syncLive` calls `setBurned(m_simulation->isBurned(id))`.
    - `QAction *m_replaceAction` (`replaceAction`, `tr("Replace")`) is the first entry, followed by a separator, in the menu of a burned load only. It calls `m_simulation->replace(m_menuLoadId)`.
  - **`eventText` for `Kind::BurnedOut`:** `tr("%1 burned out at %2 V")`, with the load's name ("Lamp 1", "TV") and whole volts.

- [ ] **Step 1: Write the failing tests** in `tst_relaying`, using the plain tutorial panel (`addTutorialDevices/Wires/Loads`), zoomed out, with QF1, QD1, QF2, QF3 and QF4 and the loads `l1`, `l2`, `l7`, `l8`, `l9`, `l10` switched on by clicks:
  - `surgeBurnsUnprotectedElectronics`, after Pause and a surge:
    - `isBurned` is true for `l1`, `l2`, `l7` (TV), `l8` (air conditioner) and `l10` (microwave). Their items are `isBurned()` and not running.
    - The kettle `l9` is not burned and is energized.
    - The status bar matches `burned out at \d+ V$`. Screenshot `f10a-burned`.
  - `menuOffersReplaceOnlyWhenBurned`: right-click the kettle: no `replaceAction`. Right-click the TV: `replaceAction` comes first.
  - `replaceRepairs`:
    - Trigger Replace on the TV during the paused surge: burned again.
    - `simulation().step(10)`, then Replace: not burned, energized, item not burned.
  - `burnIsNotAnEdit`: after the burns, `undoStack().count()` 0 and not modified.
  - `burnSurvivesDeleteAndUndo`: select burned Lamp 1, Delete, undo: still burned.
  - `tst_protecting::eventTextForEveryKind_data` row: BurnedOut of the TV at 348 V → "TV burned out at 348 V".
- [ ] **Step 2: Run them; they fail.** `cmake --build build && ctest --test-dir build -R "tst_relaying|tst_protecting" --output-on-failure`
- [ ] **Step 3: Implement**; update translations with the EditorScene row and "burned out".
- [ ] **Step 4: Run them; they pass;** look at `f10a-burned.png` in dark and light.
- [ ] **Step 5: Commit** `F10a: burned appliances and Replace`.

### Task 9: Roadmap scenario, screenshots, smoke test, gates

**Files:**
- Test: `tests/gui/tst_relaying.cpp`
- Modify: `docs/roadmap.md`

- [ ] **Step 1: Write `roadmapScenario`**, all by clicks and drags, with screenshots `f10a-scenario-<n>`:
  1. Place `voltage-relay-63` from the palette between QF1 and QD1 on an empty panel. It is KV1, and properties show 63 A.
  2. On `addRelayTutorialPanel` + `addTutorialLoads`, switch QF1, QD1 and QF2–QF4 and the loads on by clicks. Under ×10, `QTRY` KV1 Passing, the lamps glowing and the display about 230.
  3. Pause, then the surge button: KV1 CutOff, nothing burned, everything behind it dark, and the status bar says KV1 switched off.
  4. ×60: the surge ends, then KV1 recloses (`QTRY`), and the lamps glow again.
  5. On the plain tutorial panel, pause and surge: both lamps, the TV, the air conditioner and the microwave burn, while the kettle works. Right-click the TV → Replace after the surge: it works.

  Then `scenarioInRussianAndKazakh`: the toolbar during a surge, a burned appliance and the relay's properties, in ru and kk (`f10a-scenario-ru-*`, `f10a-scenario-kk-*`). Check that no text is cut off.
- [ ] **Step 2: Run the full suite.** `cmake --build build && ctest --test-dir build --output-on-failure`: all pass. Open every `f10a-*.png` and check it.
- [ ] **Step 3: Smoke test.** `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/electricity & sleep 3; import -window root build/screenshots/app.png; kill $!'`. The screenshot shows the Simulation toolbar with "Supply 230 V" and the surge button.
- [ ] **Step 4: Quality gates.** `scripts/quality_gates.sh` ends green.
- [ ] **Step 5: Roadmap.** Set F10a to ☑.
- [ ] **Step 6: Commit** `F10a: roadmap scenario, mark done`.
