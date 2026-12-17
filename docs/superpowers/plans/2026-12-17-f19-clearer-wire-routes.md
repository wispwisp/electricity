# F19 Clearer Wire Routes Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** automatic wire routes that a beginner can follow end to end: every wire on its own path, free to run outside the enclosure, with a gap between neighbours, few crossings and bends, and the same picture whatever order the wires were drawn in.

**Architecture:** the GUI-free router `routeWires` in `panelcore` keeps its A* search on a 4.5-unit grid. It loses the preferred area, routes normalised requests in a canonical order, and lays all wires out together over up to 8 rounds of negotiated congestion (sharing a lane gets dearer each round, contested nodes gather history). `EditorScene::panelRect()` grows to cover the wires so Fit shows them.

**Tech Stack:** C++20, Qt 6.12 static (Core for the router; Widgets, Test for the GUI test), Qt Test offscreen, Xvfb smoke run.

**Spec:** `docs/superpowers/specs/2026-12-17-f19-clearer-wire-routes-design.md` (approved by the owner 2026-12-17). Read it before any task.

## Global Constraints

- **Kept from today** (spec, Constraints): routes are orthogonal, start and end on the terminal screws, leave each terminal from its fixed side (`Exit`), never cross an obstacle; the boxed-in fallback stays; designations are drawn over wires; routes are never stored, files don't change; the router links only Qt Core (ADR 0006). `EditorScene::routeObstacles()`, `routeEnd()` and `kWireLaneWidth` (4.5) don't change.
- **Order independence:** `routeWires` returns one route per request, in request order, and the routes don't depend on that order or on which end a request starts from.
- **Cost bounds the core tests encode** (tune only inside them): `CrossingCost` 6–12 pitches, `BendCost` 3–6 pitches, `AdjacentCost` 1–4 pitches per step. Pitch stays 4.5.
- **Speed budget** (spec, builder's call): `TestRouting::layoutSpeed` (one change on the house panel, which re-routes every wire) under **100 ms in the Release build**; the full Debug suite's `Total Test time (real)` at most **110 %** of Task 1's baseline. If over, make each search cheaper first (Task 3, Step 7) and cut rounds last; never batch routing across changes.
- **Approved by approving this plan** (owner's test-edit rule), done in Task 2 and nowhere else:
  - A. `tests/core/tst_wirerouter.cpp`: delete the `Preferred` constant (line 14) and drop the `Preferred` argument from the `routeWires` calls at lines 64, 88, 122, 134, 158, 160 and 175. No assertion changes.
  - B. `tests/core/tst_wirerouter.cpp`: delete `staysInsidePreferredArea` (declaration line 80, body lines 143–148). It asserts the opposite of the spec's goal 2, and the router no longer has a preferred area.

  Every other existing test that fails is collected for the checkpoint (Task 5) and **not touched before the owner's answer**. Known at risk: `TestWiring::designationsDrawOverWires` (`tests/gui/tst_wiring.cpp:566`). New tests written in this plan are final once their task is reviewed; changing one later also needs the owner.
- **Order change from the spec:** the spec puts `panelRect()` after the checkpoint. It moves before it (Task 4), so that its test fallout (zoom after Fit) is on the one list the owner approves. The owner asked to be asked once.
- **Red/green TDD.** Run each new test red before writing code. A test marked *guard* may pass before the change; say so in the report. Never adjust a test's values to make it pass; if a test seems wrong, stop and report.
- **Commands:** build `cmake --build build`; one test `ctest --test-dir build --output-on-failure -R '^<name>$'`; full suite `ctest --test-dir build --output-on-failure > <scratchpad>/ctest.log 2>&1; echo exit $?`, then `grep -E "tests passed|Total Test time" <scratchpad>/ctest.log` (never pipe ctest into `tail`); gates `scripts/quality_gates.sh` (about 10 minutes: `run_in_background` or a 600000 ms timeout).
- **No polling or wait loops** (`until`/`while` with grep, pgrep or sleep) in any command or subagent. Before reporting, nothing you started is still running.
- **Commits:** on `main`, message starts with `F19: ` and ends with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never `git push`. Commit only if the owner agreed to commits for this plan; otherwise skip the commit steps.
- **GUI tests** run offscreen through `add_gui_test`, save screenshots with `tests/gui/screenshot.h`, and every screenshot is opened and looked at. Smoke runs use `./build/electricity`.
- **No new strings**, so no translations.

## Review Focus

1. **Two wires on one terminal** (a device terminal holds two): canonical sorting and direction flips must keep each route with its own request. → Task 2, `sharedTerminalKeepsRequestOrder`.
2. **A wire with no way out among routable ones**: its fallback must not disturb the others' rounds. → Task 3, `boxedInWireLeavesOthersAlone`.
3. **A load placed far out on the canvas**: the wider grid border and the rounds must still reach it. → Task 3, `reachesAFarTerminal`.
4. **Undo and redo**: after deleting and redrawing a wire, undoing both gives back exactly the picture before. → Task 2, `redrawnWireLeavesThePictureAlone`.
5. **An empty panel** (no wires, or the last one deleted). → Task 2, `noRequestsGiveNoRoutes`.

---

### Task 1: Baseline scenario test and measurements

**Files:**
- Create: `tests/gui/tst_routing.cpp`
- Modify: `tests/CMakeLists.txt` (after the `tst_threephasescenario` lines)

**Interfaces:**
- Produces, in `tst_routing.cpp` (class `TestRouting`, members `window`, `canvas`, `scene` set up in `init()` exactly as `TestWiring::initTestCase/init/cleanup` in `tests/gui/tst_wiring.cpp:308-332`):
  - `void checkRoutes()`: the invariants below, for every wire of the project.
  - `QString wireBetween(const QString &a, const QString &b) const`: as `TestThreePhaseScenario::wireBetween`.
  - `WireItem *wireItem(const QString &id) const`: as `TestWiring::wireItem`.
  - `QMap<QString, QPolygonF> routesByEnds() const`: each wire's route keyed `"<a>|<b>"` with `a < b` its two terminal ids, the polygon reversed if needed so it starts at `a`'s terminal.
  - `void clickWireButton()`, `void clickTerminal(const QString &id)`, `void clickWire(const QString &id)`: as in `tests/gui/tst_wiring.cpp` (`clickWire` clicks the midpoint of the longest segment that this wire alone covers).

- [ ] **Step 1: Register the test**

```cmake
add_gui_test(tst_routing gui/tst_routing.cpp housepanel.cpp)
target_include_directories(tst_routing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
```

- [ ] **Step 2: Write the baseline test**

`checkRoutes()`, with `orthogonal()` and `routesOverlap()` as file-local helpers (`routesOverlap` = `overlaps` of `tests/core/tst_wirerouter.cpp:44-59`, skipping each route's first and last segment, the stubs two wires on one terminal share):

```cpp
for (const Wire &wire : project.wires()) {
    const QPolygonF route = wireItem(wire.id)->route();
    QVERIFY2(orthogonal(route), qPrintable(wire.id));
    QCOMPARE(route.first(), scene->terminalPos(wire.from));
    QCOMPARE(route.last(), scene->terminalPos(wire.to));
    for (const PlacedDevice &device : project.devices())
        QVERIFY2(!crossesInside(route, scene->slotRect(device.row, device.module,
                                                       project.moduleWidth(device))),
                 qPrintable(wire.id + u" crosses "_s + device.id));
    QVERIFY2(!crossesInside(route, sceneItem(scene, u"supply"_s)->sceneBoundingRect()),
             qPrintable(wire.id));
    for (const PlacedLoad &load : project.loads())
        if (load.socket.isEmpty())
            QVERIFY2(!crossesInside(route, project.loadOutline(load)),
                     qPrintable(wire.id + u" crosses "_s + load.id));
    for (const Wire &other : project.wires())
        if (other.id != wire.id)
            QVERIFY2(!routesOverlap(route, wireItem(other.id)->route()),
                     qPrintable(wire.id + u" on "_s + other.id));
}
```

Test functions:
- `tutorialPanelRoutes()`: `addRelayTutorialPanel(project)`, `addTutorialLoads(project)`, `canvas->fitToPanel()`, `checkRoutes()`; `saveScreenshot(*window, "f19", "tutorial-panel")`; `QCOMPARE(PanelPrint(project, u"F19"_s, QDate(2026, 12, 17)).writePng(QStringLiteral(SCREENSHOT_DIR "/f19-tutorial-printout.png")), QString())`.
- `housePanelRoutes()`: the same with `addHousePanel(project)`, screenshots `f19-house-panel` and `f19-house-printout.png`.
- `layoutSpeed()`: `addHousePanel(project)`; `id` = the first wire whose `to` starts with `l`; `bool flip = false; QBENCHMARK { QVERIFY(project.setCableLength(id, flip ? 15 : 16)); flip = !flip; }`.

- [ ] **Step 3: Run it**

Run: `cmake --build build && ctest --test-dir build --output-on-failure -R '^tst_routing$'`
Expected: PASS. This is today's behaviour; if an invariant fails, stop and report it to the owner as an existing bug (don't weaken the check).

- [ ] **Step 4: Keep the before pictures and numbers**

Open the four PNGs. Copy them to `build/screenshots/f19-before/`. Record in `build/screenshots/f19-before/measurements.txt`:
- Debug: the `RESULT : TestRouting::layoutSpeed()` line from `ctest --test-dir build -R '^tst_routing$' -V`;
- Release: `cmake --preset release && cmake --build build-release --target tst_routing`, then the same line from `ctest --test-dir build-release -R '^tst_routing$' -V`;
- the full Debug suite's `Total Test time (real)` (full-suite command above; all tests must pass).

If Release is already over 100 ms, stop and report before Task 2.

- [ ] **Step 5: Commit**

```bash
git add tests/CMakeLists.txt tests/gui/tst_routing.cpp
git commit -m "F19: baseline routing scenario test"
```

### Task 2: Outside costs the same; routes don't depend on order or direction

**Files:**
- Modify: `src/core/wirerouter.h`, `src/core/wirerouter.cpp`
- Modify: `src/app/editorscene.cpp:1417-1418` (the `routeWires` call)
- Test: `tests/core/tst_wirerouter.cpp` (edits A and B of Global Constraints, then new tests), `tests/gui/tst_routing.cpp`

**Interfaces:**
- Produces: `[[nodiscard]] QList<QList<QPointF>> routeWires(const QList<QRectF> &obstacles, const QList<RouteRequest> &requests);` The header comment loses the preferred area and says the routes don't depend on the requests' order or direction.

- [ ] **Step 1: Apply edits A and B, and write the failing core tests**

`D1 = QRectF(32, 39, 18, 99)` (a 1-module body, terminal column 41 in its middle, so going round it left or right ties).

```cpp
void TestWireRouter::routesDoNotDependOnRequestOrder()
{
    const QList<QRectF> obstacles{ DeviceA, DeviceB, DeviceC };
    const QList<RouteRequest> requests{
        request({ 41, 56 }, Exit::Up, { 113, 56 }, Exit::Up),
        request({ 59, 56 }, Exit::Up, { 131, 56 }, Exit::Up),
        request({ 41, 130 }, Exit::Down, { 95, 130 }, Exit::Down),
    };
    const QList<QList<QPointF>> forward = routeWires(obstacles, requests);
    QList<RouteRequest> reversed = requests;
    std::ranges::reverse(reversed);
    QList<QList<QPointF>> backward = routeWires(obstacles, reversed);
    std::ranges::reverse(backward);
    QCOMPARE(backward, forward);
}

void TestWireRouter::routeDoesNotDependOnDirection()
{
    const QList<QPointF> there
            = routeWires({ D1 }, { request({ 41, 56 }, Exit::Up, { 41, 130 }, Exit::Down) }).value(0);
    QList<QPointF> back
            = routeWires({ D1 }, { request({ 41, 130 }, Exit::Down, { 41, 56 }, Exit::Up) }).value(0);
    std::ranges::reverse(back);
    QCOMPARE(back, there);
}

void TestWireRouter::sharedTerminalKeepsRequestOrder() // guard
{
    const QList<RouteRequest> requests{
        request({ 41, 56 }, Exit::Up, { 113, 56 }, Exit::Up),
        request({ 77, 56 }, Exit::Up, { 41, 56 }, Exit::Up),
    };
    const QList<QList<QPointF>> routes = routeWires({ DeviceA, DeviceB, DeviceC }, requests);
    QCOMPARE(routes.size(), 2);
    QCOMPARE(routes[0].first(), QPointF(41, 56));
    QCOMPARE(routes[0].last(), QPointF(113, 56));
    QCOMPARE(routes[1].first(), QPointF(77, 56));
    QCOMPARE(routes[1].last(), QPointF(41, 56));
}

void TestWireRouter::noRequestsGiveNoRoutes() // guard
{
    QVERIFY(routeWires({ DeviceA }, {}).isEmpty());
}
```

- [ ] **Step 2: Write the failing GUI test**

`redrawnWireLeavesThePictureAlone()` in `tst_routing.cpp`: relay tutorial panel with loads, `canvas->fitToPanel()`, `before = routesByEnds()`; `clickWire(wireBetween("d1:2", "d6:1"))`, `canvas->setFocus()`, `QTest::keyClick(canvas, Qt::Key_Delete)`, assert the wire is gone; `clickWireButton()`, `clickTerminal("d6:1")`, `clickTerminal("d1:2")`, assert `wireBetween` finds it; `QCOMPARE(routesByEnds(), before)`; screenshot `f19-redrawn`. Then `QTest::keyClick(canvas, Qt::Key_Escape)` (tool off) and `QTest::keyClick(canvas, Qt::Key_Z, Qt::ControlModifier)` twice: the wire is back with its old id and `QCOMPARE(routesByEnds(), before)`.

- [ ] **Step 3: Run them to see them fail**

Run: `cmake --build build`: it fails to compile, the tests use the new signature. Make only Step 4's first bullet (the signature and its one caller), then run `ctest --test-dir build --output-on-failure -R '^tst_(wirerouter|routing)$'`.
Expected: FAIL in `routesDoNotDependOnRequestOrder` and `redrawnWireLeavesThePictureAlone`; `routeDoesNotDependOnDirection` should fail too (report it if it passes; keep it as a guard).

- [ ] **Step 4: Implement in `src/core/wirerouter.cpp`**

- Drop the `preferred` parameter, `OutsideFactor`, `stepsToPreferred` and `goalOutside`; the heuristic becomes `steps * Pitch`. Update the call in `EditorScene::syncWires()` (no other caller).
- Normalise each request so `from` is the smaller end point (x, then y), swapping the exits with the points; remember which were flipped.
- Route in canonical order: request indices stably sorted by (Manhattan length, from.x, from.y, to.x, to.y) of the normalised request.
- `makeGrid` takes its x origin from the first request in that order (today `requests.first()`).
- Return each route at its request's own index, reversed if its request was flipped.

- [ ] **Step 5: Run the tests**

Run: `ctest --test-dir build --output-on-failure -R '^tst_(wirerouter|routing)$'`
Expected: PASS. Other GUI tests may now fail on route details: don't touch them; Task 5 collects them.

- [ ] **Step 6: Commit**

```bash
git add src/core/wirerouter.h src/core/wirerouter.cpp src/app/editorscene.cpp tests/core/tst_wirerouter.cpp tests/gui/tst_routing.cpp
git commit -m "F19: routes don't depend on the wires' order or direction, outside costs the same"
```

### Task 3: Gap, crossings, bends and repair rounds

**Files:**
- Modify: `src/core/wirerouter.cpp`
- Test: `tests/core/tst_wirerouter.cpp`

**Interfaces:**
- Consumes: Task 2's `routeWires(obstacles, requests)`. No interface change.

- [ ] **Step 1: Write the failing core tests**

File-local helpers: `int crossings(const QList<QPointF> &a, const QList<QPointF> &b)` counts pairs of perpendicular segments, one from each route, that meet at a point inside both (not at a segment's end); `double parallelGap(const QList<QPointF> &a, const QList<QPointF> &b)` is the least distance between two parallel segments, one from each route, whose runs overlap by more than 0, or infinity.

```cpp
void TestWireRouter::keepsALaneFreeBetweenParallelWires()
{
    const QList<QList<QPointF>> routes = routeWires(
            { DeviceA, DeviceB, DeviceC },
            { request({ 41, 56 }, Exit::Up, { 113, 56 }, Exit::Up),
              request({ 59, 56 }, Exit::Up, { 131, 56 }, Exit::Up) });
    QVERIFY(parallelGap(routes[0], routes[1]) >= 9);
}

// Three short wires stand between Top and Bottom; the fourth runs from Left to Right. Over Top
// is 45 longer with one more bend; across is three crossings.
QList<QList<QPointF>> groupAndCrossing(const QRectF &top)
{
    const QRectF bottom(90, 121.5, 36, 18), left(36, 103.5, 18, 27), right(162, 103.5, 18, 27);
    QList<RouteRequest> requests;
    for (double x : { 99.0, 108.0, 117.0 })
        requests << request({ x, top.bottom() }, Exit::Down, { x, 121.5 }, Exit::Up);
    requests << request({ 45, 103.5 }, Exit::Up, { 171, 103.5 }, Exit::Up);
    return routeWires({ top, bottom, left, right }, requests);
}

void TestWireRouter::goesAroundAGroupRatherThanAcross()
{
    const QList<QList<QPointF>> routes = groupAndCrossing(QRectF(90, 81, 36, 9));
    for (int i = 0; i < 3; ++i)
        QCOMPARE(crossings(routes[3], routes[i]), 0);
}

void TestWireRouter::crossesRatherThanALongDetour() // guard: over a tall Top is 207 longer
{
    const QList<QList<QPointF>> routes = groupAndCrossing(QRectF(90, 0, 36, 90));
    QVERIFY(std::ranges::all_of(routes[3], [](QPointF p) { return p.y() > 90 && p.y() < 121.5; }));
}

// One free lane, x 94.5, between two tall blocks. The short wire takes it alone but can go round
// the left block 54 longer; the long wire's way round is 108 longer with three bends.
void TestWireRouter::aLongWireGetsTheChannelAShortOneCanLeave()
{
    const QList<QRectF> obstacles{
        QRectF(45, 0, 45, 180), QRectF(99, 0, 45, 180),        // the blocks
        QRectF(72, -27, 18, 13.5), QRectF(72, 193.5, 18, 13.5), // the short wire's bodies
        QRectF(85.5, -36, 18, 13.5), QRectF(85.5, 202.5, 18, 13.5), // the long wire's
    };
    const QList<QList<QPointF>> routes = routeWires(
            obstacles, { request({ 81, -13.5 }, Exit::Down, { 81, 193.5 }, Exit::Up),
                         request({ 94.5, -22.5 }, Exit::Down, { 94.5, 202.5 }, Exit::Up) });
    QVERIFY(std::ranges::all_of(routes[1], [](QPointF p) { return p.x() == 94.5; }));
    QVERIFY(std::ranges::any_of(routes[0], [](QPointF p) { return p.x() < 45; }));
}

void TestWireRouter::boxedInWireLeavesOthersAlone() // guard
{
    // a copy of fallsBackWhenBoxedIn's five obstacles; that test stays as it is
    const QList<QRectF> obstacles{ /* … */ };
    const RouteRequest free = request({ 140, 140 }, Exit::Up, { 200, 140 }, Exit::Up);
    const QList<QList<QPointF>> routes = routeWires(
            obstacles, { request({ 41, 56 }, Exit::Up, { 122, 110 }, Exit::Down), free });
    QCOMPARE(routes[0], (QList<QPointF>{ { 41, 56 }, { 41, 110 }, { 122, 110 } }));
    QCOMPARE(routes[1], routeWires(obstacles, { free }).value(0));
}

void TestWireRouter::reachesAFarTerminal() // guard
{
    const QList<QPointF> route = routeWires(
            { DeviceA }, { request({ 41, 56 }, Exit::Up, { 2000.5, 56 }, Exit::Up) }).value(0);
    QVERIFY(orthogonal(route));
    QCOMPARE(route.last(), QPointF(2000.5, 56));
    QVERIFY(route[1].y() < 56);
    QVERIFY(!crossesInside(route, DeviceA));
}
```

- [ ] **Step 2: Run them to see them fail**

Run: `cmake --build build && ctest --test-dir build --output-on-failure -R '^tst_wirerouter$'`
Expected: FAIL in `keepsALaneFreeBetweenParallelWires`, `goesAroundAGroupRatherThanAcross` and `aLongWireGetsTheChannelAShortOneCanLeave`; the guards pass.

- [ ] **Step 3: Implement the costs and the rounds**

The grid keeps, per node, `count[axis]` (how many wires run along that axis through it) and `history` (double), replacing `used`. A wire's usage is added and removed as a whole. Fallback routes take no usage, as today.

```
Pitch 4.5; BendCost 4·Pitch; CrossingCost 8·Pitch; AdjacentCost 2·Pitch;
SharedLaneCost 40·Pitch (today's); MaxRounds 8; BoundsPadding max(10, 2·requests + 2) lanes
share(r) = min(SharedLaneCost, Pitch·(2^r − 1))       // 0 in round 0

step into `next` along `axis`, from `node`, for the wire being routed (its own usage removed;
its own end nodes pay only length and bends):
    Pitch
  + BendCost                          if axis changes at node
  + share(r) + history[node]          if it bends on a node another wire uses
  + share(r) + history[next]          if another wire runs along axis through next
  + CrossingCost                      else if another wire runs across next
  + AdjacentCost                      if a neighbour of next, across axis, has another wire along axis

round 0: route every wire in canonical order, adding its usage
for r in 1 .. MaxRounds-1:
    if r > 1 and the last round changed no route and no node has a count ≥ 2: stop
    history += Pitch on every node with some count[axis] ≥ 2
    for each wire in canonical order: remove its usage, route it with share(r), add it back
```

Sharing is free in round 0 so every wire first takes its own best path; it gets dearer each round, and the wire with the cheaper way out leaves first. History is paid only where another wire is, so a wire alone on a once-contested lane isn't pushed off it. Crossings gather no history.

- [ ] **Step 4: Run the core tests**

Run: `ctest --test-dir build --output-on-failure -R '^tst_wirerouter$'`
Expected: PASS, all of them, including the ones from before F19.

- [ ] **Step 5: Look and tune**

Run `ctest --test-dir build --output-on-failure -R '^tst_routing$'` and open the four `f19-*` PNGs next to `build/screenshots/f19-before/`. Look for: a visible gap between neighbouring wires, few crossings, jumpers (QF1→KV1, QD1→QF2) just above or below the devices, wires going round the outside where that is clearer and not far from the panel. Change only the constants, inside the bounds in Global Constraints, and rerun `tst_wirerouter` after each change. Record each change and why.

If a wire runs over the supply caption or a load caption (spec, Constraints): red test first (`keepsOffAvoidedAreas`: a straight route through an avoided rect goes round it when that is at most a few lanes longer), then a third parameter `const QList<QRectF> &avoid = {}` to `routeWires`, each step into an avoided area costing extra, and `EditorScene::syncWires()` passing the supply text's and the load captions' scene rects. Not otherwise.

- [ ] **Step 6: Measure**

Release and Debug `layoutSpeed` and the full Debug suite's total time, as in Task 1 Step 4, into `build/screenshots/f19-after/measurements.txt`. The full suite will have failures in older GUI tests; note them, don't fix them.

- [ ] **Step 7: Stay inside the budget**

If over budget: first allocate the search buffers (cost, parent, done) once per `routeWires` call and reset them per search with a visit stamp; then mark blocked nodes per obstacle over the node range it covers instead of testing every node against every obstacle; then lower `MaxRounds`. Re-measure after each.

- [ ] **Step 8: Commit**

```bash
git add src/core/wirerouter.cpp tests/core/tst_wirerouter.cpp
git commit -m "F19: wires keep a gap, avoid crossings and negotiate lanes over rounds"
```

### Task 4: Fit shows the wires

**Files:**
- Modify: `src/app/editorscene.cpp` (`panelRect()`, end of `syncWires()`), `src/app/editorscene.h` (`panelRect()` comment if it has one)
- Test: `tests/gui/tst_routing.cpp`

**Interfaces:**
- Produces: `EditorScene::panelRect()` also covers every wire item's `sceneBoundingRect()`; `syncWires()` ends with `updateSceneRect()`.

- [ ] **Step 1: Write the failing test**

```cpp
void TestRouting::fitShowsWiresOutsideThePanel()
{
    Project &project = window->project();
    addRelayTutorialPanel(project);
    const QRectF panel = scene->panelRect();
    // A lamp above and left of everything: its wire comes in from above, outside the old frame.
    const QPointF topLeft(std::floor(panel.left() / 4.5) * 4.5 - 90,
                          std::floor(panel.top() / 4.5) * 4.5 - 63);
    const QString lamp = project.addLoad(
            loadFromType(*project.catalog().loadType(u"ceiling-lamp"_s), topLeft));
    QVERIFY(!lamp.isEmpty());
    canvas->fitToPanel();
    clickWireButton();
    clickTerminal(u"d3:2"_s);
    clickTerminal(lamp + u":L"_s);
    QVERIFY(!wireBetween(u"d3:2"_s, lamp + u":L"_s).isEmpty());
    QTest::keyClick(canvas, Qt::Key_Escape);
    auto *viewMenu = window->findChild<QMenu *>(u"viewMenu"_s);
    clickMenuBarItem(*window, viewMenu);
    clickMenuItem(viewMenu, window->findChild<QAction *>(u"fitAction"_s));
    for (const Wire &wire : project.wires()) {
        const QRectF rect = wireItem(wire.id)->sceneBoundingRect();
        QVERIFY2(scene->panelRect().contains(rect), qPrintable(wire.id));
        QVERIFY2(fullyVisible(canvas, rect), qPrintable(wire.id));
    }
    QVERIFY(saveScreenshot(*window, u"f19"_s, u"fit"_s));
}
```

- [ ] **Step 2: Run it to see it fail**

Run: `cmake --build build && ctest --test-dir build --output-on-failure -R '^tst_routing$'`
Expected: FAIL on `scene->panelRect().contains(rect)` for the lamp's wire.

- [ ] **Step 3: Implement** `panelRect()` unites each `WireItem`'s `sceneBoundingRect()`; `syncWires()` calls `updateSceneRect()` last.

- [ ] **Step 4: Run it**

Run: `ctest --test-dir build --output-on-failure -R '^tst_routing$'`
Expected: PASS. Look at `f19-fit.png`.

- [ ] **Step 5: Commit**

```bash
git add src/app/editorscene.cpp src/app/editorscene.h tests/gui/tst_routing.cpp
git commit -m "F19: Fit shows the wires"
```

### Task 5: Checkpoint — the owner approves the look and the list

No code. Work stops at the end of this task until the owner answers.

- [ ] **Step 1: Collect the failures**

Run the full suite (command in Global Constraints). For each failing test, from the `Loc: [file(line)]` lines and the code, list every failing assertion: `file:line`, what it checks, why the new routes break it, the proposed new form (old → new). A helper that fails (a click that finds no free midpoint, a view that no longer contains a segment) is listed as the helper's line with its proposed change. Nothing is edited.

- [ ] **Step 2: Send the owner one message** with:
- the before/after pairs: `build/screenshots/f19-before/` and the current `build/screenshots/f19-tutorial-panel.png`, `f19-tutorial-printout.png`, `f19-house-panel.png`, `f19-house-printout.png`, plus `f19-fit.png`;
- the list from Step 1;
- the speed numbers, before and after (Release `layoutSpeed`, Debug `layoutSpeed`, suite total time), against the budget;
- the constant values chosen in Task 3 Step 5.

Ask them to approve the look and the list in one answer. If they don't like the look, go back to Task 3 Step 5 with their words and come back here.

### Task 6: The approved test edits

**Files:** exactly those on the approved list.

- [ ] **Step 1: Make exactly the approved edits**, no others.
- [ ] **Step 2: Run the full suite.** Expected: `100% tests passed`. A new failure is not covered by the approval: stop and report it.
- [ ] **Step 3: Look at the screenshots** of every test touched; open them.
- [ ] **Step 4: Commit** `F19: tests follow the new routes (approved by the owner)`.

### Task 7: ADR, roadmap, gates, smoke run

**Files:**
- Create: `docs/adr/0043-wire-routes-laid-out-together.md` (format of `docs/adr/0042-release-licenses-icon.md`)
- Modify: `docs/adr/README.md` (row 0043), `docs/roadmap.md` (row and section F19)

- [ ] **Step 1: Write ADR 0043**, Status Accepted, refining 0027. Decision: the router has no preferred area, a step costs the same inside and outside the enclosure; requests are normalised and routed in a canonical order (shortest first), so routes don't depend on the wires' order or direction; wires negotiate lanes over up to 8 rounds, sharing free in round 0 and dearer each round up to today's 40 lanes, with history on contested nodes; crossings, bends and running beside another wire have fixed costs (the values chosen); a free lane between parallel wires is a cost, not a rule, because bar holes are 9 apart and two wires share a terminal; `panelRect()` covers the wires. Rejected: cables (owner), keeping drawn wires in place (owner chose relayout), corridors first, a hard gap rule. Consequences: adding or deleting a wire can move others; the measured routing time; files unchanged.
- [ ] **Step 2: Index and roadmap.** A 0043 row in `docs/adr/README.md` in the style of the others. In `docs/roadmap.md`: the row `| F19 | Clearer wire routes | ☑ |` and a section "## F19. Clearer wire routes": added 2026-12-17 after F18, links to the spec and ADR 0043, goal in one sentence, scenario test `tst_routing`.
- [ ] **Step 3: Quality gates.** `scripts/quality_gates.sh` with `run_in_background`, output to a log; read its end. Expected: every step passes.
- [ ] **Step 4: Smoke run.** `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/electricity & sleep 3; import -window root build/screenshots/f19-app.png; kill $!'` (check `./build/electricity` is freshly built); open the PNG.
- [ ] **Step 5: Commit** `F19: ADR 0043, roadmap`.
