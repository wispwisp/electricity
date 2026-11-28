# F13 — Parts list

Date: 2026-11-28 · Status: draft for the owner

Roadmap item: [F13](../../roadmap.md#f13-parts-list).
ADRs: [0006](../../adr/0006-core-and-app-layering.md),
[0009](../../adr/0009-component-catalog.md),
[0012](../../adr/0012-internationalization.md),
[0015](../../adr/0015-exports.md),
[0023](../../adr/0023-catalog-schema.md),
[0024](../../adr/0024-placed-devices-and-designations.md),
[0027](../../adr/0027-wires-roles-colours-routes.md),
[0028](../../adr/0028-loads-plugging-cables.md),
[0031](../../adr/0031-project-files.md),
[0033](../../adr/0033-tutorial-steps-as-expected-actions.md),
[0034](../../adr/0034-engineering-values.md).
Previous feature: [F12b design](2026-11-27-f12b-reading-results-design.md).

## Intent

The product exists so that people can "get a parts list" and "create a design
for a future real installation" (product design). A finished panel has to
turn into what to buy for a real installation: what a regular user takes to a
shop or hands to an electrician. ADR 0015 fixed the outline: rows generated
from the model, grouped by identical items, wire totals, the enclosure, PDF
and CSV, no prices.

Today nothing links a placed device to a real product. The catalog carries
139 verified products (IEK, EKF, Chint, ABB, Schneider Electric,
Welrok, DigiTOP), but a placed device stores only its type, poles and
parameters, and nothing reads the products. F13 makes them useful: the user
picks **one brand for the whole list** and every row shows that brand's model
and article number.

## Goals

### The Parts list panel

- Opened from **View → Parts list** (a checkable item, as View → Results).
  It is part of the basic UI: shown whether or not "Show engineering
  details" is on.
- A dock along the bottom of the window titled **Parts list**. When the
  Results dock is also shown, the two share the bottom area as tabs.
- Closable with its ✕. Not open at launch.
- **Updates live** as the design changes (every project change).
- Top row: a **Brand** selector, **Save as PDF…** and **Save as CSV…**.

```
Parts list          Brand: [ EKF          ▾ ]        [Save as PDF…] [Save as CSV…]
───────────────────────────────────────────────────────────────────────────────
Item                            Designation  Modules  Qty    Model · article
Enclosure 12 modules, N/PE bars      —          12    1      —
Breaker 2P C40                  QF1           2       1      ВА 47-63N 2P C40 · M634240C
Voltage relay 63 A              KV1           2       1      MRVA 63A · …
RCD 2P 40 A 30 mA, type A       QD1           2       1      ВД-100N 2P 40A 30mA тип A · E1026MA4030
Breaker 1P C10                  QF2           1       1      ВА 47-63N 1P C10 · M634110C
Breaker 1P C16                  QF3, QF4      1       2      ВА 47-63N 1P C16 · M634116C
Double socket                        —           —    4
Ceiling lamp, LED 10 W               —           —    2
Cable 3×1.5 mm²                                       30 m
Cable 3×2.5 mm²                                       60 m
Wire 10 mm², brown                                    0.3 m
Wire 10 mm², blue                                     0.3 m
…
```

(Tutorial panel; panel-wire lengths illustrative.)

### Brand (owner chose 1: one brand for the whole list)

- The selector lists **"Any brand"** first, then every brand that has
  products in the catalog, alphabetically.
- **"Any brand" is the default**, so the app doesn't push a brand: rows show
  only the generic description.
- The choice is **remembered by the app** (settings), not stored in the
  project file. No file format change. A remembered brand that is no longer
  in the catalog falls back to "Any brand".
- A device row shows the chosen brand's product whose type, poles and every
  product parameter equal the device's (`curve`, `ratedCurrent`,
  `residualCurrent`, `rcdType`). Engineering overrides (time constant, relay
  limits, F12) don't affect matching or grouping.
- **No product of that brand → the row keeps its generic description and the
  model cell is empty.** The list never borrows another brand. (Chint and EKF
  cover the whole tutorial panel; IEK and ABB have no voltage relay; Welrok
  and DigiTOP make only relays.)

### Rows, in this order

