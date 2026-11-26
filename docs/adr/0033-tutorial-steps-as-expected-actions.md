# 0033. Tutorial steps as expected actions

- **Status:** Accepted
- **Date:** 2026-11-26

## Context

F11 adds the tutorial: 18 steps that walk the user through assembling the
basic apartment panel, with the screen showing what to do next. The editor must
let only the expected action through, tell when a step is done, and be able to
rebuild the panel at any step for Back and resume. Design:
`docs/superpowers/specs/2026-11-26-f11-tutorial-design.md`.

## Decision

This refines 0017, 0016 and 0032.

- **Steps:** each step is an ordered list of expected actions in a JSON script
  (`TutorialStep`, loaded by `loadTutorial`). The one list is the filter (only
  the next action passes), the completion check and what Next performs.
  Automatic actions are done by the tutorial when it reaches them. Waits run
  simulated time. A Save action ends the script.
- **Order:** strict, with one next action at a time.
- **References:** objects by designation, `type#number` and terminal name
  (`QF1:2`, `socket#3`, `supply:L`), resolved at run time, so the script holds
  no ids.
- **Start of a step:** reset the simulation, replace the project with an empty
  one and perform every earlier action. Waits step by 0.5 s, up to 3600 s,
  then count as done. Before each rebuild (start, Back, Next, Help →
  Tutorial) the window drops the selection, a wire in progress and its
  status-bar conditions, as Open does, since the ids come back; events of
  the replay itself still show.
- **The gate:** `UserAction` in core describes what the user is about to do;
  `ActionGate` in the app answers yes or no. Callers ask only before changes.
  New, Open, Save, Undo and Redo are locked, except Save at the end.
- **Undo and saving:** the undo history is emptied at start, Back, resume and
  end. After Skip or Finish without saving, the stack's clean state is reset
  unless the panel is empty. No "Save changes?" while the tutorial runs.
- **Progress:** kept in `QSettings` (the running step, and whether the
  tutorial was ended). The launch path starts the tutorial, not the window's
  constructor.
- **Texts:** instructions are generated from the actions in the app. Step
  texts in the JSON are English, registered in the translation context
  "Tutorial".
- **Refinements:** the 18-step outline (refines 0017), the washing machine
  switched off instead of unplugged (refines 0016), and 10 mm² jumpers inside
  the panel (refines 0032).

## Rejected alternatives

- **A fixture file per step** - 18 files to keep in step with each other; a
  replay of earlier actions needs only the script.
- **Steps in C++** - texts and order could not be read or checked as data, and
  a change would need a rebuild of the logic.
- **Allow rules kept separate from completion conditions** - two lists that
  must agree; one action list serves as filter, check and Next.

## Consequences

- Every editor entry point that changes the design or the simulation asks the
  gate first, so new user-facing changes must add a `UserAction` kind.
- The script is validated at load against the catalog; a bad script is a
  development error, reported as a list.
- Back and resume cost a replay of all earlier steps, which is cheap at 18
  steps.
