# 0046. Folding component groups

- **Status:** Accepted
- **Date:** 2026-12-25

## Context

Protection fills most of the Components menu, so reaching Loads takes
scrolling. The owner wants the groups to fold. F04 switched folding off,
because a double click folded a group and nothing showed how to get it back.
The tutorial rings a component in this menu (design:
[F22](../superpowers/specs/2026-12-25-f22-folding-component-groups-design.md)).

## Decision

This refines [0014](0014-progressive-disclosure.md) and
[0033](0033-tutorial-steps-as-expected-actions.md). It reverses F04's choice to
keep the groups open, which is safe now that an arrow shows a folded group and
a single click on its heading opens it.

- **One list, the arrow drawn in the heading.** `PaletteWidget` stays one tree;
  a delegate draws the arrow, so component rows don't move or get narrower.
- **Folded groups are a list of catalog names** in the app settings, not in the
  project file. Names of groups that aren't shown are kept.
- **The tutorial opens a group it needs.** A group folded during that step
  stays folded, and the ring moves to its heading; opening that heading scrolls
  to the component. A group the tutorial opened is saved as open.

## Rejected alternatives

- **Qt's own arrows** — every row moves right, and the longest descriptions
  already nearly fill the width.
- **A separate foldable panel per group** — dragging and the tutorial's rings
  would have to be rebuilt for no visible gain.

## Consequences

- A new group folds and is remembered by its catalog name; renaming the group
  opens it again once.
- Code that needs a component to be seen goes through `entryRect()`, which
  opens its group.
