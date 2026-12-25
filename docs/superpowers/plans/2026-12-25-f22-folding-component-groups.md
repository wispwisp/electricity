# F22 Folding Component Groups Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Each group in the Components menu folds to its heading and opens again, and the app remembers it.

**In short, for the owner**

1. Headings get an arrow; a click folds or opens the group.
2. Folded groups are remembered after a restart.
3. The tutorial opens a group it needs, and rings the heading if you fold it. Then documents and quality gates.

**Architecture:** `PaletteWidget` stays one `QTreeWidget`. Its items become expandable, a small delegate draws the arrow inside the heading, and `clicked` toggles the group. The fold state is a list of group names in `Settings`. `RingOverlay` rings the heading while the ringed entry's group is folded.

**Tech Stack:** C++20, Qt 6.12 static (Widgets), Qt Test offscreen, Xvfb smoke run.

**Spec:** `docs/superpowers/specs/2026-12-25-f22-folding-component-groups-design.md` (approved by the owner 2026-12-25). Read it before any task.

## Global Constraints

- **One existing test changes,** approved by name: `tst_palette::groupStaysExpandedOnDoubleClick` is replaced in Task 1. If any other existing test fails, stop and report it; don't edit it. (`tst_palette::cleanup()` also gets a line that resets the new setting; it asserts nothing.)
- **Red/green TDD.** See each new test fail before writing code. Never adjust a test's values to make it pass.
- Component rows keep their x position, width and height. `rootIsDecorated` stays false.
- No new user-visible text, so no translation changes.
- **Commands:** build `cmake --build build`; one test `ctest --test-dir build --output-on-failure -R '^<name>$'`; full suite `ctest --test-dir build --output-on-failure -j4 > <scratchpad>/ctest.log 2>&1; echo exit $?`, then grep "tests passed" in the log. No polling or wait loops.
- **Commits:** one per task on `main`, message starts with `F22: ` and ends with `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`. Never `git push`.
- Every screenshot (`tests/gui/screenshot.h`) is opened and looked at. Smoke runs use `./build/electricity`.

## Review Focus

1. **Press on a heading, release elsewhere, or a right click.** Nothing folds and no drag starts. → Task 1, `onlyALeftClickOnTheHeadingFolds`.
2. **Dragging a component that moved up because the group above is folded.** The right component is dragged. → Task 1, `dragsFromBelowAFoldedGroup`.
3. **Changing the language after folding.** The group stays folded, also after a restart in the other language. → Task 2, `foldingSurvivesALanguageChange`.
4. **More or Three-phase folded, hidden, shown again.** It comes back folded. → Task 2, `hiddenGroupsKeepTheirFolding`.
5. **Pausing the simulation while the ringed component's group is folded.** The tutorial refreshes its rings, but the group must not spring open. → Task 3, `foldedGroupIsRingedAtItsHeading`.

## File Structure

- `src/app/palettewidget.h/.cpp`: folding, the arrow, restoring and saving the state.
- `src/app/settings.h/.cpp`: the list of folded groups.
- `src/app/ringoverlay.h/.cpp`: the ring on the heading of a folded group.
- `tests/gui/tst_palette.cpp`, `tests/gui/tst_tutorial.cpp`: everything the user sees.
- `docs/adr/0046-folding-component-groups.md` (new), `docs/adr/README.md`, `docs/roadmap.md`.

---

### Task 1: Headings with an arrow that fold their group

**Files:** modify `src/app/palettewidget.h`, `src/app/palettewidget.cpp`; test `tests/gui/tst_palette.cpp`.

**Produces:** top-level items of `paletteTree` that fold through `QTreeWidgetItem::setExpanded()` and emit `itemExpanded` / `itemCollapsed`. No new public functions.

