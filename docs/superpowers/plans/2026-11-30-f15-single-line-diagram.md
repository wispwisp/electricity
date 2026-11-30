# F15 Single-Line Diagram Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** **View → Single-line diagram** opens a tab in the bottom dock with the однолинейная схема generated from the wiring. It is for an electrician who checks the panel before installing it. It shows the devices in series from the supply, one column per line with a table (purpose, cable, length, power, current), totals, and warnings wherever the phase or the neutral goes somewhere a single-line diagram can't show. Two buttons export it to one A4 page as PDF or PNG.

**Architecture:**
- **Core** (`src/core/diagram.*`, new): `traceDiagram(project)` returns a `Diagram`, which holds:
  - the tree of devices from the supply;
  - the lines, with their loads, cables and sums;
  - the warnings.

  It follows the phase through every device's contacts and each line's neutral back to the supply, by the rules in **Trace rules** below. It is pure data with no text, like `partsList()` and `resultRows()`.
- **App:**
  - `diagramtext.*` makes every text.
  - `diagramdrawing.*` lays the diagram out in millimetres and paints it with `QPainter`, on screen in theme colours and on paper in black on white.
  - `diagramprint.*` puts it on an A4 page with F14's title block, writing the PDF and the PNG through page helpers extracted from `panelprint.*`.
  - `diagrampanel.*` is the dock's widget: the drawing scaled to fit, plus the two export buttons.
  - `MainWindow` adds the dock and its View menu item.

**Tech Stack:** C++20, Qt 6.12 static (Core, Gui, Widgets, PrintSupport, all already linked), Qt Test (offscreen GUI), Xvfb smoke run.

**Spec:** `docs/superpowers/specs/2026-11-30-f15-single-line-diagram-design.md`

## Global Constraints

- **No new dependency.** No change to the project file format, the catalog, the simulation or the tutorial steps.
- **Every existing test passes unchanged**, `tst_printout` included after Task 6's extraction. New tests go in `tests/core/tst_diagram.cpp` (target `tst_diagram`) and `tests/gui/tst_diagram.cpp` (target `tst_diagramgui`, registered under the comment `# The core test is tst_diagram.`). If an existing test fails, stop and report.
- **Object names:**
  - the dock is `diagramDock` and its `toggleViewAction()` is `diagramAction`, placed in the View menu right after `partsListAction`;
  - the dock's widget is `diagramPanel`, and the widget painting the drawing is `diagramView`;
  - the buttons are `diagramPdfButton` and `diagramPngButton`;
  - the save dialogs are `exportDiagramPdfDialog` and `exportDiagramPngDialog`, and the error box is `exportErrorBox` (the same name the parts list uses).
- **Dock:**
  - features `DockWidgetClosable | DockWidgetMovable | DockWidgetFloatable` (only this dock floats);
  - `addDockWidget(Qt::BottomDockWidgetArea, …)`, then `tabifyDockWidget(m_partsListDock, m_diagramDock)`;
  - hidden at start;
  - when the action shows it, `raise()`;
  - title `tr("Single-line diagram")` in `MainWindow`; the menu item and the tab show that title;
  - it is not a tutorial action and passes through no gate.
- **Drawing:**
  - millimetres throughout;
  - designations bold, 3.5 mm high; all other text 2.5 mm;
  - lines 0.35 mm, the table grid 0.25 mm;
  - a line column 32 mm wide, the row-header column 24 mm;
  - the text height in mm must not depend on the device's dpi.
- **Colours:**
  - screen ink is `palette().color(QPalette::WindowText)` on the widget's background;
  - paper ink is `Qt::black` on white;
  - warning lines and marks are `Theme::overloadedColor()` on both;
  - a mark is a 3 mm triangle with a "!", drawn as shapes.
- **Page:**
  - F14's: A4, 15 mm margins, the title block from `titleBlockLines()` in the lower-right corner, a 5 mm gap, orientation by the larger scale, the PDF at 300 dpi and the PNG at 200 dpi (1654 × 2339 in portrait, swapped in landscape, white, 7874 dots per metre);
  - the diagram's scale on the page is `min(1, fit)`: a small diagram keeps its true size and is never enlarged;
  - on screen it is fitted to the view, at most 2 × true size at the view's `logicalDpiX()`.
- **Numbers**, all in `QLocale(languageCode(currentLanguage()))`:
  - power: `toString(qRound(power))` with `QLocale::OmitGroupSeparator` ("4340");
  - current: `currentText()` ("0.09 A", "4.87 A", "13.9 A");
  - length: `toString(length)` ("30", "15.5");
  - section: `toString(section)` ("2.5", "2,5").
- **Strings, English source.** Enter these translations exactly. Run `cmake --build build --target update_translations` in each task that adds strings.

  Context `DiagramText`:

  | English | Russian | Kazakh |
  |---|---|---|
  | Supply %1 V | Ввод %1 В | Кіріс %1 В |
  | Feed %1 mm² | Провод ввода %1 мм² | Кіріс сымы %1 мм² |
  | Total %1, %2 | Всего %1, %2 | Барлығы %1, %2 |
  | %1 m | %1 м | %1 м |
  | Line | Линия | Желі |
  | Purpose | Назначение | Мақсат |
  | Cable | Кабель | Кабель |
  | Length | Длина | Ұзындық |
  | Power | Мощность | Қуат |
  | Current | Ток | Ток |
  | Spare | Резерв | Резерв |
  | bypassed: a wire joins its input and output | зашунтирован: провод соединяет вход и выход | айналып өтілген: сым кірісі мен шығысын қосады |
  | loop in the wiring | замкнутый контур в проводке | сымдарда тұйық контур |
  | fed from both %1 and %2 | питание и от %1, и от %2 | қорек әрі %1, әрі %2 арқылы келеді |
  | no feed | нет питания | қорек жоқ |
  | no N | нет N | N жоқ |
  | N bypasses %1 | N в обход %1 | N %1 айналып өтеді |
  | N goes through %1 | N проходит через %1 | N %1 арқылы өтеді |
  | L joined to N | L соединён с N | L N-ге қосылған |
  | L and N swapped | L и N перепутаны | L мен N ауыстырылған |

  Reused through `QCoreApplication::translate`, with no new entries:
  - `("PaletteWidget", "%1 W")`;
  - `("EventText", "%1 mA")`;
  - `("PartsListText", "type %1")`;
  - `("EventText", "Supply")`.

  Context `DiagramPanel`:

  | English | Russian | Kazakh |
  |---|---|---|
  | Export PDF… | Экспорт в PDF… | PDF-ке экспорттау… |
  | Export PNG… | Экспорт в PNG… | PNG-ге экспорттау… |
  | Export diagram as PDF | Экспорт схемы в PDF | Сұлбаны PDF-ке экспорттау |
  | Export diagram as PNG | Экспорт схемы в PNG | Сұлбаны PNG-ге экспорттау |
  | %1 - diagram | %1 - схема | %1 - сұлба |

  Reused:
  - `("PartsListPanel", "Untitled")`;
  - `("PartsListPanel", "Can't save %1: %2")`;
  - `("PartsListPanel", "PDF files (*.pdf)")`;
  - `("MainWindow", "PNG images (*.png)")`.

  Context `MainWindow`:

  | English | Russian | Kazakh |
  |---|---|---|
  | Single-line diagram | Однолинейная схема | Бір сызықты сұлба |

