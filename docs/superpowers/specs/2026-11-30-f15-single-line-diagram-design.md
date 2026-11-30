# F15 — Single-line diagram

Date: 2026-11-30 · Status: draft for the owner

Roadmap item: [F15](../../roadmap.md#f15-single-line-diagram).
ADRs: [0006](../../adr/0006-core-and-app-layering.md),
[0007](../../adr/0007-electrical-model.md),
[0012](../../adr/0012-internationalization.md),
[0013](../../adr/0013-dark-theme-and-svg-art.md),
[0014](../../adr/0014-progressive-disclosure.md),
[0015](../../adr/0015-exports.md),
[0016](../../adr/0016-electrical-reference-data.md),
[0028](../../adr/0028-loads-plugging-cables.md),
[0029](../../adr/0029-live-simulation-state-and-contacts.md),
[0032](../../adr/0032-voltage-relay-surge-burning.md),
[0033](../../adr/0033-tutorial-steps-as-expected-actions.md),
[0034](../../adr/0034-engineering-values.md),
[0036](../../adr/0036-parts-list.md),
[0037](../../adr/0037-panel-printout.md).
Previous feature: [F14 design](2026-11-28-f14-panel-printout-design.md).

## Intent

ADR 0015: a finished design must be usable for a real installation. F13 gives
the parts to buy and F14 the picture to assemble from. F15 gives the
single-line diagram (однолинейная схема), and **its reader is an electrician
who checks the panel before installing it** (owner, 2026-11-30).

So the diagram has to let them check, at a glance:

- that each line's breaker suits its cable (C16 on 2.5 mm², C10 on 1.5 mm²);
- which lines are behind the RCD and the voltage relay;
- each line's load against its breaker;
- the total load against the main breaker and the feed.

The diagram is generated from the wiring the user drew; it is never drawn by
hand (ADR 0015). It must not look right while the wiring under it is wrong,
so it traces **both the phase and the neutral** and says where the neutral
goes somewhere the diagram can't show (owner's choice).

## Goals

### What the diagram shows

The diagram is the **design only**, like the F14 printout: no live currents,
trips, burned appliances, switch positions or relay state. Every contact is
taken as closed for the trace.

Fixed layout (ADR 0015), top to bottom:

1. **The supply**: its voltage (the supply setting, 230 V by default), the feed
   section (the section of the wire from supply L to the first device), and
   the **totals**: installed power and current of the whole panel.
2. **The devices in series** from the supply: in the tutorial panel QF1 → KV1
   → QD1. Each has its graphic symbol in the style of ГОСТ 2.755 / 2.710, its
   designation and its rating text: "QF1 C40 2P", "KV1 63 A", "QD1 40 A 30 mA
   A" (the device's own parameters; no brand or model, those are in the parts
   list).
3. Where the path branches, **one column per outgoing line**. Breakers whose
   tops are joined by jumpers are siblings under the device that feeds the
   jumpers (QF2, QF3 and QF4 side by side under QD1), never a chain.
4. **A table under the line columns**, one column per line:

| Row | Content | Tutorial QF2 · QF3 · QF4 |
|---|---|---|
| Line | the line's breaker designation and rating | QF2 C10 · QF3 C16 · QF4 C16 |
| Purpose | made from the loads (below) | Lamps 1–2 · Sockets 1–2 (TV, air conditioner) · Sockets 3–4 (kettle, microwave) |
| Cable | cores × section in mm² | 3×1.5 · 3×2.5 · 3×2.5 |
| Length | sum of the line's cables, m | 30 · 30 · 30 |
| Power | installed power, W | 20 · 1120 · 3200 |
| Current | calculated, A | 0.09 · 4.87 · 13.9 |

Totals for the tutorial panel: 4340 W, 18.9 A. The totals count the lines
drawn. Currents are written as the canvas's current labels write them (two
decimals below 10 A, one below 100 A).

