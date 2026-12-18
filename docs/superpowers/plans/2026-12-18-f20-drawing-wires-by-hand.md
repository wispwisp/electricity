# F20 Drawing Wires by Hand Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a "Draw by hand" regime in which the user draws wires point by point and moves, adds or removes the points of any wire, while automatic wires make way for the hand-drawn ones.

**Architecture:** the shape rules are pure functions in a new `panelcore` unit, `handroute`. A `Wire` optionally carries its points (file version 5). The scene lays out as today, then a second router step, `makeWay`, moves only the automatic wires that lie on a hand-drawn one. Drawing extends the Wire tool's code in `EditorScene`; the dots, their dragging and menus are a separate class, `HandPoints`.

**Tech Stack:** C++20, Qt 6.12 static (Core for `panelcore`; Widgets, Svg, Test), Qt Test offscreen, Xvfb smoke run.

**Spec:** `docs/superpowers/specs/2026-12-18-f20-drawing-wires-by-hand-design.md` (approved by the owner 2026-12-18). Read it before any task.

## Global Constraints

- Hand-drawn wires have only horizontal and vertical lines, start and end on their terminals, meet them vertically and never run back over themselves. Lanes: 4.5 units apart, in y at multiples of 4.5, in x in step with the supply's first terminal (0.5 off the multiples).
- With no hand-drawn wire, every route is exactly today's. `routeWires()` keeps its signature and results.
- A change by hand doesn't run `routeWires()` again. Target: under 50 ms in a Release build on a panel of 100+ wires.
- The picture depends only on the project's contents: the same after save and reopen, whatever the wire order.
- `panelcore` links only Qt Core (ADR 0006). Edits go through undo commands (0011) and the action gate (0033) as `AddWire` and `EditWire`. New texts in en, ru and kk (0012); a missing one fails the translation test.
- **Existing assertions approved for change by the owner (2026-12-18), all in Task 2 and nowhere else:** `tests/core/tst_projectfile.cpp` 168, 569, 663 (4 → 5) and 231 (5 → 6); `tests/gui/tst_catalogextension.cpp` 621 (4 → 5); `tests/gui/tst_threephasescenario.cpp` 904, 934 (4 → 5) and the comment at 921; `tests/gui/tst_files.cpp` 651 (5 → 6). If any other existing test fails, stop and report it; don't edit it.
- **Red/green TDD.** Run each new test red before writing code. Never adjust a test's values to make it pass; if one seems wrong, stop and report.
- **Commands:** build `cmake --build build`; one test `ctest --test-dir build --output-on-failure -R '^<name>$'`; full suite `ctest --test-dir build --output-on-failure > <scratchpad>/ctest.log 2>&1; echo exit $?`, then `grep -E "tests passed|Total Test time" <scratchpad>/ctest.log` (never pipe ctest into `tail`); gates `scripts/quality_gates.sh` (about 10 minutes: background or a 600000 ms timeout).
- **No polling or wait loops** in any command or subagent. Before reporting, nothing you started is still running.
- **Commits:** on `main`, message starts with `F20: ` and ends with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never `git push`. Commit only if the owner agreed to commits for this plan; otherwise skip the commit steps.
- GUI tests run offscreen through `add_gui_test`, save screenshots with `tests/gui/screenshot.h`, and every screenshot is opened and looked at. Smoke runs use `./build/electricity`.

## Review Focus

1. **A line drawn level with a load's terminal.** Load terminals stand on a lane, so this is easy to do; the wire must go round by the lane outside, not enter sideways. → Task 1, `goesRoundWhenLevelWithATerminal`.
2. **An undo, or a lost mouse release, in the middle of a drag.** The drag ends, nothing is pushed, the wire shows what the project has. → Task 6, `undoDuringADragDropsIt`.
3. **Fast clicking.** A second click soon after the first arrives as a double click; it must neither lose a drag nor place a point twice. → Task 5, `doubleClickAddsOnePoint`; Task 6, `dragStartedByADoubleClick`.
4. **A device moved to another row**, so that its terminal passes the wire's points. The wire stays right-angled and on its terminals, and undo restores the picture. → Task 4, `movedDeviceKeepsThePoints`.
5. **Opening or creating a project with the regime on.** Dots of the old wires go, those of the new ones show, an unfinished wire is dropped. → Task 6, `openingAProjectShowsItsDots`.

## File Structure

| File | Responsibility |
|---|---|
| `src/core/handroute.h/.cpp` (new) | Shape rules: pure functions on point lists |
| `src/core/wirerouter.h/.cpp` | + `makeWay()` |
| `src/core/project.h/.cpp`, `projectfile.h/.cpp` | Points on a wire, their checks, enclosure changes, file v5 |
| `src/app/editcommands.h/.cpp` | `SetEnclosureCommand` restores points |
| `src/app/editorscene.h/.cpp` | Two-step layout; the regime and drawing |
| `src/app/handpoints.h/.cpp` (new) | Dots: show, light up, drag, menus |
| `src/app/sceneitems.h/.cpp` | `PointItem`; `WireItem::setLit()` |
| `src/app/mainwindow.cpp`, `resources/svg/ui/hand-wire.svg` (new) | Button, icon, tutorial lock |
| `tests/core/tst_handroute.cpp`, `tests/gui/tst_handwires.cpp` (new) | Shape rules; everything the user sees |