1. **Enclosure:** one row, its module count, "with N and PE bars" (the bars
   are pre-fitted, ADR 0007, so they are not rows of their own). Always
   generic: the catalog has no branded enclosures (see Non-goals).
2. **Devices:** identical devices (same type, poles and parameters) share one
   row with their quantity and all their designations ("QF3, QF4"); rows in
   panel order of their first device. Module width per item.
3. **Sockets and ceiling lamps:** counted, generic; lamps grouped by power.
4. **Cables:** wires to loads, by the cable rule of ADR 0028 (the wires whose
   ends lie on the same two sides, one side a load). A cable is one row item
   "Cable <cores>×<section> mm²" (aluminium marked), its length counted once;
   totals per cores, section and material.
5. **Panel wires:** every other wire, totals per section, colour (conductor:
   L brown, N blue, PE yellow-green, ADR 0027) and material.

- **Lengths are exact sums** (one decimal), with no margin added.
- **Left out:** the supply block, the hidden stairwell breaker, and plug-in
  and wired **appliances** (kettle, TV, cooktop…): they are not part of the
  installation's purchase. A cooktop's cable *is* counted.

### Exports

- **CSV:** the same columns and rows as the table, UTF-8 with BOM (ADR
  0015). Written in the current interface language.
- **PDF:** A4, black on white whatever the theme, with a title ("Parts
  list"), the project name (file name, or "Untitled"), the date, the brand,
  and the table; long lists continue on the next page. Written in the
  current interface language.
- System save dialog, starting in the last used folder (ADR 0031), with a
  suggested name from the project name. Exporting doesn't change the
  project's saved/unsaved state. A failed write shows a message.

### Tutorial

- A new step **before the final Save**, already planned by F11: the text
  explains the parts list in plain words (what to buy, the brand selector,
  saving it) and the step completes when the learner opens the parts list.
  Its target is ringed as the Save step's is. The tutorial goes from 18 to 19
  steps; the F11 walkthrough test walks the new step.

### Unchanged

- The project file format (no version change).
- The Results dock, the status bar, the simulation.

## Non-goals

- Prices, shops, ordering (product non-goal).
- A brand per device; editing rows by hand; adding items that aren't in the
  design.
- Branded enclosures, sockets or lamps: researching verified products is
  catalog work (F16, Catalog extension).
- A reserve margin on wire and cable lengths.
- Sorting or filtering the table; printing (F14 adds the print dialog);
  `.xlsx` (ADR 0015).
- Editable designations (ADR 0015 "editable in engineer mode" stays for
  later).

## Anti-goals

- A parts list that tells someone to buy the wrong thing: a model whose
  rating, poles, curve or residual current differ from the device's, or a
  model from a brand other than the one chosen.
- A list that disagrees with the design on screen (stale after an edit).
- Anything that makes the basic flow harder: the parts list must read
  without engineering knowledge.

## Constraints

- Core and app layering (ADR 0006): rows, grouping, matching and cable
  rules come from `panelcore` as data (kinds, ids, parameters, quantities,
  lengths, the matched product). The app turns them into translated text, as
  it does for all runtime text (ADR 0033, 0035), shows them and writes the
  PDF; core turns that text table into the CSV bytes (BOM, separator,
  quoting).
- No new Qt module: `QPdfWriter` and `QTextDocument` are in Qt Gui, already
  linked (the static Qt has the `pdf` feature).
- Texts in ru/kk/en; the translation check must pass (ADR 0012, 0022).
- Red/green TDD; an offscreen GUI scenario test with screenshots; the full
  suite and the quality gates (ADR 0018).
- New decisions get an ADR (next number 0036); roadmap updated.

## Approaches considered

How it is built (the owner left the how to the builder):

- **A. Core rows, dock table, PDF from a `QTextDocument` — chosen.** A core
  function builds the rows from the project, the catalog and the brand as
  data; the app makes the text, and core writes the CSV from it. The app shows the rows in a dock and lays the same
  rows out as a table in a `QTextDocument` printed to `QPdfWriter`, which
  gives page breaks, Cyrillic and the embedded DejaVu font for free. Every
  rule is covered by fast core tests.
- **B. The same with a hand-painted PDF (`QPainter`).** Pixel control and
  possible sharing with F14/F15, but much more code for a plain table, and
  the sharing is a guess today.
- **C. Render the on-screen table into the PDF.** Dropped: it carries the
  dark theme and splits rows badly across pages.

## Decided by the owner

- One brand for the whole list (option 1 of 3), 2026-11-28.
- Played back and confirmed ("Looks right, go ahead", 2026-11-28): "Any
  brand" first and default; the choice remembered by the app, not the file;
  an empty model cell when the brand lacks the part, never another brand;
  identical devices grouped with all designations; sockets and lamps counted,
  appliances left out; load lines as cable counted once, panel wires per
  section and colour, exact lengths without margin; the enclosure generic,
  branded enclosures left to F16; a bottom panel opened from the menu that
  updates as you edit; PDF and CSV in the interface language, the PDF with
  title, project name and date; a tutorial step before the final Save.

## Builder's calls (for the owner to check)

1. Approach A.
2. The panel opens from **View → Parts list**, shares the bottom area with
   Results as tabs, isn't open at launch, and its open/closed state isn't
   remembered.
3. **CSV uses a semicolon separator** and the interface language's decimal
   separator (comma for ru/kk), because Excel with Russian or Kazakh regional
   settings splits columns on semicolons and reads "0,3" as a number; a
   comma-separated file opens there as one column.
4. With "Any brand", the PDF and CSV leave out the model and article columns;
   the on-screen table keeps them, empty.
5. A cable whose wires differ in section or material is counted as separate
   panel-style wires by colour, since no such cable is sold.
6. Lamps grouped by power ("Ceiling lamp, LED 10 W"); a socket has no power.
7. When a brand has several matching products, the first in catalog order.
8. The PDF date is the export date; the project name is the file name
   without extension.
9. The supply's feed wires (supply → QF1, supply PE → PE bar) are panel
   wires: "every other wire".
10. A cable of any number of cores reads "Cable n×s"; its length is its first
    wire's, as `Project::newWireLength` takes it (only a hand-edited file
    gives one cable different lengths).
