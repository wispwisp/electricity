# 0036. Parts list

- **Status:** Accepted
- **Date:** 2026-11-28

## Context

F13 turns the design into a list of what to buy: the enclosure, the devices
with their ratings, the lamps and sockets, and the lengths of cable and wire,
with the models and article numbers of one brand, saved as PDF or CSV for the
shop or the electrician. It must stay out of the way of the basic flow.
Design: `docs/superpowers/specs/2026-11-28-f13-parts-list-design.md`.

## Decision

This refines 0009, 0015, 0023 and 0033.

- The rows are core data, `partsList()` in `panelcore`; the text of a row is
  made in the app, as for all runtime text (0033, 0035).
- One brand for the whole list, kept as an app setting, not in the file. A
  product matches a device when brand, type and poles are equal and every key
  of the product's parameters has an equal value in the device's parameters.
  The first match in catalog order wins. A device with no match gets an empty
  cell; a model is never borrowed from another brand.
- Devices with equal type, poles and parameters share a row. Overrides such as
  the time constant and the relay limits don't split it.
- Cables follow 0028's cable rule: a cable is one row per cores, section and
  material, its length the sum of its cables'. A cable whose wires differ in
  section or material counts as wires. Wires with no load end are rows by
  section, conductor and material.
- Loads join the list by the optional catalog key `partsList`, set on the lamp
  and the socket. Appliances, the wired cooktop included, are left out, but
  their cables count. The catalog keeps `schemaVersion` 1.
- CSV uses `;` and the language's decimal separator, because Russian- and
  Kazakh-locale Excel splits columns on `;`. It has a BOM, per 0015.
- The PDF is a `QTextDocument` printed to `QPdfWriter`, with no PrintSupport.
- The dock is part of the basic UI, tabbed with Results, and its open state
  isn't saved.
- `OpenPartsList` is a tutorial action the app ticks off.

## Rejected alternatives

- **A brand per device** — a field in the basic flow and a change to the file.
- **Listing every brand's product** — catalog-like cells instead of a list to
  buy from.
- **A hand-painted PDF** — page breaks and table layout by hand.
- **Comma-separated CSV** — Russian- and Kazakh-locale Excel would put a row in
  one column.
- **A list of load-type ids in code** — the catalog already describes its loads.

## Consequences

- A new load type that is bought with the installation sets `partsList` in the
  catalog; nothing else changes.
- A product with a parameter the device lacks never matches, so a catalog
  product with a new key needs the device type to carry that key.