---

### Task 1: Shape rules

**Files:**
- Create: `src/core/handroute.h`, `src/core/handroute.cpp`, `tests/core/tst_handroute.cpp`
- Modify: `src/core/CMakeLists.txt`, `tests/CMakeLists.txt` (`add_core_test(tst_handroute core/tst_handroute.cpp)`)

**Interfaces:**
- Consumes: `RouteEnd`, `Exit` (`core/wirerouter.h`).
- Produces:

```cpp
inline constexpr double LaneWidth = 4.5;

// A wire's end for the shape rules.
struct HandEnd
{
    QPointF point;
    Exit exit;
    double outside; // y of the first lane on the exit side whose wire clears the terminal's body
};
[[nodiscard]] HandEnd handEnd(const RouteEnd &end, const QList<QRectF> &obstacles);

// In all of these, points are what lies between the ends, in order: every turn, and the straight
// points the user placed. A straight point is one on a straight stretch; the first and the last
// stretch are vertical.
[[nodiscard]] QList<bool> straightPoints(const QList<QPointF> &points); // true where straight
// A wire being drawn through the clicks, without and with its second end.
[[nodiscard]] QList<QPointF> joinedPoints(const HandEnd &from, const QList<QPointF> &clicks);
[[nodiscard]] QList<QPointF> joinedPoints(const HandEnd &from, const QList<QPointF> &clicks,
                                          const HandEnd &to);
// Stored points where the terminals are now.
[[nodiscard]] QList<QPointF> followedPoints(const HandEnd &from, const QList<QPointF> &points,
                                            const HandEnd &to);
[[nodiscard]] QList<QPointF> movedPoint(const HandEnd &from, const QList<QPointF> &points,
                                        const HandEnd &to, qsizetype index, QPointF target);
// nullopt: the wire can't do without this turn
[[nodiscard]] std::optional<QList<QPointF>> withoutPoint(const HandEnd &from,
                                                         const QList<QPointF> &points,
                                                         const HandEnd &to, qsizetype index);
// A straight point on the stretch nearest to at, on a lane; nullopt if there is no room for one.
[[nodiscard]] std::optional<QList<QPointF>> withPoint(const HandEnd &from,
                                                      const QList<QPointF> &points,
                                                      const HandEnd &to, QPointF at, double laneX);
// The line to draw: the ends and the turns.
[[nodiscard]] QList<QPointF> handRoute(const HandEnd &from, const QList<QPointF> &points,
                                       const HandEnd &to);
// Each coordinate level with the nearest of level within 3 units, else on the nearest lane.
[[nodiscard]] QPointF snappedPoint(QPointF p, const QList<QPointF> &level, double laneX);
```

- [ ] **Step 1: Write the failing tests**

All values below were checked with a prototype. `A = { {41,130}, Exit::Down, 144 }`, `B = { {200,400}, Exit::Up, 391.5 }`, `C = { {41,400}, Exit::Up, 391.5 }`, `A59` = `A` at x 59. `four = (41,150)(100,150)(100,300)(200,300)`, `bar = (41,150)(100,150)(200,150)`, `six = (41,150)(100,150)(100,200)(150,200)(150,300)(200,300)`.

