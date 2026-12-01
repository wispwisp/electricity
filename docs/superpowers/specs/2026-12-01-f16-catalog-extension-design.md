# F16 — Catalog extension

Date: 2026-12-01 · Status: approved by the owner (2026-12-01)

Roadmap item: [F16](../../roadmap.md#f16-catalog-extension).
ADRs: [0007](../../adr/0007-electrical-model.md),
[0009](../../adr/0009-component-catalog.md),
[0010](../../adr/0010-project-file-format.md),
[0011](../../adr/0011-undo-redo.md),
[0012](../../adr/0012-internationalization.md),
[0013](../../adr/0013-dark-theme-and-svg-art.md),
[0014](../../adr/0014-progressive-disclosure.md),
[0023](../../adr/0023-catalog-schema.md),
[0024](../../adr/0024-placed-devices-and-designations.md),
[0027](../../adr/0027-wires-roles-colours-routes.md),
[0029](../../adr/0029-live-simulation-state-and-contacts.md),
[0031](../../adr/0031-project-files.md),
[0033](../../adr/0033-tutorial-steps-as-expected-actions.md),
[0034](../../adr/0034-engineering-values.md),
[0036](../../adr/0036-parts-list.md),
[0038](../../adr/0038-single-line-diagram.md).
Previous feature: [F15 design](2026-11-30-f15-single-line-diagram-design.md).

## Intent

The app's components mirror what is sold in Kazakhstan, so that a design
turns into a real installation (CLAUDE.md; ADR 0009). After F15 the catalog
still holds only what the tutorial panel needs: C-curve breakers, 30 mA type A
RCDs, an RCBO, the voltage relay and ten loads. Real panels also use B and D
curves, cheaper type AC RCDs, 100 mA fire-protection RCDs, a
switch-disconnector as the main switch, and comb busbars instead of chains of
jumper wires; real apartments have more appliances than ten. F16 adds them,
with real products for the parts list.

The owner kept F16 whole (one session) when offered a split into three
(2026-12-01).

## Goals

### B and D curves, RCD type AC and 100 mA

- The simulation already handles any curve (F12) and any trip current. F16
  adds the products, the presets and the means to choose.
- **RCD** (`rcd`): trip current **30 or 100 mA**; type **A or AC**.
- **RCBO** (`rcbo`): type **A or AC**; trip current stays 30 mA.
- The simulation treats A and AC the same: its leaks are plain AC. The RCD
  and RCBO descriptions gain a sentence saying type A also catches leaks
  from washing machines and other electronics, and type AC is the simpler
  kind.
- **Properties panel:** an RCD's or RCBO's trip current and type are shown to
  everyone (the type row is new; the trip current row exists, read-only) and
  can be changed only with "Show engineering details" on, as drop-downs, the
  same way the breaker curve works today (ADR 0014, 0034). Changes are
  undoable.

### Switch-disconnector

- A new device type `switch-disconnector`, designation **QS**, variants
  **1P** and **2P**, one module per pole. 3P/4P wait for F17.
- It only switches by hand and never trips (no protection data). Its current
  against its rating shows in the Currents table like any device's (already
  generic in `resultRows()`).
- Its own original picture: a generic modular switch with a handle and no
  test button, readable on the dark theme and at icon size (ADR 0013).
- On the single-line diagram it gets the switch-disconnector symbol of
  ГОСТ 2.755 / IEC 60617 (the switch contact with the disconnector and
  load-break marks), drawn in F15's mm routine.
- Description, in plain words: switches the panel on and off by hand; does
  not protect, never turns off by itself.

### Comb busbar

What it is for (owner, 2026-12-01): **a quicker, tidier replacement for the
chain of jumper wires between breakers' top terminals**, not a part with
limits of its own. Played back and confirmed ("Looks right"):

```
          QD1           QF2     QF3     QF4
        ●     ●         ●━━━━━━━●━━━━━━━●      ← comb busbar
      ┌─────────┐     ┌───┐   ┌───┐   ┌───┐
      │   RCD   │     │C10│   │C16│   │C16│
      └─────────┘     └───┘   └───┘   └───┘
        ●     ●         ●       ●       ●
        └───────────────┘
        one feed wire into QF2's top, beside the busbar
```

- **One kind: single-pole.** It joins the top terminal of every module it
  covers into one conductor. Two- and three-pole combs wait (a three-pole one
  may come with F17).
- **Placing it:** drag it from the palette onto the first device of a row,
  then stretch it over the others.
- **It takes one of a terminal's two places** (ADR 0007, 0027), as on a real
  screw terminal, so one wire can still feed it into any terminal it covers.
