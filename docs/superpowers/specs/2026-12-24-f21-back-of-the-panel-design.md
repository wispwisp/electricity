# F21 — Wires on the back of the panel

Date: 2026-12-24 · Status: approved by the owner (2026-12-24)

Roadmap item: F21 (to be added after F20).
ADRs: [0005](../../adr/0005-ui-qt-widgets-graphics-view.md),
[0010](../../adr/0010-project-file-format.md),
[0013](../../adr/0013-dark-theme-and-svg-art.md),
[0031](../../adr/0031-project-files.md),
[0037](../../adr/0037-panel-printout.md),
[0043](../../adr/0043-wire-routes-laid-out-together.md),
[0044](../../adr/0044-wires-drawn-by-hand.md).
Earlier design this builds on:
[F20 drawing wires by hand](2026-12-18-f20-drawing-wires-by-hand-design.md).

Who decided what: **owner** = the owner said or chose it (2026-12-24);
**proposed** = proposed in the conversation, and the owner did not object;
**my call** = decided while writing this document, approved with it.

## Intent

The owner wants to press Tab, see the panel from behind, and route wires by
hand there. On the front those wires go behind the devices. The builder's
reading of the why, which the owner did not correct: the panel should look
neatly assembled, with the device faces clear and the wiring tucked behind, as
an electrician would do it. Today every wire is painted over the devices, so a
hand-drawn wire across a breaker hides its handle and rating.

## Goals

1. **Tab turns the panel around, at any time** (owner), not only while drawing
   by hand.
2. **On the back the user draws wires by hand** (owner), with the tool and the
   rules of F20.
3. **On the front, back wires go behind the elements** (owner).
4. **A wire is on one side for its whole length** (owner, choice A).
5. **The back is for wires only** (owner, choice A): look, select wires, draw by
   hand. Devices are added, moved and switched on the front.
6. **The back looks like the rest of the app** (owner: "in the same style").

## Non-goals

- A wire that changes sides on its way.
- Automatic wires on the back.
- Printing or exporting the back.
- A command that moves a wire to the other side without drawing it.
- Any effect of the side on a wire's length, ampacity or heating.

## Anti-goals (a failure even if it technically works)

- The user can't tell which side they are looking at.
- On the front, a wire that only passes behind a breaker looks as if it were
  connected to it.
- Mirrored text anywhere.
- Turning the panel moves a wire, changes the project or loses work.
- The front looks or behaves differently for someone who never presses Tab,
  other than Tab itself.

## Approaches

**How the back is shown:**

1. **One canvas, flipped by the view — chosen (my call; the owner leaves code
   design to the builder).** The items and their coordinates stay. The view
   mirrors them left to right, the items paint their back look and texts are
   turned so they read normally. Drawing by hand, snapping, selection, undo and
   the simulation work on the back without a second version of any of them.
2. **A second canvas for the back.** The two looks would be cleanly separate,
   but selection, tool state, the simulation's display and every edit would have
   to be kept in step between the two.
3. **Mirrored coordinates in the same canvas.** Every position, route and hit
   test would need a mirrored version. Most work and most room for mistakes.

**Which side a wire is on:** one value per wire (owner, choice A). A side per
stretch would let a wire cross over one device and behind the next, but every
rule for moving points would have to handle sides too.

## Turning the panel

- **Tab turns the panel** to the other side, and again to turn it back (owner).
  The turn is instant (my call).
- The point in the middle of the canvas stays there and the zoom stays, as far
  as the scroll range allows (my call). So the part the user was looking at is
  still in view.
- **Typing in a field:** Tab still turns the panel. The typed value is kept, as
  when leaving the field (proposed).
- **Dialogs, open menus and open drop-down lists** keep their ordinary Tab
  (dialogs: proposed; the rest: my call).
- **While a mouse button is held** on the canvas, Tab does nothing, so a move or
  a point drag is never cut in half (my call).
- **In the tutorial** Tab does not turn the panel, as drawing by hand is off
  there too (proposed). Starting the tutorial turns the panel to its front.
- **New, Open and starting the app** show the front. The side being shown is not
  saved, is not a change to the project and is not an undo step (my call).
- **View menu:** a checkable item "Back of the panel", with Tab shown beside it
  (my call). It is greyed out in the tutorial. There is no toolbar button: the
  toolbars only just fit 1280 px in Russian (0044). Existing tests pin two pairs
  of neighbours in this menu, "Fit to window" with "Show currents" and "Parts
  list" with "Single-line diagram", so the item doesn't go between either.