- **Warning text** = the object's name + ": " + the problem.
  - Names:
    - a line is `loadsText()` of its loads;
    - a device is its designation;
    - the supply is the reused "Supply".
  - A NeutralMismatch's two parts are joined with "; ".
  - Devices inside one part are joined with ", ".
- **Red/green TDD:** run every new test red before writing code. Never weaken a test.
- **Commands:**
  - Build: `cmake --build build`.
  - One test: `ctest --test-dir build --output-on-failure -R tst_diagram`.
  - Full suite: `ctest --test-dir build --output-on-failure`.
  - Quality gates: `scripts/quality_gates.sh`, about 10 minutes, so run it with a 600000 ms timeout or in the background.
- **Commits:** every message starts with `F15: ` and ends with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never `git push`.
- **File-dialog tests** read and write the real `~/.config/QtProject.conf` (`lastVisited`). Point `QSettings::NativeFormat` at a temp dir as `tst_partslist` does, and always type a full absolute path. Copy `onModal`, `typeText`, `fileNameField`, `typeInFileDialog` and `readAll` from `tests/gui/tst_partslist.cpp` into the new GUI test's anonymous namespace (each GUI test file keeps its own copies).

## Review Focus

- **An empty socket line**, with sockets wired and nothing plugged in. The line reads "Socket 1–2", 0 W, "0.00 A", with no brackets, and is not Spare. Task 1 `emptySocketLine`, Task 4 `emptySocketLineCells`.
- **A breaker just dropped on the rail and not wired.** "QF5: no feed" appears, it isn't drawn, and nothing crashes. Task 2 `noFeedDevice`.
- **Deleting QD1 while the tab is open.** The diagram follows: QF2–QF4 show "no feed" and nothing refers to a removed id. Task 7 `followsDeletedDevice`.
- **A 36-module enclosure with 15 one-lamp lines** (its bars have 16 holes). Still one page, the drawing inside the printable area and clear of the title block, and no two texts overlap. Task 5 `manyLinesDontOverlap`, Task 6 `manyLinesFitOnePage`.
- **Switching the language while the tab is open.** The texts change at once: "Розетка 1–2 (Телевизор, Кондиционер)", "Всего 4340 Вт, 18,9 А". Task 7 `tabTranslates`.

## Trace rules

These rules define `traceDiagram()`, built across Tasks 1–3. Each task's tests cover the rules it names.

1. **Nets.**
   - A conductor key is a terminal id, except that every hole of a bar shares one key: "nbar" or "pebar".
   - Union the keys joined by a wire or by a device variant's `links` entry. Each union is a *net*.
   - Plugged appliances have no terminals; they belong to their socket.
2. **N anchor.**
   - A net is *N-anchored* if it holds a supply, bar or device terminal whose catalog role is `Conductor::N`: supply:N, the N bar, and N1/N2 of the RCD, RCBO and voltage relay.
   - Load terminals never anchor.
3. **Phase trace (Task 1, warnings in Task 2).** Breadth-first over nets, starting at net(supply:L), whose feeder is the supply node, `nodes[0]`.
   - **If net(supply:L) is N-anchored**, emit `LineToNeutral` with no objects. Nothing else is traced or warned, and the diagram is the supply node alone.
   - **For each net X taken from the queue**, walk the devices not yet in the tree, in (row, module) order. For each one, look at its contacts in catalog order. The first contact with an end in X feeds the device: that contact is its *L pole*, and the other end's net Y is its *output*. The device becomes a child node of X's feeder. Then:
     - **Y == X:** `Bypassed{device}`. The node is marked and gets no line and no children.
     - **Y was already reached:** if Y holds the L terminal of a wired load, emit `TwoFeeds{feeder of Y, device}` with `line` = Y's line, and mark both nodes and the line. Otherwise emit `Loop{device}` and mark the node. Either way the node gets no line and no children.
     - **Y is N-anchored:** `LineToNeutral{device}`, and the node is marked. Y counts as reached and its loads form the node's line, but that line gets no N check. Y is not searched further and never gets a Spare line.
     - **Otherwise:** Y is reached and queued.
   - A device's other contacts are never followed by the phase trace.
4. **Loads (Task 1, warnings in Task 2).** For each wired load, in `loads()` order:
   - L terminal in a reached net, and N terminal in a different reached net that isn't N-anchored: `TwoFeeds{feeder of the L net, feeder of the N net}`. The load is fed from the L net, and that line is marked.
   - Otherwise, L terminal in a reached net: fed from it.
   - Otherwise, N terminal in a reached net that isn't N-anchored: fed from it, and `Swapped{load}`; that line is marked.
   - Otherwise: not fed.
5. **Lines (Task 1).**
   - Each reached net with fed loads is a line: the supply net's, or a device output's.
   - A device whose output (not N-anchored) has no fed loads and feeds no device gets a *Spare* line, with no loads.
   - `ownBreaker` is true when the line's device feeds no device.
   - Lines are ordered depth-first from the supply node: a node's line, then each child's subtree, in children order.
   - Each line's `appliances` are the loads plugged into its sockets, in `loads()` order.
6. **No feed (Task 2).**
   - Each device not in the tree gets `NoFeed{device}`, in (row, module) order.
   - The wired loads that aren't fed are grouped by the net of their L terminal: one `NoFeed{ids in loads() order}` per group, the groups ordered by their first load.
   - Neither is drawn.
7. **Neutral (Task 3).** For each line that has loads and isn't on an N-anchored output:
   - **Its N nets** are the nets of its loads' N terminals, or the L terminal for a Swapped load.
   - **The N graph** joins nets by every device contact except the L pole of a device in the tree.
   - **NoNeutral:** the loads whose N net doesn't reach net(supply:N) in the N graph give `NoNeutral{those loads}` with `line`, and the line is marked. Only the loads that do reach take part in the next check.
   - **The two-pole devices** are the devices in the tree whose variant has two or more contacts. Their *N poles* are their contacts other than the L pole. The voltage relay has one contact and is never one.
   - **`bypassed`:** each two-pole device on the line's path (the line's device and its ancestors) such that, with that device's N poles removed, the line's N nets still reach net(supply:N).
   - **`through`:** each two-pole device not on the path such that, with its N poles removed, the line's N nets reach one end of one of its N poles, and the other end reaches net(supply:N).
   - **NeutralMismatch:** either list non-empty gives `NeutralMismatch{line, bypassed, through}`, each list in (row, module) order, and the line is marked.