- **Over full terminals it is refused** (owner, 2026-12-01). A busbar can't be
  dropped, moved or stretched over a terminal that already holds two wires —
  for example breakers still chained by jumpers, as the tutorial panel is.
  It shows refused while dragged, as a device does, and on release the hint
  says to remove the jumpers first. It never deletes wires by itself.
- **It doesn't check what's under it.** Laid over an RCD or RCBO it joins L
  to N, and the simulation shows the short: the app lets any wrong wiring
  happen and shows the result (ADR 0007).
- **No rating, no overload, no heating.** It isn't in the Currents table or
  the log.
- **It stays where it's put**, by row and modules, not tied to devices. A
  device moved away leaves it in place; a device dropped under it is joined.
- **It has no designation** and is not a node on the single-line diagram:
  the diagram traces connectivity, so a busbar gives the same tree as the
  jumpers it replaces. No diagram change.
- **Saved in the project file** (version 3), **drawn on the printout** (F14
  reuses the editor scene), and **counted in the parts list** with its length
  and the chosen brand's product.
- **The tutorial keeps its jumper wires;** busbar actions are not expected
  by any tutorial step, so the tutorial gate refuses them (ADR 0033).

### Palette (owner confirmed, 2026-12-01)

The basic palette stays short and job-named (ADR 0014). It gains two entries
anyone assembling a panel buys; the less common jobs appear in a new group
only with engineering details on. This is how ADR 0014's "full catalog in the
palette" is read: the properties panel already reaches every rating, so the
engineer's extra entries are jobs, not a raw list of types.

```
Protection                               More  (details on only)
  Breaker 2P C40      apartment main       Breaker 1P B16   long or weak supply
  Switch-disconnector 2P 63 A  main switch Breaker 1P D16   motors and pumps
  Voltage relay 63 A                       RCD 63 A 100 mA  fire protection at entry
  RCD 40 A 30 mA                           RCD 40 A 30 mA AC  leakage, plain loads
  Breaker 1P C10 / C16 / C32
  RCBO C16 30 mA
  Comb busbar         joins breaker tops
Loads
  …
```

- Basic additions: **Switch-disconnector 2P 63 A** — "main switch, when the
  breaker is in the floor panel"; **Comb busbar** — "joins the tops of the
  breakers in a row instead of jumper wires".
- **More** (visible only with "Show engineering details" on, hidden again
  when it is turned off): Breaker 1P B16 — sockets on a long or weak supply
  line; Breaker 1P D16 — motors and pumps that start with a high current;
  RCD 63 A 100 mA — fire protection at the entry; RCD 40 A 30 mA type AC —
  leakage protection for lighting and plain loads.
- No tutorial step expects a More preset, so the tutorial gate refuses them
  even if details are on (ADR 0033).

### Loads (owner confirmed, 2026-12-01)

Nine new loads, each with an original picture (ADR 0013):

| Load | Power | Connects | Burns on a surge |
|---|---|---|---|
| Single socket | — | wired (L, N, PE), one plug place | — |
| Electric heater | 2000 W | plugs in | no |
| Iron | 2000 W | plugs in | no |
| Hair dryer | 1800 W | plugs in | yes |
| Vacuum cleaner | 1400 W | plugs in | yes |
| Oven | 3500 W | plugs in | yes |
| Dishwasher | 2000 W | plugs in | yes |
| Computer | 300 W | plugs in | yes |
| Underfloor heating | 1500 W | wired (L, N, PE), like the cooktop | no |

Left out: an instantaneous water heater (the cooktop already teaches "its own
line"), light switches (a new kind of thing, not a load), lamp variants (the
lamp's power already covers them).

### Products

The rule F04 set and ADR 0009 requires: for each brand, **one commonly sold
series per kind, every value that series actually sells**, each series with a
source on the manufacturer's own domain and an access date. **Anything that
can't be verified stays out**, never invented; the parts list then shows an
empty model cell, as today (ADR 0036). New ground, for IEK, EKF, Schneider
Electric, ABB and Chint:

- breakers and RCBOs with B and D curves;
- RCDs of type AC; RCDs of 100 mA (type A and AC); RCBOs of type AC;
- switch-disconnectors (1P, 2P);
- 1P comb busbars;
- enclosures of 12, 24 and 36 modules;
- single and double sockets, and ceiling lamps, where the brand makes them.

Rough size: 300–400 new entries; the research is most of the session.

### Unchanged

- The simulation engine (no new physics: curves and trip currents are
  already parameters; a busbar is one conductor like a bar, ADR 0029).
- The tutorial's steps, panel and texts.
- The single-line diagram's trace and warnings.

## Non-goals

- Two- and three-pole comb busbars; 3P/4P switch-disconnectors (F17).
- A busbar rating, overload or heating; busbars on bottom terminals.
- Any simulated difference between RCD type A and AC (no DC or pulsating
  leakage in the model); 10 mA and 300 mA RCDs; 100 mA RCBOs.
- Inrush (starting) currents, so the D curve's advantage isn't simulated.
- Flush versus surface enclosures as a choice; light switches; lamp variants.
- Prices or shops (product non-goal).

## Anti-goals

- An invented product, article number or source.
- Brand logos or artwork traced from manufacturer photos or catalogs.
- A beginner's palette that asks for electrical knowledge (B vs C, A vs AC,
  30 vs 100 mA).
