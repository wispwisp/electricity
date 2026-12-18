# 0043. Wire routes laid out together

- **Status:** Accepted
- **Date:** 2026-12-18

## Context

[0027](0027-wires-roles-colours-routes.md) computes routes on every change
and never stores them. Its router laid wires out one after another, in the
order they were drawn, and preferred the area inside the enclosure. On busy
panels neighbouring wires touched and read as one flat ribbon, some ran on
top of each other, wires to loads squeezed through the enclosure, and the
picture depended on the drawing order. The owner asked for clearer routes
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
  the way out of a contested wire pay a one-round toll. Stops early once a
  round changes no route and no wire shares a node outside its own ends.
- **A free border** of 2n + 2 lanes around everything for n wires, at least
  10 and at most 30. A wider one changed no route on full panels, but
  searches that find no free way flood it.
- **Routed only when the geometry changed.** The scene keeps the last
  obstacles, wire ends and routes in memory. An edit that leaves the first
  two equal (cable length, section, power, breaker values) reuses the
  routes; any other routes every wire at once, without delay or batching.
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
- **Time**, Release build. An edit that moves something, such as adding a
  wire, takes 44–50 ms on the three-phase house panel (46 wires; the old
  router about 13 ms), but on full 36-module panels it is a visible pause:
  370–410 ms with 111 wires on one phase (old router 110–130 ms) and about
  440 ms with 82 wires on three phases (85–100 ms). An edit that moves
  nothing doesn't route and takes 3–13 ms on the same panels. The full Debug
  suite takes about 5 minutes, no longer than with the old router.
- **Known limits.** Two wires can still run on top of each other. None do on
  the tutorial and house fixtures, apart from the stub of a terminal they
  share; about half of 200 randomly thinned house panels had a pair or more.
  On a very full three-phase panel many do: 56 pairs, 1450 units in all, on
  the 82-wire panel (149 pairs, 5150 units before). A wire may also take a
  long way round. The owner judged the result much better but not yet good
  (2026-12-18), so more routing work may follow.
- Files are unchanged; no new strings.