```
        Supply 230 V · feed 10 mm²
        Total 4340 W · 18.9 A
                 │
               QF1  C40 2P
                 │
               KV1  63 A
                 │
               QD1  40 A 30 mA A
        ┌────────┼────────┐
      QF2 C10  QF3 C16  QF4 C16
        │        │        │
  ┌──────────┬──────────┬──────────┐
  │Lamps 1–2 │Sockets   │Sockets   │ purpose
  │          │1–2 (TV…) │3–4 (…)   │
  │3×1.5     │3×2.5     │3×2.5     │ cable
  │30 m      │30 m      │30 m      │ length
  │20 W      │1120 W    │3200 W    │ power
  │0.09 A    │4.87 A    │13.9 A    │ current
  └──────────┴──────────┴──────────┘
```

Rules for the table:

- **Purpose** is made from the line's wired loads by their captions and
  numbers ("Lamps 1–2", "Socket 1", "Cooktop 1", "Lamp 1, Socket 3"), with the
  appliances plugged into its sockets in brackets. Nothing is typed by the
  user, and the project file doesn't change (owner, 2026-11-30).
- **Power** is everything installed on the line: the wired loads' power plus
  the power of every appliance plugged into its sockets, whether switched on
  or not. A socket itself adds nothing. No demand factor.
- **Current** is calculated from the loads' power and cos φ at the supply
  voltage, not taken from the simulation.
- **Cable** is cores × section (ADR 0028's cable rule gives the cores; a
  cable whose PE is missing reads 2×2.5, which is how a missing PE shows on the
  diagram). An aluminium cable gets "Al" after the section, as on the F14
  printout. A line whose cables differ in cores, section or material lists
  each distinct cable. A cable whose own wires differ in section is written
  wire by wire, so an undersized L isn't hidden behind a "3×".
- **Length** is the sum of the lengths of the line's cables: the tutorial
  lamp chain is 15 m to Lamp 1 plus 15 m on to Lamp 2.
- A breaker with a feed and nothing on its output is a **"Spare"** column
  (Резерв), with only its Line cell filled.
- A load wired straight to a device that isn't the last one in its path (a
  socket on QD1's output, with no breaker of its own) is still a line under
  that device, with an empty Line cell.

### Phase and neutral, and the warnings

The trace follows L from the supply to every device and load, and the N of
every line back to the supply.

- A line is drawn under the devices its **L** passes through.
- **A line's N must pass through the same RCDs, RCBOs and two-pole breakers as
  its L, no more and no fewer.** Both directions are mistakes:
  - N skips one that L goes through: "Sockets 1–2: N bypasses QD1";
  - N goes through one that L doesn't: "Lamps 1–2: N goes through QD1". This
    is lighting fed outside the RCD with its N on the RCD's N bar, which trips
    QD1 whenever the lamps are on (ADR 0016 plans it as an engineer example,
    and the enclosure has one N bar).
  
  Lines behind two RCDs that share one N bar trip both rules. Each line gets
  one warning naming all its mismatches, and the line is marked.
- **The voltage relay's N only powers it**, so N wired around KV1 is not
  flagged. A relay with no N at all is not flagged either: the simulation
  shows it never switching on.
- **PE is not traced.** A line with no PE shows as a 2-core cable.
- Other warnings (ADR 0015):
  - **a loop**: two paths from the supply to one device or load, such as the
    tutorial's wire that bypasses KV1;
  - **a load fed from two lines**;
  - **no feed**: a device or a wired load that L doesn't reach from the
    supply;
  - **no N**: a line whose loads have no N path back to the supply;
  - **L joined to N**: a wire or a bar joins the phase to the neutral with no
    load between, such as a breaker's output wired to the N bar (ADR 0007's
    "phase wired to neutral"). The warning names where; the lines behind that
    point are drawn but not checked for N, since their L and N are one
    conductor;
  - **L and N swapped** on a wired load: the breaker's wire on the load's N
    terminal and the N wire on its L. The load still counts as fed, as the
    simulation sees it, and stays in its line.
- The traceable part is always drawn. Each problem is listed in **a warning
  above the diagram**, in the tab and on the exported page, and the line or
  device it concerns gets a warning mark in the drawing.
- The diagram doesn't judge the design: no warning for a breaker larger than
  its cable can carry or a line loaded past its breaker. The electrician reads
  the numbers. The product design leaves out static design-rule warnings.

### In the app

