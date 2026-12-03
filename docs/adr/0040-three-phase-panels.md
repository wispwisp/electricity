# 0040. Three-phase panels

- **Status:** Accepted
- **Date:** 2026-12-03

## Context

F17 adds three-phase panels for owners of private houses with a 15 kW feed, who
are not electricians. They have to spread the loads over the phases, and a PEN
break can put up to 400 V into their sockets and a dangerous voltage on metal
cases. Single-phase panels must not change in any way.
Design: `docs/superpowers/specs/2026-12-02-f17-three-phase-design.md`.

## Decision

This refines 0007, 0008, 0023, 0027, 0028, 0030, 0031, 0032, 0033, 0035, 0036,
0038 and 0039. All of it uses the existing simulation, with the sources of L1,
L2 and L3 at 0°, −120° and +120°.

### Project, catalog and file

- `Conductor` has L1, L2 and L3 beside L, N and PE. The project holds its supply
  type: `supply-1p` (the default) or `supply-3p`, which is what makes it
  three-phase. `setSupply()` refuses once there are devices, loads or wires.
- **File → New three-phase panel** is the only way to start one, with the
  24-module enclosure. It asks the gate as New does. A project is never
  converted.
- **File version 4:** the stored supply type may be `supply-3p`, and a wire's
  conductor L1, L2 or L3. v3 to v4 only bumps the version.
- The breaker before the panel defaults to **C32**, one step above a C25 main,
  so that the user's own main trips first. It is one 3-pole breaker, judged by
  the largest phase, and its texts say "breaker at the meter".
- The palette's Three-phase group (after Protection, before More), and 3P and 4P
  in the poles list, appear only in three-phase projects.
- **Load connections** follow from the terminals: L N PE is single-phase, L1 L2
  L3 N PE a star (a third of the power between each phase and N), L1 L2 L3 PE a
  delta (a third between each pair of phases). A delta is a motor: it runs only
  with more than 70 % of 400 V between every two phases, and otherwise stops but
  still draws. Faults use the first branch: L1–N or L1–L2 for a short circuit,
  L1 for leakage and an earth fault.
- **Products:** all ten EKF 3P and 4P switch-disconnector rows are the current
  ВН-63N and ВН-125N. ABB and Schneider Electric sell no 32 A 4P RCD. Seven ABB
  rows (three F204 A 100 mA, four E200 100 and 125 A) have no article because it
  could not be verified (0009).

### Wire colours

In a three-phase project a new wire's conductor is set once and stored (0027):

1. A wire to a single-phase load's L is L, brown like real 3-core cable.
2. Otherwise the first clicked end that tells decides, then the second: by its
   own L1, L2, L3, N or PE role, else by the phase or N wire already on it, else
   by the one on the other end of the same pole.
3. Otherwise 0027's rule applies.

Black L2 has a light edge, in the wire and in its preview.

### Watching it

- The Simulation toolbar shows the current of each phase and of N. A phase is
  orange above the **main rating**: that of the first breaker all three phases
  pass through, going from the supply by only children until a node has a line
  of its own; without one, the upstream breaker's. A symbol is never the main.
- The **balance hint** replaces "Ready" in the status bar when the calculated
  currents of the busiest and the quietest phase differ by more than 30 % of the
  busiest's, and that one has at least 10 A. It comes from the diagram's sums,
  so it counts everything connected and doesn't flicker.
  The 30 % is СП 256.1325800.2016 (10.5), a Russian code, as quoted by secondary
  sources (220blog.ru, rostokelectro.ru). The text of СП РК 4.04-106 was not
  found.
- The results have four supply rows, `supply:L1` to `supply:L3` and `supply:N`.

### PEN break

- It is live state in `Simulation`, like the surge: not saved, not undoable,
  cleared by New and Open, only in three-phase projects. It is started in the
  supply's context menu with engineering details on, and ended there with them on
  or off, through the gate action `SetPenBreak`, which the tutorial refuses.
- **Node model:** the break is upstream of the TN-C-S split. The ties of N and PE
  to the reference go, and one tie joins N to PE. The sources keep the reference,
  so N and PE shift together by the imbalance. The house has no earth rod, the
  worst case. Burning, relays and RCDs follow with no special rule.
- **Event kinds:** `LiveCases` (PE above 50 V with the PEN broken) is a
  condition, ended by `Cleared`, and comes after `BurnedOut`, before the log-only
  kinds.
  `PenBroken` and `PenRestored` are log-only and come last.
- The cases are judged on settled voltages. In the house panel with relays, KV3
  closes every 5 simulated seconds and drops out in the same solve, so no "metal
  cases" warning appears although the cases are live for that instant.

### Single-line diagram

The trace is run once per phase and the three are merged. `diagramwalk.*` holds
the nets, the walks and the warnings as found; `diagram.*` merges them and makes
the tree, the lines, the neutral checks and the sums. The **Merge rules** below
extend the Trace rules 1–9 of
`docs/superpowers/plans/2026-11-30-f15-single-line-diagram.md` (0038). They
replace those in the F17 plan, and the code's comments use their numbers. With
one phase every rule is 0038's, except that a 3P device no longer counts as
having an N pole (rule 10).

