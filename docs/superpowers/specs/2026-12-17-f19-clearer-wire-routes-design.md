# F19 — Clearer wire routes

Date: 2026-12-17 · Status: approved by the owner (2026-12-17)

Roadmap item: F19 (to be added after F18; the roadmap was complete).
ADRs: [0006](../../adr/0006-core-and-app-layering.md),
[0007](../../adr/0007-electrical-model.md),
[0027](../../adr/0027-wires-roles-colours-routes.md),
[0028](../../adr/0028-loads-plugging-cables.md),
[0037](../../adr/0037-panel-printout.md).
Earlier designs this changes: [F06 wiring, "Routes"](2026-11-22-f06-wiring-design.md),
[F07 loads](2026-11-22-f07-loads-design.md).

## Intent

The owner does not like how the automatic wire routes look today and wants
them **clear**: someone who is not an electrician should be able to follow any
single wire on the canvas (and on the printout) from one end to the other.
Clarity beats realism: **wires may run well outside the enclosure** if that
makes them easier to follow (owner, 2026-12-17).

What makes them hard to follow today (from the router and the screenshots
`build/screenshots/f14-printout-en.png`, `f11-panel-last.png`,
`f17-3-unbalanced-connected.png`):

- Every grid step outside the enclosure interior costs 3× a step inside
  (`OutsideFactor` in `src/core/wirerouter.cpp`), so wires to loads squeeze
  through the enclosure first and then drop to the loads.
- Wires that share a stretch take neighbouring lanes 4.5 units apart, and a
  wire is drawn as wide as its lane (`kWireLaneWidth`), so neighbours touch
  and read as one flat ribbon: the three loops over QF1–QF4 in the tutorial
  panel, the tangle just above the sockets.
- Wires are routed one by one in creation order and the first claims its lanes
  for good, so an early wire (the supply PE, say) can take the path a later one
  needed, and the picture depends on the order the user drew the wires in.

## Goals

Marked **owner** where the owner chose; **proposed** where the builder proposed
it in the conversation and the owner did not object.

1. **Every wire keeps its own path** (owner, 2026-12-17: option B). The L, N and
   PE to one load are not bundled into a cable; each can be traced alone.
2. **Outside the enclosure costs the same as inside** (owner). A wire goes round
   the outside whenever that is the clearer way.
3. **The whole picture is laid out again after every change** (owner: option
   (a)). The same set of wires gives the same picture, whatever order they were
   drawn in. Adding one wire may shift others; that is accepted.
4. **A visible gap between neighbouring wires** (proposed): about one wire's
   width of free lane between parallel wires, wherever there is room.
5. **Fewer crossings** (proposed): a crossing costs more than a moderate detour,
   so a wire goes around a group of wires rather than across it.
6. **Fewer bends** (proposed): a longer straight run beats a short zigzag.
7. **Short jumpers stay short** (proposed): QF1→KV1 or QD1→QF2 still hop just
   above or below the devices and do not take a trip outside.

## Non-goals

- Cables or bundles of a load's wires (owner rejected option A).
- Moving the current and section labels by a new rule; they keep today's
  placement (`WireItem::placeCurrentLabel`), which should simply have more room.
