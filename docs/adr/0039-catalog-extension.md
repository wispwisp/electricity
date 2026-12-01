# 0039. Catalog extension

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

F16 adds the devices and loads sold in Kazakhstan that the first catalog lacked:
a switch-disconnector, a comb busbar, B/D presets, RCD types and more products.
The basic panel must stay as simple as before.
Design: `docs/superpowers/specs/2026-12-01-f16-catalog-extension-design.md`.

## Decision

This refines 0007, 0014, 0023, 0027, 0031, 0033, 0036 and 0038.

- **Comb busbar as its own object**, not a device and not a wire. `Busbar` is
  stored by row, module and length, with ids `b<n>`. It is a catalog type with
  busbar types (0007).
  - It joins the top terminals (y < 45) of the modules it covers.
  - It takes one of a terminal's two places (0027); a terminal with both places
    taken is full, and `Project::placesUsed` counts the busbar.
  - A drop over full terminals is refused, and so is a device move that brings
    a two-wire terminal under a busbar (`UnderBusbar`), each with its hint.
  - The simulation and the diagram join the covered terminals into one net,
    like a bar (0029, 0038).
  - Editing: a dropped busbar starts at the module under the cursor, 2 modules
    long. Either end (a 4-unit zone) stretches it, snapped to modules, kept at
    least 2 modules, inside the rail and short of a neighbouring busbar. The
    body drag moves it; Esc cancels. It is drawn at Z 1.6, above devices and
    wires (1.5). Its picture is a rail along the top of the cell with one pin
    reaching the terminal at y 8, so the screw stays visible.
- **Gate actions:** the editor asks the gate (0033) with four new `UserAction`
  kinds, `PlaceBusbar` (preset, row, module), `MoveBusbar` (id, row, module),
  `EditBusbar` (id, a stretch) and `DeleteBusbar` (id). The tutorial refuses
  them by default (NotNow), so a busbar cannot be placed, changed or deleted
  while it runs. The gate is asked before the placement is judged.
- **Project file version 3** with a `busbars` array: optional on read, always
  written. v2 to v3 only bumps the version (0031).
- **Catalog:** busbar and engineering presets are data (0023). "Full catalog in
  the palette" is the More group, the presets with `engineering: true`, after
  Protection and only while engineering details are on (refines 0014). Preset
  purposes are short enough for the palette row in all three languages.
- **Switch-disconnector:** `allowedValues.ratedCurrent` is 32, 40, 63, 100 and
  125 A, the ratings at least four of the five brands sell in both 1P and 2P
  (research 2026-12-01). Its diagram mark is the ГОСТ 2.755-87 table 1
  "switch-disconnector function" qualifying symbol (a bar with a circle) at the
  fixed contact, drawn when the type has neither protection nor a voltage relay
  (refines 0038).
- **Loads:** sockets have one place as well as two. Loads are numbered by
  caption, so single and double sockets share the series "Socket n". A full
  one-place socket has its own hint.
- **Products** (refines 0036) for enclosures by enclosure id, sockets by load
  type, lamps by exact power, and comb busbars by the brand's shortest at least
  as long. The first match in catalog order wins, the research order kept. The
  parts list has Busbar rows. ABB enclosures are left out: the size cannot be
  verified and the text is Czech only.
- **`residual-label`** is a picture element on RCD and RCBO pictures that shows
  the residual current rating (refines 0023).

## Rejected alternatives

- **A busbar as a device with a variant** — it spans modules and has no
  contacts, so every device rule would need an exception.
- **A busbar as a wire between terminals** — a wire has one end per terminal
  and a route; a comb is one object over many terminals and is drawn as such.
- **A separate "full catalog" window** — a second place to look for parts
  (0014).

## Consequences

- A new busbar type needs only catalog data and a picture.
- The terminal place count now has two users, wires and busbars; a third must
  use `Project::placesUsed`.
- Older programs cannot open v3 files.
