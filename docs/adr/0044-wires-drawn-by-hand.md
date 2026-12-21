# 0044. Wires drawn by hand

- **Status:** Accepted
- **Date:** 2026-12-18

## Context

[0027](0027-wires-roles-colours-routes.md) never stores routes and
[0043](0043-wire-routes-laid-out-together.md) lays all wires out together.
The owner judged the result good enough but not right everywhere, and wants
to draw wires by hand: press a button, click point by point, and see clean
cables (design:
[F20](../superpowers/specs/2026-12-18-f20-drawing-wires-by-hand-design.md)).
A hand-drawn line has to stay where the user put it, so it must be stored.

## Decision

This refines 0027 and 0043 and adds to [0031](0031-project-files.md).

- **Points are stored on the wire.** A wire has optional points: none means
  automatic, a list means hand-drawn. Everything else is still computed.
  Files are version 5; a hand-drawn wire has `points` and, if it was
  automatic first, `startedAutomatic`. The v4 to v5 step only bumps the
  version.
- **Right angles only.** The shape rules live in core (`handroute.h`): lines
  are horizontal or vertical, wires meet terminals vertically, and a removed
  turn is joined to its neighbours by one corner.
- **Two-step layout.** Step 1 is 0043's layout, unchanged, over the automatic
  wires and the wires that were automatic before a hand change. Step 2,
  `makeWay()`, puts the hand-drawn routes in place and re-routes only the
  automatic wires that run so close beside one that the painted wires would
  overlap. A change by hand does not run step 1 again.
  Laying everything out again after moving one wire by two lanes moved about
  half of the others: on average 14 of 28 on the tutorial panel and 24 of 45
  on the house panel. Moving only the wires in the way: 0.52 on average and at
  most 1 on the tutorial panel, 0.72 and at most 3 on the house panel. One
  change by hand takes 11 ms in a Release build on a 106-wire panel (step 1
  takes about 400 ms on full panels, 0043).
- **`startedAutomatic`.** A wire changed by hand keeps its place in step 1,
  so the others do not move when the first change is made, and the result
  depends on the project's contents only, not on its history.
- **Making way is a preference.** Where no better way is free, an automatic
  wire may still lie on a hand-drawn one.
- **Hand-drawn wires may cross devices, loads and other wires.** The app does
  not refuse it; the user decides.
- **The first change of a point makes an automatic wire hand-drawn.** There is
  no command to make it automatic again; the user deletes it and draws it
  with the Wire button. Undo of the change does restore it.
- **Drawing over a wire redraws it.** By hand, a wire drawn between two
  terminals that a wire already joins gives that wire the new points; the
  rest of it stays. So a wire can also start at a full terminal. Before, the
  user had to delete the wire first, and a deleted automatic wire loses its
  place in step 1: deleting and redrawing on the very same line moved on
  average 13.9 of 28 others on the tutorial panel and 21.5 of 45 on the house
  panel. Drawn over, it keeps its place, and only wires in its way move. The
  Wire tool still refuses joined terminals.
- **Points follow their terminals.** The stretch next to a moved terminal
  follows it; points of wires on the bars and loads move with the enclosure's
  height.
- **The "Draw by hand" button** stands beside "Wire", is disabled in the
  tutorial and excludes the Wire tool. On three-phase panels the "Voltage
  surge" button shows only its icon, because the toolbars must fit 1280 px
  in Russian. The owner may still change that.

## Rejected alternatives

- **Automatic wires ignoring hand-drawn ones** — nothing would ever move, but
  wires could lie on each other; the owner preferred that they make way.
- **Freezing every wire at the first change by hand** — moving a device would
  no longer tidy its wires.
- **Storing a few points and letting the router fill in between** — the path
  would change when other wires change.
- **Laying everything out again after each change** — moves about half of the
  other wires.

## Consequences

- **Routes are no longer all computed.** Hand-drawn points are project data,
  covered by undo, the file and the action gate.
- **Older versions refuse files of version 5** with the "newer version"
  message; files of versions 1 to 4 open as before.
- A hand-drawn wire can end up across a device after a device is moved; the
  user fixes it by hand.