- A parts list that names a product whose rating, poles, curve, trip current
  or type differs from the device's.
- Breaking the tutorial or older project files (v1 and v2 open as before).

## Constraints

- Catalog data in `resources/catalog/*.json`, loaded and validated in
  `panelcore` (ADR 0006, 0023); a broken embedded catalog stays a `qFatal`.
  The catalog test validates every new entry and picture.
- Every new shown string registered for translation (catalog strings in
  `src/core/catalogstrings.cpp`) and translated into Russian and Kazakh; the
  translation check passes (ADR 0012, 0022). Brand and model text is not
  translated.
- New SVGs carry the SPDX header (ADR 0002), follow the picture ids of ADR
  0023 and are embedded through Qt resources.
- The project file moves to **version 3** for busbars, with an upgrade step
  from v2 (ADR 0031); v1 and v2 files open unchanged.
- Every design edit (busbar place, move, stretch, delete; RCD trip current
  and type) is a `QUndoStack` command (ADR 0011).
- Red/green TDD; core unit tests; offscreen GUI scenario tests with
  screenshots; the full suite and the quality gates (ADR 0018).
- New decisions get an ADR (next number 0039); the roadmap row and section
  are updated.

## Approaches considered

The owner left the how to the builder (CLAUDE.md). The only real choice is
how to build the comb busbar; the rest is catalog data plus small changes to
the palette and the properties panel.

- **1. Its own kind of object — chosen.** The project keeps busbars beside
  devices, wires and loads, each with a row, a first module and a length.
  Every top terminal under one shares one simulation node, as a bar's holes
  already do. It gives exactly the agreed behaviour (stays put, joins what is
  dropped under it) and never shows up as a device in designations, the
  diagram or the Currents table. Cost: its own drag, stretch, delete, undo and
  file entry — the most new code of the three.
- **2. A special "device" with no rail width.** Reuses device drag, delete,
  undo and files, but every device consumer — designations, the on/off
  handle, the diagram tree, the Currents table — needs an exception. Cheaper
  to start, leakier everywhere.
- **3. Hidden jumper wires drawn as a strip.** Reuses wires entirely but
  can't do what was agreed: wires are tied to terminals, so it can't stay put
  or join a device dropped under it, and chained wires fill each terminal's
  two places, leaving no room for the feed wire. Dropped.

## Decided by the owner

- F16 stays whole, one session (2026-12-01).
- The comb busbar is a quicker, tidier replacement for jumper wires
  (2026-12-01); the busbar playback above confirmed as written.
- A busbar over a terminal already holding two wires is refused with a hint
  to remove the jumpers first; it never absorbs them (option a of a/b,
  2026-12-01).
- The palette split above: two basic entries, a More group with details on,
  trip current and type changeable with details on (2026-12-01).
- The nine loads above (2026-12-01).
- Products, switch-disconnector, RCD type and trip current, and the
  unchanged tutorial as played back (2026-12-01).
- The how left to the builder; approach 1 for the busbar.

## Builder's calls (for the owner to check)

1. **Busbar editing:** dropped on a row, it starts at the slot under the
   cursor (clamped to the rail like a device, ADR 0025) with a length of two
   modules; stretched by dragging either end, moved by dragging its body,
   each snapping to modules; at least two modules, at most the row. Two
   busbars on one row can't overlap. Deleted with Delete or its context
   menu, like a device.
2. **Busbar and full terminals, beyond the owner's rule:** a device move
   that would bring a terminal holding two wires under a busbar is refused
   too; a wire to a terminal that holds a busbar and one wire is refused as
   full, with the existing full-terminal hint. Covered terminals stay
   clickable for the wire tool.
3. **"Top terminal"** means a device terminal in the upper half of its
   picture (all current pictures have their terminals at y 8 and y 82).
4. **Busbar picture:** an original SVG cell, one module wide with one tooth,
   tiled along the busbar (as the N and PE bars are tiled, ADR 0023), drawn
   over the top terminals.