8. **Sums (Task 1).**
   - A line's power is the sum of its loads' and appliances' `power`, on or off.
   - A line's current is |Σ P·(1 + j·tan φ)| / `supplySettings().voltage`, with tan φ from each load's `powerFactor`. The totals are the same sums over every line.
   - A line's cables: for each wire with an end on one of the line's loads, take `project.cableWires(from, to)`, once per cable across the whole diagram, so a cable shared by two lines goes to the first.
     - A cable's make-up is its wires' sections, largest first, and Aluminium if any of its wires is.
     - `cables` keeps the distinct make-ups, ordered by each one's first wire in `wires()`.
     - `length` is the sum of every cable's length, which is its first wire's length.
   - `feedSection` and `feedMaterial` come from the first wire in `wires()` with an end at supply:L; the section is 0 if there is none.
9. **Warning order:**
   - the phase trace, as found;
   - then the loads' `TwoFeeds` and `Swapped`, in `loads()` order;
   - then `NoFeed`;
   - then, line by line in `lines` order, `NoNeutral` and then `NeutralMismatch`.

---

### Task 1: ADR 0038, roadmap, the phase trace, lines and sums

**Files:**
- Create `docs/adr/0038-single-line-diagram.md`. Modify `docs/adr/README.md` (add a row) and `docs/roadmap.md`. In the roadmap's F15 section: status ◐; a Design line and a decisions line as F14 has; the scenario reads "QF1 → KV1 → QD1 → QF2/QF3/QF4".
- Create `src/core/diagram.h`/`.cpp`, and add both to `panelcore` in `src/core/CMakeLists.txt`.
- Create `tests/core/tst_diagram.cpp`, and register `add_core_test(tst_diagram core/tst_diagram.cpp)`.

**Interfaces:**
- Produces (`diagram.h`):
  ```cpp
  // A cable of a line (ADR 0028's cable rule), by its make-up.
  struct DiagramCable
  {
      QList<double> sections;               // mm², one per wire, largest first
      Material material = Material::Copper; // Aluminium if any of its wires is
      friend bool operator==(const DiagramCable &, const DiagramCable &) = default;
  };

  // The fed loads on one output, or a Spare output (no loads).
  struct DiagramLine
  {
      QString device;             // the device whose output feeds it; "" for the supply
      bool ownBreaker = false;    // the device feeds no other device
      QStringList loads;          // wired loads, in loads() order
      QStringList appliances;     // plugged into those loads, in loads() order
      QList<DiagramCable> cables; // distinct make-ups
      double length = 0;          // m
      double power = 0;           // W
      double current = 0;         // A
      bool marked = false;        // a warning concerns it
  };

  struct DiagramNode
  {
      QString device;      // "" for the supply, nodes[0]
      QList<int> children; // node indexes, by (row, module)
      int line = -1;       // index in Diagram::lines of its output's line; -1 if none
      bool marked = false;
  };

  struct DiagramWarning
  {
      enum class Kind : std::uint8_t {
          Bypassed, Loop, TwoFeeds, LineToNeutral, Swapped, NoFeed, NoNeutral, NeutralMismatch
      };
      Kind kind = Kind::NoFeed;
      QStringList objects{};  // the devices or loads it names (Trace rules); none: the supply
      int line = -1;          // TwoFeeds, Swapped, NoNeutral, NeutralMismatch
      QStringList bypassed{}; // NeutralMismatch
      QStringList through{};  // NeutralMismatch
      friend bool operator==(const DiagramWarning &, const DiagramWarning &) = default;
  };

  // The single-line diagram traced from the design (ADR 0038); switch states play no part.
  struct Diagram
  {
      QList<DiagramNode> nodes; // nodes[0] is the supply
      QList<DiagramLine> lines;
      QList<DiagramWarning> warnings;
      double feedSection = 0; // mm²; 0 if nothing is wired to supply:L
      Material feedMaterial = Material::Copper;
      double power = 0;   // W, every line
      double current = 0; // A
  };

  [[nodiscard]] Diagram traceDiagram(const Project &project);
  // the index in diagram.nodes of the device's node; -1 if it isn't in the tree
  [[nodiscard]] int nodeOf(const Diagram &diagram, const QString &deviceId);
  ```
- Test fixture in `tests/core/tst_diagram.cpp`:
  - Copy `addDevice`, `addLoad`, `plugIn`, `addWire` and `addCable` from `tests/core/tst_partslist.cpp`.
  - Add `QString wireBetween(const Project &, const QString &from, const QString &to)`, which returns the id of the wire with those ends in either direction and calls `qFatal` if there is none.
  - Add `void relayTutorialPanel(Project &, bool withLoads = true)`. It builds the same devices, wires, loads and ids as `addRelayTutorialPanel` + `addTutorialLoads` in `tests/gui/editorhelpers.cpp`:
    - devices d1 QF1, d2 QD1, d3 QF2, d4 QF3, d5 QF4 and d6 KV1;
    - loads l1–l6 wired, l7 TV and l8 air conditioner in l3 and l4 place 1, l9 kettle and l10 microwave in l5;
    - every load wire 15 m.

- [ ] **Step 1: Write the ADR, the README row and the roadmap edit.** ADR 0038, "Single-line diagram". It refines 0015 and records:
  - The trace is core data, `traceDiagram()`, with text in the app.
  - It uses the simulation's connectivity:
    - bars are one conductor;
    - `links` are always joined;
    - contacts are taken as closed;
    - appliances belong to their socket.
  - The phase is followed breadth-first through each device's first contact reached (its L pole). Jumpered breakers become siblings.
  - The neutral of each line must pass through the same two-pole devices (two or more contacts) as its L, no more and no fewer. The voltage relay's N, being a link, is never checked.
  - N anchors come from catalog roles.
  - The warning kinds and when each fires (Trace rules 3–7).
  - Line purpose comes from the loads, with no typed names and no file change.
  - Power counts every plugged appliance; current is calculated, not simulated.
  - The drawing is one `QPainter` routine in mm, shared by the tab and the page.
  - The page reuses F14's layout, title block and writers, at scale `min(1, fit)`.
  - The dock is floatable, tabbed with Parts list, and not a tutorial action.
  - Rejected alternatives:
    - scene items, like the editor (nothing to select, and a second print look);
    - generated SVG (text measurement and translation);
    - tracing L only (hides N mistakes, owner 2026-11-30).
  - Consequences:
    - F17's three phases need the trace to follow each phase;
    - a new device type with an N pole is a two-pole device automatically;
    - a new catalog terminal with role N anchors.