- Shift+Tab keeps moving the focus as it does today (my call). Tab no longer
  does in the main window; that is the price of "always".

## What the back looks like

Left and right are swapped, as when the real panel is turned around; top and
bottom stay (proposed).

```
 front   QF1      QF2      QF3         back    QF3      QF2      QF1
        ┌────┐   ┌────┐   ┌────┐              ┌────┐   ┌────┐   ┌────┐
  ══════╡    ╞═══╡    ╞═══╡    ╞═══      ═════════════════════════════════
        │ ▮  │   │ ▮  │   │ ▮  │              │ ░░ │   │ ░░ │   │ ░░ │
        └────┘   └────┘   └────┘              └────┘   └────┘   └────┘
```

All of this is my call, following the owner's "same style":

- **Devices** show a plain back: a grey housing in the style of the other
  pictures, with an opening at every terminal, where the front has its screws.
  It is a new original SVG for one module, repeated over the device's width. No
  rating, handle, display, current, heat glow or trip mark: those are on the
  face. The designation (QF1) stands above the device as on the front.
- **The rail** passes over the device backs, as it does behind a real panel.
- **The enclosure** has the same frame and interior, as if its back wall were
  taken off.
- **N and PE bars, the supply and the loads** keep their pictures, mirrored with
  their terminals. The pictures hold no text (0013). Loads show whether they
  run, are faulty or burned, but not their on/off buttons, as those don't work
  here.
- **Comb busbars** are not shown: they sit on the front of the devices. A
  terminal under one still counts it (0039), and the hint for a full terminal
  works as on the front.
- **Texts** — designations, captions, "Supply", its letters, current labels —
  read normally, at their mirrored places.
- **A label in the corner of the canvas** says "Back of the panel — Tab turns
  it". It stays put when the user zooms or pans, and is only there on the back.
- Dark and light themes both apply.

## Wires and sides

**Which side.** Automatic wires are always on the front (proposed). A hand-drawn
wire is on the side where it was finished (proposed). Projects made before this
feature have all their wires on the front.

**What is painted over what**, from the viewer inwards (my call, from the
owner's "wires just go behind elements"):

| Front | Back |
|---|---|
| Current labels, designations | Current labels, designations |
| Front wires | Back wires |
| Comb busbars, devices, bars, supply, loads | The rail |
| The rail | Devices, bars, supply, loads |
| Back wires | Front wires |
| The enclosure's frame and interior | The enclosure's frame and interior |

(On the front, comb busbars stay above wires, as today.)

So each side shows the other side's wires in the gaps between the elements.

**Wire ends** (proposed). The end of a wire from the other side is painted over
the element, from its terminal to the element's edge, so that the user sees
which terminals it really joins. A wire that only passes behind a device shows
nothing on it. If the wire leaves its terminal the other way, across the
element, only a round end on the terminal is shown (my call). Both sides follow
this rule.

**Making way** (proposed). Automatic wires make way for back wires as they do
for hand-drawn front wires (0044), so a front wire doesn't hide a back one in
the gaps where another way is free. Nothing changes in the layout.

**Current labels** (my call). A wire of the other side has its label too, on a
part of it that is visible if there is one.

**Selecting** (my call). A press on a visible part of a wire selects it, on
either side, and Properties shows it as always. Its highlight is visible where
the wire is. Any selected wire can be deleted and its section and length edited
on either side.

## Drawing by hand on the back

The tool, its clicks, hints, shape rules, snapping and undo are those of F20.
What is new:

- **Points.** Each side shows only the points of its own wires (proposed). On
  the front that includes the automatic wires' turns, as today.
- **A press on a wire of the other side** selects it. A right press opens the
  menu with Delete only, and a hint says that the wire is on the other side and
  that Tab turns the panel (my call).
- **Tab while a wire is being drawn** keeps the wire, its points so far and the
  tool. The preview goes on to where the cursor now is on the mirrored canvas.
  The wire belongs to the side where it is finished (proposed).
- **Drawing over a wire** (F20) also moves it to the side where the new path is
  finished, as one undo step with the path; everything else on the wire stays
  (proposed). This works both ways, and also if the new path is the same as the
  old one.
- **The Wire tool** makes automatic wires, which are on the front, so its button
  is greyed out on the back. If Tab is pressed while it is on, Draw by hand
  takes over, with the wire in progress if there is one (my call). Turning back
  leaves Draw by hand on.
- Draw by hand may be switched on and off on either side, and stays as it is
  when the panel is turned. Esc works as in F20 and never turns the panel.

## What the back refuses

Each of these does nothing and shows a hint in the status bar that devices are
handled on the front and that Tab turns the panel (my call):

- dropping anything from the palette (no preview is shown while dragging);
- a left or right press on a device, a load, a bar, the supply or the enclosure
  while no tool is on;
- a right press on any of them while Draw by hand is on and no wire is being
  drawn. On the front this opens the element's menu (Delete, faults, PEN
  break); on the back it must not, as the back is for wires only.