- [ ] **Step 1: Write the failing tests.** Remove `groupStaysExpandedOnDoubleClick`. "Click" is `QTest::mouseClick` on the viewport, "heading" is `visualItemRect(group)`. `QTest::mouseDClick` on a widget sends only the double-click event, so a user's double click is `mouseClick`, `mouseDClick`, `mouseRelease`.
  - `headingClickFoldsAndOpens`: click the centre of Protection's heading → `!protection->isExpanded()`, `loads->isExpanded()`, `visualItemRect(protection->child(0)).isEmpty()`, and Loads' heading top equals Protection's heading bottom + 1. Click 5 px from the heading's left edge → open again. Click 5 px from its right edge → folded. Fold Loads too → both headings visible. Screenshots `tst_palette-folded` (Protection folded, Loads open) and `tst_palette-all-folded`.
  - `doubleClickCountsAsOne`: a user's double click on an open heading → folded; another → open.
  - `arrowKeysFold`: `setCurrentItem(protection)`, `Key_Left` → folded, `Key_Right` → open.
  - `arrowShowsTheState`: grab the heading's left 14 px, open and folded: the images differ, and each has pixels that differ from the row's background (the pixel at the heading's right end). In the dark and the light theme, with screenshot `tst_palette-folded-light`. The text of the heading stays `"Protection"`.
  - `onlyALeftClickOnTheHeadingFolds`: right click on the heading → still open. Left press on the heading, move to and release on the first component → still open, no `QDrag` child of the palette.
  - `dragsFromBelowAFoldedGroup`: fold Protection, press on `loadItem(palette, "kettle")` and move past `startDragDistance()` as in `providesLoadDragData` → the drag's data is `"kettle"`.
- [ ] **Step 2: Run** `^tst_palette$`. Expected: the new tests fail because the groups stay expanded and no arrow is drawn, except `onlyALeftClickOnTheHeadingFolds`, a guard that already passes.
- [ ] **Step 3: Implement in `palettewidget.cpp`.**
  - Constructor: remove `setItemsExpandable(false)`, add `setExpandsOnDoubleClick(false)`. Connect `itemClicked` to toggle `setExpanded(!isExpanded())` for an item without a parent. Qt emits it only for a left press and release on the same item, and once per double click.
  - `class HeadingDelegate : public QStyledItemDelegate` in the anonymous namespace, overriding `paint()`. For an index without a parent it draws `PE_IndicatorArrowDown` or `PE_IndicatorArrowRight` (by `QStyle::State_Open`) in a 14 px wide box at the row's left, centred vertically, and paints the item in the rest of the row. Other rows go to the base class unchanged. `sizeHint()` is not overridden.
- [ ] **Step 4: Run** `^tst_palette$`. Expected: PASS, including the unchanged text-fit tests. Open the three screenshots: the arrows are clear in both themes and the component rows sit where they did in `f04-palette-dark.png`.
- [ ] **Step 5: Commit** the task with the spec and this plan: `F22: component groups fold from their headings`.

### Task 2: Folded groups are remembered

**Files:** modify `src/app/settings.h`, `src/app/settings.cpp`, `src/app/palettewidget.h`, `src/app/palettewidget.cpp`; test `tests/gui/tst_palette.cpp`.

**Produces:** in `Settings`, key `foldedGroups`:

```cpp
// The Components groups that are folded, by their catalog names; empty when unset.
QStringList savedFoldedGroups();
void saveFoldedGroups(const QStringList &groups);
```

- [ ] **Step 1: Write the failing tests.** `cleanup()` also calls `Settings::saveFoldedGroups({})`.
  - `foldingSurvivesARestart`: fold Loads by a click, destroy the window, open a new one → Loads folded, Protection open, `savedFoldedGroups() == QStringList{ "Loads" }`. Open Loads by a click, new window → both open, the list is empty.
  - `foldingSurvivesALanguageChange`: fold Protection in English, `chooseLanguage(window, "ru")` → still folded, heading "Защита"; a new window → still folded. Back to English at the end.
  - `hiddenGroupsKeepTheirFolding`: engineering details on and `setThreePhase(true)`; fold More and Three-phase; hide and show each → both folded, Protection and Loads open; a new window with both shown → the same.
  - `unknownFoldedGroupIsIgnored`: `saveFoldedGroups({ "NoSuchGroup" })` → a new window has every group open.
- [ ] **Step 2: Run** `^tst_palette$`. Expected: the build fails on `savedFoldedGroups`; with empty stubs for the two functions, the first three tests fail on the fold state.
- [ ] **Step 3: Implement.** Every place that calls `setExpanded(true)` on a new group (the constructor twice, `setEngineeringDetails`, `setThreePhase`) opens it only if its catalog name (`Qt::UserRole + 1`) is not in the saved list. `itemExpanded` and `itemCollapsed` remove or add that name in the saved list and leave other names alone.
- [ ] **Step 4: Run** `^tst_palette$` and `^tst_preferences$`. Expected: PASS.
- [ ] **Step 5: Commit** `F22: folded component groups are remembered`.

### Task 3: The tutorial with folded groups; documents and gates

**Files:** modify `src/app/palettewidget.h`, `src/app/palettewidget.cpp`, `src/app/ringoverlay.h`, `src/app/ringoverlay.cpp`, `docs/adr/README.md`, `docs/roadmap.md`; create `docs/adr/0046-folding-component-groups.md`; test `tests/gui/tst_tutorial.cpp`.

**Consumes:** groups that fold and are saved (Tasks 1 and 2).

**Produces:** `PaletteWidget::entryRect(id)` opens the entry's group before it scrolls to it. `RingOverlay` gets a private `QString m_paletteId`, the entry it was last asked to ring.

- [ ] **Step 1: Write the failing tests** (step 9, `start(8)`, asks for `ceiling-lamp` in Loads; step 2, `start(1)`, for `breaker-2p-c40` in Protection).
  - `foldedGroupOpensForItsStep`: fold Loads and Protection by clicks, `start(8)` → Loads is open, `ringedAt()` the lamp's row, Protection still folded.
  - `foldedGroupIsRingedAtItsHeading`: `start(8)`, fold Loads by a click → `ringedAt()` the heading of Loads, not at the lamp's old row; screenshot `f22-tutorial-folded`. Click Pause in the simulation toolbar → still folded and ringed at the heading. Open Loads by a click → `ringedAt()` the lamp's row.
  - `nextStepOpensAFoldedGroupAgain`: `start(1)`, fold Protection, `start(0)`, then `start(1)` → Protection open and the breaker's row ringed.
- [ ] **Step 2: Run** `^tst_tutorialgui$`. Expected: the second test fails (no ring at the heading). The other two may already pass, as Qt's `scrollToItem()` opens the parent; keep them as guards and say so in the report.
- [ ] **Step 3: Implement.**
  - `entryRect()`: `(*it)->parent()->setExpanded(true)` before `scrollToItem(*it)`.
  - `RingOverlay::setRings()`: when `paletteId` equals `m_paletteId` and the group of `m_entry` is folded, keep `m_entry` and don't call `entryRect()`. In every other case look the entry up as today. Connect the palette's `itemExpanded` and `itemCollapsed` to `relayout()` with `Qt::UniqueConnection`, beside the scroll bars.
  - `RingOverlay::relayout()`: while the entry's parent is not expanded, ring the parent's row instead.
- [ ] **Step 4: Run** `^tst_tutorialgui$`. Expected: PASS. Open the screenshot.
- [ ] **Step 5: Documents.** ADR 0046 (status Accepted, 2026-12-25): one list with the arrow drawn in the heading, fold state as catalog names in the app settings, the tutorial's rule; rejected: Qt's own arrows, separate panels; refines 0014 and 0033. Its line in `docs/adr/README.md`. Roadmap: the F22 row in the table (☑) and a section after F21 with goal, links and scenario test `tst_palette::headingClickFoldsAndOpens`.
- [ ] **Step 6: Smoke run of `./build/electricity`** under `xvfb-run` with a fresh `XDG_CONFIG_HOME` in the scratchpad: with `xdotool` click Protection's heading, double-click Loads' heading, drag a component from an open group onto the rail, quit, start again → the same groups are folded. Look at the screenshots.
- [ ] **Step 7: Quality gates:** `scripts/quality_gates.sh` in the background or with a 600000 ms timeout (about 10 minutes). Expected last line: `All quality gates passed`.
- [ ] **Step 8: Commit** `F22: the tutorial opens or rings a folded group; ADR 0046 and the roadmap`.