- [ ] **Step 2: Write the failing tests.**
  ```cpp
  void tutorialTree();
  // relayTutorialPanel(p): nodes[0].device == "" and nodes[0].children == {nodeOf(d, "d1")};
  // d1's children {d6}; d6's {d2}; d2's {d3, d4, d5} (siblings, not a chain); d3–d5 have none;
  // nodes.size() == 7

  void tutorialLines();
  // lines.size() == 3; devices "d3", "d4", "d5", all ownBreaker; nodes of d3–d5 have line 0, 1, 2;
  //   d1, d2, d6 and the supply have line -1
  // d3: loads {l1, l2}, appliances {}, cables {DiagramCable{{1.5, 1.5, 1.5}, Copper}}, length 30,
  //     power 20, current 20 / 230.0
  // d4: loads {l3, l4}, appliances {l7, l8}, cables {{{2.5, 2.5, 2.5}, Copper}}, length 30,
  //     power 1120, current 1120 / 230.0
  // d5: loads {l5, l6}, appliances {l9, l10}, length 30, power 3200, current 3200 / 230.0
  // feedSection 10, feedMaterial Copper, power 4340, current 4340 / 230.0 (all doubles ± 1e-9);
  // warnings.isEmpty()

  void feedIntoBottomTerminals();
  // one breaker-1p-c16 d1 at (0, 0); supply:L→d1:2, supply:N→nbar:1, supply:PE→pebar:1;
  // socket l1 by addCable(d1:1, nbar:2, pebar:2, l1, 15, 2.5):
  //   nodes[0].children == {d1's node}; lines == one line, device d1, loads {l1}; no warnings

  void spareBreakers();
  // relayTutorialPanel(p, false): three lines d3, d4, d5, each loads empty, ownBreaker, power 0

  void emptySocketLine();                       // Review Focus
  // relayTutorialPanel(p); remove l7 and l8: d4's line loads {l3, l4}, appliances {}, power 0,
  // current 0, still a line with loads (not Spare)

  void loadOnRcdOutput();
  // relayTutorialPanel(p); socket l11 at (418.5, 270), addCable(d2:2, nbar:5, pebar:5, l11, 15, 2.5):
  // d2's node line == 0: device d2, ownBreaker false, loads {l11}; then lines d3, d4, d5;
  // totals unchanged (a socket has no power)

  void powerFactorSetsCurrent();
  // supply→d1 breaker-2p-c40 (0,0) (L→1, N→3, PE→pebar:1), d1:2→d2:1 for breaker-1p-c32 d2 (0,2),
  // d1:4→nbar:1; cooktop l1 (power 7000, powerFactor 0.8 by updateLoad) by
  // addCable(d2:2, nbar:2, pebar:2, l1, 20, 6); lamp l2 by addCable(l1:L, l1:N, l1:PE, l2, 5, 1.5)
  // (both at free spots below the enclosure; addLoad's qFatal says if a spot is taken):
  //   d2's line: power 7010, current == std::abs(std::complex<double>(7010, 5250)) / 230 (± 1e-9),
  //   cables {{{6, 6, 6}, Copper}, {{1.5, 1.5, 1.5}, Copper}}, length 25

  void missingPeIsTwoCores();
  // relayTutorialPanel(p); remove wire pebar:2→l1:PE: d3's cables
  // {{{1.5, 1.5}, Copper}, {{1.5, 1.5, 1.5}, Copper}}, length 30

  void mixedSectionCable();
  // relayTutorialPanel(p); the wire nbar:3→l3:N set to section 1.5 by updateWire:
  // d4's cables {{{2.5, 2.5, 1.5}, Copper}, {{2.5, 2.5, 2.5}, Copper}}

  void aluminiumCable();
  // relayTutorialPanel(p); the three wires of the cable to l3 set to Material::Aluminium:
  // d4's cables {{{2.5, 2.5, 2.5}, Aluminium}, {{2.5, 2.5, 2.5}, Copper}}

  void supplyVoltageSetsCurrent();
  // relayTutorialPanel(p); setSupplySettings with voltage 220: current == 4340 / 220.0

  void emptyProject();
  // nodes.size() == 1, lines empty, warnings empty, feedSection 0
  ```

- [ ] **Step 3: Run them and see them fail.** The build fails on `core/diagram.h`. Add the header and a `traceDiagram` returning `{}`, then see the assertions fail.

- [ ] **Step 4: Implement Trace rules 1, 2, 3 (with no warnings yet), 4 (feeding only), 5 and 8 in `diagram.cpp`.** Pick a union-find or a map of terminal → net index. The nets come from `project.terminalIds()`, the wires, and each variant's `links`.

- [ ] **Step 5: Run `tst_diagram` and the full suite.** Expected: all PASS.

- [ ] **Step 6: Commit.** Message: `F15: ADR 0038, roadmap, the phase trace with lines and sums`.

### Task 2: Phase warnings

**Files:**
- Modify `src/core/diagram.cpp`.
- Test: `tests/core/tst_diagram.cpp`.

**Interfaces:**
- Consumes: Task 1's types.
- Produces the warnings of Trace rules 3, 4 and 6, the `marked` flags, and the order of rule 9.

- [ ] **Step 1: Write the failing tests.** `W(kind, objects, line = -1)` is a local helper that builds a `DiagramWarning`.
  ```cpp
  void bypassedRelay();
  // relayTutorialPanel(p) + wire d1:2→d2:1 (10): warnings == {W(Bypassed, {"d6"})};
  // d6's node marked, line -1, no children; d1's children == {d6, d2}; lines still d3, d4, d5

  void loopBackUpstream();
  // relayTutorialPanel(p, false) + wire d5:2→d6:1: warnings == {W(Loop, {"d5"})}; d5's node
  // marked, line -1; lines d3, d4 only

  void twoBreakersFeedOneLine();
  // relayTutorialPanel(p) + wire d5:2→l4:L (2.5): warnings == {W(TwoFeeds, {"d4", "d5"}, 1)};
  // lines d3, d4; d4's line loads {l3, l4, l5, l6} and marked; d4's and d5's nodes marked

  void loadBetweenTwoLines();
  // relayTutorialPanel(p); lamp l11 at (418.5, 270): wires d3:2→l11:L, d4:2→l11:N,
  // pebar:5→l11:PE (1.5): warnings starts with W(TwoFeeds, {"d3", "d4"}, 0); l11 in d3's line

  void lineToNeutral();
  // relayTutorialPanel(p); remove d3:2→l1:L; wire d3:2→nbar:5:
  // warnings == {W(LineToNeutral, {"d3"}), W(NoFeed, {"l1", "l2"})}; d3's node marked, line -1;
  // lines d4, d5

  void shortAtSocketIsLineToNeutral();
  // relayTutorialPanel(p) + wire l4:L→l4:N (2.5): warnings == {W(LineToNeutral, {"d4"})};
  // d4's line has loads {l3, l4} (drawn) and no N warning follows

  void supplyJoinedToNeutral();
  // relayTutorialPanel(p, false) + wire supply:L→nbar:5: warnings == {W(LineToNeutral, {})};
  // nodes.size() == 1; lines empty

  void swappedLoad();
  // relayTutorialPanel(p); remove d3:2→l1:L and nbar:2→l1:N; wires d3:2→l1:N, nbar:2→l1:L:
  // warnings == {W(Swapped, {"l1"}, 0), W(Swapped, {"l2"}, 0)}; d3's line loads {l1, l2}, marked

  void noFeedDevice();                          // Review Focus
  // relayTutorialPanel(p) + breaker-1p-c16 at (0, 9), unwired (d7):
  // warnings == {W(NoFeed, {"d7"})}; nodeOf(d, "d7") == -1

  void noFeedLoads();
  // relayTutorialPanel(p); remove d5:2→l5:L: warnings == {W(NoFeed, {"l5", "l6"})};
  // d5's line loads empty (Spare)
  ```

