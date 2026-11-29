# 0037. Panel printout

- **Status:** Accepted
- **Date:** 2026-11-28

## Context

F14 turns the panel picture into a sheet for paper: a PNG, a PDF and the
system print dialog, with a title block and the wire sections written on the
wires. The screen look is dark and has buttons and plug places that mean
nothing on paper.
Design: `docs/superpowers/specs/2026-11-28-f14-panel-printout-design.md`.

## Decision

This refines 0004, 0005, 0013 and 0015.

- The printout comes from a second `EditorScene` in `SceneLook::Print`, built
  from the live project with its own fresh `Simulation`, painted and
  discarded, so the live scene never changes.
- The print look:
  - black text;
  - the enclosure interior `#34373c` is swapped to `#f0f1f3` when the SVG is
    loaded (`printedRenderer`);
  - section labels sit in the current-label slots, dark on white;
  - no load buttons or empty plug places;
  - handles off, as a fresh simulation has them.
- The page:
  - A4 with 15 mm margins, orientation by the larger scale;
  - the title block 80 mm wide, lower right;
  - the PDF via `QPdfWriter` at 300 dpi and the PNG the same page at 200 dpi;
  - printing via `QPrinter` and `QPrintDialog`, preset to A4 and the
    orientation, with the layout following whatever page the dialog leaves.
- `Qt6::PrintSupport` is linked. Our Qt has no CUPS, so on Linux printing is
  print-to-PDF only. Accepted, to keep the binary free of `libcups`.
- Export and Print are not tutorial actions.

## Rejected alternatives

- **Switching the live scene into print mode** — it disturbs the user's panel,
  and a failure leaves state behind.
- **Painting from the model** — duplicates all drawing.
- **Separate print SVG files per enclosure** — duplicated art.
- **Enabling CUPS** — a new shared-library dependency and a CI Qt rebuild.

## Consequences

- A new scene item that draws in theme colours needs a print look.
- A new enclosure SVG must use `#34373c` for its interior, or `printedRenderer`
  must learn the new fill.
- Qt's own Linux print-dialog texts stay English.
- The print-dialog tests are skipped on Windows, where QPrintDialog is native and can't be
  driven; printing to a PDF printer without the dialog is still tested there.