- **View → Single-line diagram** opens a **Diagram** tab in the bottom dock,
  beside Results and Parts list (owner's choice, 2026-11-30). As the Parts list
  dock: closed at launch, part of the basic UI (no engineering details needed),
  open state not remembered.
- It **follows every edit** and the language, and is scaled to fit the tab.
  The Diagram dock can be dragged out of the window and enlarged (the existing
  docks can only be moved, not floated).
- On screen it is drawn in the theme's colours, so it reads on the dark theme;
  on paper it is black on white.
- Two buttons on the tab: **Export PDF…** and **Export PNG…**, as on the parts
  list.

### Export

- **One A4 page**, black on white whatever the theme, portrait or landscape by
  the diagram's shape, 15 mm margins and the title block as the F14 printout
  (project name, date, the units note). The warnings print above the diagram.
- PDF at 300 dpi and PNG at 200 dpi, as F14.
- The save dialog starts in the last used folder with a suggested name
  "<project name> - diagram" (translated); a missing suffix is added; a failed
  write shows the error box, as the parts list exports.
- Exporting doesn't change the project's saved state or the live panel.

### Tutorial

- **No tutorial step** (owner, 2026-11-30). Opening the tab and exporting are
  viewing, so the tutorial lets them through and the step doesn't change
  (ADR 0033).

### Unchanged

The project file format, the simulation, the panel canvas, the parts list,
the printout, the tutorial steps.

## Non-goals

- Typed line names, rooms or any new project data.
- Design-rule warnings (breaker vs cable, overloaded lines).
- PE tracing beyond the cable's cores.
- Live values on the diagram, or clicking the diagram to select on the canvas.
- Printing from the tab (the PDF prints from any viewer), several pages,
  paper sizes other than A4.
- Brands and models on the diagram.
- The stairwell (upstream) breaker on the diagram: it isn't part of the panel
  being installed.
- Demand factors (Кс) and calculated power (Рр).
- Strict ГОСТ 21.613 frames and stamps (ADR 0015).
- Three-phase diagrams (F17 extends this).

## Anti-goals

- A diagram that looks correct while the wiring under it is wrong: a missing
  line, a wrong section, a neutral that skips the RCD with no warning.
- A diagram that shows a moment of the simulation as the design.
- A warning that's on screen but missing from the exported page.
- Unreadable text on A4 for the tutorial panel.

## Constraints

- Core and app layering (ADR 0006): the trace (tree, lines, sums, warnings)
  is data in `panelcore` with unit tests; the drawing and the texts are in the
  app, as for the parts list and results (ADR 0035, 0036).
- The trace uses the same connectivity as the simulation (ADR 0029): wires,
  every bar as one conductor, device contacts taken as closed, a relay's
  `links` always joined, a socket's appliances on its L and N.
- Exports through `QPdfWriter` and `QImage`, reusing F14's page layout and
  title block (ADR 0037).
- Texts in ru/kk/en; the translation check must pass (ADR 0012, 0022).
- Red/green TDD; an offscreen GUI scenario test with screenshots; the full
  suite and the quality gates (ADR 0018).
- New decisions get an ADR (next number 0038); the roadmap is updated,
  including its F15 scenario, which predates KV1 (the tutorial panel has been
  QF1 → KV1 → QD1 → QF2–QF4 since F10a).

## Approaches considered

The owner left the how to the builder (CLAUDE.md); the builder picked A. The
trace is new core code in every case.

- **A. One drawing routine — chosen.** The app lays the diagram out in
  millimetres and paints it with one routine, used by the tab (theme colours)
  and by the PDF and PNG export (black on white), with F14's A4 layout and
  title block. Least code; nothing on the tab is interactive.
- **B. Scene items, like the panel editor.** Zoom and selection for free,
  but there is nothing to select, it needs more classes, and a print look as
  F14's did.
- **C. Generate SVG and render it.** Text measurement for the layout and
  translated text make it awkward. Rejected.

## Decided by the owner

- The reader is an electrician checking the panel before installing it,
  2026-11-30.
- The trace follows both the phase and the neutral, and N bypassing an RCD is
  a warning (option 2 of 2), 2026-11-30.
- A tab in the bottom dock beside Results and Parts list (option A of 3),
  2026-11-30.
- No tutorial step (option 1 of 2), 2026-11-30.
- Played back and not objected to, 2026-11-30: design only, no live state;
  power includes plugged appliances; current calculated, not simulated; line
  purpose made from the loads, no typed names and no file change; cables as
  cores × section, a missing PE showing as 2×; totals at the top; the diagram
  doesn't judge; the relay's N not checked; PE not traced; the tab closed at
  launch, basic UI, follows edits, scaled to fit; Export PDF… and Export PNG…
  buttons; one A4 page with the F14 title block; warnings on the page too;
  "Spare" lines; line length as the sum of its cables; no demand factor;
  current at the supply voltage.

## Builder's calls (for the owner to check)

1. Approach A.
2. On screen the diagram uses the theme's colours; the page is black on
   white.
3. Device labels carry designation and the device's own parameters, no brand
   or model.
4. A line's power counts every plugged appliance, on or off, as installed
   power.
5. A load on a device's output with no breaker of its own is a line under
   that device with an empty Line cell.
6. Warnings name the line by its purpose text and the device by its
   designation.
7. The stairwell breaker is left out of the diagram.
8. The suggested export name is "<project name> - diagram", translated.
9. The neutral rule runs both ways: N going through an RCD that L doesn't is
   flagged as well as N skipping one, so lighting outside the RCD on a shared
   N bar is caught. One warning per line.
10. Two more warnings: L joined to N (the lines behind it drawn but not
    checked for N), and L and N swapped on a wired load (still counted as
    fed).
11. The totals count only the lines drawn; currents use the canvas's current
    format ("4.87 A").
12. A cable whose wires differ in section is written wire by wire.
13. Only the Diagram dock can float; Results and Parts list stay as they are.

## Left to the builder

The trace's data structures and algorithm (within the connectivity rule
above) and how a loop is told from a jumper chain; the exact symbols and their
sizes in the ГОСТ style for a breaker, a two-pole breaker, an RCD, an RCBO and
the voltage relay; the layout's spacing, fonts and how wide line columns get;
the purpose text's exact wording, ranges and how long text wraps in a column;
the warning texts and mark; how the current sums loads with different cos φ;
the empty diagram (no devices or no feed); the new ADR; the roadmap update.