- [ ] **Step 2: Run them and see them fail** on their assertions.

- [ ] **Step 3: Implement the warnings and marks.**

- [ ] **Step 4: Run `tst_diagram` and the full suite.** Expected: all PASS.

- [ ] **Step 5: Commit.** Message: `F15: loops, two feeds, no feed, L joined to N and swapped loads`.

### Task 3: The neutral

**Files:**
- Modify `src/core/diagram.cpp`.
- Test: `tests/core/tst_diagram.cpp`.

**Interfaces:**
- Produces Trace rule 7.
- `NeutralMismatch` has `objects` empty; its line is in `line`, and its devices are in `bypassed` and `through`.

- [ ] **Step 1: Write the failing tests.** `N(line, bypassed, through)` is a local helper that builds a NeutralMismatch.
  ```cpp
  void neutralBypassesRcd();
  // relayTutorialPanel(p); remove nbar:3→l3:N; wire d2:N1→l3:N (2.5):
  // warnings == {N(1, {"d2"}, {})}; lines[1].marked

  void neutralBypassesTwoPoleBreaker();
  // relayTutorialPanel(p); remove nbar:3→l3:N; wire supply:N→l3:N: warnings == {N(1, {"d1", "d2"}, {})}

  void neutralBypassesRcbo();
  // breaker-2p-c40 d1 (0,0) and rcbo-c16-30 d2 (0,2); supply:L→d1:1, supply:N→d1:3,
  // supply:PE→pebar:1, d1:2→d2:1, d1:4→d2:N1, d2:N2→nbar:1; socket l1 by
  // addCable(d2:2, d1:4, pebar:2, l1, 15, 2.5): warnings == {N(0, {"d2"}, {})}

  void lightingOutsideRcd();
  // relayTutorialPanel(p); remove d2:2→d3:1 and d3:1→d4:1; wires d6:2→d3:1 and d2:2→d4:1 (6):
  // d6's children {d2, d3}; the line of d3 has index i; warnings == {N(i, {}, {"d2"})}

  void twoRcdsShareNBar();
  // relayTutorialPanel(p) + rcd-2p-40-30 at (0, 9) (d7, QD2); wires d6:2→d7:1, d6:N2→d7:N1,
  // d7:N2→nbar:5 (10); remove d4:1→d5:1; wire d7:2→d5:1 (6):
  // one NeutralMismatch per line: d3's and d4's {bypassed {"d2"}, through {"d7"}},
  // d5's {bypassed {"d7"}, through {"d2"}}; warnings.size() == 3

  void relayNeutralNotChecked();
  // relayTutorialPanel(p); remove d6:N2→d2:N1; wire d1:4→d2:N1: warnings empty;
  // then also remove d1:4→d6:N1 (the relay has no N at all): warnings still empty

  void lineWithoutNeutral();
  // relayTutorialPanel(p); remove nbar:2→l1:N: warnings == {W(NoNeutral, {"l1", "l2"}, 0)};
  // lines[0].marked
  ```

- [ ] **Step 2: Run them and see them fail.**

- [ ] **Step 3: Implement Trace rule 7.** The reach checks are breadth-first searches over the N graph, each with a set of removed contacts.

- [ ] **Step 4: Run `tst_diagram` and the full suite, including `tutorialLines` (no warnings on the correct panel).** Expected: all PASS.

- [ ] **Step 5: Commit.** Message: `F15: the neutral of each line through the same two-pole devices as its phase`.

### Task 4: Diagram texts

**Files:**
- Create `src/app/diagramtext.h`/`.cpp`, and add both to `electricity_lib` in `src/app/CMakeLists.txt`.
- Create `tests/gui/tst_diagram.cpp`, and register `add_gui_test(tst_diagramgui gui/tst_diagram.cpp)` under `# The core test is tst_diagram.`.

**Interfaces:**
- Consumes: `traceDiagram`, `loadCaption` (`editorscene.h`), `catalogText`, `currentText`, `ratingText`, `languageCode(currentLanguage())`, `objectName()` (`eventtext.h`, for "Supply").
- Produces (`diagramtext.h`), all in the current language:
  ```cpp
  // "Lamp 1–2", "Socket 1–2 (TV, Air conditioner)", "Lamp 1; Socket 1, 3": per load type in order
  // of first appearance, its translated caption and the loads' numbers ascending, a run of two or
  // more consecutive numbers as "a–b" (en dash), joined by ", "; types joined by "; "; the
  // appliances' translated names in brackets, joined by ", "
  [[nodiscard]] QString loadsText(const Project &project, const QStringList &loads,
                                  const QStringList &appliances = {});
  // "3×2.5", "2×2.5+1×1.5" (sections largest first, grouped), then " Al" when aluminium
  [[nodiscard]] QString cableText(const DiagramCable &cable);
  // {"QF1", "C40 2P"}, {"KV1", "63 A 1P+N"}, {"QD1", "40 A 2P", "30 mA, type A"}
  [[nodiscard]] QStringList deviceLabel(const Project &project, const QString &deviceId);
  // {"Supply 230 V", "Feed 10 mm²", "Total 4340 W, 18.9 A"}; no Feed line when feedSection is 0
  [[nodiscard]] QStringList supplyLines(const Project &project, const Diagram &diagram);
  // {"Line", "Purpose", "Cable", "Length", "Power", "Current"}
  [[nodiscard]] QStringList rowHeaders();
  // in rowHeaders() order: {"QF2 C10", "Lamp 1–2", "3×1.5", "30 m", "20 W", "0.09 A"}; the Line
  // cell empty unless ownBreaker; a Spare line {"QF5 C16", "Spare", "", "", "", ""}; cables
  // joined by ", "
  [[nodiscard]] QStringList lineCells(const Project &project, const DiagramLine &line);
  // Global Constraints, Warning text
  [[nodiscard]] QString warningText(const Project &project, const Diagram &diagram,
                                    const DiagramWarning &warning);
  ```
- The `Feed` section uses `QLocale::toString(section)` plus " Al" when aluminium.

