# 0038. Single-line diagram

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

F15 generates the single-line diagram (однолинейная схема) from the wiring the
user drew. Its reader is an electrician who checks the panel before installing
it: which lines are behind the RCD and the voltage relay, each line's breaker
against its cable and load, and the totals against the main breaker and the
feed. The diagram must not look right while the wiring under it is wrong.
Design: `docs/superpowers/specs/2026-11-30-f15-single-line-diagram-design.md`.

## Decision

This refines 0015.

- The trace is core data, `traceDiagram()` in `panelcore`: the tree of devices
  from the supply, the lines with their loads, cables and sums, and the
  warnings. Its text is made in the app, as for the results and the parts list
  (0035, 0036).
- It uses the simulation's connectivity (0029):
  - every bar is one conductor;
  - a variant's `links` are always joined;
  - every contact is taken as closed, so switch states play no part;
  - plugged appliances belong to their socket.
- The phase is followed breadth-first from the supply's L. A device is fed
  through the first of its contacts, in catalog order, with an end in a
  reached net: that contact is its L pole, and its other end is the device's
  output. The phase never follows a device's other contacts. Breakers whose
  inputs are joined by jumpers are fed from one net, so they become siblings
  under the device that feeds it, never a chain.
- The neutral of each line must pass through the same two-pole devices (those
  whose variant has two or more contacts: two-pole breakers, RCDs, RCBOs) as
  its L, no more and no fewer. The voltage relay's N is a link, not a contact,
  so it is never checked.
- N anchors come from catalog roles: a net is N-anchored if it holds a supply,
  bar or device terminal with role N. Load terminals never anchor.
- The warnings (Trace rules 3–7 of `docs/superpowers/plans/2026-11-30-f15-single-line-diagram.md` give them exactly, except where this list adds to them after the final review):
  - **LineToNeutral**: the supply's L, or a device's output, is in a net with
    the supply's N or the N bar. For the supply nothing else is traced. For a
    device its output's loads are its line, drawn but not checked for N.
  - **PhaseOnNeutral**: as LineToNeutral, but the net's only N terminals are
    devices': L and N swapped into the 2P main breaker, whose poles carry no
    roles, put the phase on KV1's N. It isn't a short in itself, so it names
    the first such device by (row, module) instead of saying L joined to N.
  - **LineToEarth**: the supply's L, or a device's output, is in a net that
    holds a PE terminal: the supply's PE, the PE bar or a load's PE. N and PE
    are bonded at the source (0007), so this is a short. It changes nothing
    else in the trace: the net's loads are still a line.
  - **Bypassed**: a device's L pole has both ends in one net.
  - **Loop**: a device's output was already reached another way and holds no
    load's L.
  - **TwoFeeds**: a device's output was already reached and holds a load's L,
    or a load's L and N are in two different reached nets, the N's not
    N-anchored. The load stays in its L's line. Either feeder can be the
    supply, and the loads that join the same two nets give one warning.
  - **Swapped**: a load's L is not reached but its N is, in a net that isn't
    N-anchored. It counts as fed, in its N's line.
  - **NoFeed**: a device the phase doesn't reach, or the loads that aren't fed,
    one warning per net of their L. Neither is drawn.
  - **NoNeutral**: a line's loads whose N has no path back to the supply's N.
  - **NeutralMismatch**: a line whose N bypasses a two-pole device its L goes
    through, or goes through one its L doesn't; one warning per line naming
    both lists.

  A warning marks the nodes and the line it concerns.
- A line's purpose comes from its loads' captions and numbers, with the
  appliances plugged into its sockets in brackets. Nothing is typed, and the
  project file doesn't change.
- A line's power counts every plugged appliance, on or off, as installed power.
  Its current is calculated, |Σ P·(1 + j·tan φ)| over the supply voltage, not
  taken from the simulation.
- The drawing is one `QPainter` routine laid out in millimetres, shared by the
  tab (theme colours) and the page (black on white).
- The page reuses F14's A4 layout, title block and PDF and PNG writers (0037),
  with the diagram at scale `min(1, fit)`: a small diagram keeps its true size.
- The Diagram dock is floatable, the only dock that is, tabbed with Parts list,
  and not a tutorial action.

## Rejected alternatives

- **Scene items, like the editor** — there is nothing to select, and the page
  would need a second print look, as F14's did.
- **Generated SVG** — the layout needs text measurement, and the text is
  translated.
- **Tracing L only** — it hides N mistakes such as N bypassing the RCD (owner,
  2026-11-30).

## Consequences

- F17's three phases need the trace to follow each phase.
- A new device type with an N pole is a two-pole device automatically.
- A new catalog terminal with role N anchors.
- A 2P breaker whose two poles are both fed from the phase, used as two 1P
  lines, shows the second pole's loads as "no feed": the trace follows only
  the L pole.