| Test | Call | Result |
|---|---|---|
| `outsideLane` | `handEnd` at (41,130) Down and (41,56) Up in body (32,39 36×99); (9,279) Up in (0,270 45×60); (108.5,176) Up in (104,168 72×40) | 144; 36; 265.5; 162 |
| `joinsClicks` | `joinedPoints(A, {(100,150)})` | (41,150)(100,150) |
| | `joinedPoints(A, {(100,150),(200,300)}, B)` | (41,150)(100,150)(200,150)(200,300) |
| | `joinedPoints(A, {(41,150),(120.5,150),(80,202.5)}, B)`: turns at the click rather than run back | (41,150)(120.5,150)(120.5,202.5)(200,202.5) |
| | `joinedPoints(A, {(41,150),(120.5,150),(80,150)}, B)`: a click back along the line shortens it | (41,150)(80,150)(200,150) |
| `joinsWithoutClicks` | `A`→`C`; `A`→`B` | none; (41,270)(200,270) |
| | two ends Up at (41,56), (95,56), outside 36 | (41,36)(95,36) |
| | `A` → (95,56) Up, outside 36 | (41,144)(95,144) |
| `goesRoundWhenLevelWithATerminal` | `joinedPoints(A, {(41,400),(100,400)}, B)` | (41,400)(100,400)(100,391.5)(200,391.5) |
| | `joinedPoints(A, {(77,130)}, B)` | (41,144)(77,144)(77,130)(200,130) |
| `followsMovedTerminals` | `followedPoints(A, four, B)`; `(A, bar, B)` | unchanged |
| | `(A59, four, B)` | (59,150)(100,150)(100,300)(200,300) |
| | `(A at x 100, four, B)` | (100,300)(200,300) |
| | `(A59, {(41,148.5),(41,160),(200,160)}, B)` | (59,148.5)(59,160)(200,160) |
| | `(A59, {(41,200)}, C)`; `(A59, {}, C)` | (59,200)(41,200); (59,270)(41,270) |
| `straightensPointsThatAreNot` | `followedPoints(A, {(41,150),(90,170),(200,300)}, B)` | (41,170)(90,170)(90,300)(200,300) |
| `dragsATurn` | `movedPoint(A, four, B, 1, (120,170))` | (41,170)(120,170)(120,300)(200,300) |
| | index 1 to (200,150): onto the next line | (41,150)(200,150) |
| | index 0 to (60,170): a step by the terminal | (41,144)(60,144)(60,170)(100,170)(100,300)(200,300) |
| | index 0 to (41,170) | (41,170)(100,170)(100,300)(200,300) |
| | index 3 to (180,310) | (41,150)(100,150)(100,310)(180,310)(180,391.5)(200,391.5) |
| | `bar`, index 2 to (220,170): the straight point rides along | (41,170)(100,170)(220,170)(220,391.5)(200,391.5) |
| `dragsAStraightPoint` | `bar`, index 1 to (100,180); to (90,180) | (41,150)(100,150)(100,180)(200,180); (41,180)(100,180)(100,150)(200,150) |
| | to (120,150); to (300,150) | (41,150)(120,150)(200,150); (41,150)(200,150) |
| | `A`→`C`, `{(41,200)}`, index 0 to (60,210) | (41,200)(60,200)(60,391.5)(41,391.5) |
| `removesPoints` | `four`, index 0 and 1; 2 and 3 | (41,300)(200,300); (41,150)(200,150) |
| | `six`, index 2 | (41,150)(150,150)(150,300)(200,300) |
| | `bar`, index 1 | (41,150)(200,150) |
| `keepsTheTurnsItNeeds` | `{(41,150),(200,150)}`, index 0, 1; `bar`, index 0 | nullopt |
| `addsAPoint` | `withPoint(A, four, B, (70,152), 0.5)`; at (101,200) | (68,150) as the 2nd; (100,198) as the 3rd |
| | at (41,150) | nullopt |
| `snaps` | `snappedPoint((43,151), {}, 0.5)`; level {(45,0)}; level {(100,152)} | (41,153); (45,153); (41,152) |

`keepsTheRulesOnRandomEdits`: seeded `QRandomGenerator(1)`, 5000 sequences. Each starts with `joinedPoints` of 0–5 random clicks on lanes, between a Down end at y 130 or an Up end at y 56 and an Up end at (4.5·k, 279) with outside 265.5, then makes 4 random `movedPoint`, `withoutPoint` or terminal moves in x with `followedPoints`. After each: every line of the ends and points is horizontal or vertical, no point repeats, the first and last line are vertical, no line runs back over the one before.

`earlierCornersStay`: for 5 random clicks, `joinedPoints(A, first k)` is the beginning of `joinedPoints(A, first k + 1)`.

- [ ] **Step 2: Run them red**

Run: `cmake --build build 2>&1 | grep -m3 error`
Expected: `core/handroute.h: No such file or directory`.

- [ ] **Step 3: Implement `handroute.cpp`**

The parts the tests don't determine by themselves:

- *Outside lane:* the obstacle that contains the point, its edge on the exit side plus 1.8 (half a 10 mm² wire, the router's `HalfWidth`), then the next multiple of 4.5; without such an obstacle, the next multiple beyond the point.
- *Tidying, after every operation:* each point carries whether it is kept when straight (true for clicks and for points that were straight before the edit, false for turns and added corners). Repeat until nothing changes: drop a point that lies on a terminal; merge repeated points; drop a point where the line runs back over itself; drop a straight point that isn't kept. Then, if the point next to a terminal isn't in the terminal's column, the line is level with the terminal: insert (terminal x, outside) and (point x, outside), and tidy once more.
- *Joining clicks:* go on in the direction of travel up to the click's column or row and turn there. If that would run back, turn at the last point instead. A first click level with the start terminal goes round by the outside lane. Earlier corners never change.
- *No points:* terminals in one column need none. Exits on the same side: the outer one of the two outside lanes. Facing exits with room between: the lane nearest the middle. Otherwise the first end's outside lane.
- *Following:* the points in the first point's column at the start of the list take the first terminal's x, those in the last point's column at its end the second's. If one column holds all of them and the terminals differ: a corner at the first point's y, and all points go to the second terminal's column.
- *Dragging:* the stretch on each side of the point, up to and with the next turn, takes the new x or y. A stretch that reaches a terminal, off its column, gets the two corners on the outside lane. For a straight point the side is the sign of the drag along the line, 0 counting as towards the second end.
- *Removing a turn:* among the turns, take the one at `index`, moved inwards by one if it is the first or last. Its corner goes to the other side between the turns before and after it; straight points between those two go.

- [ ] **Step 4: Run them green**

Run: `cmake --build build && ctest --test-dir build --output-on-failure -R '^tst_handroute$'`
Expected: PASS.

- [ ] **Step 5: Commit** — `F20: shape rules of hand-drawn wires`

### Task 2: Points in the model and the file

**Files:**
- Create: `tests/core/data/v4-house.panel`
- Modify: `src/core/project.h`, `src/core/project.cpp`, `src/core/projectfile.h`, `src/core/projectfile.cpp`, `src/app/editcommands.h`, `src/app/editcommands.cpp`
- Test: `tests/core/tst_wires.cpp`, `tests/core/tst_projectfile.cpp`, `tests/gui/tst_editcommands.cpp`, `tests/gui/tst_catalogart.cpp`, and the approved lines

**Interfaces:**
- Consumes: `LaneWidth` (Task 1).
- Produces:

```cpp
// struct Wire, after timeConstant:
std::optional<QList<QPointF>> points{}; // drawn by hand, from `from` to `to`; none: automatic
bool startedAutomatic = false; // drawn by hand now, but keeps its place in the automatic layout

// WireCheck, last:
InvalidPoints // over MaxWirePoints, outside ±MaxPointCoordinate, NaN, or startedAutomatic without points

inline constexpr qsizetype MaxWirePoints = 500;
inline constexpr double MaxPointCoordinate = 10000;
inline constexpr double BarsHeight = 76; // from the N bar's top to the enclosure's bottom edge

// class Project
[[nodiscard]] QHash<QString, QList<QPointF>> handPoints() const; // by wire id
// as setEnclosure(id, movedLoadIds), but puts these points back instead of moving them: an undo
bool setEnclosure(const QString &enclosureId, const QStringList &movedLoadIds,
                  const QHash<QString, QList<QPointF>> &handPoints);
```

- [ ] **Step 1: Save the v4 fixture with today's code**

Before any change, add a temporary slot to `tst_wires.cpp` that calls `addHousePanel(project)` and writes `writeProject(project, housePanelOn())` to `tests/core/data/v4-house.panel`. Run it, check the file says `"version": 4`, then remove the slot (`git diff tests/core/tst_wires.cpp` is empty).

- [ ] **Step 2: Write the failing tests**

- `tst_wires`: `checksHandDrawnPoints`: `Ok` for no points, `{}`, 500 points and (±10000, ±10000); `InvalidPoints` for 501 points, 10000.5, `qQNaN()`, `qInf()`, and `startedAutomatic` without points.
- `tst_wires`: `enclosureCarriesPointsOfBarAndLoadWires`, enclosure 12 → 24, with a breaker `d1`, `d2` and a lamp at (0, 270), every wire with points. Wire `pebar:1`→`l1:PE` with points at y 216 → y 342. Wire `d1:2`→`l1:L` with y 144 → 144, with y 216 → 342. Jumper `d1:2`→`d2:2` with y 144 → 144 and, as a second case, y 216 → 216. Then 24 → 12 from a fresh project: a wire to a bar or the lamp with y 342 → 216 and y 270 → 162; the jumper's y 270 → 270.
- `tst_editcommands`: `setEnclosureUndoRestoresPoints`: for both directions of the cases above, `project.wires()` after undo equals the one before, and after redo equals the one after the first redo.
- `tst_catalogart`: `barsHeightMatchesThePictures`: for every enclosure, `size.height() - mappedBounds(r, "nbar-mount").top()` is `BarsHeight`.
- `tst_projectfile`: `roundTripKeepsHandDrawnPoints`: wires with no points, with `{}`, and with three points and `startedAutomatic`; `compareModels`, plus the keys: an automatic wire has neither `points` nor `startedAutomatic`, the second has `points: []` only.
- `tst_projectfile`: `opensVersion4Fixture`: opens; no wire has points; 46 wires; saving it again gives version 5 and otherwise the same JSON.
- `tst_projectfile`, new rows in the refusal table, all `Refused` at `wires[0]`: `points` a string; a point `[1]`; `[1, "2"]`; `[1, 2, 3]`; 501 points; `[10001, 0]`; `startedAutomatic: true` without points; `startedAutomatic: "yes"` with points.
- The approved version edits (Global Constraints).

- [ ] **Step 3: Run them red**

Run: `cmake --build build 2>&1 | grep -m3 error`
Expected: `'struct Wire' has no member named 'points'`.

- [ ] **Step 4: Implement**

- `ProjectFileVersion = 5`; a v4→v5 upgrade step that changes only the version. `points` is written for hand-drawn wires only, `startedAutomatic` only when true.
- `setEnclosure` with points to move: `shift` = the height difference; `barsTop` = old height − `BarsHeight`; `lanes = std::round(shift / LaneWidth) * LaneWidth`. Only wires with an end on `nbar`, `pebar` or a load in `movedLoadIds`. A point with y ≥ `barsTop` moves by `lanes`. On a shrink, any other point with y ≥ new height − `BarsHeight` goes to the first lane at least 1.8 above the new bars (162 for enclosure-12).
- `SetEnclosureCommand` keeps `project.handPoints()` from its creation and passes it in `undo()`.

- [ ] **Step 5: Run them green, then the full suite**

Run: `cmake --build build`, then the full-suite command.
Expected: `100% tests passed`.

- [ ] **Step 6: Commit** — `F20: wires keep hand-drawn points, file version 5`

### Task 3: Automatic wires make way

**Files:**
- Modify: `src/core/wirerouter.h`, `src/core/wirerouter.cpp`
- Test: `tests/core/tst_wirerouter.cpp`

**Interfaces:**
- Produces:

```cpp
// A wire drawn by hand: its route, and its own place among the requests, -1 if it has none.
struct FixedRoute
{
    QList<QPointF> route;
    qsizetype request = -1;
    friend bool operator==(const FixedRoute &, const FixedRoute &) = default;
};
// routes is what routeWires() gives for the same obstacles and requests. Returns them with the
// fixed ones in place: a fixed route at its own request, and another way for each route that runs
// along a fixed one so close that the painted wires would overlap. The other routes stay.
[[nodiscard]] QList<QList<QPointF>> makeWay(const QList<QRectF> &obstacles,
                                            const QList<RouteRequest> &requests,
                                            const QList<QList<QPointF>> &routes,
                                            const QList<FixedRoute> &fixed);
```

- [ ] **Step 1: Write the failing tests**

Base for the first four: no obstacles, three requests straight down from (0,0), (45,0), (90,0) `Down` to (0,200), (45,200), (90,200) `Up`; `routes = routeWires(...)`.

- `noFixedRoutesChangeNothing`: `makeWay(…, {})` equals `routes`.
- `onlyTheWireInTheWayMoves`: fixed `(22.5,0)(22.5,49.5)(45,49.5)(45,148.5)(22.5,148.5)(22.5,200)`. Results 0 and 2 equal `routes`; result 1 differs, is orthogonal, keeps its ends, and `overlaps()` neither the fixed route nor results 0 and 2.
- `crossingIsNotInTheWay`: fixed `(-45,0)(-45,99)(135,99)(135,200)`; all equal `routes`.
- `betweenLanesIsStillInTheWay`: the second fixed route with 47 for 45: result 1 moves, and no vertical line of it beside the fixed one is nearer than 3.6. With 48.7 for 45: all equal `routes`.
- `sharedStubIsNotInTheWay`: obstacle `D1`, one request (41,130) `Down` → (41,400) `Up`, fixed `(41,130)(41,144)(95,144)(95,400)`: unchanged.
- `fixedRouteTakesItsOwnPlace`: base requests, fixed `{ shifted route of wire 1, 1 }`, its inner line at x 63: result 1 is the fixed route, 0 and 2 equal `routes`.
- `makingWayIgnoresTheOrder`: 8 requests in the style of the file's existing order test, two fixed routes each lying on another wire: for 20 shuffles of requests and of fixed routes, each wire gets the same route.
- `farPointsDontGrowTheGrid`: fixed `(-45,0)(-45,9999)(9999.5,9999)(9999.5,0)`: all equal `routes`, and the call takes under 1 s.
- `boxedInWireStaysPut`: the obstacles and requests of the file's boxed-in test plus a fixed route over the boxed-in wire's fallback: that wire's route is unchanged.

- [ ] **Step 2: Run them red** (build error: `'makeWay' was not declared`)

- [ ] **Step 3: Implement `makeWay`**

Share `routeWires()`'s canonical order, `makeGrid()`, `wireEnds()`, `findPath()` and `polyline()`; the grid must come from the same requests, so that its columns are the same. No fixed routes: return `routes`. Otherwise:

1. Read each automatic route back into grid nodes and add its usage. A route without ends or through a blocked node (the fallback) takes no part and stays.
2. Mark each fixed route on every lane nearer to it than 3.6 (one or two), by axis, clipped to the grid; add that as usage.
3. A route is in the way if two consecutive nodes of it are marked along its axis and aren't both in its `Ends`. In canonical order, take each such route's usage away and find it a path at `SharedLaneCost`.

- [ ] **Step 4: Run them green**

Run: `cmake --build build && ctest --test-dir build --output-on-failure -R '^tst_wirerouter$'`
Expected: PASS, the existing tests unchanged.

- [ ] **Step 5: Commit** — `F20: automatic wires make way for hand-drawn ones`

### Task 4: The scene shows hand-drawn wires

**Files:**
- Create: `tests/gui/tst_handwires.cpp`
- Modify: `src/app/editorscene.h`, `src/app/editorscene.cpp` (`syncWires`), `tests/CMakeLists.txt` (register like `tst_routing`, with `housepanel.cpp`)

**Interfaces:**
- Consumes: Tasks 1–3.
- Produces, public in `EditorScene`:

```cpp
// A hand-drawn wire's points where the terminals are now, an automatic wire's turns.
[[nodiscard]] QList<QPointF> wirePoints(const QString &wireId) const;
// The x of a lane, for snappedPoint() and withPoint().
[[nodiscard]] double laneX() const;
```
  and private `std::pair<HandEnd, HandEnd> handEnds(const QString &from, const QString &to) const`.
- In `tst_handwires.cpp`, class `TestHandWires` with `window`, `canvas`, `scene`, `wireItem()`, `wireBetween()` and `routesByEnds()` as in `tst_routing.cpp`, and `void setPoints(const QString &id, const QList<QPointF> &points, bool startedAutomatic)` through `Project::updateWire`.

- [ ] **Step 1: Write the failing tests**

- `freezingAWireMovesNothing`, tutorial and house panel: for each wire in turn, give it its own `wirePoints()` with `startedAutomatic`; `routesByEnds()` is unchanged; then make it automatic again.
- `movingAWireMovesFewOthers`, both panels: for each wire with an inner line, move its longest inner line by 9 with `movedPoint`. Its route is the new one; at most 4 other routes differ; over all wires the average is below 1.5.
- `newHandDrawnWireMovesOnlyWhatIsInItsWay`: tutorial panel without the wire `d3:2`–`l1:L`; add it through the model with points round the left of the enclosure, 45 left of every other wire, not `startedAutomatic`. Every route that differs from before ran along the new one, nearer than 3.6, before it moved.
- `movedDeviceKeepsThePoints`: enclosure-24 with the tutorial panel, `d3:2`–`l1:L` hand-drawn. Move `d3` with `UpdateDeviceCommand` to a free module of row 0, then of row 1. The route is orthogonal, starts and ends on `terminalPos()`, and has the stored points except in the first stretch. Two undos give back every route.
- `reopenedPanelLooksTheSame`: house panel, one wire moved as above, one drawn anew; `writeProject`, `readProject`, `replace`: `routesByEnds()` is the same.
- `enclosureChangeCarriesPoints`: tutorial panel, `pebar:2`–`l1:PE` hand-drawn; 12 → 24 → undo through `SetEnclosureCommand`: orthogonal, on its terminals, clear of the bars' block; undone, every route as before.
- `handChangeSpeed`: `QBENCHMARK` of one `updateWire` that moves a point, on a local `addFullPanel(Project &)`: enclosure-36, 36 C10 breakers, a lamp each, wires breaker–lamp L (36), jumpers between neighbouring breakers (35), lamp–lamp N (35); built with a `QSignalBlocker` and one `changed()` as in `tst_simulating.cpp:996`.
- Screenshots `f20-model-tutorial`, `f20-model-house`.

- [ ] **Step 2: Run them red**

Run: `cmake --build build 2>&1 | grep -m3 error`
Expected: `'class EditorScene' has no member named 'wirePoints'`.

- [ ] **Step 3: Implement**

`syncWires()`: requests come from the automatic and the `startedAutomatic` wires, and `routeWires()` is cached on them as today. Hand-drawn wires: `followedPoints()` between `handEnds()`, then `handRoute()`. `makeWay()` runs when the base routes or the fixed routes changed since its last run, and not at all without a hand-drawn wire. Wire items take their routes as before.

- [ ] **Step 4: Run them green, then the full suite.** Open both screenshots.

- [ ] **Step 5: Measure in Release**

Run: `cmake --preset release && cmake --build build-release --target tst_handwires && ctest --test-dir build-release -V -R '^tst_handwires$' > <scratchpad>/speed.log; grep -A1 "RESULT" <scratchpad>/speed.log`
Expected: under 50 ms per iteration. If over, profile `makeGrid` and `placeCurrentLabels` first, and report the number either way.

- [ ] **Step 6: Commit** — `F20: the canvas shows hand-drawn wires and moves only what is in their way`

### Task 5: The regime and drawing

**Files:**
- Create: `resources/svg/ui/hand-wire.svg` (24×24, the accent blue of `wire.svg`: an orthogonal wire with a dot at each of its two turns; SPDX and a comment line)
- Modify: `src/app/editorscene.h/.cpp`, `src/app/mainwindow.h/.cpp`, `src/app/CMakeLists.txt` (the icon), `translations/*.ts`
- Test: `tests/gui/tst_handwires.cpp`

**Interfaces:**
- Produces, in `EditorScene`: `void setHandMode(bool on)`, `bool isHandMode() const`, signal `void handModeChanged(bool on)`. `wireStart()`, `setWireSection()` and `escapeWireTool()` serve both tools. Scene items with ids `handPreview` and `handPreviewCore`.
- Produces, in `MainWindow`: checkable action `handAction`, between `wireAction` and the section drop-down.

Texts:

| en | ru | kk |
|---|---|---|
| Draw by hand | Провести вручную | Қолмен жүргізу |
| Draw a wire point by point, or move the points of any wire. | Проведите провод по точкам или передвиньте точки любого провода. | Сымды нүктелермен жүргізіңіз немесе кез келген сымның нүктелерін жылжытыңыз. |
| Click a terminal to start a wire, or drag a point. | Щёлкните клемму, чтобы начать провод, или перетащите точку. | Сымды бастау үшін клемманы басыңыз немесе нүктені сүйреңіз. |
| Click to add points, then a terminal. Right-click takes back the last point. | Щёлкайте, чтобы ставить точки, затем клемму. Правая кнопка убирает последнюю точку. | Нүктелер қою үшін, содан кейін клемманы басыңыз. Оң жақ түйме соңғы нүктені алып тастайды. |

- [ ] **Step 1: Write the failing tests** (real clicks on the tutorial panel without the wire `d3:2`–`l1:L`)

- `drawsAWireByHand`: click the button, `d3:2`, two points left of the panel, `l1:L`. One wire more; `points` equals `joinedPoints()` of the snapped clicks; `startedAutomatic` false; conductor, section and length as the Wire tool gives them; the wire is selected; one undo removes it, a redo restores it.
- `previewShowsTheCorner`: after the start and one point, move the cursor off level: `handPreview`'s path is orthogonal, ends at the snapped cursor, and the next click adds exactly its corner. Over `l1:L` it ends on the terminal. Screenshot `f20-drawing`.
- `rightClickTakesBackAPoint`: two points, right-click, finish: the points are those of one click. Right-click with no points left: `wireStart()` is empty, the regime stays on.
- `escDropsTheWireThenLeaves`: Esc with two points: no wire, the regime on; Esc again: off.
- `fullTerminalKeepsTheWireGoing`: with two points placed, click a terminal with two wires: the Wire tool's hint, the points still there; then finish on `l1:L`.
- `startTerminalAgainKeepsThePoints`: with a point placed, click the start terminal: nothing is dropped. With none, the wire is dropped, as by the Wire tool.
- `doubleClickAddsOnePoint`: `QTest::mouseDClick` at an empty place while drawing adds one point.
- `toolsExcludeEachOther`: each button switches the other off and drops an unfinished wire; the section drop-down serves both.
- `undoOfTheStartDropsTheWire`: place a device, start at its terminal, add a point, Ctrl+Z: no wire in progress.
- `disabledInTheTutorial`: on → start the tutorial: off and disabled; enabled again after Skip.
- `switchesDontReact`: a click on a breaker's handle in the regime changes neither the switch nor the selection, and shows the hint.
- `toolbarFitsInEveryLanguage`: at the window's default size, with engineering details on and a three-phase panel, every button of both toolbars is visible in en, ru and kk. Screenshots `f20-toolbar-<lang>`.

- [ ] **Step 2: Run them red** (build error: no member `setHandMode`)

- [ ] **Step 3: Implement**

- One private tool state (none, Wire, by hand). `pressWireTool()`, `clickTerminal()`, `finishWire()`, `cancelWire()`, `syncWireTool()` and `updateWireOverlays()` serve both, with a list of clicked points for drawing by hand.
- A click within `kTerminalReach` of a terminal is on it. Elsewhere it is `snappedPoint()` with the start terminal and the points so far as `level`.
- Finishing stores `joinedPoints(from, clicks, to)`, also when empty. The gate is asked with `StartWire` and `AddWire`.
- `handPreview` is a `QGraphicsPathItem` with the pens of `wirePreview`, the black core for L2 included.
- The Esc shortcut is enabled while either tool is on. `MainWindow` disables `handAction` in `startTutorial()`, switching the regime off first, and enables it in `endTutorial()`.

- [ ] **Step 4: Translate.** `cmake --build build --target update_translations`, fill in the table, and keep unrelated `.ts` changes out of the diff.

- [ ] **Step 5: Run green, then the full suite.** Open the screenshots.

- [ ] **Step 6: Commit** — `F20: draw wires by hand`

### Task 6: Points: light up, drag, remove, add

**Files:**
- Create: `src/app/handpoints.h`, `src/app/handpoints.cpp`
- Modify: `src/app/sceneitems.h/.cpp`, `src/app/editorscene.h/.cpp`, `src/app/CMakeLists.txt`, `translations/*.ts`
- Test: `tests/gui/tst_handwires.cpp`

**Interfaces:**
- Produces:

```cpp
// sceneitems.h: a dot of the regime, 3 units in radius, light with a dark edge in both themes.
class PointItem : public QGraphicsItem // data(EditorScene::IdKey) is "point"
{
public:
    PointItem(const QString &wireId, qsizetype index);
    [[nodiscard]] QString wireId() const;
    [[nodiscard]] qsizetype index() const; // in EditorScene::wirePoints()
};
void WireItem::setLit(bool lit); // drawn as when selected
[[nodiscard]] bool WireItem::isLit() const;

// handpoints.h: the points shown in the regime and what the mouse does to them. A friend of
// EditorScene, which owns it and passes it the mouse events the drawing doesn't take.
class HandPoints : public QObject
{
public:
    HandPoints(EditorScene &scene, Project &project, QUndoStack &undoStack);
    void setShown(bool shown);
    void sync(); // after every layout, selection change and change of the wire in progress
    bool press(QGraphicsSceneMouseEvent *event); // false: not on a point or a wire
    void move(QGraphicsSceneMouseEvent *event);
    void release(QGraphicsSceneMouseEvent *event);
    bool cancelDrag(); // false if there was none
    void retranslate();
};
```
  Actions `removePointAction` and `addPointAction` in the existing `deviceContextMenu`.

Texts: Remove point / Убрать точку / Нүктені алып тастау; Add point / Добавить точку / Нүкте қосу.

- [ ] **Step 1: Write the failing tests** (tutorial panel, real mouse events)

- `showsAPointAtEveryTurn`: in the regime there is one `PointItem` per entry of `wirePoints()`, 92 on this panel, none on a terminal; none after leaving. Screenshots `f20-points-dark`, `f20-points-light`, and of the house panel.
- `pointingLightsTheWireUp`: the cursor over a dot: only its wire `isLit()`; off it: none.
- `dragsAPointOfAnAutomaticWire`: drag a turn of `d3:2`–`l1:L` by (−27, 18) in the scene. While dragging only its route changes. After release its points equal `movedPoint()` to the snapped target and `startedAutomatic` is true. One undo makes it automatic again, with every route as before; redo.
- `aDragBackToItsPlaceChangesNothing`: press, move away and back, release: nothing on the undo stack, the wire still automatic.
- `escDuringADragPutsThePointBack`: the route as before, nothing pushed, the regime still on.
- `undoDuringADragDropsIt`: Ctrl+Z with the button held, after an earlier edit: the edit is undone, the drag is over, the release pushes nothing, every route matches the project. The same for a press that never saw its release, followed by a new press.
- `dragStartedByADoubleClick`: `mouseDClick`'s second press on a dot starts a drag.
- `removesAPointFromTheMenu`: right-click a dot of a wire with 4 turns: wire selected, "Remove point" and Delete in the menu; chosen, the wire has 2 turns and `points`. One undo step.
- `neededPointsCantBeRemoved`: on a wire with 2 turns "Remove point" is there and disabled.
- `addsAPointFromTheMenu`: right-click the middle of a wire's longest line, "Add point": one straight point there, the wire is hand-drawn, no other route changes. Drag it off the line: a step.
- `selectedWireGetsThePress`: two wires with a turn on the same spot (`d5:1` area on this panel, or built through the model): click one wire, drag from the shared spot: that wire moves; then the same with the other.
- `clickSelects`: a left click on a wire or on a dot selects that wire; Delete removes it.
- `drawingIgnoresDots`: while drawing, a click on a dot adds a point there and moves nothing.
- `openingAProjectShowsItsDots`: in the regime with an unfinished wire, File → New, then File → Open the v4 house file: no wire in progress, one dot per entry of `wirePoints()` each time.
- `lockedWiresDontMove`: with a gate that refuses `EditWire`, a drag puts the point back and shows the gate's hint.

- [ ] **Step 2: Run them red** (build error: `app/handpoints.h` missing)

- [ ] **Step 3: Implement**

- Press order when no wire is in progress: the nearest of terminal and dots within `kTerminalReach`; between dots at the same distance the selected wire's, else the last wire's; then a wire; then the hint.
- A drag starts after `QApplication::startDragDistance()`, works from the points at the press, and shows `handRoute(movedPoint(…))` on the wire's own item. `level` for snapping: the wire's other turns and both terminals.
- Every edit pushes `UpdateWireCommand` with `points` set and, if the wire was automatic, `startedAutomatic = true`. If the points are the ones it had, nothing is pushed. The gate is asked with `EditWire`.
- A `Project::changed` during a drag cancels it.

- [ ] **Step 4: Translate** (as in Task 5). **Run green, then the full suite.** Open the screenshots.

- [ ] **Step 5: Commit** — `F20: move, remove and add the points of any wire`

### Task 7: Scenario, documents, gates

**Files:**
- Create: `docs/adr/0044-wires-drawn-by-hand.md`
- Modify: `docs/adr/README.md`, `docs/adr/0027-…md` and `0043-…md` (a status note "refined by 0044"), `docs/roadmap.md` (table row and section F20)
- Test: `tests/gui/tst_handwires.cpp`

- [ ] **Step 1: Write the scenario test** `drawsAndCorrectsWiresByHand`

On the tutorial panel, by mouse only: enter the regime; draw `d3:2`–`l1:L` anew over three points; drag a turn of an automatic wire; remove one; add one and pull it into a step; undo and redo all of it; leave the regime (no `PointItem` left); move `d5` by a module with the mouse; save through File → Save as, New, Open. Every route equals the one before saving; `checkRoutes()`-style: orthogonal, on the terminals. The printout (`PanelPrint::writePng`) has no dots. Screenshots `f20-scenario-<step>` and `f20-printout.png`.

- [ ] **Step 2: Run it.** It may pass at once, as Tasks 4–6 built everything; if it fails, fix the code, not the test. Open every screenshot: straight lines, wires on their terminals, no dots outside the regime, readable dots in both themes.

- [ ] **Step 3: Write ADR 0044.** Decisions: points stored on the wire, and why that now replaces 0027's "never stored"; right angles and the shape rules; the two-step layout with the measured 14–25 against under 1 wires moved, and the Release time of Task 4; `startedAutomatic`; points following the bars and loads; file v5. Rejected: automatic wires ignoring hand-drawn ones, freezing everything, letting the router fill in between points. Add it to the index; add F20 to the roadmap as done.

- [ ] **Step 4: Smoke-test the real binary**

Run: `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/electricity & sleep 3; import -window root build/screenshots/app.png; kill $!'`
Open `app.png`: the new button with its icon.

- [ ] **Step 5: Quality gates**

Run: `scripts/quality_gates.sh > <scratchpad>/gates.log 2>&1; echo exit $?`
Expected: `exit 0` and `All quality gates passed`.

- [ ] **Step 6: Commit** — `F20: scenario test, ADR 0044, roadmap`

- [ ] **Step 7: Owner acceptance.** Show the owner the screenshots and ask them to redraw a wire they don't like.
