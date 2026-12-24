# 0045. The back of the panel

- **Status:** Accepted
- **Date:** 2026-12-24

## Context

Every wire is painted over the devices, so a hand-drawn wire
([0044](0044-wires-drawn-by-hand.md)) across a breaker hides its handle and
rating. The owner wants to turn the panel around with Tab, draw wires by hand
on its back, and see them pass behind the devices on the front (design:
[F21](../superpowers/specs/2026-12-24-f21-back-of-the-panel-design.md)).

## Decision

This refines 0044 and adds to [0031](0031-project-files.md).

- **A side per wire.** A wire is on the front or, with `back`, on the back for
  its whole length. Only a hand-drawn wire can be on the back; the model
  refuses `back` without points. The side is where the wire was finished, and
  drawing over a wire brings it to the side shown. It has no effect on the
  simulation, the parts list or the diagram.
- **One canvas, turned by the view.** `EditorScene` knows which side is shown
  and `CanvasView` mirrors its transform. Scene coordinates, routes, snapping,
  selection and undo are the same on both sides. Items paint a back look, and
  every text goes through one helper that turns it back when the painter is
  mirrored.
- **Stacking says what is in front.** Wires of the side not shown lie under
  every element. Their ends are painted again over the elements they join,
  from the terminal to the element's edge, so that a wire that only passes
  behind a device doesn't look connected to it. The rails are painted again as
  items of their own: over those wires, and on the back over the devices.
- **Automatic wires make way** for back wires as for other hand-drawn ones.
  Turning the panel routes nothing: in a Release build a turn takes about 11 ms
  on a panel with 111 wires and 78 current labels, 40 to 66 ms with painting.
- **The back is for wires only.** Devices, loads and the supply are placed,
  moved, switched and selected on the front; on the back a press on one, or a
  drop from the palette, only shows a hint. The Wire tool makes automatic
  wires, so on the back it hands over to drawing by hand.
- **Tab turns the panel** from anywhere in the main window, as a shortcut of
  the last View menu item. So Tab no longer moves the focus there; Shift+Tab
  does. Menus, drop-down lists and dialogs keep their Tab, and it does nothing
  in the tutorial or while a mouse button is held.
- **The side shown is not project data:** not saved, not undone. New, Open, the
  tutorial and the printout show the front.
- **Files stay at version 5.** A back wire has `"back": true`. Version 5 came
  with F20 and is in no release (v0.1.0 writes version 4), so only builds from
  the source since then would drop the key.

## Rejected alternatives

- **A second canvas for the back** — selection, tools, the simulation's display
  and every edit would have to be kept in step between the two.
- **Mirrored coordinates in the same canvas** — every position, route and hit
  test would need a mirrored version.
- **A side per stretch of a wire** — a wire could cross over one device and
  behind the next, but every rule for moving points would have to handle sides.
- **File version 6** — it would only protect files from unreleased builds.

## Consequences

- New painting code must not call `QPainter::drawText()` directly, or its text
  is mirrored on the back.
- New elements need a place in the stacking order on both sides, and a back
  look if their picture shows a front.
- If a release with version 5 files comes out without this feature, the side
  needs version 6.
