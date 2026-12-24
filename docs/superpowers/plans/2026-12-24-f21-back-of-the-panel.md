# F21 Back of the Panel Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Tab turns the panel around, wires are drawn by hand on its back, and on the front those wires pass behind the elements.

**In short, for the owner**

1. A wire remembers that it is on the back, also in the file.
2. The front shows back wires behind the devices, with their ends on the screws. The printout follows.
3. The panel can be turned: mirrored picture, plain device backs, readable text.
4. Tab, the View menu item and the corner label, with all their exceptions.
5. Drawing by hand on the back, and what the back refuses.
6. A full walk-through test, documents, quality gates.

**Execution** (owner, 2026-12-24): all tasks in one session, one fresh reviewer at the end; one commit per task on `main`, never pushed.

**Architecture:** `Wire` gets a `back` flag in `panelcore`. `EditorScene` knows which side is shown and gives every wire its place in the stack; `CanvasView` mirrors its transform; items paint a back look and turn their text upright when the painter is mirrored. Scene coordinates, routing, snapping and undo stay as they are.

**Tech Stack:** C++20, Qt 6.12 static (Core for `panelcore`; Widgets, Svg, Test), Qt Test offscreen, Xvfb smoke run.

**Spec:** `docs/superpowers/specs/2026-12-24-f21-back-of-the-panel-design.md` (approved by the owner 2026-12-24). Read it before any task.

## Global Constraints

- With no back wire and the front shown, the picture and every route are exactly today's.
- Only a hand-drawn wire can be on the back. Automatic wires are always on the front. `routeWires()` and `makeWay()` don't change.
- The file version stays 5. `"back": true` is written only for back wires.
- Turning is not an undo step, not a change to the project, not saved, and never routes wires.
- `panelcore` links only Qt Core (0006). Edits go through undo commands (0011) and the action gate (0033).
- **No existing test changes.** If one fails, stop and report it; don't edit it.
- **Red/green TDD.** See each new test fail before writing code. Never adjust a test's values to make it pass.
- New texts, en / ru / kk (a missing one fails the translation test):
  - "Back of the panel" / "Задняя сторона щита" / "Қалқанның артқы жағы"
  - "Back of the panel — Tab turns it" / "Задняя сторона щита — Tab поворачивает" / "Қалқанның артқы жағы — Tab бұрады"
  - "Devices are handled on the front. Tab turns the panel." / "Аппараты меняют на лицевой стороне. Tab поворачивает щит." / "Аппараттармен алдыңғы жағында жұмыс істейді. Tab қалқанды бұрады."
  - "This wire is on the other side. Tab turns the panel." / "Этот провод на другой стороне. Tab поворачивает щит." / "Бұл сым басқа жағында. Tab қалқанды бұрады."
- **Commands:** build `cmake --build build`; one test `ctest --test-dir build --output-on-failure -R '^<name>$'`; full suite `ctest --test-dir build --output-on-failure > <scratchpad>/ctest.log 2>&1; echo exit $?`, then grep "tests passed" in the log. No polling or wait loops.
- **Commits:** message starts with `F21: ` and ends with `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`. Never `git push`.
- GUI tests save screenshots with `tests/gui/screenshot.h`; every screenshot is opened and looked at. Smoke runs use `./build/electricity`.

## Review Focus

1. **Zooming on the back.** The mirrored view has a negative scale, and today's zoom limits assume a positive one. The wheel must zoom as on the front, within the same limits. → Task 3, `zoomsOnTheBack`.
2. **Undo on the back that brings back a device, load or comb busbar.** The new item must have its back look, and the busbar must stay hidden. → Task 3, `undoOnTheBackKeepsTheBackLook`.
3. **Pressing a handle with a back wire behind it.** The breaker switches; the hidden wire is not selected, with or without Draw by hand. → Task 2, `hiddenWireGetsNoPress`.
4. **Resizing the window on the back before any zoom.** The panel is fitted again and stays mirrored. → Task 3, `refitsMirrored`.
5. **Changing language or theme on the back.** The label is translated, text stays upright, the side stays. → Task 4, `languageAndThemeOnTheBack`.

## File Structure