- [ ] **Step 1: Write the failing tests.**
  - `initTestCase` as in `tst_printout`: temporary settings, English, `setupApplication`.
  - The fixture `panel(Project &)` = `addRelayTutorialPanel` + `addTutorialLoads`.
  ```cpp
  void loadsTexts();
  // loadsText(p, {"l1", "l2"}) == "Lamp 1–2"; (p, {"l3", "l4"}, {"l7", "l8"}) ==
  // "Socket 1–2 (TV, Air conditioner)"; (p, {"l1", "l3", "l5"}) == "Lamp 1; Socket 1, 3";
  // (p, {"l3", "l4", "l5"}) == "Socket 1–3"; (p, {"l4"}) == "Socket 2"

  void cableTexts();
  // {{2.5,2.5,2.5}, Copper} "3×2.5"; {{1.5,1.5}, Copper} "2×1.5"; {{2.5,2.5,1.5}, Copper}
  // "2×2.5+1×1.5"; {{2.5,2.5,2.5}, Aluminium} "3×2.5 Al"; Russian: {{2.5,2.5,2.5}} "3×2,5"

  void deviceLabels();
  // d1 {"QF1", "C40 2P"}; d6 {"KV1", "63 A 1P+N"}; d2 {"QD1", "40 A 2P", "30 mA, type A"};
  // d3 {"QF2", "C10 1P"}

  void supplyAndCells();
  // d = traceDiagram(p): supplyLines == {"Supply 230 V", "Feed 10 mm²", "Total 4340 W, 18.9 A"};
  // lineCells(lines[0]) == {"QF2 C10", "Lamp 1–2", "3×1.5", "30 m", "20 W", "0.09 A"};
  // lineCells(lines[1]) == {"QF3 C16", "Socket 1–2 (TV, Air conditioner)", "3×2.5", "30 m",
  //   "1120 W", "4.87 A"}; lines[2] current cell "13.9 A"
  // empty project: supplyLines == {"Supply 230 V", "Total 0 W, 0.00 A"}

  void emptySocketLineCells();                  // Review Focus
  // remove l7 and l8: lineCells(d4's line) == {"QF3 C16", "Socket 1–2", "3×2.5", "30 m", "0 W",
  // "0.00 A"}

  void spareCells();
  // a project with only addRelayTutorialPanel: lineCells(lines[0]) ==
  // {"QF2 C10", "Spare", "", "", "", ""}

  void warningTexts();
  // d = traceDiagram(p) on panel(p); each warning built by hand (copy the core test's W and N
  // helpers), then warningText(p, d, w) ==
  //   W(Bypassed, {"d6"})          "KV1: bypassed: a wire joins its input and output"
  //   W(Loop, {"d5"})              "QF4: loop in the wiring"
  //   W(TwoFeeds, {"d4", "d5"}, 1) "Socket 1–2: fed from both QF3 and QF4" (line names use loads
  //                                only, never appliances)
  //   W(NoFeed, {"l5", "l6"})      "Socket 3–4: no feed";  W(NoFeed, {"d3"}) "QF2: no feed"
  //   W(NoNeutral, {"l1", "l2"}, 0) "Lamp 1–2: no N"
  //   N(1, {"d2"}, {})             "Socket 1–2: N bypasses QD1"
  //   N(0, {"d1", "d2"}, {"d6"})   "Lamp 1–2: N bypasses QF1, QD1; N goes through KV1"
  //   W(LineToNeutral, {"d3"})     "QF2: L joined to N";  W(LineToNeutral, {}) "Supply: L joined to N"
  //   W(Swapped, {"l1"}, 0)        "Lamp 1: L and N swapped"

  void russianTexts();
  // installLanguage(Russian): loadsText(p, {"l3","l4"}, {"l7","l8"}) ==
  // "Розетка 1–2 (Телевизор, Кондиционер)"; supplyLines starts {"Ввод 230 В",
  // "Провод ввода 10 мм²", "Всего 4340 Вт, 18,9 А"}; NeutralMismatch text
  // "Розетка 1–2: N в обход QD1"; restore English
  ```

- [ ] **Step 2: Run them and see them fail.** The build fails on `diagramtext.h`. Add stubs, then see the assertions fail.

- [ ] **Step 3: Implement `diagramtext.cpp`.** Then run `update_translations` and enter the `DiagramText` translations.

- [ ] **Step 4: Run `tst_diagramgui` and the full suite, including `translations_complete`.** Expected: all PASS.

- [ ] **Step 5: Commit.** Message: `F15: diagram texts`.

### Task 5: The drawing

**Files:**
- Create `src/app/diagramdrawing.h`/`.cpp`, and add them to `electricity_lib`.
- Test: `tests/gui/tst_diagram.cpp`.

**Interfaces:**
- Consumes (Task 4): every `diagramtext.h` function.
- Produces:
  ```cpp
  struct DiagramColors
  {
      QColor ink;
      QColor warning; // Theme::overloadedColor()
  };

  struct DiagramLabel
  {
      QString text;
      QRectF rect; // mm
      bool bold = false;
      bool warning = false;
  };

  // The diagram laid out in mm (ADR 0038), top to bottom: the warning lines, the supply lines, the
  // devices in series, the branches, the line table with its row headers on the left.
  class DiagramDrawing
  {
  public:
      DiagramDrawing(const Project &project, Diagram diagram); // texts made now, in the current language
      [[nodiscard]] const Diagram &diagram() const;
      [[nodiscard]] QSizeF size() const;                   // mm, the bounds of everything drawn
      [[nodiscard]] const QList<DiagramLabel> &labels() const;
      [[nodiscard]] const QList<QRectF> &marks() const;    // mm: one per warning line, marked node
                                                           // and marked line column
      // Paints at scale = min(target.width() / size().width(), target.height() / size().height()),
      // top-centred in target, in device coordinates.
      void paint(QPainter &painter, const QRectF &target, const DiagramColors &colors) const;
  };
  ```
- Symbols, about 8 × 14 mm each, in the ГОСТ 2.755 / 2.710 style:
  - **breaker:** a switch blade with a cross at the fixed contact;
  - **RCD:** a blade with a small oval on the line below it, joined to the blade by a dashed line;
  - **RCBO:** the breaker plus the RCD's oval;
  - **voltage relay:** a blade with a small box marked "U" joined by a dashed line.
  - The poles are told by the label ("2P"). The device label sits to the right of its symbol.

- [ ] **Step 1: Write the failing tests.**
  ```cpp
  void tutorialTexts();
  // DiagramDrawing(p, traceDiagram(p)) on panel(p): the labels() texts include "QF1", "C40 2P", "KV1",
  // "QD1", "30 mA, type A", "QF2", "QF3", "QF4", every rowHeaders() entry, every lineCells() cell
  // that isn't empty, and every supplyLines() line; "QF1"…"QF4", "KV1", "QD1" are bold; none is
  // warning; marks() is empty

  void textsDontOverlapAndFit();
  // tutorial: no two label rects intersect; each lies inside QRectF(QPointF(0, 0), size())

  void seriesThenColumns();
  // tutorial: the rect of "QF1" is above "KV1", which is above "QD1", which is above "QF2";
  // "QF2", "QF3", "QF4" share one y and go left to right

  void warningsOnTop();
  // N bypass (neutralBypassesRcd's wiring): exactly one warning label, "Socket 1–2: N bypasses QD1",
  // whose rect.bottom() <= every other label's top; marks().size() == 2 (the warning line and
  // the QF3 column)

  void manyLinesDontOverlap();                  // Review Focus
  // setEnclosure("enclosure-36") (12 modules a row, 16 holes a bar); QF1 2P at (0, 0) fed from
  // the supply, QF1:4→nbar:1, supply:PE→pebar:1; 15 breaker-1p-c10 at (0, 2…11) and (1, 0…4), the
  // first's 1 from QF1:2, each next one's 1 from the previous one's 1; lamp n (n = 1…15) at
  // x = 45·(n − 1), y = 30 below the enclosure's bottom edge, by addCable(breaker n:2,
  // nbar:n+1, pebar:n+1): 15 lines; no label rects intersect; all inside size()

  void paintsInk();
  // tutorial: paint into a white 1600×1200 RGB32 image with {Qt::black, overloadedColor()};
  // >= 2000 pixels with qGray < 128. With the N bypass: >= 20 pixels within 40 of
  // overloadedColor() in each channel
  ```