5. An enclosure change that would leave a busbar off its rail is refused,
   as for devices.
6. **Parts list:** busbars of the same length share a row ("Comb busbar 1P,
   N modules", quantity); the model cell shows the brand's shortest 1P comb
   at least that long (combs are sold in lengths and cut). No cutting
   optimisation.
7. **File version 3:** a `busbars` array of `{id, row, module, modules}`,
   ids `b<n>` from their own counter (ADR 0031); the v2→v3 step only bumps
   the version.
8. **Switch-disconnector ratings:** 32, 40, 63 and 100 A, unless the research
   shows another set is what the five brands commonly sell; 63 A is always
   in it (the preset). Its 2P poles carry no conductor role, like the 2P
   breaker's (ADR 0027).
9. **Palette order:** the switch-disconnector right after Breaker 2P C40; the
   comb busbar last in Protection; the single socket after the double socket;
   the new appliances after the existing ones, the underfloor heating after
   the cooktop.
10. **More presets:** B16 and D16 with 2.5 mm² wire; the 100 mA RCD is type
    AC (fire-protection RCDs are usually sold as AC); the AC RCD is 40 A like
    the basic RCD preset.
11. **Canvas label:** an RCD's and RCBO's picture shows the trip current
    ("100 mA") under its rating, so 30 and 100 mA can be told apart on the
    panel; the type shows in the properties panel, the diagram's label and
    the parts list (the last two already print it).
12. **Matching new products:** enclosures by module count; sockets by load
    type; lamps by exact power (a 10 W lamp without a 10 W product shows an
    empty cell); busbars as in call 6. The single socket is counted in the
    parts list like the double one; the new appliances are not (ADR 0036).
13. Products also fill today's gaps where they can be verified: Schneider
    Electric RCDs and RCBOs, Chint RCBOs.

## Left to the builder

Exact wording of names, purposes, descriptions and their translations; the
SVG drawings; which series to pick per brand when several are common; the
catalog schema details for busbars, enclosures, sockets and lamps as products
(ADR 0023's schema version may stay 1 if the loader only gains optional
sections); how the palette hides the More group; the diagram symbol's exact
geometry; how research is split across subagents; the new ADR; the roadmap
update; how the scenario below is split across GUI tests.

## Scenario test

The roadmap's scenario, made concrete, plus the new pieces:

1. **Curves.** Tutorial fixture, details on, supply loop impedance raised so
   a short on a socket line draws about 120 A (between 5×16 and 10×16). A
   Breaker 1P B16 dragged from **More** feeds one socket line, a C16 another.
   Shorting the C16's socket doesn't trip it at once; shorting the B16's
   socket trips it at once. Screenshot.
2. **Trip current.** A socket's leakage fault resistance set for about
   50 mA: QD1 (30 mA) trips. QD1 changed to 100 mA in the properties panel:
   the same leak leaves it on; the picture reads "100 mA". Undo restores
   30 mA. Screenshot.
3. **Palette.** Details off: no More group, the switch-disconnector and comb
   busbar shown; details on: More shown. Screenshots, also in Russian and
   Kazakh.
4. **Busbar.** On the tutorial panel, drag the comb busbar onto QF2: it is
   refused (QF2's top holds the feed and a jumper) and the hint says to
   remove the jumpers. Delete the jumpers QF2→QF3 and QF3→QF4, drag it onto
   QF2 again and stretch it over QF4: all three lines carry their loads. A
   wire into QF3's top is still accepted (one place left). Undo/redo; save and open keeps the busbar (file version 3);
   the diagram shows the same tree as with jumpers. Screenshot of the canvas
   and the printout.
5. **Switch-disconnector.** A Switch-disconnector 2P 63 A as the main switch
   feeding the panel: off, no load draws current; on, they do. The diagram
   shows QS1 with its symbol. Screenshot.
6. **Loads.** An oven and an electric heater plugged into one double socket
   on a C16 line overload it (5500 W ≈ 23.9 A, above the breaker's 1.3 × 16 =
   20.8 A thermal limit) and it trips on heat. Screenshot of the new loads on
   the canvas.
7. **Parts list.** With EKF picked, QS1, the busbar, the enclosure and the
   sockets show EKF models where EKF makes them.
8. An older v2 file opens unchanged.

Core unit tests cover: the new catalog entries and pictures validate; RCD
trip current and type allowed values and range checks; the busbar joining top
terminals into one node, its place count on terminals, overlap and full
terminal refusals, a device dropped under it, a busbar over an RCD shorting L
to N; the file v3 round trip and the v2→v3 upgrade; parts-list matching for
busbars, enclosures, sockets and lamps; the switch-disconnector switching and
never tripping.