11. Quantity and unit are separate columns ("4" · "pcs", "30" · "m") on
    screen, in the CSV and in the PDF, so a spreadsheet reads the quantity
    as a number.

## Left to the builder

Exact wording of item descriptions and column headers and their
translations; column widths; how designations are joined; the tutorial
step's wording and what exactly is ringed (a button on the tutorial panel, as
for Save, or the menu); how the tutorial observes the opening (ADR 0033
lets viewing through the gate without asking); the PDF's fonts, margins and
table styling; the suggested export file names; the new ADR; the roadmap
update.

## Scenario test

The roadmap's scenario, made concrete:

1. Tutorial fixture (with KV1). View → Parts list: the dock appears with
   "Any brand"; assert the rows: enclosure 12 modules; QF1 2P C40; KV1 63 A;
   QD1 40 A 30 mA type A; QF2 C10; QF3, QF4 C16 ×2; 4 double sockets;
   2 ceiling lamps; cable 3×1.5 mm² 30 m; cable 3×2.5 mm² 60 m; panel-wire
   totals per section and colour equal to the sums of the fixture's wire
   lengths. Screenshot.
2. Pick EKF: every device row shows its EKF model and article. Screenshot.
3. Pick IEK: KV1's model cell is empty, the others show IEK models.
4. Change the design (delete QF4's socket line, or add a breaker): the table
   follows without reopening.
5. Save as CSV and Save as PDF to a temp folder (dialogs answered by the
   test): both files exist; the CSV starts with the UTF-8 BOM, uses `;`, and
   holds the expected rows; the PDF is non-empty and its page is A4.
6. The brand survives a window restart (settings).
7. Russian and Kazakh screenshots of the panel.

Core unit tests cover: grouping and designations; matching per brand with
each parameter (curve, rating, residual current, RCD type, poles), a missing
product, several matches; overrides ignored; sockets, lamps by power,
appliances left out; cables vs panel wires, a cable counted once, two-core
cables, a mixed-section cable, aluminium; exact length sums; the CSV text
(BOM, separator, quoting, decimal separator).

The F11 tutorial walkthrough test gains the parts-list step before Save.