## Scenario test

The roadmap's scenario, made concrete for the tutorial panel with KV1:

1. Tutorial fixture with KV1 and its loads (TV, air conditioner, kettle,
   microwave plugged in). View → Single-line diagram: the Diagram tab appears
   beside Results and Parts list. The trace is QF1 → KV1 → QD1 → QF2, QF3,
   QF4; the lines and totals are as in the table above; no warnings.
   Screenshot.
2. Rewire Socket 1's N by real clicks from the N bar to QD1's N in (before
   the RCD): the warning "Sockets 1–2: N bypasses QD1" appears and the QF3
   line is marked. Screenshot.
3. Undo; add the tutorial's KV1 bypass wire (QF1:2 → QD1:1): a loop warning
   appears. Undo.
4. Delete the wire QF4 → Socket 3: QF4 becomes Spare and Sockets 3–4 get a
   no-feed warning. Undo.
5. Export PDF… and Export PNG… by the dialogs (answered by the test): both
   files exist, the PDF page is A4, the PNG is 1654 × 2339 or 2339 × 1654 with
   a white corner; the live panel is unchanged. The PNG is opened and
   inspected.
6. Russian and Kazakh: screenshots of the tab and an exported PNG each, with
   the decimal comma.
7. During the tutorial the tab opens and exports work, and the step doesn't
   change.
8. File → New: the diagram shows only the supply.

Core unit tests cover: the tutorial panel's trace; jumpered breakers as
siblings; a feed into a device's bottom terminals; a loop; a load fed from
two lines; a device and a load with no feed; N bypassing an RCD, an RCBO and
a two-pole breaker; a line outside the RCD with its N through it; two RCDs
sharing an N bar (one warning per line); N around the relay not flagged; a
line with no N; L joined to N; a load with L and N swapped; a missing PE as
2 cores; a cable with mixed sections; a Spare breaker; a load
straight on an RCD's output; power with plugged appliances on and off;
current with cos φ below 1; aluminium cables; a line with mixed cables.