- `src/core/project.h/.cpp`, `projectfile.cpp`: a wire's side, its check, its key in the file.
- `src/core/handroute.h/.cpp`: `endOnBody()`, the part of a wire's end painted over an element.
- `src/app/sceneitems.h/.cpp`: wires behind elements, their ends, the rails, back looks, upright text.
- `src/app/editorscene.h/.cpp`: the side shown, stacking, what the back refuses, drawing there.
- `src/app/handpoints.h/.cpp`: points of the shown side only.
- `src/app/canvasview.h/.cpp`: the mirrored view.
- `src/app/mainwindow.h/.cpp`: Tab, menu item, corner label, New/Open/tutorial/Results.
- `resources/svg/devices/device-back.svg` (new): one module's back.
- `tests/gui/tst_backside.cpp` (new): everything the user sees. `tests/core/data/v5-back.panel` (new).

---

### Task 1: A wire's side in the model and the file

**Files:** modify `src/core/project.h`, `project.cpp`, `projectfile.cpp`; test `tests/core/tst_wires.cpp`, `tst_projectfile.cpp`; create `tests/core/data/v5-back.panel`.

**Produces:** `bool back = false;` as the last member of `Wire`, commented "on the back of the panel; only a hand-drawn wire can be".

- [ ] Set the spec's status to approved; commit it and this plan with the task.
- [ ] Failing tests:
  - `tst_wires::checksTheSide`: `back` with points → `WireCheck::Ok`; `back` without points → `WireCheck::InvalidPoints`.
  - `tst_projectfile::roundTripKeepsTheSide`: a back wire has `"back": true`, a front hand-drawn and an automatic wire have no such key; the copy equals the source.
  - `tst_projectfile::refusesABadSide`: `"back": "yes"` with points and `"back": true` without points → `Status::Refused`, reason names `wires[0]`.
  - `tst_projectfile::opensVersion5Fixture`: opens; one wire on the back, one hand-drawn on the front, the rest automatic; writing it again gives the same JSON.
  - In the version 4 case, a new test `version4WiresAreOnTheFront` on `v4-house.panel`.
- [ ] Run both, see them fail. Implement in `Project::wireCheck()`, `readPoints()` and the wire writer.
- [ ] Make the fixture with the app's own `writeProject()` from `v1-tutorial.panel` plus the two hand-drawn wires.
- [ ] Both tests pass, full suite passes. Commit: spec, plan, code, tests.

### Task 2: The front shows back wires behind the elements

**Files:** modify `handroute.h/.cpp`, `sceneitems.h/.cpp`, `editorscene.h/.cpp`, `handpoints.h/.cpp`; create `tests/gui/tst_backside.cpp`, registered as `add_gui_test(tst_backside gui/tst_backside.cpp housepanel.cpp)` with the include directory `tst_handwires` has; test `tests/core/tst_handroute.cpp`, `tests/gui/tst_printout.cpp`.

**Produces:**

```cpp
// handroute.h. The end of a wire painted over the element it joins: from the terminal to the
// body's edge, or to next if that is nearer. Both points are the terminal if the wire leaves
// across the body instead.
[[nodiscard]] QLineF endOnBody(const RouteEnd &end, QPointF next, const QRectF &body);

// WireItem
static constexpr qreal BehindZ = 0.2; // a wire of the other side, under everything but the wall
void setBehind(bool behind, const QList<QLineF> &ends); // the ends are drawn at WireZ
[[nodiscard]] bool isBehind() const;

// EditorScene, replacing HandPoints::wireAt(): the wire seen at this place, "" if none. A wire
// behind is not seen under a device's or load's picture, a bar, the supply, a busbar or a rail.
[[nodiscard]] QString wireAt(QPointF scenePos) const;
```

Also `WireEndsItem` (owned by `WireItem`, top-level, id `"wireEnds"`, takes no presses) and `RailItem` (one per rail, id `"rail"`, `FrontZ = 0.3`, `BackZ = 1.2`, takes no presses). A rail repaints the enclosure's picture clipped to that rail, and is visible on the front only while a back wire exists. The bars become top-level items and, with the supply and its texts, get Z 0.5.

