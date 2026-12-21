# F20 — Drawing wires by hand

Date: 2026-12-18 · Status: approved by the owner (2026-12-18)

Roadmap item: F20 (to be added after F19).
ADRs: [0007](../../adr/0007-electrical-model.md),
[0010](../../adr/0010-project-file-format.md),
[0011](../../adr/0011-undo-redo.md),
[0027](../../adr/0027-wires-roles-colours-routes.md),
[0028](../../adr/0028-loads-plugging-cables.md),
[0031](../../adr/0031-project-files.md),
[0033](../../adr/0033-tutorial-steps-as-expected-actions.md),
[0043](../../adr/0043-wire-routes-laid-out-together.md).
Earlier designs this changes: [F06 wiring](2026-11-22-f06-wiring-design.md),
[F19 clearer wire routes](2026-12-17-f19-clearer-wire-routes-design.md), which
excluded editing routes by hand and storing them.

Who decided what: **owner** = the owner said or chose it (2026-12-18);
**proposed** = the builder proposed it in the conversation and the owner did not
object; **my call** = decided while writing this document, approved with it.

## Intent

The owner wants to draw wires by hand: press a button, click point by point,
leave the regime, and see clean cables. F19 closed with the automatic layout
"good enough"; some wires still don't look right and nobody can say by what
rule they should. Drawing by hand lets the user place exactly those wires
themselves (the builder's reading of the why; the owner did not correct it).

## Goals

1. **A regime for manual wires, entered by a button** (owner). In it the user
   draws a wire by clicking points, and every wire shows its points.
2. **Points can be changed later, on automatic wires too** (owner, choice C).
   An automatic wire shows a point only where it changes direction.
3. **A point can be removed by a right-click menu, and the wire straightens out
   there** (owner), with a right angle where the neighbours aren't level.
4. **Right angles only** (owner). There are no slanted wires.
5. **Points vanish on leaving the regime** (owner), and hand-drawn wires look
   exactly like automatic ones.
6. **Automatic wires make way for hand-drawn ones** (owner, choice 1), and only
   the wires in the way move (my call, see Layout).

## Non-goals

- Slanted or curved wires, or a new look for cables.
- A command that turns a hand-drawn wire back into an automatic one. The user
  deletes it and draws it with the Wire button (proposed).
- Dragging a line instead of a point, selecting several points at once.
- Changing the automatic layout itself (costs, rounds, order).
- Drawing by hand in the tutorial.
- Any effect of the drawn path on the wire's length. Length stays a typed value.

## Anti-goals (a failure even if it technically works)

- One change by hand rearranges the rest of the picture.
- A crooked or slightly slanted wire, or a 1-unit step, made by accident.
- A hand-drawn wire that moves by itself, other than beside a terminal that
  moved or with an enclosure that changed size.
- A different picture after saving and reopening the same project.
- The Wire button, the tutorial or an old project behaving differently for
  someone who never opens the regime.

## Approaches

**How hand-drawn and automatic wires live together:**

1. **Automatic wires make way — chosen (owner).** Hand-drawn wires are fixed and
   the automatic ones avoid them where they can. As first shown to the owner,
   every automatic wire was laid out again after each change, which moved about
   half of them. The refinement under Layout keeps the promise without that.
2. **Automatic wires ignore the hand-drawn ones.** Nothing ever moves after a
   change by hand, but an automatic wire can lie on a hand-drawn one. The
   builder recommended it; the owner preferred 1.
3. **The first change by hand freezes every wire.** Nothing jumps, but moving a
   device no longer tidies its wires. Rejected.

**What is stored:** the wire's points, so that the line is where the user put
it. Storing a few points and letting the router find the way between them was
rejected: the path would change when other wires do.

## The regime

**Button (my call).** "Draw by hand" stands beside "Wire" in the toolbar, with
its own icon, in Russian, Kazakh and English. The two exclude each other:
switching one on switches the other off. Both use the same section drop-down.
While the tutorial runs, the button is disabled.

**Points.** Entering the regime shows the points of every wire:

- an automatic wire: each place where it turns (owner);
- a hand-drawn wire: each place where it turns, plus any point on a straight
  stretch that the user put there (my call).

Terminals get no point. Leaving the regime hides them all; they are never
printed. In a trial this gave 92 points on the tutorial panel (29 wires) and 164
on the three-phase house panel (46 wires), where points between the device rows
touch.

**Pointing at a dot lights up its whole wire** (proposed), the way a selected
wire looks. Where dots of two wires overlap, the dot of the selected wire is on
top and gets the press, so the user can click the wire first (my call).

**What a press does when no wire is being drawn:**

| Press | Effect |
|---|---|
| Left on a terminal | Starts a wire, with the same checks and hints as the Wire tool, except that a full terminal can start one too: one of its wires may be redrawn (owner, 2026-12-21) |
| Left on a dot, then drag | Moves the point |
| Left on a dot without dragging, or on a wire | Selects the wire (my call) |
| Right on a dot | Selects the wire; menu: Remove point, Delete (the wire) |
| Right on a wire | Selects the wire; menu: Add point, Delete |
| Left anywhere else | A hint in the status bar; devices and switches don't react, as under the Wire tool |
| Esc | Leaves the regime |

If a dot and a terminal are both in reach, the nearer one gets the press.

**What a press does while a wire is being drawn:**

| Press | Effect |
|---|---|
| Left on a free terminal | Finishes the wire |
| Left on a terminal that a wire already joins to the start | That wire gets the drawn path and keeps everything else, as one undo step; it counts as changed by hand (owner, 2026-12-21) |
| Left on another terminal, if it or the start is full | The Wire tool's hint, naming the full one; the wire goes on (owner, 2026-12-21) |
| Left anywhere else | Adds a point; never grabs an existing dot (proposed) |
| Right | Takes back the last point (proposed); with none left, drops the wire |
| Esc | Drops the unfinished wire (proposed); the regime stays on |

Leaving the regime, opening another project and losing the start terminal to an
undo also drop an unfinished wire. A preview in the wire's colour follows the
cursor and shows the corner before the click (proposed).

A finished wire gets its conductor, section and length by the Wire tool's rules.
Wires drawn by hand may cross devices, loads and other wires: that is the user's
choice, and the app doesn't refuse it (my call).

**Undo (proposed).** A finished wire, a dropped point, a removed point and an
added point are one undo step each.

## Shape rules

Every hand-drawn wire, at any time, has only horizontal and vertical lines,
starts and ends exactly on its terminals, and meets each terminal vertically, as
automatic wires do (my call). It never runs back over itself.

In these rules a **turn** is a point where the wire changes direction, and a
**straight point** is one on a straight stretch. Only turns and terminals shape
the wire (my call): where a rule speaks of neighbours, straight points are
skipped. A straight point moves along with its stretch and goes if the stretch
goes.

- **Joining two points.** If they are level, a straight line. If not, one corner
  is added, the one that leaves the wire with fewer turns. A corner the app
  added is a point like any other once the wire is finished.
- **Wire finished without any point.** The simplest right-angled path with two
  turns, leaving each terminal from its usual side if two turns allow that.
- **Snapping.** Points land on the lanes of the automatic wires: 4.5 units
  apart, in x in step with the device, bar and supply terminals, in y at
  multiples of 4.5. (Load terminals stand 0.5 beside those lanes in x, so the
  loads' own grid would give half-unit steps.) A point that comes close to level
  with a neighbouring turn or terminal snaps level with it, which beats the
  lanes (proposed; the distance is the builder's).
- **Dragging a turn.** Both lines next to it move along and stay straight
  (proposed), so the neighbouring turns slide along their own other lines. If
  the neighbour is a terminal, which can't slide, a step of two turns appears
  just outside the device, load, bar or supply.
- **Dragging a straight point** (my call). Along the line it only
  slides. Pulled off the line, the wire makes a step where the point was, and
  the part on the side the cursor is on moves; straight off the line, the part
  towards the wire's second end. The drag shows this live.
- **Removing a turn.** The wire joins the two neighbouring turns by the rule
  above, with the corner on the other side. That takes two turns out of the
  wire:

  ```
   ●──────●  ◄─ removed        ●
          │                    │
          ●──────●             ●──────●
  ```

  For the turn next to a terminal, the same two turns go as for the turn after
  it. Removing a straight point leaves the wire's shape as it is.
- **A point the wire can't do without** (my call). A wire that leaves and enters
  vertically needs two turns unless its terminals stand in one column. On a
  wire with only those two, "Remove point" is greyed out for both. In the trial this was 14 of the 29 tutorial
  wires and 18 of the 46 house wires.
- **Cleaning up.** After an edit, turns that became straight are dropped.
  Straight points the user placed stay.

While a point is being dragged only its own wire follows the cursor. Everything
else is updated once, on release. Esc during a drag puts the point back, and the
regime stays on (my call).

## When other things change

- **A device or load with a hand-drawn wire moves** (proposed). The points stay
  where they are, except that the stretch next to the moved terminal, up to the
  wire's first turn, follows it sideways, so the wire stays right-angled. A
  straight wire between two terminals gets a step at its straight point, or by
  the rule for a wire without points. The line may then cross a device;
  the user fixes it by hand. Undoing the move gives the old picture back
  exactly.
- **The enclosure changes size** (my call). The bars and the loads below the
  enclosure move by the difference in height (0028). In a wire with at least one
  end on them, the points level with the top of the N bar or lower, as it stood
  before the change, move by the same distance, rounded to whole lanes so that
  their spacing stays. All other points stay: a jumper under row 1 doesn't move
  when row 2 appears or goes. When the enclosure shrinks, a point of such a wire
  that stays but would end up below the top of the bars goes to the nearest lane
  above them; wires may then lie on each other there, and the user moves them.
  Undo restores the points exactly.
- **A device, load or wire is deleted.** Its wires go with their points, and
  undo brings both back.
- **An automatic wire is changed by hand** (owner). Its first dragged, removed or
  added point makes it hand-drawn: all its present turns become its points and
  the automatic layout doesn't move it any more. Drawing over it does the same,
  with the drawn points (owner, 2026-12-21). Undoing that change makes it
  automatic again. Changing its section, length or other values doesn't count.

## Layout

Today `EditorScene::syncWires()` gives every wire to `routeWires()`, which lays
all of them out together (0043), and keeps the result until the geometry
changes.

Taking a single wire out of that calculation, even without moving it, changes
about half of the others. Measured in a throwaway copy, moving the longest inner
stretch of one wire by 1 to 4 lanes, for every wire in turn:

| Panel | All laid out again: other wires moved, average (most) | Only those in the way: average (most) |
|---|---|---|
| Tutorial, 29 wires | 14–16 (19) | 0.2–0.7 (3) |
| House, 46 wires | 24–25 (37) | 0.5–0.7 (4) |

The second way also left as few automatic wires on top of the hand-drawn one, or
fewer. So the layout has two steps (my call):

1. **Base layout:** today's `routeWires()`, unchanged, over the automatic wires
   **and** the wires that were automatic before they were changed by hand. The
   latter keep their place in the calculation, though they are drawn elsewhere.
   Wires drawn by hand from the start take no part.
2. **Making way:** the hand-drawn routes are put in place. An automatic wire is
   in the way if it runs alongside one of them so close that the two painted
   wires would overlap, apart from a shared terminal's stub; crossing is fine.
   Only such a wire looks for another way, with all the others in place. The
   order is the canonical one of 0043. The measurement above counted wires on
   the same lane; hand-drawn lines can also lie between lanes.

Rules:

- With no hand-drawn wire, the result is exactly today's.
- The result depends only on the project's contents, not on the order of wires
  or on the editing history, so a reopened project looks the same.
- A change by hand doesn't run step 1 again. Target: under 50 ms in a Release
  build on the 111-wire panel of `tst_simulating::fullPanelSwitchesWithoutLag`,
  where step 1 takes about 400 ms.
- Making way is a preference, as sharing a lane is in 0043: where no other way
  is free, wires may still overlap.
- Points far outside the panel must not make the router's grid huge.
- Current labels, section labels, Fit, the printout and selection treat a
  hand-drawn route like any other. No change is expected there.

## Model and file

- A wire optionally has points: none = automatic; a list, possibly empty =
  hand-drawn. It also remembers whether it takes part in the base layout. Both
  are part of the design, are copied by undo commands with the rest of the wire,
  and don't touch the simulation.
- Points are in scene coordinates, like load positions, in order from the wire's
  `from` end to its `to` end.
- **File version 5.** A hand-drawn wire has `"points": [[x, y], …]`, and
  `"startedAutomatic": true` if it was automatic first. Automatic wires have
  neither key. The v4→v5 step only changes the version number (0031).
- A file is refused, as for other malformed fields, if `points` isn't a list of
  pairs of finite numbers, has more than 500 points, has a coordinate beyond
  ±10 000, or if `startedAutomatic` stands without `points`. A path that isn't
  right-angled is not an error: the shape rules straighten it when drawn.
- Versions of the app before this one refuse such files with today's "newer
  version" message. Files of versions 1 to 4 open as before.

## Constraints

- The geometry (shape rules, making way) lives in `panelcore`, without GUI
  dependencies (0006), and is covered by core unit tests.
- Edits go through undo commands (0011) and the action gate (0033), as `AddWire`
  and `EditWire`.
- All new texts are in ru, kk and en (0012).
- A new ADR (0044) refines 0027 ("routes are never stored") and 0043.

## Existing tests this changes

The owner approved these by name (2026-12-18). All of them pin the file version:

| Test | Now | Becomes |
|---|---|---|
| `tests/core/tst_projectfile.cpp:168`, `:569`, `:663` | version 4 | 5 |
| `tests/core/tst_projectfile.cpp:231` ("newer") | 5 | 6 |
| `tests/gui/tst_catalogextension.cpp:621` | 4 | 5 |
| `tests/gui/tst_threephasescenario.cpp:904`, `:934` and the comment at `:921` | 4 | 5 |
| `tests/gui/tst_files.cpp:651` | 5 | 6 |

If the plan finds more, it lists them too. No test of routes or of the Wire tool
should need a change.

## Verification

- **Core unit tests** (red first): every shape rule, including its terminal
  cases; the result of `routeWires()` unchanged without hand-drawn wires; only
  wires in the way move; no dependence on wire order; points through save, load
  and each refusal; a v4 fixture written by today's app opens; enclosure change
  and its undo.
- **GUI scenario test**, with real clicks on the tutorial panel: enter the
  regime, see the points, draw a wire over several points, drag a point of an
  automatic wire, remove one, add one, undo and redo each, move a device, leave
  the regime (no points left), save, reopen and compare every route. Also the
  Wire button and the regime switching each other off, Esc and right-click while
  drawing, and the disabled button in the tutorial.
- **Screenshots** of the regime and of the finished panel, dark and light, for
  the tutorial and house panels, plus the printout.
- The full suite and the quality gates.
- **Owner acceptance:** the owner redraws a wire they don't like and finds the
  result good and the rest of the picture undisturbed.

## Left to the builder

Class and function names, the size and colour of the dots, the snapping
distance, the hint texts, the icon, the press distance for dots, and how the
second layout step is joined to the router.

## Reviewed

A second reader checked this document against the code on 2026-12-18. Their four
questions are answered above, all as my calls: straight points don't shape the
wire, which points follow an enclosure change, selecting a wire in the regime,
and the lanes points snap to with what counts as in the way.