- [ ] **Step 2: Run them and see them fail.**

- [ ] **Step 3: Implement the layout and painting.**
  - Lay out once in the constructor.
  - A column's width is 32 mm. A node with children is as wide as its subtree's columns, so a device sits above the middle of its columns.
  - A Purpose cell wraps on words. Its row is as tall as its tallest cell.

- [ ] **Step 4: Run `tst_diagramgui` and the full suite.** Expected: all PASS.

- [ ] **Step 5: Commit.** Message: `F15: the diagram drawing in mm with ГОСТ-style symbols and the line table`.

### Task 6: The page

**Files:**
- Modify `src/app/panelprint.h`/`.cpp`: extract the shared page code; `PanelPrint` behaves exactly as before.
- Create `src/app/diagramprint.h`/`.cpp`, and add them to `electricity_lib`.
- Test: `tests/gui/tst_diagram.cpp`; `tests/gui/tst_printout.cpp` stays unchanged and green.

**Interfaces:**
- Produces in `panelprint.h` (moved out of `PanelPrint`, same behaviour):
  ```cpp
  // mm: 80 × (lines × 6 + 4)
  [[nodiscard]] QSizeF titleBlockSize(const QStringList &lines);
  // The frame and the lines as F14 draws them; unit = device units per mm.
  void paintTitleBlock(QPainter &painter, const QRectF &frame, const QStringList &lines, qreal unit);
  using PagePainter = std::function<void(QPainter &painter, const QRectF &printable)>;
  // A4, 15 mm margins, 300 dpi, through QSaveFile; "" on success, else the reason
  [[nodiscard]] QString writeA4Pdf(const QString &path, QPageLayout::Orientation orientation,
                                   const PagePainter &paint);
  // 200 dpi, white, RGB32, 7874 dots per metre, printable = the image less 118 px a side
  [[nodiscard]] QString writeA4Png(const QString &path, QPageLayout::Orientation orientation,
                                   const PagePainter &paint);
  ```
  `PanelPrint::titleBlockSize()`, `paint()`, `writePdf()` and `writePng()` call these.
- Produces (`diagramprint.h`):
  ```cpp
  // The diagram on one A4 page (ADR 0038): the drawing, black on white at scale min(1, fit), in the
  // picture area of layoutPage(), and F14's title block.
  class DiagramPrint
  {
  public:
      DiagramPrint(const Project &project, QString projectName, QDate date);
      [[nodiscard]] const DiagramDrawing &drawing() const;
      [[nodiscard]] QSizeF titleBlockSize() const;                // mm
      [[nodiscard]] QPageLayout::Orientation orientation() const; // bestOrientation(drawing size, block)
      void paint(QPainter &painter, const QRectF &printable);
      [[nodiscard]] QString writePdf(const QString &path);
      [[nodiscard]] QString writePng(const QString &path);
  };
  ```

- [ ] **Step 1: Write the failing tests.**
  ```cpp
  void pngIsA4AndBlackOnWhite();
  // dark theme; DiagramPrint(p, "Flat 12", QDate(2026, 11, 30)).writePng(temp/"d.png") == "":
  // size per orientation() (1654×2339 or 2339×1654); pixel(0, 0) white; dotsPerMeterX 7874;
  // >= 2000 pixels with qGray < 128; the whole image's mean qGray >= 200 (white paper, dark ink)

  void pdfIsA4();
  // writePdf(temp/"d.pdf") == ""; starts with "%PDF"; /MediaBox 595.28 × 841.89 (± 1) per
  // orientation()

  void smallDiagramIsNotEnlarged();
  // empty project: in its writePng image, the bounding box of the pixels with qGray < 128 outside
  // the title block's rect is no wider than drawing().size().width() / 25.4 × 200 + 4 px

  void manyLinesFitOnePage();                   // Review Focus
  // the 15-line project of Task 5: the drawing's rect from layoutPage (mm, printable for
  // orientation(), drawing().size(), titleBlockSize(), 5) lies inside the printable area and
  // doesn't intersect the title block; writePng succeeds with the A4 size

  void writeFailureReturnsError();
  // writePng("/nonexistent-dir/x.png") and writePdf("/nonexistent-dir/x.pdf") are not empty
  ```

- [ ] **Step 2: Run them and see them fail.**

- [ ] **Step 3: Extract the page helpers from `panelprint.cpp`.** Their error strings stay `PanelPrint::tr(...)`, so no translation changes. Then implement `DiagramPrint`.

- [ ] **Step 4: Run `tst_diagramgui`, `tst_printout` and the full suite.** Expected: all PASS, with `tst_printout` untouched.

- [ ] **Step 5: Commit.** Message: `F15: the diagram page, sharing F14's page helpers`.

### Task 7: The Diagram tab

**Files:**
- Create `src/app/diagrampanel.h`/`.cpp`, and add them to `electricity_lib`.
- Modify `src/app/mainwindow.h`/`.cpp`.
- Test: `tests/gui/tst_diagram.cpp`.

**Interfaces:**
- Consumes: `DiagramDrawing`, `DiagramPrint`, `withSuffix()` (`filesuffix.h`), and `Settings::savedFileFolder()` / `saveFileFolder()`.
- Produces:
  ```cpp
  // The Diagram dock's contents (ADR 0038): the drawing fitted to the view and the two exports.
  // Re-traces on every project change and on a language change.
  class DiagramPanel : public QWidget
  {
      Q_OBJECT
  public:
      explicit DiagramPanel(const Project &project, QWidget *parent = nullptr);
      void setProjectName(const QString &name); // "" while untitled
      [[nodiscard]] const DiagramDrawing &drawing() const; // what the view shows now
      // On failure, show "Can't save %1: %2" in exportErrorBox and return false.
      bool savePdf(const QString &path);
      bool savePng(const QString &path);
  };
  ```
- Export flow, for each button:
  1. A `QFileDialog` titled "Export diagram as PDF" or "…as PNG", starting at `savedFileFolder()/"<name> - diagram.pdf"` (or `.png`).
  2. Its one filter is the PDF or the PNG filter; `AcceptSave`; default suffix `pdf` or `png`.
  3. `withSuffix()`; an empty result stops.
  4. `savePdf()` or `savePng()`; on success, `saveFileFolder()`.
