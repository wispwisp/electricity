# 0032. Voltage relay, voltage surge and burned appliances

- **Status:** Accepted
- **Date:** 2026-11-25

## Context

F10a adds a voltage relay, a voltage surge the user can cause and appliances
that burn out in a surge, so that the tutorial (F11) can show a relay saving
them. Design: `docs/superpowers/specs/2026-11-25-f10a-voltage-relay-design.md`.

## Decision

This refines 0008, 0014, 0016 and 0030.

- The relay is a catalog device type with an optional `voltageRelay` object
  (limits, delays, no-power voltage). Its settings are type data, not device
  parameters, so files store only `ratedCurrent`; F12 makes them parameters,
  with a file version step (ADR 0031).
- A variant may list `links`: pairs of terminals always joined, whatever the
  switch (a relay's N passes straight through). Links share the contacts'
  checks, and a terminal is in one contact or link only. A relay has no
  handle and no switch setting; it switches at least one contact and has a
  link for its N.
- `VoltageRelay` is a pure state machine in the core: voltage in, whether the
  contact is closed out, with its timers. It knows nothing of the wiring.
- A relay draws its own power, about 2 W: a branch of RelayInputResistance
  (26450 Ω) between its L in and N in. So an unwired N in follows L in, the
  input reads about 0 V and the relay stays without power; a floating N in
  would otherwise sit at 0 V and power a relay that has no N.
- The relay's display shows its measured voltage in whole volts, coloured by
  state: green passing power, amber waiting (the power-up delay, and the
  back-on delay while it is cut off), red cut off with no delay running (the
  voltage is still out of limits). It is dark without power.
- Relay state, the surge and burned appliances are live state in `Simulation`,
  kept by id, not undoable and not saved, like switch settings, trips and
  faults (0029, 0030). New and Open clear them.
- Each solve runs in this order: instant trips (breakers, RCDs), then relays
  opening, then burns, and every change re-solves the circuit. The relay thus
  opens before anything behind it can burn.
- Delays (power-up, back-on, low voltage) and the surge's end land at their
  exact simulated moment, like thermal trips (0030), so a long step is never
  late.
- A weak short circuit, one that trips its breaker only on heat, may pull the
  relay's input below its low limit, and the relay cuts off first. Real relays
  do the same; there is no special rule. A strong short trips the breaker at
  once and the relay never sees 0.5 s of it.
- The surge raises only the source voltage, to 350 V for 10 s. Load
  resistances stay at their 230 V nominal values, so a load's current and
  power rise with the voltage.
- Burn rule: a load whose catalog type has `burnsOnSurge` burns at once when it
  is on and has more than 300 V across it (BurnVoltage). The ceiling lamp, TV,
  microwave, fridge, washing machine and air conditioner burn; the kettle,
  water heater, cooktop and sockets do not. A burned load draws nothing until
  replaced, and Replace keeps its on/off setting.
- The Simulation toolbar refines 0014's basic surface: the time controls move
  into it from the editing toolbar, with a supply voltage readout and the
  Voltage surge button.
- The tutorial panel, refining 0016, has modules 0-1 QF1 (C40), 2-3 KV1
  (63 A), 4-5 QD1, 6-8 QF2, QF3, QF4. Wiring: supply, QF1, KV1 (L and N),
  QD1, then as before. F11 builds it.
- One relay setting serves every relay product: 250 V and 170 V limits, 0.5 s
  low delay, 5 s power-up, 15 s back-on, 245 V and 173 V recovery, 50 V no
  power. The parts list names a real product of the same rating.
- The file format stays version 1: the relay is a new type with only
  `ratedCurrent`, which ADR 0031's rules do not count as a version change.

## Rejected alternatives

- **A surge button that traces the wiring** to open relays and burn loads -
  0008 rejects path tracing; a relay wired after the loads, or a load on a
  line that bypasses it, would get the wrong answer.
- **Supply voltage in the design** - every surge would become an unsaved change
  and an undo step.
- **Relay settings as device parameters now** - needs a file version step for
  numbers a beginner never edits.

## Consequences

- Later features read relay limits from the catalog; F12 moves them into
  parameters and adds the upgrade step.
- Every load type in the catalog must say whether it burns.
- Load currents rise in a surge (fixed resistances), so a surge without a
  relay may also trip breakers.
- A powered relay's own draw (about 9 mA) shows as "0.01 A" current labels on
  the wires and devices that feed it.
