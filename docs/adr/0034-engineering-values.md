# 0034. Engineering values

- **Status:** Accepted
- **Date:** 2026-11-27

## Context

F12 lets an engineer put their own numbers into the model: curve, thermal
constants, relay settings, wire material and rating, cos φ, fault resistance,
and the supply. With the values at their defaults the simulation must behave
exactly as before. Design:
`docs/superpowers/specs/2026-11-27-f12-engineering-values-design.md`.

## Decision

This refines 0014, 0016, 0024, 0030 and 0031.

- Overrides sit on the design structs (device, wire, load, supply). An unset
  override means the catalog default, so an untouched panel is the same as
  before.
- The curve stays a device parameter. The catalog now allows B, C and D for
  breakers and RCBOs; their three trip bands already exist.
- Range checks live in `Project`, so the editor, the gate and the file loader
  share them; the fault resistance range is the exception, as it is live state
  checked in `Simulation`.
- Aluminium is a wire material: the catalog has an `aluminiumRatings` list
  (ПУЭ РК annex 1 table 5, two single-core wires in one pipe; no 1.5 mm²) and
  the resistivity is 0.028 Ω·mm²/m (copper 0.0175).
- Fault resistance is live state in `Simulation`, like the fault itself: not
  saved, not undoable, back to the fault's default when the fault changes.
- A relay's settings are applied at each solve through
  `VoltageRelay::setSpec`. A delay already running keeps its remaining time;
  new settings apply from the next change of state.
- Loads draw power at the nominal 230 V whatever the supply voltage is set to.
  The "energized" and RCD-test checks stay at half of 230 V.
- Two new gate kinds, `EditSupply` and `SetFaultResistance`, are refused by the
  tutorial like the other edits it does not teach.
- ADR 0030's rule "wire τ never below the breakers'" can no longer be
  guaranteed with per-wire values, so it becomes a note under the field.
- The supply is selectable while details are on, and its values show in the
  properties panel. Earth fault stays in the basic load menu.
- Files go to version 2. Optional keys are written only when set or not the
  default. The v1 to v2 step only changes the version. An older build refuses
  version 2, so overrides are never silently dropped.

## Rejected alternatives

- **Project-wide defaults** - a second layer of values to explain.
- **A separate engineering table** - a second editing surface beside the
  properties panel.
- **Storing every value in every file** - bigger files, and a v1 file would
  change on resave for no reason.

## Consequences

- Every override needs a core range check and a file check.
- Aluminium 1.5 mm² is refused both ways, so a wire never lacks a rating.
- The relay's brown-out under a weak supply is possible and is not special-cased.