With Draw by hand on, left presses there, and right presses while a wire is
being drawn, do what they do on the front in F20.

Turning the panel deselects anything but a wire, so that Delete and Properties
never act on something the back doesn't let the user select. A click on a line
in Results about anything but a wire turns the panel to the front and selects
it there; one about a wire selects it without turning (my call).

Undo, redo, saving, the simulation's controls, zoom, pan and Fit work the same
on both sides. Undo and redo don't turn the panel (my call).

## Printout

The printout and the exported picture always show the front, whichever side is
on the screen, with back wires behind the elements and their ends on the
terminals as on the canvas (my call). Section labels follow the same rule as
current labels.

## Model and file

- A wire has a side, front unless said otherwise. The back needs points: an
  automatic wire on the back is invalid, and the model refuses it.
- The side doesn't touch the simulation, the parts list or the diagram.
- In the file a back wire has `"back": true`; a front wire has no such key. A
  file is refused, as for other malformed fields, if `back` isn't a boolean or
  is true without `points`.
- **The file version stays 5** (my call). Version 5 came with F20 and is in no
  release: v0.1.0 writes version 4. Only builds made from the source since F20
  would drop the key silently. If a release with version 5 comes out before F21
  is done, F21 needs version 6 instead.
- F21 adds the version 5 fixture that `tst_projectfile.cpp` asks for with every
  version, with hand-drawn wires on both sides.

## Constraints

- The side of a wire and its checks live in `panelcore` (0006), covered by core
  unit tests. Turning and painting live in the app.
- Edits go through the undo commands (0011) and the action gate (0033).
- All new texts are in ru, kk and en (0012).
- New pictures follow 0013: original, generic, no text, legible at 32 px.
- Turning the panel doesn't lay out any wires, so it is immediate on full
  panels.
- A new ADR (0045) refines 0044 and records the flipped view.

## Existing tests this changes

None expected, because the file version stays and the front looks the same until
a back wire exists. If the plan finds one, it lists it by name for the owner's
approval.

## Verification

- **Core unit tests** (red first): a wire's side through adding, updating,
  saving and loading; the refusals; a version 4 file opens with every wire on
  the front; the version 5 fixture opens.
- **GUI scenario test** with real keys and clicks on the tutorial panel: Tab;
  Draw by hand; a wire over several points behind the devices; Tab back and
  check that the devices are painted over it and its ends reach the screws;
  start a wire on the front, press Tab and finish it on the back; draw over a
  front wire on the back; move, add and remove a point there; undo and redo
  each; save, reopen and compare.
- **Further GUI tests:** Tab in a field keeps the typed value; Tab does nothing
  in the tutorial, in a dialog and with a mouse button held; the Wire tool hands
  over to Draw by hand; everything the back refuses, with its hint, both with no
  tool and with Draw by hand on; the menu
  item; New and Open show the front; Results turns the panel; zooming and Fit
  on the back; the printout is the front from either side.
- **Pixel checks:** on the front a breaker's face is the same with and without a
  back wire behind it, apart from wire ends; texts on the back aren't mirrored.
- **Screenshots** of both sides, dark and light, for the tutorial panel and the
  three-phase house panel, in the three languages where text shows, plus the
  printout.
- The full suite and the quality gates.
- **Owner acceptance:** the owner moves a few wires of a real panel to the back
  and finds the front clearer and the back easy to work on.

## Left to the builder

Names, exact colours and stacking values, the drawing of the device back, how
texts are turned, the wording of hints, where exactly in the corner the label
stands, and how the rail is painted apart from the enclosure's picture.

## Reviewed

A second reader checked this document against the code on 2026-12-24. They found
one contradiction: with Draw by hand on, a right press on the back would have
opened a device's menu. It is settled above by the owner's choice A, wires only.
They found no existing test that has to change.
