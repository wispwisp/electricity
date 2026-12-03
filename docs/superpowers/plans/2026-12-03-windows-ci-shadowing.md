# Windows CI Shadowing Fix Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Remove the shadowing that breaks the MSVC build and make the Linux build reject it from now on.

**Architecture:** `-Wshadow` joins the GCC/Clang flags, so the build itself is the red test. Six renames and one deleted alias make it green. MSVC's C4702 is switched off for `tests/` only.

**Tech Stack:** CMake, GCC 13, clang-tidy 18, MSVC 2022 (CI only), Qt 6.12.

**Spec:** [2026-12-03-windows-ci-shadowing-design.md](../specs/2026-12-03-windows-ci-shadowing-design.md)

## Global Constraints

- No behaviour change; no test checks anything different.
- Edit only the lines listed here, plus reflow if clang-format asks for it.
- Work on `main`. Never push. Commit only if the owner asked for it.
- Never edit `CLAUDE.md`.
- `scripts/quality_gates.sh` takes about 10 minutes: run it in the background or with a 600000 ms timeout. No polling loops.

## Test edits approved by the owner (2026-12-03)

| Place | Test or class | Edit |
|---|---|---|
| `tests/gui/tst_gate.cpp:62` | `MovingGate::refusal` | local `answer` → `reply` |
| `tests/gui/tst_threephase.cpp:493` | `supplyPictureShowsTheBlackLead` | binding `palette` → `colours` |
| `tests/gui/tst_diagram.cpp:1396` | `scenarioTutorialPanel` | lambda parameter `box` → `question`, inside a `QVERIFY` |
| `tests/gui/tst_relaying.cpp:649` | `scenarioInRussianAndKazakh` | local struct `Language` → `LanguageCase` |
| `tests/core/tst_tutorial.cpp:292` | local alias | delete `using Kind`; line 38 has the same one |

Any other test edit that turns out to be needed goes to the owner first.

## Review Focus

A container without MSVC can't test the first three; the owner's CI run does.

1. MSVC warnings GCC has no match for: expect a new CI log, not a silenced warning.
2. C4702 from the Windows-only `QSKIP`s: expect the tests to compile and skip.
3. Windows test failures since F02: expect a fix from the log, no test turned off.
4. Shadowing only in Debug or only in Release code: Task 1 builds both.
5. Shadowing only Clang sees: the gates run clang-tidy with the same flags, on changed files.

---

### Task 1: Shadowing is an error on Linux, and the project is clean

**Files:**
- Modify: `CMakeLists.txt:20`, `tests/CMakeLists.txt:1`
- Modify: `src/app/palettewidget.cpp:288-290`, `src/app/mainwindow.cpp:587-588`
- Modify: the five test files in the table above
- Create: `docs/adr/0041-shadowing-warnings.md`
- Modify: `docs/adr/README.md` (index row)

**Interfaces:** none; every renamed name is local to its function.

- [ ] **Step 1: Make the build the failing test.** In `CMakeLists.txt`, the non-MSVC line becomes:

```cmake
    add_compile_options(-Wall -Wextra -Wpedantic -Wshadow -Werror)
```

- [ ] **Step 2: See it fail**

Run: `cmake --preset dev && cmake --build build -- -k 0 2>&1 | grep -E "error:.*shadow" | sort -u`
Expected: six lines: `palettewidget.cpp:288`, `mainwindow.cpp:587`, `tst_gate.cpp:62`, `tst_threephase.cpp:493`, `tst_diagram.cpp:1396`, `tst_relaying.cpp:649`. If a place outside this list shows up in `tests/`, stop and ask the owner.

- [ ] **Step 3: Rename in the app.** `palettewidget.cpp`: `data` → `mime` in `PaletteWidget::mimeData` (declaration, `setData` call, `return`). `mainwindow.cpp`: the `stepChanged` lambda's parameter `step` → `newStep` and its one use.

- [ ] **Step 4: Make the five test edits** exactly as in the table, with every use of the renamed name in its scope.

- [ ] **Step 5: Switch off C4702 for the tests.** In `tests/CMakeLists.txt`, after the licence line and before `function(add_core_test`:

```cmake
# A Windows-only QSKIP at the start of a test leaves the rest of it unreachable (ADR 0041).
if(MSVC)
    add_compile_options(/wd4702)
endif()
```

- [ ] **Step 6: Build Debug and Release**

Run: `cmake --build build && cmake --preset release && cmake --build build-release`
Expected: both finish with no warnings.

- [ ] **Step 7: Write ADR 0041** from `docs/adr/0000-template.md`, status Accepted, date 2026-12-03, title "Shadowing warnings on every compiler". It adds to 0003's warnings line and does not replace it. Decision: `-Wshadow` on GCC/Clang, because MSVC `/W4` reports hidden members (C4458), including Qt's private ones; `/wd4702` for `tests/` only. Rejected: `/wd4458`; fixing only the reported line. Consequences: GCC and MSVC don't match exactly, so CI still has the last word. Index row in `docs/adr/README.md` after 0040:

```markdown
| 0041 | [Shadowing warnings on every compiler](0041-shadowing-warnings.md) | `-Wshadow` on GCC/Clang to match MSVC's C4458; C4702 off on MSVC for `tests/` only; adds to 0003. | Accepted |
```

- [ ] **Step 8: Run the quality gates**

Run: `scripts/quality_gates.sh`
Expected: last line `All quality gates passed`. `tst_tutorialgui` `saveAtTheEnd` is known to fail now and then: report it and rerun, don't edit it.

- [ ] **Step 9: Look at the app.** Open `f05-devices.png` (palette drag) and one `f11-*` tutorial screenshot in `build/screenshots/`, then smoke-run `./build/electricity` under `xvfb-run` as in `CLAUDE.md` and open `build/screenshots/app.png`.
Expected: the window, palette and pictures look as before.

- [ ] **Step 10: Check the diff.** Run `git diff`. Expected: only the files listed above, and no assertion changed beyond the renamed parameter in `tst_diagram.cpp`.

- [ ] **Step 11: Commit, only if the owner asked for it.** Message: `Windows CI: make shadowing an error on Linux too (ADR 0041)`, with the attribution line. Don't push.

### After the owner's push

The Windows job is the only proof. If it fails, the next fix starts from its log.