- [ ] Failing tests:
  - `tst_handroute::endOnBody`: up from (9, 8) in a body 0–90 → (9, 8)–(9, 0); next at (9, 4) → ends there; next at (9, 50) → both points (9, 8); the same downwards from (9, 82).
  - `backWireGoesBehindTheDevices`: on the relay tutorial panel, currents hidden, a back wire across QF1's face at y 99. The pixels of QF1's face between its terminals equal those without the wire; the gap between two elements shows the wire's colour; the free rail hides it.
  - `endsReachTheScrews`: the terminal of a back wire shows its conductor's colour, and a device it only passes shows none on its terminals.
  - `hiddenWireGetsNoPress`: a click on QF1's handle over the hidden wire switches QF1, and selects no wire; with Draw by hand on, no wire either; a click on a visible part selects the wire, also in the band above a device.
  - `labelsOfBackWiresAreVisible`: with current flowing, the label's rect meets no element and no rail when a visible stretch has room.
  - `frontWithoutBackWiresIsUnchanged`: no visible `"rail"` or `"wireEnds"` item, and every wire at `WireZ`.
  - `biggerEnclosureCoversTheWires`: enclosure 12 → 24 with a back wire gives two rails.
  - `tst_printout::backWiresGoBehind`: the same face check on the exported PNG.
- [ ] Run, see them fail. Implement. In `syncWires()` a wire is behind if `wire.back != isBack()`; until Task 3 the shown side is the front.
- [ ] New tests pass, full suite passes. Look at the screenshots: tutorial and house panels, dark and light, printout. Commit.

### Task 3: Turning the panel

**Files:** create `resources/svg/devices/device-back.svg` (18 × 90, terminal openings centred on (9, 8) and (9, 82), listed in `src/app/CMakeLists.txt`); modify `sceneitems.h/.cpp`, `editorscene.h/.cpp`, `canvasview.h/.cpp`; test `tst_backside.cpp`, `tst_catalogart.cpp`.

**Produces:**

```cpp
// EditorScene: the side shown. Turning drops a selection that isn't a wire.
void setBack(bool back);
[[nodiscard]] bool isBack() const;
signals: void backChanged(bool back);

// CanvasView, connected to backChanged: left and right swapped, the middle and the zoom kept.
void setMirrored(bool mirrored);

// DeviceItem and LoadItem: the back look.
void setBack(bool back);
```

- [ ] Failing tests:
  - `tst_catalogart::deviceBackFitsEveryDevice`: every device terminal in the catalog is at x 9 in its module and y 8 or 82; the picture renders at 32 px, has no text, and is saved for review.
  - `turnsTheView`: after `setBack(true)` QF1 is right of QF4 on the screen, the scene point in the middle of the viewport moves by 2 px at most, the zoom is the same; turning back restores the transform.
  - `backLook`: no busbar is visible; rails are visible above the devices; device pixels show no label or handle; loads have no on/off button; front wires are behind, back wires in front.
  - `textIsUpright`: a designation, "Supply", a load caption and a current label each render on the back as they do on the front, compared as images.
  - `turningKeepsRoutes`: every wire's route is the same object of points before, on the back and after.
  - `turningKeepsOnlyAWireSelected`: a selected wire stays selected, a device or the enclosure doesn't.
  - `zoomsOnTheBack`, `refitsMirrored`, `undoOnTheBackKeepsTheBackLook` (Review Focus 1, 4, 2).
- [ ] Run, see them fail. Implement:
  - Text: one helper in `sceneitems.cpp` flips the painter around the text's middle when `worldTransform().m11() < 0`; every `drawText` there uses it.
  - View: `scale(-1, 1)`, then `centerOn()` the old middle. Qt replays the last mouse move, so the scene gets the cursor's new place (checked in a trial, Qt 6.12). `wheelEvent()` uses the scale's absolute value.
  - `syncDevices()`, `syncLoads()`, `syncBusbars()` give new items the shown side.
- [ ] New tests pass, full suite passes. Look at both sides, dark and light, tutorial and three-phase house. Commit.

### Task 4: Tab, the menu item and the label

**Files:** modify `mainwindow.h/.cpp`, `translations/*.ts`; test `tst_backside.cpp`.

**Produces:** checkable `QAction` `backAction`, shortcut Tab, last in the View menu; `QLabel` `backLabel`, a child of the canvas (not of its viewport, which scrolls its children), top left, letting clicks through.

- [ ] Failing tests, with real keys sent to the focus widget:
  - `tabTurns`: twice, from the canvas, with no tool; the label shows only on the back; the menu item follows and turns too; Shift+Tab doesn't turn.
  - `tabInAFieldKeepsTheValue`: a length typed in Properties is in the project after Tab, and the panel has turned.
  - `tabElsewhere`: with a menu, a drop-down list or a dialog open, Tab doesn't turn; with a mouse button held on the canvas it doesn't either, and the device move goes on.
  - `tutorialStaysOnTheFront`: starting it on the back shows the front, the item is greyed out and Tab doesn't turn; after the tutorial it works.
  - `newAndOpenShowTheFront`.
  - `resultsTurnToTheDevice`: a click on a device's line turns to the front and selects it; on a wire's line it selects without turning.
  - `printoutIsTheFront`: the PNG exported from the back equals the one exported from the front.
  - `languageAndThemeOnTheBack` (Review Focus 5), with screenshots in the three languages.
