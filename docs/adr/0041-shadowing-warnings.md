# 0041. Shadowing warnings on every compiler

- **Status:** Accepted
- **Date:** 2026-12-03

## Context

[0003](0003-toolchain.md) sets the warning flags: `-Wall -Wextra -Wpedantic
-Werror` on GCC/Clang and `/W4 /WX` on MSVC. The Windows CI job failed with
C4458 at `palettewidget.cpp:288`: a local variable named `data` hid
`QWidget::data`, a private Qt member. MSVC `/W4` reports a local that hides
any class member, private ones included. GCC's `-Wshadow` reports the same,
but it was not on, so the Linux build and its tests passed.

MSVC is also expected to report C4702 (unreachable code) in tests that start
with a Windows-only `QSKIP`, since the rest of the test cannot run there. This
has not been confirmed on the Windows CI yet.

## Decision

- We add `-Wshadow` to the GCC/Clang flags, so a hidden member is a build
  error on Linux too. The places it found are renamed (a local, a lambda
  parameter, a structured binding, a local struct); no behaviour changes.
- We add `/wd4702` for MSVC in `tests/` only. The application code keeps
  C4702 as an error.
- This adds to 0003's warnings line and does not replace it.

## Rejected alternatives

- **`/wd4458` on MSVC** — it would hide exactly the class of mistake that
  failed the CI, in the application code too.
- **Fix only the reported line** — the same mistake would come back the next
  time a local shares a name with a member, and only the Windows job would
  notice, after a push.

## Consequences

- GCC's `-Wshadow` and MSVC's C4458 do not match exactly, so the Windows CI
  still has the last word.
- A new local that shares a name with a member, a parameter or a global fails
  the Linux build and has to be renamed.
