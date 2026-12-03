# Windows CI build: shadowing warnings

Date: 2026-12-03 · Status: approved by the owner (2026-12-03)

ADRs: [0003](../../adr/0003-toolchain.md),
[0018](../../adr/0018-testing-and-quality-gates.md),
[0019](../../adr/0019-build-ci-distribution.md).

## Intent

The Windows job on GitHub has failed since the F06 push (2026-11-22). Make it
build again, and make the Linux build catch this kind of error from now on.

## What was found

- `src/app/palettewidget.cpp:288`: a local `data` (added in F05) hides the
  private member `QWidget::data`. MSVC reports C4458 and `/WX` makes it an error.
- GCC 13 with `-Wshadow` reports that line and five more: `mainwindow.cpp:587`,
  `tst_gate.cpp:62`, `tst_threephase.cpp:493`, `tst_diagram.cpp:1396`,
  `tst_relaying.cpp:649`. MSVC accepted `mainwindow.cpp` in the owner's log and
  never reached the tests.
- Clang 18 with `-Wshadow` also reports `tst_tutorial.cpp:292`, but not line 288.
- Five tests start with `QSKIP` under `#ifdef Q_OS_WIN`, followed by code that
  can then never run. MSVC will probably report C4702 there. Not confirmed.

## Goals

- `-Wshadow` is on for GCC and Clang, and the whole project builds with it.
- C4702 is off on MSVC for the targets in `tests/` only.
- ADR 0041 records both.

## Non-goals

- No change in behaviour, and no test checks anything different.
- No guesses at Windows test failures nobody has seen. They are fixed from a CI
  log if they show up.

## Approaches

1. **`-Wshadow` on Linux plus renames (picked).** The same mistake fails here
   first. Costs six renames and one deleted line.
2. **Fix line 288 only.** Smallest fix, but the next push would probably fail on
   the tests.
3. **`/wd4458` on MSVC.** Smallest change overall, but hides real shadowing bugs.

## Limits

There is no MSVC in the container. Only the owner's push proves the Windows
build. The Windows tests have not run since the F02 push and may fail for other
reasons.