- [ ] Run, see them fail. Implement: the handler does nothing while `QGuiApplication::mouseButtons()` isn't empty; otherwise it calls `m_properties->sendTypedValues()`, then `m_scene->setBack()`. `takeOver()` and `startTutorial()` show the front. In the trial, a window shortcut on Tab already left menus, lists and dialogs alone.
- [ ] Run `update_translations`, fill in ru and kk.
- [ ] New tests pass, full suite passes. Look at the screenshots. Commit.

### Task 5: Drawing on the back, and what it refuses

**Files:** modify `editorscene.h/.cpp`, `handpoints.h/.cpp`, `mainwindow.cpp`, `translations/*.ts`; test `tst_backside.cpp`.

- [ ] Failing tests:
  - `drawsOnTheBack`: Draw by hand, clicks behind the devices, a terminal; the wire has `back` and its points; one undo step removes it.
  - `eachSideShowsItsPoints`: dots on the front are those of front wires, on the back those of back wires.
  - `editsPointsOnTheBack`: drag, add and remove a point, each undone and redone; the dot follows the mouse in the mirrored view.
  - `tabWhileDrawing`: start and one click on the front, Tab, finish on the back; both points are kept, the wire is on the back, the preview ends at the cursor right after Tab.
  - `drawingOverChangesTheSide`: front → back and back → front, also with the same path; one undo step; section, length and `startedAutomatic` as F20 keeps them.
  - `wireToolHandsOver`: Tab with the Wire tool on, with and without a wire started; Draw by hand is on and has the start; the Wire button is grey on the back and works again on the front, where Draw by hand is still on.
  - `otherSidesWire`: a left press selects it; the right-press menu holds only Delete and the hint shows; Delete removes it.
  - `backRefuses`, one row per element (device, load, bar, supply, enclosure) and button, with no tool and, for the right button, with Draw by hand on: nothing selected, switched or opened, and the hint shows. Also a palette drop of a device, a load and a busbar: no preview, nothing added, the hint. Also the PEN menu on a three-phase supply.
  - `lockedWiresStay`: a gate that refuses `EditWire` keeps the side too.
- [ ] Run, see them fail. Implement:
  - `HandPoints::sync()` skips wires of the other side. `HandPoints::edit()` sets the wire's side to the shown one and counts a changed side as a change. `wireTo()` sets it for a new wire.
  - `setBack()` with the Wire tool on switches to Draw by hand and puts the start back after it.
  - One early branch in `mousePressEvent()` and `mouseDoubleClickEvent()` handles the back for every press the tool didn't take; `dragMoveEvent()` and `dropEvent()` refuse there.
- [ ] New tests pass, full suite passes. Look at the screenshots. Commit.

### Task 6: Scenario, documents, gates

**Files:** test `tst_backside.cpp`; create `docs/adr/0045-back-of-the-panel.md`; modify `docs/adr/README.md`, `docs/roadmap.md`.

- [ ] `wiresThePanelFromBehind`: the spec's GUI scenario from start to end in one window, by keys and clicks only, with a screenshot per step, ending with save, reopen and comparing every wire and route.
- [ ] Measure one turn on the full panel of `tst_handwires` in a Release build and note it in the ADR. If it is over 100 ms, stop and report.
- [ ] ADR 0045: one canvas flipped by the view; a side per wire; ends on the screws; wires only on the back; version 5 kept, and why; Tab no longer moves the focus in the main window. It refines 0044. Add the index line and roadmap item F21.
- [ ] Smoke-run `./build/electricity` under Xvfb, press Tab with `xdotool`, look at both sides.
- [ ] All six gates of `scripts/quality_gates.sh`: build and full suite first, then format, clang-tidy, cppcheck and the sanitizer build at the same time.
- [ ] A fresh reviewer reads the whole change against the spec; fix what they find, run the gates again. Commit.
- [ ] Owner acceptance: you move a few wires of a real panel to the back.
