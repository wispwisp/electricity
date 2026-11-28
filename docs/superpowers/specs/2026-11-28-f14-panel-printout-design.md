# F14 — Panel printout

Date: 2026-11-28 · Status: draft for the owner

Roadmap item: [F14](../../roadmap.md#f14-panel-printout).
ADRs: [0004](../../adr/0004-dependencies.md),
[0005](../../adr/0005-ui-qt-widgets-graphics-view.md),
[0006](../../adr/0006-core-and-app-layering.md),
[0012](../../adr/0012-internationalization.md),
[0013](../../adr/0013-dark-theme-and-svg-art.md),
[0015](../../adr/0015-exports.md),
[0019](../../adr/0019-build-ci-distribution.md),
[0027](../../adr/0027-wires-roles-colours-routes.md),
[0029](../../adr/0029-live-simulation-state-and-contacts.md),
[0031](../../adr/0031-project-files.md),
[0033](../../adr/0033-tutorial-steps-as-expected-actions.md),
[0036](../../adr/0036-parts-list.md).
Previous feature: [F13 design](2026-11-28-f13-parts-list-design.md).

## Intent

ADR 0015: a finished design must be usable for a real installation, which
means buying the parts (F13) and handing the design to an electrician. F14
covers the hand-over. **An electrician assembles the panel from the printout**
(owner, 2026-11-28).

So the page has to let them:

- put the devices on the rail in the right order, with their designations and
  ratings;
- run every wire from terminal to terminal in the right colour and **section**;
- run the lines out to the lamps and sockets.

The canvas already shows all of this except the section. On screen a section
only shows as wire thickness (ADR 0027), and nobody can read 1.5 vs 2.5 mm²
off paper. The printout writes **the section on each wire** (owner's choice).

## Goals

### What's on the page

The picture is the panel as drawn on the canvas: the supply block with its
L/N/PE letters and caption, the enclosure with its devices, designations
(QF1, KV1…), rating labels, the N and PE bars, every wire with its colour,
and the loads with their captions (Lamp 1, Socket 2), including appliances
plugged into sockets and wired ones (cooktop).

On top of the canvas picture:

- **A section label on every wire**: the section in mm² as a number ("10",
  "2.5", written with the interface language's decimal separator, so "2,5" in
  Russian and Kazakh). The labels sit where the wire current labels go today,
  using the same placement, which already keeps labels from overlapping each
  other and the devices. The wires of a cable to a load get one label each,
  like any wire.
- **A title block** in the lower-right corner of the page: the project name,
  the date, and a note that wire sections are in mm².

Left out, because it's simulation state or editing UI rather than design:

- current labels on wires and devices;
- lamp glow, burned appliances, overheating wire colours, tripped handles and
  the trip marks, the relay's voltage reading (its display is drawn dark);
- the selection, the terminal highlight, the wire-tool preview, the tutorial
  rings.

Every handle is drawn in the **off** position: the electrician assembles
the panel switched off, and this matches a freshly opened panel's default.

### Page

- **One A4 page**, black text on a white page whatever the theme (as the
  F13 PDF). Device and load pictures keep their colours. Wire colours (brown,
  blue, yellow-green) stay.
- **The enclosure prints with a light inside** (owner's choice): the mounting
  plate, dark grey on screen, prints white or very light grey, and the
  designations above the devices print black instead of the on-screen light
  grey. Rails and bars stay grey. The wires inside the enclosure, where most
  of the terminal-to-terminal wiring runs, then stand out on any printer,
  black-and-white included, with far less ink. The enclosure's outer shell
  stays as it is.
- The page is **portrait or landscape, whichever lets the picture print
  larger**. The picture is scaled to fit the printable area beside the title
  block. A large enclosure (36 modules, 3 rows) prints smaller but still on
  one page.
- Margins as the F13 PDF (15 mm).

```
┌──────────────────────────────────────────┐
│            [Supply L N PE]               │
│   ┌──────────────────────────────────┐   │
│   │ QF1   KV1   QD1   QF2 QF3 QF4    │   │
│   │ [C40] [63A] [40A] [C10][C16][C16]│   │
│   │   wires ── 10 ──   ── 2.5 ──     │   │
│   │        [N bar]  [PE bar]         │   │
│   └──────────────────────────────────┘   │
│   Lamp 1  Lamp 2  Socket 1 … Socket 4    │
│                    ┌───────────────────┐ │
│                    │ My flat           │ │
│                    │ 28.11.2026        │ │
│                    │ Sections in mm²   │ │
│                    └───────────────────┘ │
└──────────────────────────────────────────┘
```

### Commands

- **File → Export panel picture…** opens the system save dialog with two
  types, **PDF** (default) and **PNG**. It starts in the last used folder (ADR
  0031) with a suggested name from the project name. The chosen type decides
  the format; a missing suffix is added as for the parts list exports.
- **File → Print…** (Ctrl+P, the platform's standard Print shortcut) opens the
  print dialog and prints the same page.
- **PNG** is the same page as an image, white background.
- Exporting or printing **never changes the canvas**: the selection, the
  currents, the handles, trips and burns on screen stay as they were.
- It doesn't change the project's saved/unsaved state.
- A failed write shows a message, as the parts list exports do.
- Both commands work during the tutorial: they don't change the design (ADR
  0033 lets viewing through without asking). No tutorial step is added.

### Printing on Linux

Our static Qt is built without CUPS (`-no-feature-cups`), so on Linux the
print dialog can only print to a PDF file and sees no printers. On Windows it
prints to real printers. **We keep it that way**: enabling CUPS would give
the Linux binary a dynamic dependency on `libcups` and change the Qt build in
CI (ADR 0019, 0020, 0021). A Linux user prints the exported PDF from any
viewer.

### Unchanged

- The project file format, the canvas on screen, the simulation, the parts
  list (it gets no Print button; owner, 2026-11-28).

## Non-goals

- A connection table or numbered wires (owner chose section labels instead).
- Wire lengths on the picture (they're in the parts list).
- Section labels on the screen canvas.
- Several pages, tiling, or other paper sizes from the export (the print
  dialog may still offer other paper; the page is laid out for what it
  chooses, see Left to the builder).
- Print preview, printing the parts list or the diagram (F15 brings its own
  exports).
- Frames and stamps per ГОСТ 21.613 (ADR 0015).
- A tutorial step.

## Anti-goals

- A printout that disagrees with the design: a missing wire, a wrong section,
  a device in the wrong slot.
- A printout that shows a moment of the simulation (a tripped breaker, a lamp
  glowing) as if it were the design.
- Exporting that disturbs the user's live panel.
- White text on white paper, or labels too small to read on A4 for the
  tutorial panel.

## Constraints

- Core and app layering (ADR 0006): this is drawing, so it lives in the app.
  Nothing in `panelcore` is expected to change.
- `Qt6::PrintSupport` is linked for `QPrinter` and `QPrintDialog`. It's
  already built in our static Qt and listed in ADR 0004. Without CUPS it adds
  no Linux shared library. On Windows it adds system DLLs only
  (`check_windows_deps.ps1` accepts any System32 DLL).
- PDF through `QPdfWriter` and printing through `QPrinter`, with the same
  painting code (ADR 0015).
- Texts in ru/kk/en; the translation check must pass (ADR 0012, 0022).
- Red/green TDD; an offscreen GUI scenario test with screenshots; the full
  suite and the quality gates (ADR 0018).
- New decisions get an ADR (next number 0037); roadmap updated.

## Approaches considered

The owner left the how to the builder and agreed with the pick ("go with A").

- **A. A separate print copy of the panel — chosen.** At export time the app
  builds a second, hidden `EditorScene` from the same project, in a print
  mode: its own fresh `Simulation` (so nothing is on, tripped or burned),
  black text, section labels in the current-label slots, no editing UI. It is
  rendered with `QGraphicsScene::render` onto the page (PDF writer, printer
  or image) and then discarded. The live canvas is never touched.
- **B. Switch the live canvas into print mode for a moment.** The same drawing
  code with less plumbing, but it changes the panel the user is looking at,
  and a failure midway can leave the simulation or the selection wrong.
- **C. Draw the printout separately from the model.** Duplicates all device,
  wire and load drawing in a second place that drifts out of step. Rejected.

## Decided by the owner

- The reader is an electrician assembling the panel from the page,
  2026-11-28.
- Sections written on each wire (option 1 of 3: not a connection table, not
  the picture alone), 2026-11-28.
- Approach A; Print covers the panel picture only, not the parts list
  ("go with A, panel only"), 2026-11-28.
- The enclosure prints with a light inside rather than the on-screen dark
  grey (option 1 of 2), 2026-11-28.
- Not objected to when proposed, 2026-11-28: the design only, without live
  state; black on white whatever the theme; one A4 page, picture scaled to
  fit, orientation by shape, title block with project name and date; PNG as
  the same page; File → Export panel picture… and File → Print… (Ctrl+P); on
  Linux printing stays save-to-PDF, no CUPS dependency.

## Builder's calls (for the owner to check)

1. Handles drawn off, the relay display dark, appliances not burned: what a
   fresh `Simulation` gives, and what the electrician sees while assembling.
2. Plug-in appliances stay on the picture: they show what each socket is for,
   though the parts list leaves them out.
3. A load's on/off button is editing UI and is left out of the picture.
4. Section labels are numbers without a unit; the title block says
   "Sections in mm²". Decimal separator from the interface language. An
   aluminium wire (ADR 0034) is labelled with "Al" after the number ("2.5 Al",
   the chemical symbol, the same in every language), so the page agrees with
   the design and the parts list; the title block then adds "Al: aluminium"
   (translated). Copper wires carry no mark.
5. Section labels print as dark text on a white chip with a thin dark edge,
   instead of the on-screen current chip's light text on dark, to save ink and
   read well on black-and-white printers.
6. One menu item for both formats, PDF the default type; the suggested name
   is "<project name> - panel" (translated), the project name being the file
   name without extension, or "Untitled".
7. The PNG is rendered at 200 dpi: 1654 × 2339 pixels in portrait, 2339 ×
   1654 in landscape.
8. The title block holds the project name, the export date (the language's
   short date format) and the units note; no app name, enclosure or author
   fields.
9. Export and Print aren't tutorial actions and aren't filtered by the
   tutorial.

## Left to the builder

The print-mode switch in `EditorScene` and the items (what it turns off and
how); how the enclosure gets its light inside (a print colouring of the
enclosure SVGs or replacing their interior fill when loading them in print
mode), the exact light colour, and checking that rails, bars, the bars'
mounts and the wires' dark edges still read on it; the bounding rectangle of the picture (the panel rectangle plus every
wire route); the title block's exact layout, fonts and wording; how the page
layout follows a paper size or orientation the user picks in the print dialog
(the picture still fits the printable area beside the title block); the
section label's font size and chip styling within call 5; the suggested
names' wording and translations; the new ADR; the roadmap update.

## Scenario test

The roadmap's scenario ("export PNG/PDF of the tutorial fixture, assert files
and image size; open the PNG for inspection"), made concrete:

1. Tutorial fixture with KV1, dark theme. Switch everything on and select
   QF3, so the canvas shows currents, a lit lamp and a selection.
2. File → Export panel picture…, choose PNG, name a temp file (dialog answered
   by the test). The file exists; the image is 1654 × 2339 or 2339 × 1654 (the
   orientation the layout picks for the tutorial panel); a corner pixel is
   white. The canvas still shows currents, the lamp lit and QF3 selected.
   Screenshot of the window, and the PNG itself is opened and inspected:
   sections on the wires (10 on the feed, 2.5 on the socket lines, 1.5 on the
   lighting line), handles off, no current labels, the enclosure's light
   inside with black designations, the title block.
3. Export again as PDF: the file exists, is non-empty, and its page is A4.
4. File → Print…: the print dialog opens; the test points the printer at a
   temp PDF file and accepts. The file exists and is non-empty.
5. Saving to a folder that can't be written shows the error message.
6. Russian and Kazakh: export a PNG in each and inspect the title block text,
   the date and the decimal comma ("2,5").
7. During the tutorial, both commands are allowed and the step doesn't change.

Unit tests (app library, no window) cover: the page layout (orientation picked
by the picture's shape, the picture fits beside the title block, scale), the
section text per language, and the print scene leaving out live state for a
project whose live simulation has everything on, a trip and a burned
appliance.
