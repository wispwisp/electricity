# 0043. Wire routes laid out together

- **Status:** Accepted
- **Date:** 2026-12-18

## Context

[0027](0027-wires-roles-colours-routes.md) computes routes on every change
and never stores them. Its router laid wires out one after another, in the
order they were drawn, and preferred the area inside the enclosure. On busy
panels wires ran over device bodies, shared lanes, crossed needlessly, and
the result depended on drawing order. The owner asked for clearer routes
without changing files (design:
[F19](../superpowers/specs/2026-12-17-f19-clearer-wire-routes-design.md)).

## Decision

This refines 0027. Routes are still computed, orthogonal, never stored; the
router still links only Qt Core ([0006](0006-core-and-app-layering.md)).

- **No preferred area.** A step costs the same inside and outside the
  enclosure.
- **Order independence.** Requests are normalised (each wire is routed from
  one canonical end) and routed in a canonical order, shortest first, so
  routes depend neither on the order nor on the direction the wires were
  drawn in (checked on thousands of shuffled variants).
- **Lanes negotiated over up to 8 rounds.** Grid 4.5 units; hard clearance
  1.0 unit around obstacles. Round 0 lets every wire take its best path with
  sharing a node free; each later round re-routes every wire with the others
  in place, sharing dearer (doubling) up to 40 pitches, with a history cost on
  nodes found contested. In each round except the last, the wires that hold
  the way out of a contested wire pay a one-round toll. Stops early when
  nothing changes.
- **Fixed costs, in pitches:** bend 3, crossing 6, a step beside another
  wire's lane 1, a step nearer to an obstacle than a wire's painted
  half-width (1.8, a 10 mm² wire) 8. Such near-body lanes are used only where
  nothing better is free (the sixth lane between device rows). The values were
  chosen by searching all in-bounds settings and looking at the pictures.
- **A free lane between parallel wires is a cost, not a rule**: bar holes are
  9 apart and two wires share a terminal, so a hard gap rule would make some
  panels unroutable.
- **Shared stubs.** Wires on one terminal share its stub until they are clear
  of the body. A wire's last run is drawn at its terminal's own x when the
  terminal is off the grid by at most the clearance.
- **`EditorScene::panelRect()` covers the wires**, so Fit and the tutorial's
  view show them.
- **Current labels** may slide along their own segment when no other spot is
  free (short chained jumpers), instead of landing on a device's name.

## Rejected alternatives

- **Cables** (a load's wires bundled as one) — the owner rejected it: every
  wire keeps its own path and can be traced alone.
- **Keeping drawn wires in place** and routing only new ones — the owner
  chose a relayout on every change.
- **Corridors first** (choose each wire's corridors, then order wires within
  them) — loads can stand anywhere on the canvas, so the corridors are
  irregular, and it is much more code.
- **A hard gap rule** — see above.

## Consequences

- **Adding or deleting one wire can move others.**
- **Time.** One change on the three-phase house panel (about 45 wires)
  takes about 53 ms in the Release build (16 ms before); the full Debug
  suite takes about 309 s, less than with the old router on the same machine.
- **Known limits.** On crowded three-phase panels two wires can still share
  a lane for a short stretch (none on the tutorial and house fixtures; about
  half of 200 randomly thinned house panels had one or more), and a wire may
  take a long way round. The owner judged the result much better but not yet
  good (2026-12-18), so more routing work may follow.
- Files are unchanged; no new strings.
