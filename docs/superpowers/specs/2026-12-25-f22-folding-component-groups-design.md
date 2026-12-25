# F22 — Folding component groups

Date: 2026-12-25 · Status: approved by the owner (2026-12-25)

Roadmap item: F22 (to be added after F21).
ADRs: [0014](../../adr/0014-progressive-disclosure.md),
[0025](../../adr/0025-palette-drag-and-drop.md),
[0033](../../adr/0033-tutorial-steps-as-expected-actions.md).

Who decided what: **owner** = the owner asked for it; **approved** = proposed in
the conversation and approved by the owner; **my call** = decided while writing
this document.

## Intent

The owner wants the groups of the Components menu (Protection, Three-phase,
More, Loads) to fold. The reading of the why, which the owner did not correct:
Protection alone fills most of the menu, so Loads takes scrolling to reach.

## What the user gets

1. **Every group folds to its heading and opens again** (owner).
2. **An arrow in each heading** shows the state: down when open, right when
   folded (approved). In F04 folding was switched off because a double click
   folded a group and nothing showed how to get it back.
3. **A click anywhere on the heading** folds or opens the group. A double click
   counts as one click. With the menu focused, Left folds and Right opens
   (approved).
4. **Groups fold independently; all are open on first start** (approved).
5. **The app remembers folded groups** after a restart (approved), also for
   Three-phase and More while they are not shown (my call).
6. **The tutorial never loses its component** (approved). When a step needs a
   component from a folded group, the group opens by itself. If the user folds
   it during that step, the ring moves to the heading and the group stays
   folded until a step needs another component or the user opens it. A group
   the tutorial opened stays open and is remembered as open (my call).

## Non-goals

- Fold all / open all, one open group at a time, reordering or searching.
- Scrolling the list by itself when a group opens (my call), except to
  the component the tutorial rings.
- Folding anything but the Components menu.

## Anti-goals

- A folded group looks like an empty or missing one.
- Component rows move or lose text width because of the arrow.
- Dragging a component works differently than before.

## Approaches

- **Keep the current list, draw the arrow inside the heading** — picked and
  approved. Rows, dragging and tutorial rings stay as they are.
- **Qt's ready-made arrows in the same list** — least code, but every row moves
  right, and the longest descriptions already nearly fill the width.
- **A separate foldable panel per group** — free styling, but dragging and the
  tutorial rings would have to be rebuilt for no visible gain.

## Tests

`tst_palette::groupStaysExpandedOnDoubleClick` asserts that groups cannot fold.
The owner approved replacing it (2026-12-25). No other existing test changes.
There is no new text to translate.