1. **Walks.** One walk per phase from its supply terminal. The walks share the
   reached nets, each owned by one phase, and the taken contacts. They advance
   one breadth-first level at a time, in the order L1, L2, L3. In a three-phase
   project a walk goes on from a net that holds a load's phase terminal only when
   no walk can advance from any other net. Within each of these two groups, a
   device is entered by a top end before a bottom end, and the least depth goes
   first. So a phase doesn't run backwards through another's devices where the
   two are joined.
   A supply phase joined to N stops the whole diagram; all three supply nets are
   looked at first.
2. **PhasesJoined.** An output that another phase owns, in place of TwoFeeds or
   Loop; the walk stops there. It names the devices feeding the net, the supply
   as `""`; two supply terminals in one net name nothing. One per pair of phases.
   After the walks, in a three-phase project only:
   - each contact no walk took is looked at: between two phases' nets it is
     PhasesJoined; between a phase's net and an N-anchored net no phase owns, it
     is LineToNeutral or PhaseOnNeutral, unless the phase's net is N-anchored
     itself and so has its warning. The device is marked.
   - **Safety net for shorts:** the nets are joined by every device contact, all
     closed and loads not counted. Two supply phases that meet give PhasesJoined
     if that pair has none. A supply phase that meets N gives LineToNeutral if
     the diagram has no LineToNeutral or PhaseOnNeutral. Both name and mark
     nothing.
3. **Tree.** One node per device any walk takes, with its phases. Its parent is
   its feeder, if that is the same node in all its phases.
4. **Symbol.** If not, the feeders that carry a single phase become one node,
   "KV1–KV3", when they have the same type and poles and share a parent. If their
   parents differ and each carries a single phase, the parents become a symbol
   first, by the same rule and as far up as needed: 1P breakers ahead of the relays
   are "QF2–QF4" above "KV1–KV3". Nothing is joined unless all the levels can be.
   With a common parent, any other feeder must be that parent, which is allowed
   only for voltage relays: a relay bypassed there joins the symbol. Two devices of
   one phase are never in one symbol. A three-phase load is treated the same way.
5. **CannotMerge.** Anything else is named and marked, and drawn under its first
   phase's feeder, never guessed.
6. **RelaySkipped.** Either (a) of the phases that come together at a device or
   load some went through a voltage relay and others not, a bypassed relay on the
   way counting as passed, or (b) a phase feeds loads and has no relay while
   another has one. One warning per set of skipping phases, with the relays of
   every place that gives it, by (row, module). A skipping phase's own relay
   isn't named, unless no other is left. (a) marks the first device or load on
   each branch, (b) nothing.
7. **MissingPhase.** A 3P or 4P device or a three-phase load that some phase
   reaches, but not all. It is left out if the nearest 3P or 4P device above it
   lacks the same phases; 1P devices and symbols are looked through. It marks its
   node or line.
8. **BetweenPhases.** A single-phase load with L and N on two phases. It stays in
   its L's line. NoNeutral comes with it, as both are true.
9. **Lines** belong to a node and have the phases of their loads' nets, a spare
   line those of the device's live outputs. A three-phase load counts a third of
   its power on each phase. A line's current is its largest phase's. The header
   has power and current per phase and the total power, but no total current.
10. **Neutral.** A device has an N pole if it has exactly 2 or 4 contacts and at
    least one isn't taken by a phase; a 3P device has none. A line's path is the
    union of its phases' paths. A delta load has no N to check.
11. **Feed:** the first wire at each supply terminal, as one cable make-up. Its
    text is "Feed %1 mm²", for aluminium with " Al" after it, as in a
    single-phase project.
12. **Order:** the walks' warnings as found, then those of rule 2's checks after
    the walks; CannotMerge; RelaySkipped; MissingPhase; then Trace rule 9's
    order from the loads' warnings on, BetweenPhases among them.

"400 V" is the phase voltage setting × √3, rounded to 10 V.

## Rejected alternatives

- **B. Rewriting the trace to follow all phases at once** — cleaner in the end
  and better with strange wiring, but it replaces the whole F15 trace and could
  break diagrams that work today.
- **C. A separate three-phase mode beside the single-phase one** — safest for
  today's panels, but every later fix is made twice.

## Consequences

- A new device type or variant with 2 or 4 contacts has an N pole automatically,
  and one with 3 has none.
- A new log-only event kind goes after `SwitchedOn`, a new condition before it.
- The diagram warns less precisely in these cases:
  - a joint between two spare outputs may name a neighbouring breaker;
  - one LineToNeutral keeps the safety net quiet about a second phase–N short;
  - where no other phase's relay is left to name, RelaySkipped says that the
    other phases go through a relay of the skipping phase. Other warnings come
    with it.
  - a three-phase load without N (the pump) behind separate 2P RCDs, one per
    phase, gets no warning, though the RCDs trip as soon as it runs, which the
    simulation shows.
- The "metal cases" warning is judged at `supply:PE`, so on a panel whose PE isn't
  connected to the supply it overstates: it gives the voltage there while the
  cases are at 0 V.
- A relay on one phase only gives the skipped relay warning on purpose (rule 6b).
- With the PEN still broken, relays reconnect after their delays and cut off
  again, as real ones do.
