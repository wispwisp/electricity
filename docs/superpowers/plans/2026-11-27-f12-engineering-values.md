# F12 Engineering Values Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A "Show engineering details" setting reveals, in the properties panel, every value that changes what the simulation computes. Those values are: curve and thermal constant per device; relay limits; wire length, material, current rating and heating constant; load cos φ; fault resistance; and supply voltage, loop impedance and upstream breaker. All are saved in file version 2.

**Architecture:**
- `panelcore`:
  - Engineering values are optional overrides on the design structs (`PlacedDevice`, `Wire`), plus `PlacedLoad::powerFactor` and a `SupplySettings` held by `Project`.
  - "Unset" means the catalog default (ADR 0024's "type defaults with overrides").
  - `Project` validates ranges (`placement`, `wireCheck`, `loadPlacement`, `setSupplySettings`), so the editor and files share one set of rules. It also answers the effective values: `timeConstant()`, `relaySpec()`, `ampacity()`.
  - `Simulation` reads only effective values. Fault resistance is live `Simulation` state, like the fault itself.
- App:
  - `PropertiesPanel` grows engineering rows, shown by `setEngineeringDetails(bool)`.
  - `EditorScene` makes the supply selectable.
  - `MainWindow` owns the Settings menu item.

**Tech Stack:** C++20, Qt 6.12 static (Core, Gui, Widgets), Qt Test (core and offscreen GUI), Xvfb smoke run.

**Spec:** `docs/superpowers/specs/2026-11-27-f12-engineering-values-design.md`

## Global Constraints

- No new Qt modules or libraries. Catalog schema stays version 1. The project file goes to **version 2**.
- **Defaults equal today's behaviour.** Every existing test passes unchanged, except these spec-driven edits, which the owner approved with the design:
  - `tst_catalog`: the embedded breaker and RCBO `curve` lists become `["B", "C", "D"]`.
  - `tst_projectfile::writesVersion1Format` is renamed `writesVersion2Format` and expects `version` 2. The `refuses` row "newer" uses version 3.
  - `tst_files::openRefusesDamagedAndNewerFiles` writes version 3 for its "newer" file.
  - Nothing else in an existing test may change. A new test goes in a new function.
- Numbers (spec, exact):

  | Value | Default | Allowed |
  |---|---|---|
  | Curve (breaker, RCBO) | preset's | B, C, D |
  | Device thermal constant (types with `protection`) | type's (73 s) | 1–1000 s |
  | Relay upper / lower / back-on delay | 250 V / 170 V / 15 s | 220–280 V / 120–210 V / 3–600 s |
  | Relay recovery | type gaps kept | upperRecover = upper − 5, lowerRecover = lower + 3 (from 250/245, 170/173) |
  | Wire length, UI | as today | 0.1–500 m with details on; the spin's minimum stays 0.5 with details off |
  | Material | copper | copper, aluminium (resistivity 0.0175 / 0.028 Ω·mm²/m) |
  | Aluminium Iz (ПУЭ РК annex 1 table 5, two single-core in one pipe) | — | 2.5→20, 4→28, 6→36, 10→50, 16→60 A; no 1.5 mm² |
  | Current rating override | table value | 1–200 A |
  | Wire heating constant | 120 s | 10–1000 s |
  | cos φ (non-socket loads) | 1.00 | 0.50–1.00 |
  | Fault resistance (live) | 0.001 Ω short/earth, 1000 Ω leakage | 0.001–100 000 Ω |
  | Supply voltage | 230 V | 100–300 V |
  | Loop impedance | 0.4 Ω | 0.01–10 Ω |
  | Upstream breaker | C 50 A | curve B/C/D, rating from the breaker list 6–63 A |

- Loads keep their nominal 230 V for power (`SupplyVoltage` stays the nominal). The "energized" and RCD-test power checks stay at 0.5 × 230 V. The surge stays 350 V for 10 s, then returns to the set voltage.
- **Object names.**
  - Device: `curveCombo`, `timeConstantSpin`, `relayUpperSpin`, `relayLowerSpin`, `reconnectDelaySpin`, `deviceEngineeringLabel`.
  - Wire: `materialCombo`, `ampacitySpin`, `wireTimeConstantSpin`, `wireTimeConstantNote`, `wireEngineeringLabel`.
  - Load: `powerFactorSpin`, `faultResistanceSpin`, `loadEngineeringLabel`.
  - Supply: `supplyBox`, `supplyVoltageSpin`, `loopImpedanceSpin`, `upstreamCurveCombo`, `upstreamRatingCombo`.
  - Menu: `engineeringDetailsAction`.
  - Existing names keep theirs: `curveValueLabel`, `lengthSpin`, `sectionCombo`, `powerSpin`.
- Settings key `engineeringDetails`, false when unset.
- Strings (English source; enter these translations exactly). Context is `PropertiesPanel` unless marked. Run `cmake --build build --target update_translations` in each task that adds strings, so `translations_complete` passes after every task.

  | English | Russian | Kazakh |
  |---|---|---|
  | Show engineering details *(MainWindow)* | Показывать инженерные параметры | Инженерлік параметрлерді көрсету |
  | Engineering | Инженерные параметры | Инженерлік параметрлер |
  | Thermal time constant | Тепловая постоянная времени | Жылулық уақыт тұрақтысы |
  | ␠s | ␠с | ␠с |
  | Upper limit | Верхний предел | Жоғарғы шек |
  | Lower limit | Нижний предел | Төменгі шек |
  | Back-on delay | Задержка включения | Қосылу кідірісі |
  | ␠V | ␠В | ␠В |
  | Material | Материал | Материал |
  | Copper | Медь | Мыс |
  | Aluminium | Алюминий | Алюминий |
  | Current rating | Допустимый ток | Рұқсат етілген ток |
  | ␠A | ␠А | ␠А |
  | Heating time constant | Постоянная времени нагрева | Қызу уақыт тұрақтысы |
  | Shorter than a breaker's (%1 s): this wire can overheat before an overload trips the breaker. | Меньше, чем у автомата (%1 с): провод может перегреться раньше, чем автомат отключится от перегрузки. | Автоматтікінен қысқа (%1 с): асқын жүктемеден автомат ажырағанша сым қызып кетуі мүмкін. |
  | Aluminium wire starts at 2.5 mm². | Алюминиевый провод бывает от 2,5 мм². | Алюминий сым 2,5 мм²-ден басталады. |
  | cos φ | cos φ | cos φ |
  | Fault resistance | Сопротивление в месте повреждения | Зақымдану орнындағы кедергі |
  | ␠Ω | ␠Ом | ␠Ом |
  | Voltage | Напряжение | Кернеу |
  | Loop impedance | Сопротивление петли фаза-ноль | Фаза-нөл тұзағының кедергісі |
  | Upstream breaker | Автомат в этажном щите | Қабат қалқанындағы автомат |

  (␠ is a leading space, as in the existing ` W` / ` m` suffixes.) The supply box title reuses the existing `PropertiesPanel` "Supply". Rating and curve combo items stay untranslated, like the existing `%1 A` rating items.
- Red/green TDD: run every new test red before writing code. Never weaken a test.
- Build: `cmake --build build`. Tests: `ctest --test-dir build --output-on-failure -R <name>`. Full suite: `ctest --test-dir build --output-on-failure`.
- Every commit message ends with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never `git push`.

## Review Focus

- **A value typed into an engineering spin, then a click on another object:** the value goes to the object it was typed for, as Power and Length do today. Task 7 `typedTimeConstantGoesToItsDevice`.
- **Turning details off while the supply is selected:** the supply is deselected and the panel shows its hint, with no stale supply box. Task 7 `turningOffDeselectsTheSupply`.
- **Undo of a material change** brings back the custom current rating that the change reset. Task 8 `undoOfMaterialRestoresCustomRating`.
- **A relay's settings changed while its back-on delay runs:** the delay keeps its remaining time, and a new upper limit acts at the next solve. Task 2 `relaySettingsApplyWithoutRestartingDelay`.
- **The fault removed while its load is selected:** the fault resistance row hides, and it shows the new default when a different fault is set. Task 9 `faultResistanceRowFollowsTheFault`.

---

### Task 1: ADR 0034, roadmap, catalog curves and aluminium ratings

**Files:**
- Create: `docs/adr/0034-engineering-values.md`. Modify: `docs/adr/README.md` (row), `docs/roadmap.md`
- Modify: `resources/catalog/devices.json`, `src/core/catalog.h`, `src/core/catalog.cpp`
- Test: `tests/core/tst_catalog.cpp`

**Interfaces:**
- Produces:
  ```cpp
  enum class Material : std::uint8_t { Copper, Aluminium };          // catalog.h
  QList<WireRating> Catalog::aluminiumRatings;                       // from "wires.aluminiumRatings"
  double Catalog::ampacity(double section, Material material = Material::Copper) const; // 0 if none
  ```

- [ ] **Step 1: Write the ADR, the README row and the roadmap edit.**
  - ADR 0034 records these decisions, refining 0014, 0016, 0024, 0030 and 0031:
    - Overrides on the design structs; unset = catalog default.
    - The curve stays a parameter, with B and D now allowed.
    - Range checks live in `Project`.
    - Aluminium: an `aluminiumRatings` list and resistivity 0.028.
    - Fault resistance is live in `Simulation`.
    - A relay's settings are applied at each solve through `VoltageRelay::setSpec`; a running delay keeps its time.
    - ADR 0030's "wire τ never below the breakers'" becomes a note under the field.
    - The supply is selectable with details on. Earth fault stays in the basic menu.
    - Files v2: optional keys written only when set or not the default. The v1→v2 step only changes the version. An older build refuses v2, so overrides are never silently dropped.
  - Roadmap:
    - F12's bullets narrow to the spec's scope, with its scenario as in the spec.
    - Insert **F12b. Reading the results**: the event log dock and the currents table, scenario "trigger an overload and a short, assert the log rows and the table's currents; screenshots".
    - Add "full catalog in the palette (moved from F12)" to F16. F16's "B/D curves" becomes "B/D presets and products (curves allowed since F12)".
    - Drop "designations editable".

- [ ] **Step 2: Write the failing tests** in `tst_catalog.cpp`:
  - Edit the embedded expectations: breaker and RCBO `curve` lists → `QJsonArray{ "B", "C", "D" }`.
  - New test `embeddedAluminiumRatings`: `aluminiumRatings` sections and ampacities equal `{2.5,20},{4,28},{6,36},{10,50},{16,60}`; `ampacity(2.5, Material::Aluminium) == 20`; `ampacity(1.5, Material::Aluminium) == 0`; `ampacity(1.5) == 19`.
  - New rows in the loader-errors data: aluminium ampacity 0 → `"wires: aluminium ampacity of 2.5 mm² must be positive"`; duplicate aluminium section → `"wires: duplicate aluminium section 2.5"`.

- [ ] **Step 3: Run, expect FAIL.** `ctest --test-dir build --output-on-failure -R tst_catalog`

- [ ] **Step 4: Implement.**
  - `devices.json`: breaker and RCBO `allowedValues.curve` become `["B","C","D"]` (their `protection.curves` already have all three bands). Add `wires.aluminiumRatings` with the table values.
  - Loader: read the optional `aluminiumRatings` with the same checks as `ratings`.
  - `ampacity(section, material)` reads the list for the material.

- [ ] **Step 5: Run, expect PASS.** Then run the full suite: every other test passes unchanged.

- [ ] **Step 6: Commit** `F12: ADR 0034, roadmap split, curves B/C/D and aluminium ratings`.

### Task 2: Device values — thermal constant and relay settings

**Files:**
- Modify: `src/core/project.h`, `src/core/project.cpp`, `src/core/voltagerelay.h`, `src/core/voltagerelay.cpp`, `src/core/simulation.cpp`
- Create: `tests/core/tst_engineering.cpp`. Register it with `add_core_test(tst_engineering core/tst_engineering.cpp)` in `tests/CMakeLists.txt`.
- Test: `tests/core/tst_engineering.cpp`, `tests/core/tst_voltagerelay.cpp`

**Interfaces:**
- Produces (project.h):
  ```cpp
  inline constexpr double MinDeviceTimeConstant = 1, MaxDeviceTimeConstant = 1000; // s
  inline constexpr double MinRelayUpper = 220, MaxRelayUpper = 280;               // V
  inline constexpr double MinRelayLower = 120, MaxRelayLower = 210;               // V
  inline constexpr double MinReconnectDelay = 3, MaxReconnectDelay = 600;         // s
  // PlacedDevice, appended after `module` (keeps aggregate init and operator== working):
  std::optional<double> timeConstant;        // s; none: the type's protection τ
  std::optional<double> relayUpper;          // V; none: the type's
  std::optional<double> relayLower;          // V
  std::optional<double> relayReconnectDelay; // s
  // Project:
  [[nodiscard]] double timeConstant(const PlacedDevice &device) const; // own, else type's; 0 without protection
  // the type's spec with the device's three values over it, recovery thresholds keeping the
  // type's gaps; none unless a voltage relay
  [[nodiscard]] std::optional<VoltageRelaySpec> relaySpec(const PlacedDevice &device) const;
  // s: the largest timeConstant() among devices whose type trips on heat (protection with a
  // tripFactor); 0 if none
  [[nodiscard]] double largestBreakerTimeConstant() const;
  ```
  - `void VoltageRelay::setSpec(const VoltageRelaySpec &spec);` takes the new thresholds from the next `see()`, and a running delay keeps its time left.
  - `placement()` returns `Invalid` for:
    - a `timeConstant` on a type without `protection`, or outside [1, 1000];
    - a relay value on a non-relay type, or outside its range;
    - a NaN.

- [ ] **Step 1: Write the failing tests.**
  - `tst_engineering.cpp`: copy what later tasks need from `tst_protection.cpp`. That covers its hand-worked helpers (`wireResistance`, `seriesCurrent`, `baseResistance`, `loadResistance`, `secondsToHeat`, `near`, `nearTripTime`), its builders (`addDevice`, `addLoad`, `addWire`, `addBaseCircuit`, `addRcdCircuit`, `addCooktopCircuit`) and its init/cleanup.
    - `deviceValuesValidated`: a C16 breaker with `timeConstant = 0.5` → `Invalid`; `= 30` → `Fits`. A relay with `timeConstant = 30` → `Fits`; `relayUpper = 260` → `Fits`; `relayUpper = 300` → `Invalid`. A breaker with `relayUpper = 260` → `Invalid`. `relayLower = 119` → `Invalid`. `relayReconnectDelay = 601` → `Invalid`. `timeConstant = qQNaN()` → `Invalid`.
    - `effectiveDeviceValues`:
      - `timeConstant(breaker) == 73`; with an override of 30, it is 30.
      - `relaySpec(relay with upper 260, lower 150, delay 30)` equals `VoltageRelaySpec{ .upper = 260, .lower = 150, .upperRecover = 255, .lowerRecover = 153, .lowDelay = 0.5, .powerUpDelay = 5, .reconnectDelay = 30, .noPower = 50 }`.
      - `relaySpec(breaker)` has no value.
      - `largestBreakerTimeConstant()` is 0 with no devices. With a C16 (73) and a relay set to 200 it is 73; with the C16 at 90 it is 90.
    - `deviceTimeConstantSetsTripTime`: `addCooktopCircuit(16, 7000)` (≈ 30 A: above 1.3·16, below the 80 A instant band) with the breaker's `timeConstant = 30`, switched on, `step(1000)`. The overload trip's time equals `secondsToHeat(30, I, pow(1.3 * 16, 2))` within `nearTripTime`'s tolerance. Copy `nearTripTime` with a τ parameter; the 73 s value would be about 2.4× later.
    - (Relay limits against the supply voltage are tested in Task 5, once the voltage can be set.)
    - `relaySettingsApplyWithoutRestartingDelay`: a relay cut off by a surge waits 15 s after the surge ends. `step(5)` into the delay, then set `relayReconnectDelay = 60` through `updateDevice`. It closes 10 s later (the old delay's remaining time), not 60 s.
  - `tst_voltagerelay.cpp`: `setSpecKeepsRunningDelay`:
    - Waiting with a 5 s power-up delay; `advance(2)`; `setSpec` with `powerUpDelay = 50`; `timeLeft() == 3`.
    - Then `setSpec` with `upper = 220`; `see(230)` → `CutOffAbove`.

- [ ] **Step 2: Run, expect FAIL** (compile errors count as red). `-R "tst_engineering|tst_voltagerelay"`

- [ ] **Step 3: Implement.**
  - Fields and validation in `placement()`, then the three `Project` functions.
  - In `simulation.cpp`:
    - `earliestThermalTrips` and `advance` use `m_project.timeConstant(d)`. The stairwell breaker keeps its type τ: pass τ beside the `ProtectionSpec` into `consider`.
    - `relaySpec()` in the anonymous namespace returns `m_project.relaySpec(d)`.
    - `seeRelays` calls `relay->setSpec(*spec)` before `see()`. `relayEvent` gets the effective spec.

- [ ] **Step 4: Run, expect PASS**, then the full suite.

- [ ] **Step 5: Commit** `F12: per-device thermal constant and relay settings`.

### Task 3: Wire values — material, current rating, heating constant

**Files:**
- Modify: `src/core/project.h`, `src/core/project.cpp`, `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_engineering.cpp`

**Interfaces:**
- Produces:
  ```cpp
  inline constexpr double MinAmpacity = 1, MaxAmpacity = 200;                   // A
  inline constexpr double MinWireTimeConstant = 10, MaxWireTimeConstant = 1000; // s
  // Wire, appended after `length`:
  Material material = Material::Copper;
  std::optional<double> ampacity;     // A; none: the catalog's for section and material
  std::optional<double> timeConstant; // s, heating; none: the catalog's wire time constant
  // WireCheck, appended:
  NoAluminiumRating, // aluminium on a section without an aluminium rating (1.5 mm²)
  InvalidOverride    // ampacity or timeConstant outside its range, or NaN
  // Project:
  [[nodiscard]] double ampacity(const Wire &wire) const;     // own, else catalog (0 if none)
  [[nodiscard]] double timeConstant(const Wire &wire) const; // own, else catalog's
  // simulation.h:
  inline constexpr double AluminiumResistivity = 0.028; // Ω·mm²/m
  ```

- [ ] **Step 1: Write the failing tests** (`tst_engineering.cpp`):
  - `wireValuesValidated`:
    - `wireCheck` gives `NoAluminiumRating` for aluminium at 1.5 and `Ok` at 2.5.
    - `InvalidOverride` for ampacity 0.5 and 201, for timeConstant 9, and for a NaN ampacity.
    - `addWire` and `updateWire` refuse each of these.
  - `effectiveWireValues`: `ampacity(copper 2.5) == 27`, `ampacity(aluminium 2.5) == 20`, with an override of 24 it is 24; `timeConstant(w) == 120`, with an override of 60 it is 60.
  - `aluminiumWiresResistMore`: `addCooktopCircuit(32, 7000, 15, 2.5)` with both 15 m load wires set to aluminium. `loadCurrent(l1)` is `near` `seriesCurrent(2·wireResistance(1, 2.5) + 2·0.028·15/2.5 + 2·Contact + loadResistance(7000))`.
  - `ownRatingAndTimeConstantHeatTheWire`: `addCooktopCircuit(32, 3000, 15, 1.5)`, so the load wire carries ≈ 13 A and C32 never trips:
    - With the defaults (Iz 19) the wire stays `Normal` after `step(1000)`.
    - With `ampacity = 10` it is `Overloaded` after `step(1000)`.
    - With `ampacity = 8` and `timeConstant = 20`, it reaches `Overheating` (13 > 1.45·8) after `step(secondsToHeat(20, I, pow(1.45·8, 2)) + 1)` and not one second before it.

- [ ] **Step 2: Run, expect FAIL.**

- [ ] **Step 3: Implement.**
  - The checks in `wireCheck`, after `InvalidLength`.
  - `resistance(wire)` uses the resistivity for the material.
  - `advance()` heats with `m_project.timeConstant(w)` and judges with `m_project.ampacity(w)`.

- [ ] **Step 4: Run, expect PASS**, then the full suite.

- [ ] **Step 5: Commit** `F12: wire material, current rating and heating constant`.

### Task 4: Load cos φ and fault resistance

**Files:**
- Modify: `src/core/project.h`, `src/core/project.cpp`, `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_engineering.cpp`

**Interfaces:**
- Produces:
  ```cpp
  inline constexpr double MinPowerFactor = 0.5;                  // project.h; up to 1
  double PlacedLoad::powerFactor = 1;                            // appended after `place`; cos φ, inductive below 1
  inline constexpr double MinFaultResistance = 0.001, MaxFaultResistance = 100000; // simulation.h, Ω
  [[nodiscard]] double Simulation::faultResistance(QStringView loadId) const;
  bool Simulation::setFaultResistance(const QString &loadId, double ohms);
  ```
  - `loadPlacement()` returns `Invalid` for a `powerFactor` outside [0.5, 1], or NaN.
  - `faultResistance()` returns the stored value, else the fault's default: `FaultResistance` for a short circuit or earth fault, `LeakageResistance` for leakage. It returns 0 without a fault.
  - `setFaultResistance()` works only on a load with a fault, with ohms in range; otherwise it returns false and stores nothing. It solves unless the value is unchanged.
  - `setFault()` to a different fault, and `reset()`, forget the stored value.

- [ ] **Step 1: Write the failing tests.**
  - `powerFactorValidated`: 0.49 → `Invalid`, 0.5 → `Fits`, 1.01 → `Invalid`, NaN → `Invalid`.
  - `powerFactorDrawsMoreCurrent`: `addCooktopCircuit(32, 3000, 15, 2.5)` with `powerFactor = 0.8`. The expected current is `std::abs(230.0 / (0.4 + R + 1.0 / y))`, where:
    - R = the series wires and contacts, as in `cooktopCurrent`;
    - `y = (3000 / 230²) · Complex(1, −0.75)` (tan φ = 0.6/0.8).
    - `loadCurrent(l1)` and `deviceCurrent(d1)` are `near` it.
  - `faultResistanceLimitsTheShort`, in `addBaseCircuit` (C10):
    - With d1 on, a short at the load trips d1 instantly (the default 0.001 Ω).
    - Second case: with d1 off, set the short and `setFaultResistance(l1, 5)`, then switch d1 on. d1 stays on, and `deviceCurrent(u"d1")` is `near` `230 / (0.4 + baseResistance() + 5)`, ≈ 42 A, under C10's 100 A.
    - (Setting a fault solves at once, so the resistance is set while d1 is off.)
  - `leakageResistanceSetsTheResidual`: RCD circuit, leakage on l1 with `setFaultResistance(l1, 23000)` set before switching the RCD on. The RCD stays on (≈ 10 mA < 30 mA). The default 1000 Ω trips it.
  - `faultResistanceFollowsTheFault`:
    - No fault: `faultResistance(l1) == 0`, and `setFaultResistance(l1, 5)` returns false.
    - With a short: the value is 0.001. After setting 5, it is 5.
    - Switching to leakage gives 1000. Removing the fault gives 0.
    - `setFaultResistance(l1, 0.0005)` returns false.
    - `reset({})` forgets the value.

- [ ] **Step 2: Run, expect FAIL.**

- [ ] **Step 3: Implement.**
  - `admittance(load)` returns `Complex`: `(P/230²)·(1 − j·tan φ)`.
  - `result.current = voltage · |y|`.
  - `solveNetwork` fault branches use `1 / faultResistance(id)`.
  - The danger event's leakage current uses `faultResistance(l.id)`.

- [ ] **Step 4: Run, expect PASS**, then the full suite.

- [ ] **Step 5: Commit** `F12: load cos φ and live fault resistance`.

### Task 5: Supply settings

**Files:**
- Modify: `src/core/project.h`, `src/core/project.cpp`, `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_engineering.cpp`

**Interfaces:**
- Produces:
  ```cpp
  inline constexpr double DefaultSupplyVoltage = 230, MinSupplyVoltage = 100, MaxSupplyVoltage = 300; // V
  inline constexpr double DefaultLoopImpedance = 0.4, MinLoopImpedance = 0.01, MaxLoopImpedance = 10; // Ω
  struct SupplySettings
  {
      double voltage = DefaultSupplyVoltage;   // V, the source's steady voltage
      double impedance = DefaultLoopImpedance; // Ω, loop impedance, on supply L (ADR 0007)
      QString upstreamCurve;                   // the stairwell breaker (ADR 0008)
      double upstreamRating = 0;               // A
      friend bool operator==(const SupplySettings &, const SupplySettings &) = default;
  };
  [[nodiscard]] const SupplySettings &Project::supplySettings() const;
  [[nodiscard]] SupplySettings Project::defaultSupplySettings() const; // 230 V, 0.4 Ω, catalog supply's breaker
  bool Project::setSupplySettings(const SupplySettings &settings);
  ```
  - A new `Project` starts with `defaultSupplySettings()`, and `replace()` takes the source's settings.
  - `setSupplySettings()` returns false and changes nothing unless:
    - every number is in range (NaN refused);
    - the curve and rating are allowed values of the catalog's `breaker` type.
  - It returns true and emits one `changed()` when anything differs. The same values return true with no signal.
  - `SupplyImpedance` is removed from `simulation.h`. `SupplyVoltage`'s comment becomes "nominal: loads' power and the energized check".

- [ ] **Step 1: Write the failing tests.**
  - `supplySettingsValidated`: defaults are `{230, 0.4, "C", 50}`. Each of these is refused: voltage 99 and 301, impedance 0.009 and 10.5, curve "K", rating 7, a NaN voltage. `{200, 2, "B", 25}` is accepted. A `QSignalSpy` on `changed` counts 1, and setting the same again counts still 1.
  - `replaceTakesSupplySettings`: a source with `{200, 2, "B", 25}`; `replace(source)` → equal. `replace(Project(catalog))` → defaults.
  - `voltageAndImpedanceSetTheCurrent`: the circuit of `tst_protection`'s `shortWithNoBreakerTripsTheStairwellBreaker` (a short with no panel breaker), with settings `{230, 2, "D", 63}`. The stairwell breaker doesn't trip: ≈ 115 A is far below D63's 1260 A. The current from supply L is `near` `230 / (2 + R + FaultOhms)`, with R that circuit's wires and contacts.
  - `upstreamBreakerSetsTheStairwellTrip`: the same short with the default C50 trips the stairwell breaker at once (`tripCause(SupplyBreakerId) == ShortCircuit`). With D63 it doesn't.
  - `lampFollowsSupplyVoltage`: a lamp-sized circuit at 200 V. `loadVoltage` and `loadCurrent` scale by 200/230 against the 230 V run, within `near`.
  - `surgeReturnsToSetVoltage`: at 210 V, `startSurge()` gives `supplyVoltage() == 350`. After `step(10)` it is 210, and the Cleared Surge event's `voltage == 210`.
  - `relayLimitsAgainstSupplyVoltage`:
    - Supply → relay → lamp at 255 V: the default relay (250) cuts off; with `relayUpper = 260` it closes after 5 s.
    - At 160 V: the default (170) cuts off after 0.5 s; with `relayLower = 150` it stays closed.

- [ ] **Step 2: Run, expect FAIL.**

- [ ] **Step 3: Implement.** `solveNetwork`, `supplyVoltage()`, `supplyBreakerCurrent()`, `tripInstantly`, `earliestThermalTrips` and `supplyBreakerProtection` read `m_project.supplySettings()` in place of `SupplyImpedance`, `SupplyVoltage` (as the source) and `supply().upstream*`.

- [ ] **Step 4: Run, expect PASS**, then the full suite.

- [ ] **Step 5: Commit** `F12: supply voltage, loop impedance and upstream breaker`.

### Task 6: Project file version 2

**Files:**
- Modify: `src/core/projectfile.h` (`ProjectFileVersion = 2`), `src/core/projectfile.cpp`
- Create: `tests/core/data/v2-engineering.panel`
- Test: `tests/core/tst_projectfile.cpp`, `tests/gui/tst_files.cpp` (version 2 → 3 in `openRefusesDamagedAndNewerFiles` only)

**Interfaces:**
- File keys, all optional, written only when set or different from the default:
  - device: `timeConstant`, `relayUpper`, `relayLower`, `relayReconnectDelay` (numbers);
  - wire: `material` (written only as `"aluminium"`; reading accepts `"copper"` and `"aluminium"`), `ampacity`, `timeConstant`;
  - load: `powerFactor` (written when ≠ 1);
  - supply: `voltage` and `impedance` (when ≠ default), and `upstreamBreaker: {curve, ratedCurrent}` (when either differs).
- A present key of the wrong JSON type refuses the file with the existing "missing or malformed field" reason. Supply settings that `setSupplySettings` refuses give `refused("supply", "settings not valid")`.
- `UpgradeSteps` gets one step, v1→v2, which only sets `version` to 2.

- [ ] **Step 1: Write the failing tests.**
  - Rename `writesVersion1Format` → `writesVersion2Format`, expecting `version` 2. Add these assertions there: the default panel's devices, wires, loads and supply contain none of the new keys.
  - "newer" row → version 3.
  - New `refuses` rows (status Refused): device `timeConstant` 0 (devices); wire `material` "gold" (wires); aluminium on the 1.5 mm² wire (wires); wire `ampacity` "x" (wires); load `powerFactor` 0.3 (loads); supply `voltage` 400 (supply); supply `upstreamBreaker.curve` "K" (supply).
  - `roundTripKeepsEngineeringValues`: set every value on `fill()`'s project:
    - device `timeConstant` 30;
    - wire aluminium 2.5 with `ampacity` 18 and `timeConstant` 60;
    - load `powerFactor` 0.8;
    - supply `{210, 1.2, "B", 40}`.
    - Write, read into a new project: devices, wires, loads and `supplySettings()` are equal.
  - `opensVersion1FixtureWithDefaults`: `v1-tutorial.panel` opens with `supplySettings() == defaultSupplySettings()`, every device without overrides, every wire copper without overrides, every `powerFactor` 1.
  - `opensVersion2Fixture`: `v2-engineering.panel` opens with the values it holds (below).
  - `tst_files`: the version 2 → 3 edit.

- [ ] **Step 2: Run, expect FAIL.**

- [ ] **Step 3: Implement** reading and writing. Then create `v2-engineering.panel`:
  - Start from `v1-tutorial.panel`'s content written as version 2.
  - QF3 (`d4`) gets curve `"B"` and `timeConstant` 40.
  - Its socket cable's L and N wires get aluminium 2.5 with `ampacity` 18.
  - The kettle gets `powerFactor` 0.95.
  - The supply gets `{"type": "supply-1p", "voltage": 220, "impedance": 1.5, "upstreamBreaker": {"curve": "C", "ratedCurrent": 40}}`.
  - Write it with a throwaway program or by hand, and make sure the test asserts exactly those values.

- [ ] **Step 4: Run, expect PASS**, then the full suite (`tst_files` included).

- [ ] **Step 5: Commit** `F12: project file version 2 with engineering values`.

### Task 7: The setting, the selectable supply, gate kinds, device rows

**Files:**
- Modify: `src/core/useraction.h`, `src/app/settings.h`, `src/app/settings.cpp`, `src/app/mainwindow.h`, `src/app/mainwindow.cpp`, `src/app/editorscene.h`, `src/app/editorscene.cpp`, `src/app/propertiespanel.h`, `src/app/propertiespanel.cpp`, `translations/electricity_ru.ts`, `translations/electricity_kk.ts`
- Create: `tests/gui/tst_engineering.cpp`. Register it with `add_gui_test(tst_engineering gui/tst_engineering.cpp)`.
- Test: `tests/gui/tst_engineering.cpp`, `tests/gui/tst_gate.cpp`, `tests/core/tst_tutorial.cpp`

**Interfaces:**
- Produces:
  ```cpp
  // UserAction::Kind: EditSupply after EditEnclosure; SetFaultResistance (id) after SetFault
  bool Settings::savedEngineeringDetails();            // false when unset
  void Settings::saveEngineeringDetails(bool shown);
  void EditorScene::setSupplySelectable(bool selectable); // off also deselects it
  [[nodiscard]] bool EditorScene::isSupplySelected() const;
  void PropertiesPanel::setEngineeringDetails(bool shown);
  ```
- Consumes: `Project::timeConstant(device)`, `relaySpec(device)`, the `PlacedDevice` fields (Task 2).

- [ ] **Step 1: Write the failing tests.**
  - `tst_tutorial.cpp`: `refusesEngineeringEdits`: during step 1, `check()` gives `Reason::NotNow` for `EditSupply`, `SetFaultResistance` (id of any load) and `EditDevice`.
  - `tst_engineering.cpp` (GUI): window per test, temporary settings as in `tst_properties`, the tutorial panel without KV1 (`addTutorialDevices`/`Wires`/`Loads`).
    - `basicViewHidesEngineering`: details off. Select QF3: `curveValueLabel` visible with "C"; `curveCombo`, `timeConstantSpin` and `deviceEngineeringLabel` hidden. Click the supply picture: `scene->isSupplySelected()` is false and `supplyBox` is hidden. Screenshot `f12-basic`.
    - `settingShowsDeviceRows`: Settings → `engineeringDetailsAction` (by `clickMenuBarItem`/`clickMenuItem`). It is checked and `Settings::savedEngineeringDetails()` is true. Select QF3: `curveCombo` visible with items B, C, D and "C" current; `curveValueLabel` hidden; `timeConstantSpin` shows 73 with suffix " s". Select KV1 (on `addRelayTutorialPanel`): `relayUpperSpin` 250, `relayLowerSpin` 170, `reconnectDelaySpin` 15. Screenshot `f12-device`.
    - `editsCurveAndTimeConstant`: choose "B" in `curveCombo`: `parameters["curve"] == "B"` and one undo step. Type "40" + Enter in `timeConstantSpin`: `timeConstant == 40`. Undo twice gives back C and no override. Typing "73" on a device without an override adds no undo step.
    - `editsRelaySettings`: on KV1, type 260 / 150 / 30. The model has the three overrides, and the read-only `relayLimitsLabel` reads "Off above 260 V and below 150 V; back on 30 s after the voltage is normal".
    - `typedTimeConstantGoesToItsDevice`: type "50" in QF3's `timeConstantSpin` without Enter, then click QF4. QF3 has 50; QF4 has none.
    - `turningOffDeselectsTheSupply`: details on, click the supply: `isSupplySelected()` and `supplyBox` visible (the box's fields come in Task 9; the box with its title is enough here). Turn details off: deselected, `propertiesHint` visible.
    - `settingPersists`: turn it on, destroy and recreate the window: the action is checked and the rows show.
    - `clickOnTrippedSupplyStillResets`, on a window without the tutorial panel:
      - Details on. Add a ceiling lamp at (0, 270), wired supply:L→l1:L and l1:N→supply:N (2.5 mm², `Project::addWire`).
      - `simulation().setFault(l1, Fault::ShortCircuit)` trips the stairwell breaker.
      - Remove the fault. Click the supply: the trip clears, and the supply isn't selected.
  - `tst_gate.cpp`: `engineeringEditsAsk`. With a refusing `RecordingGate`, typing a thermal constant asks `EditDevice` with QF3's id, leaves the model unchanged and shows the refusal hint.

- [ ] **Step 2: Run, expect FAIL.** `-R "tst_engineering|tst_gate|tst_tutorial"`

- [ ] **Step 3: Implement.**
  - The new enum kinds need no change in `Tutorial::check`: its `default` refuses them.
  - Settings functions. The `engineeringDetailsAction` goes in the Settings menu after the theme submenu, behind a separator. It is checkable and initialized from settings. `toggled` saves, calls `m_properties->setEngineeringDetails` and `m_scene->setSupplySelectable`. Its text is set in `retranslate`.
  - The supply's `PictureItem` gets `ItemIsSelectable` per the setting.
  - `PropertiesPanel`:
    - an "Engineering" heading;
    - `curveCombo` beside `curveValueLabel`, one or the other visible;
    - `timeConstantSpin` (QSpinBox 1–1000, suffix " s") for types with `protection`;
    - three relay spins (QSpinBox, suffix " V" / " s") for relays.
    - Typed device spins edit an `m_deviceId` set in `refresh()`, like `m_loadId`, and go through `allows(EditDevice)` and `UpdateDeviceCommand`.
    - Each new spin installs the event filter and joins `sendTypedValues()`.
    - An edit equal to the shown effective value adds no step.
    - A supply box with the title "Supply", shown when `isSupplySelected()`.
  - Enter the Task strings' translations.

- [ ] **Step 4: Run, expect PASS.** Open `build/screenshots/tst_engineering-f12-basic.png` and `-f12-device.png`: rows aligned, no clipped captions.

- [ ] **Step 5: Commit** `F12: Show engineering details, selectable supply, device rows`.

### Task 8: Wire rows

**Files:**
- Modify: `src/app/propertiespanel.h`, `src/app/propertiespanel.cpp`, translations
- Test: `tests/gui/tst_engineering.cpp`

**Interfaces:**
- Consumes: `Wire` fields, `WireCheck::NoAluminiumRating`, `Project::ampacity(wire)`, `timeConstant(wire)`, `largestBreakerTimeConstant()` (Tasks 2–3).

- [ ] **Step 1: Write the failing tests.**
  - `wireRowsShowDefaults`: details on. Select QF3 2 → Socket 1 L:
    - `materialCombo` shows "Copper"; `ampacitySpin` 27 with suffix " A"; `wireTimeConstantSpin` 120; `wireTimeConstantNote` hidden.
    - Select a panel wire (d3:1→d4:1): `lengthSpin` visible with 0.3 m and minimum 0.1.
    - With details off, the same panel wire hides `lengthSpin`, and a cable's `lengthSpin` minimum is 0.5.
    - Screenshot `f12-wire`.
  - `editsPanelWireLength`: type "0.8" on the panel wire. Only that wire changes, in one undo step.
  - `aluminiumOnTheSocketWire`: choose "Aluminium" on the 2.5 mm² wire: material aluminium, `ampacitySpin` 20. Choose 1.5 in `sectionCombo`: refused, hint "Aluminium wire starts at 2.5 mm².", section still 2.5. On a 1.5 mm² lamp wire, choosing Aluminium is refused with the same hint.
  - `customRatingResetsOnSectionChange`: type 24 in `ampacitySpin` → override 24. Choose 4 mm² → no override and `ampacitySpin` shows 38.
  - `undoOfMaterialRestoresCustomRating`: override 24, choose Aluminium (no override, 20), undo → copper with override 24.
  - `shortHeatingConstantShowsTheNote`: type 60 → note visible with "Shorter than a breaker's (73 s): this wire can overheat before an overload trips the breaker." Type 80 → hidden.

- [ ] **Step 2: Run, expect FAIL.**

- [ ] **Step 3: Implement.**
  - `materialCombo` with items Copper/Aluminium (data `Material`).
  - `ampacitySpin` (QSpinBox 1–200) and `wireTimeConstantSpin` (QSpinBox 10–1000).
  - The note label, under the form, comparing with `largestBreakerTimeConstant()`.
  - The length row is visible for every wire with details on; the spin's minimum is 0.1 with details on and 0.5 off.
  - `changeLength`: a wire with no cable → `UpdateWireCommand` with the new length; a cable → `SetCableLengthCommand` as today.
  - `changeSection` and the material change reset `ampacity`. They check `wireCheck(after)`: `NoAluminiumRating` → the hint and `refresh()`; `Ok` → `UpdateWireCommand`.
  - Typed wire spins go to `m_wireId`.
  - Translations.

- [ ] **Step 4: Run, expect PASS.** Check the `f12-wire` screenshot.

- [ ] **Step 5: Commit** `F12: wire material, current rating, heating constant and panel wire length`.

### Task 9: Load rows and the supply box

**Files:**
- Modify: `src/app/editcommands.h`, `src/app/editcommands.cpp`, `src/app/propertiespanel.h`, `src/app/propertiespanel.cpp`, translations
- Test: `tests/gui/tst_engineering.cpp`, `tests/gui/tst_editcommands.cpp`, `tests/gui/tst_gate.cpp`

**Interfaces:**
- Produces: `class SetSupplyCommand : public QUndoCommand { public: SetSupplyCommand(Project &project, SupplySettings after); void undo() override; void redo() override; };` It asserts `setSupplySettings` succeeds, both ways.
- Consumes: `PlacedLoad::powerFactor`, `Simulation::faultResistance`/`setFaultResistance` (Task 4), `SupplySettings`/`setSupplySettings` (Task 5), `UserAction::Kind::EditSupply`/`SetFaultResistance` (Task 7).

- [ ] **Step 1: Write the failing tests.**
  - `tst_editcommands`: `setSupplyUndoRedo`: push `{200, 2, "B", 25}`; equal; undo → defaults; redo → equal.
  - `tst_engineering`:
    - `loadRowsAndPowerFactor`: details on, select the kettle: `powerFactorSpin` 1.00. Type "0.8" → `powerFactor == 0.8`, one undo step. A socket hides `powerFactorSpin`. `faultResistanceSpin` is hidden without a fault.
    - `faultResistanceRowFollowsTheFault`:
      - Short on Socket 1 (context menu `shortCircuitAction`) while it is selected: `faultResistanceSpin` visible with 0.001 and suffix " Ω".
      - Type 5 → `faultResistance(l3) == 5`, and the undo stack count is unchanged.
      - Choose leakage → 1000.
      - Remove the fault → hidden.
      - Screenshot `f12-load`.
    - `supplyBoxEdits`: click the supply: `supplyVoltageSpin` 230, `loopImpedanceSpin` 0.40, `upstreamCurveCombo` "C", `upstreamRatingCombo` "50 A".
      - Type 210 → `supplySettings().voltage == 210` and the toolbar `supplyVoltageLabel` reads "Supply 210 V".
      - Type 2 → impedance 2.
      - Choose "B" and "25 A" → upstream B 25.
      - Four undo steps; undo all → defaults.
      - Screenshot `f12-supply`.
  - `tst_gate`: extend `engineeringEditsAsk` with `EditSupply` (typed voltage) and `SetFaultResistance` (the load's id).

- [ ] **Step 2: Run, expect FAIL.**

- [ ] **Step 3: Implement.**
  - `powerFactorSpin` (QDoubleSpinBox 0.50–1.00, 2 decimals, step 0.01) goes through `UpdateLoadCommand`.
  - `faultResistanceSpin` (QDoubleSpinBox 0.001–100000, 3 decimals) goes through `allows(SetFaultResistance)` and `Simulation::setFaultResistance`, never the undo stack. Its row follows `Simulation::solved` through a small `refreshFault()`, which sets the value only while the spin has no focus.
  - Supply box: `supplyVoltageSpin` (QSpinBox 100–300, " V"), `loopImpedanceSpin` (QDoubleSpinBox 0.01–10, 2 decimals, " Ω"), `upstreamCurveCombo` (the breaker type's curves), `upstreamRatingCombo` (the breaker type's ratings, "%1 A"). These go through `allows(EditSupply)` and `SetSupplyCommand`.
  - The panel refreshes on `Project::changed` (already connected).
  - Translations.

- [ ] **Step 4: Run, expect PASS.** Check the `f12-load` and `f12-supply` screenshots.

- [ ] **Step 5: Commit** `F12: cos φ, fault resistance and the supply box`.

### Task 10: Scenario test, screenshots, smoke run, quality gates

**Files:**
- Test: `tests/gui/tst_engineering.cpp`
- Modify: `docs/roadmap.md` (F12 ☑)

- [ ] **Step 1: Write the scenario test** `scenarioWeakSupplyAndCurve`, on the tutorial panel without KV1:
  1. Details off: assert the hidden rows and that the supply can't be selected. Screenshot `f12-1-basic`.
  2. Settings → Show engineering details. Screenshot `f12-2-details`.
  3. Click handles d1, d2, d3, d4, d5, with time paused. Click the supply and type "2" + Enter into `loopImpedanceSpin`. Short on l3 from its menu:
     - `tripCause(u"d4") == TripCause::None`;
     - `deviceCurrent(u"d4")` in (80, 160): below C16's instant 160 A, above B16's 80 A.
     - Screenshot `f12-3-weak-supply`.
     - Remove the fault.
  4. Select QF3 and choose "B" in `curveCombo`. Short on l3: `tripCause(u"d4") == TripCause::ShortCircuit`. Screenshot `f12-4-curve-b`.
  5. Undo: QF3's curve is "C". Save to a temp file through the window's save path (as `tst_files` does), New, Open: `supplySettings().impedance == 2` and QF3's curve "C".
  6. Language → Русский, then Қазақша, with QF3 selected: screenshots `f12-6-ru` and `f12-6-kk`. The captions "Тепловая постоянная времени" and "Жылулық уақыт тұрақтысы" show.

- [ ] **Step 2: Run it.** It passes on first run if Tasks 1–9 are right. If it fails, find the cause with superpowers:systematic-debugging; never edit an assertion.

- [ ] **Step 3: Full suite** `ctest --test-dir build --output-on-failure`: all pass.

- [ ] **Step 4: Inspect every `build/screenshots/tst_engineering-f12-*.png`.** Check the rows, the heading, that no text is clipped in ru and kk, and the dark theme.

- [ ] **Step 5: Smoke run.**
  ```sh
  xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/src/app/electricity & sleep 3; import -window root build/screenshots/app.png; kill $!'
  ```
  Use the binary path the build produces. Inspect `app.png`.

- [ ] **Step 6: Quality gates.** `scripts/quality_gates.sh`. It takes ~10 min: run it in the background or with a 600000 ms timeout. Every gate must be green; fix clang-tidy/cppcheck findings in the code, not by suppressions.

- [ ] **Step 7: Mark F12 ☑ in the roadmap table and commit** `F12: roadmap scenario, mark done`.