- `MainWindow`:
  - creates the dock per Global Constraints;
  - calls `m_diagram->setProjectName()` wherever it calls `m_partsList->setProjectName()`;
  - adds the dock title to `retranslateUi()`.

- [ ] **Step 1: Write the failing tests.**
  - `createWindow`, `relayPanelInWindow` and `cleanup` come from `tst_partslist`.
  - `openDiagram()` opens the View menu and walks to `diagramAction` by keyboard, like `openPartsList()`.
  ```cpp
  void dockOpensFromViewMenu();
  // diagramDock hidden at start; the View menu has diagramAction right after partsListAction;
  // openDiagram(): visible, title "Single-line diagram", tabified with partsListDock, its
  // features include DockWidgetFloatable; the close button hides it

  void showsTheTrace();
  // relayPanelInWindow(); openDiagram(): panel->drawing().diagram()'s lines (device and loads of
  // each) and warnings equal traceDiagram(window->project())'s; the diagramView has a non-empty
  // size

  void followsEdits();
  // scene->select(wireBetween(project, "d5:2", "l5:L")); QTest::keyClick(canvas, Qt::Key_Delete):
  // drawing().diagram().warnings contains NoFeed {l5, l6}; Ctrl+Z: warnings empty
  // (wireBetween: the same helper as the core test's, copied into this file)

  void followsDeletedDevice();                  // Review Focus
  // scene->select("d2"); Delete: warnings contain NoFeed {d3}, {d4} and {d5}, and every device
  // and load id in drawing().diagram() exists in the project

  void tabTranslates();                         // Review Focus
  // tab open; installLanguage(Russian): drawing().labels() texts include
  // "Розетка 1–2 (Телевизор, Кондиционер)" and "Всего 4340 Вт, 18,9 А"; dock title
  // "Однолинейная схема"; buttons "Экспорт в PDF…", "Экспорт в PNG…"

  void exportPdfByDialog();
  // onModal<QFileDialog>("exportDiagramPdfDialog"): its selected file ends with
  // "Untitled - diagram.pdf"; type temp/"d.pdf": "%PDF" file; isWindowModified() unchanged

  void exportPngByDialog();
  // the PNG button and "exportDiagramPngDialog"; type temp/"d" → temp/"d.png" loads as a QImage
  // of the A4 size for DiagramPrint's orientation()

  void failedExportShowsMessage();
  // onModal<QMessageBox>(savePdf("/nonexistent-dir/x.pdf"), "exportErrorBox"): false, text
  // starts with "Can't save x.pdf:"

  void worksDuringTutorial();
  // window->startTutorial(5); the step label text is remembered; openDiagram(); export a PNG by
  // the dialog → the file exists; the step label is unchanged
  ```

- [ ] **Step 2: Run them and see them fail.** The build fails on `diagrampanel.h`. Add stubs, then see the assertions fail.

- [ ] **Step 3: Implement `DiagramPanel` (with its `diagramView` child that paints the drawing fitted, per Global Constraints) and the `MainWindow` changes.** Then run `update_translations` and enter the `DiagramPanel` and `MainWindow` translations.

- [ ] **Step 4: Run `tst_diagramgui` and the full suite.** Expected: all PASS.

- [ ] **Step 5: Commit.** Message: `F15: the Diagram tab with PDF and PNG export`.

### Task 8: Scenario test, screenshots, smoke run, gates, roadmap done

**Files:**
- Test: `tests/gui/tst_diagram.cpp`.
- Modify `docs/roadmap.md` (F15 ☑).

- [ ] **Step 1: Write `scenarioTutorialPanel()`.** The spec's scenario, steps 1–8, by real clicks: menus, the wire tool (`clickTerminal` as in `tst_loading`), a wire selected by a click on its route (`clickWire` as in `tst_wiring`), Delete, Ctrl+Z, the export buttons and their dialogs. Dark theme.
  1. Relay panel with loads; `openDiagram()`.
     - Assert the tree: QF1 → KV1 → QD1 → QF2, QF3, QF4.
     - Assert the three lines' cells as in Task 4, the totals "Total 4340 W, 18.9 A", and no warnings.
     - Screenshot `f15/1-tutorial`.
  2. Select the wire nbar:3→l3:N and delete it. With the wire tool, click d2:N1 then l3:N.
     - The warnings are exactly "Socket 1–2: N bypasses QD1", and QF3's line is marked.
     - Screenshot `f15/2-n-bypass`.
  3. Ctrl+Z twice: no warnings. With the wire tool, click d1:2 then d2:1.
     - A Bypassed warning for KV1.
     - Screenshot `f15/3-bypass`. Ctrl+Z.
  4. Delete the wire d5:2→l5:L.
     - QF4's line is Spare, and "Socket 3–4: no feed" is shown.
     - Screenshot `f15/4-no-feed`. Ctrl+Z.
  5. Export PDF and PNG by the buttons and dialogs.
     - The files exist, the PDF is A4, and the PNG has the A4 size with a white corner.
     - The canvas selection is unchanged.
     - Save the PNG as the screenshot `f15/5-page-en`.
  6. `installLanguage(Russian)`: screenshot `f15/6-tab-ru`, and export a PNG saved as `f15/6-page-ru`. Kazakh likewise: `f15/7-tab-kk` and `f15/7-page-kk`. Restore English.
  7. `startTutorial(5)`: the tab opens, an export works, and the step label is unchanged.
  8. File → New, answering the unsaved-changes box with Discard.
     - `drawing().diagram()`: nodes.size() == 1, and lines and warnings are empty.

  This test comes after Tasks 1–7, so it passes at once. Before the next step, run it once with the `DiagramPanel`'s `Project::changed` connection commented out and see it fail; then restore it.
- [ ] **Step 2: Run `tst_diagramgui` and the full suite.** Expected: all PASS.
- [ ] **Step 3: Look at every `build/screenshots/f15*` PNG.** Check:
  - the symbols read as a breaker, an RCD and a relay;
  - the devices run in series and QF2–QF4 branch from QD1;
  - every table cell is readable;
  - "2,5" and the Cyrillic and Kazakh texts in ru and kk;
  - the warning line and the marks in orange;
  - black on white on the page, with the title block;
  - light ink on the dark tab;
  - nothing cut off.

  If anything is wrong, fix the code, not the test, and rerun.
- [ ] **Step 4: Smoke-test the real binary.** Run `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/electricity & sleep 3; import -window root build/screenshots/f15-smoke.png; kill $!'` and check that the window comes up. On a crash, get a backtrace with `gdb -batch -ex run -ex bt --args ./build/electricity`.
- [ ] **Step 5: Quality gates.** Run `scripts/quality_gates.sh` with a 600000 ms timeout. Fix every finding, rerun until green, and commit as `F15: quality gate findings`.
- [ ] **Step 6: Mark the roadmap done and commit.**
  - Set F15 to ☑ and write its Scenario test line concretely, as F14's is.
  - Commit `tests/gui/tst_diagram.cpp` and `docs/roadmap.md` as `F15: scenario test, roadmap done`.