- Editing routes by hand, or storing routes in the file (ADR 0027 stands:
  routes are computed, never stored; files don't change).
- Changing which side a wire leaves a terminal from (`Exit`), or what counts as
  an obstacle (`EditorScene::routeObstacles`).

## Anti-goals (a failure even if it technically works)

- The editor feels slower: routing runs after every model change.
- The same panel gives a different picture on a different run or machine.
- Wires flung far from the panel, so Fit and the printout shrink everything.
- A wire on top of another, through a device body, the supply block, the bars or
  a load (today's hard rules, F06 spec "Routes").
- Anything in the tutorial breaks or reads differently.

## Constraints

- The router stays in `panelcore`, which links only Qt Core (ADR 0006).
- **Kept from today:** routes are orthogonal, start and end on the terminal
  screws, leave each terminal from its fixed side, never cross obstacles; the
  boxed-in fallback stays; designations are drawn over wires. Wires don't run on
  top of each other: today that is a very high cost, not a hard block, and it
  stays a cost (builder's call); the tests check that no two routes overlap on
  the fixtures.
- **Text that isn't an obstacle** (the supply caption, load captions): wires
  running outside may now pass over it. Obstacles are out of scope; if the
  screenshots show it, the builder handles it with costs (builder's call).
- **Order independence:** `routeWires` still returns one route per request in
  request order, but the result must not depend on that order. Requests carry
  geometry only; two wires between the same two terminals are refused by the
  model (ADR 0027), so a sort by the two end points (lower one first) is a total
  order.
- **Speed:** routing runs on every `Project::changed` and enclosure change, and
  also inside every GUI test step (fixtures add wires one at a time, each
  followed by a full layout). The builder measures today's time on the largest
  fixture (the three-phase house panel, `tests/housepanel.cpp`, and the F17
  scenario panel) before changing anything, in both the Release and the Debug
  (`dev`) build. Builder's call on the budget: the editor must feel instant to
  users, who run the Release build, so the target is under 100 ms for a full
  layout of that panel in Release; and the full test suite, which runs in
  Debug, must not get noticeably slower (the quality gates already take about
  10 minutes). If the budget is tight, make each search cheaper first (today
  every grid node is tested against every obstacle, and each search may cover
  the whole grid) and cut rounds last. Routing once per batch of changes is out
  of scope: tests read a route straight after a model call.
- **Fit must show the wires:** `EditorScene::panelRect()` (used by Fit, the
  scene rect and the tutorial's view target) covers only the supply, the
  enclosure and the loads. Wires that now run outside them must be inside it,
  or Fit cuts them off. The printout already frames every visible item
  (`PanelPrint::pictureRect`).
- **Tests:** an existing assertion that this changes goes to the owner by name
  before it is touched (owner's rule). Known now:
  `TestWireRouter::staysInsidePreferredArea` asserts the opposite of goal 2;
  `TestWiring::designationsDrawOverWires` expects wire w5 to run over QF2's
  designation. The rest can't be known until the routes are tuned: label
  placement checks (`tst_simulating`), helpers that click the midpoint of a
  wire's longest free segment, the tutorial's in-view wire click. Hence the
  checkpoint below.

## Checkpoint (owner, 2026-12-17)

The plan names the two known assertions. After the new router is built and
tuned, work stops and the owner gets, in one message:

- before/after screenshots of the tutorial panel (canvas and printout) and the
  three-phase panel;
- the full list of existing assertions that now fail, each with file:line,
  old → new and why.

The owner approves the look and the list in one answer. Only then are tests
edited and the rest done (GUI scenario test, `panelRect()`, ADR, roadmap). If
the owner doesn't like the look, only the tuning is redone.

## Approaches

All three keep today's grid search (A* on a 4.5-unit grid with bend, crossing
and shared-lane costs); they differ in how wires share the space.

1. **Tune and reorder.** Outside costs the same as inside, a gap is kept between
   neighbours, crossings and bends cost more, and wires are routed once in a
   fixed order that doesn't depend on drawing order. Cheapest and fastest, but an
   early wire can still take the path a later one needed.
2. **Tune, reorder, and repair in rounds — chosen (owner, 2026-12-17).** As 1,
   then every wire is routed again, round after round, against all the others;
   each round, crowded spots and crossings get dearer, so wires settle who gets
   which lane (negotiated congestion, as chip-layout routers do it). Stops when
   no route changes or after a fixed number of rounds. Several times slower than
   today; with tens of wires it should still be instant.
3. **Corridors first.** Choose each wire's corridors (above a row, between rows,
   round the enclosure, below), then order the wires within each corridor to
   avoid crossings. The neatest schematic look, but loads stand anywhere on the
   canvas, so the corridors are irregular and it is much more code. Rejected.

## Design

What the owner decided is in Goals 1–3 and the approach. The rest are the
builder's calls, marked as such.

- **Grid (builder's call).** Stays at 4.5 units. Device terminals sit 18 apart,
  bar holes 9 apart, and most load terminals on multiples of 4.5, so they stay on
  grid lines.
- **Gap (builder's call).** A strong preference, not a hard rule: running along a
  lane next to another wire's lane costs extra. Two wires share a device
  terminal, and bar holes are only 9 units apart, so near terminals wires must
  be able to sit closer.
- **Outside.** The preferred area no longer makes steps dearer (goal 2). Whether
  `routeWires` keeps the `preferred` parameter for anything else is the
  builder's call.
- **Room outside (builder's call).** The grid's free border today is 10 lanes;
  it must be wide enough for wires to go round the whole panel side by side with
  gaps. Length still costs, so wires go only as far out as they need to.
- **Order (builder's call).** Wires are first routed in a canonical geometric
  order (for example shortest first, ties by end points); the result is returned
  in request order. Everything else that hangs on the first request must go too:
  today the grid's origin is taken from it (`grid.x0`).
- **Rounds.** Each round re-routes every wire with all the others in place;
  sharing a lane, running next to another wire and crossing get a price that
  grows with how often that spot was contested in earlier rounds. The final
  routes never overlap (today's rule). The number of rounds, the weights and the
  stop rule are the builder's, tuned by looking at the fixture screenshots
  within the speed budget.
- **Fit.** `panelRect()` grows to cover the wire routes (builder's call on how).
- **ADR.** A new ADR refines 0027: routes are laid out together and do not depend
  on wire order; outside the enclosure is not penalised; neighbouring wires keep
  a gap where they can.

## Verification

- **Core unit tests** (red first): the routes do not depend on request order
  (shuffled requests give the same routes); a route that is shorter round the
  outside of the preferred area takes it; two parallel wires keep a free lane
  between them where there is room; a wire goes round a group of wires rather
  than across it when the detour is moderate; no two routes overlap; the result
  is deterministic; the boxed-in fallback still works.
- **GUI scenario test:** on the tutorial panel and the three-phase panel, every
  route is orthogonal, ends on its terminals, avoids every obstacle and overlaps
  no other route; Fit shows every wire; a wire added later in a different order
  gives the same picture.
- **Screenshots** of the tutorial panel (screen and printout) and the
  three-phase panel, before and after, for the builder to inspect and for the
  owner to compare.
- **Owner acceptance:** at the checkpoint, the owner looks at the after
  screenshots and finds the wires easy to follow. This is the real success
  test; the counts in the unit tests only guard against regressions.

## Left to the builder

Cost weights, number of rounds and stop rule, the canonical order, the border
size, how `panelRect()` takes in the routes, and the exact metrics used in the
tests.
