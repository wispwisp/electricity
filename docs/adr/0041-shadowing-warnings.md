# 0041. Shadowing warnings on every compiler

- **Status:** Accepted
- **Date:** 2026-12-03

## Context

[0003](0003-toolchain.md) sets the warning flags: `-Wall -Wextra -Wpedantic
-Werror` on GCC/Clang and `/W4 /WX /permissive-` on MSVC. The Windows CI job
failed with C4458 at `palettewidget.cpp:288`: a local variable named `data`
hid `QWidget::data`, a private Qt member. MSVC `/W4` reports a local that
hides a data member, private ones included (a local that hides a member
function, such as `project` at `mainwindow.cpp:827`, compiled). GCC's
`-Wshadow` reports most hidden data members, this one included, but not a
local in a static member function. It was not on, so the Linux build and its
tests passed.

MSVC is also expected to report C4702 (unreachable code) in tests that start
with a Windows-only `QSKIP`, since the rest of the test cannot run there. This
has not been confirmed on the Windows CI yet.

The next Windows run failed with C4715 (not all control paths return a value)
in test helpers that end in `qFatal()`. Qt's `qlogging.h` leaves `noreturn` off
`fatal()` on MSVC only. 23 places in `tests/` are like this, none in `src/`.

## Decision

- We add `-Wshadow` to the GCC/Clang flags, so a hidden member is a build
  error on Linux too. The places it found are renamed (a local, a lambda
  parameter, a structured binding, a local struct). The duplicate alias in
  `tst_tutorial.cpp`, which Clang reports and GCC does not, is deleted. No
  behaviour changes.
- We add `/wd4702` and `/wd4715` for MSVC in `tests/` only. The application
  code keeps both as errors. A missing `return` in a test still fails the Linux
  build, through `-Wreturn-type` in `-Wall`.
- This adds to 0003's warnings line and does not replace it.

## Rejected alternatives

- **`/wd4458` on MSVC** — it would hide exactly the class of mistake that
  failed the CI, in the application code too.
- **Fix only the reported line** — the same mistake would come back the next
  time a local shares a name with a member, and only the Windows job would
  notice, after a push.
- **A line after `qFatal()` in each of the 23 places** — noise in 16 test
  files, and every new helper would need it, with only the Windows job noticing.

## Consequences

- GCC's `-Wshadow` and MSVC's C4458 do not match exactly, so the Windows CI
  still has the last word.
- A new local that shares a name with a data member, a parameter or another
  local usually fails the Linux build and has to be renamed. GCC is silent
  about names in an unnamed namespace that a function in the global namespace
  hides; Clang reports those, so clang-tidy in the gates catches them.
