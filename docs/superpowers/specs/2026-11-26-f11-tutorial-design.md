# F11 — Tutorial: single-phase apartment panel

Date: 2026-11-26 · Status: draft for the owner's approval

Roadmap item: [F11](../../roadmap.md#f11-tutorial-single-phase-apartment-panel).
ADRs: [0006](../../adr/0006-core-and-app-layering.md),
[0011](../../adr/0011-undo-redo.md),
[0012](../../adr/0012-internationalization.md),
[0014](../../adr/0014-progressive-disclosure.md),
[0016](../../adr/0016-electrical-reference-data.md),
[0017](../../adr/0017-tutorial-engine.md),
[0018](../../adr/0018-testing-and-quality-gates.md),
[0022](../../adr/0022-translation-check.md),
[0024](../../adr/0024-placed-devices-and-designations.md),
[0025](../../adr/0025-palette-drag-and-drop.md),
[0027](../../adr/0027-wires-roles-colours-routes.md),
[0028](../../adr/0028-loads-plugging-cables.md),
[0029](../../adr/0029-live-simulation-state-and-contacts.md),
[0030](../../adr/0030-protection-faults-and-time.md),
[0031](../../adr/0031-project-files.md),
[0032](../../adr/0032-voltage-relay-surge-burning.md).
Previous feature: [F10a design](2026-11-25-f10a-voltage-relay-design.md).

## Intent

The app exists so that a non-expert in Kazakhstan can learn what goes into an
apartment panel and design one (CLAUDE.md). The tutorial is the first thing
they see: on first launch, after choosing a language, it walks them step by
step through building the single-phase apartment panel of ADR 0016 and 0032
(QF1 → KV1 → QD1 → QF2, QF3, QF4) in the real editor, and then lets them see
the protection work: power on, overload, short circuit, leakage and a voltage
surge. The owner is not an electrical expert and learns from the tutorial too
(ADR 0016), so the texts assume no background.

Keeping this basic flow simple takes priority over everything else in the app
(CLAUDE.md). A learner who gets stuck must never be trapped, and a learner
who finishes must be in the ordinary editor with their panel, not in a
special mode.

The surge lesson (owner's choice A, 2026-11-26): the learner bypasses the
relay with one wire, as people here do when a relay "keeps switching off",
presses Voltage surge and sees the lamps, TV, microwave and air conditioner
burn. They remove the bypass, repair the appliances, press Voltage surge
again, and the relay cuts the power and switches it back on by itself while
nothing burns. The lesson ends on the relay saving everything.

## Goals

### What the learner sees

```
 File Edit View Settings Language Help
 ↶ ↷ │ Wire [10 mm² ▾]  ║  Time ⏸ ×1 ×10 ×60 │ Supply 230 V │ ⚡ Voltage surge
┌ Components ─┐                                     ┌ Tutorial ─────────────────────┐
│ Breaker 2P  │        Supply  L N PE               │ Step 6 of 18 · Wire the feed  │
│ C40 ◯◯◯◯◯◯◯ │          ◯ ◯                        │                               │
│ Voltage     │   ┌────────────────────────┐        │ The supply brings three wires:│
│ relay 63 A  │   │ QF1   KV1   QD1  QF2.. │        │ L (phase), N (neutral), PE    │
│ …           │   │ ◯                      │        │ (earth). The feed carries the │
│             │   │ ═══ N bar ═══ PE bar ══│        │ whole apartment: 10 mm².      │
│             │   └────────────────────────┘        │                               │
│             │    ◯ = ring on what to act on       │ ▸ Click supply L, then QF1's  │
│             │                                     │   top left terminal.          │
│             │                                     │                               │
│             │                                     │ [◀ Back] [Next ▶] Skip        │
│             │                                     ├ Properties ───────────────────┤
└─────────────┘                                     └───────────────────────────────┘
 Choose 10 mm² first                                 (status bar: why an action was refused)
```

- A **Tutorial panel** docks on the right, above Properties; Properties stays
  visible below it, shorter. The palette, canvas, toolbars and menus are the
  normal ones.
- The panel shows "Step N of 18", the step's title, its text (2–4 short
  sentences, no background assumed), the instruction for the next action, and
  Back, Next and Skip tutorial. When the step is done, a short result text
  replaces the instruction ("QF4 switched off by itself after 2 min 43 s: that
  is overload protection") and the ring moves to Next.
- A **ring** marks the one thing to act on next: a palette entry, the slot on
  the rail where a device goes, the spot where a lamp goes, both terminals of
  the next wire, a handle, a load's on/off button, a load to right-click, both
  ends of the wire to delete, the Wire button, the section drop-down (when the
  wrong section is chosen), the Voltage surge button, or Next.
- Anything else that would change the panel or the simulation is **refused**,
  and the status bar says why in one line ("Choose 10 mm² first", "Put it on
  the ringed place", "Not now: finish or skip the tutorial first").

### How steps behave (owner's choices, 2026-11-26)

- Each step expects a list of actions in order; the ring always shows the next
  one. Devices go on their own modules; wires run between their two terminals
  at the right section, clicked in either order.
- **Next always works.** On a step that isn't done, Next does what is left of
  it for the learner, who sees the devices and wires appear and the result text.
  Pressing Next again goes on (builder's call: two presses, so the result text
  is seen).
- **Back** goes to the start of the previous step: the panel and the simulation
  are rebuilt to exactly that moment.
- **Always allowed**: selecting, zoom, pan, fit, the time controls, View
  (fit, show currents), Settings, Language (the step text switches language at
  once), Quit, and a click on a tripped supply block (it only resets the hidden
  stairwell breaker, ADR 0030).
- **Refused during the tutorial**: Undo and Redo (Back does that job), New,
  Open…, Open Recent, Save and Save As before the last step, and every edit or
  simulation action the step doesn't expect.

### Start and end

- **First launch**: the language chooser (F03), then the main window with the
  tutorial at step 1 on a new project (supply and the 12-module enclosure).
- **Quitting midway** doesn't ask to save. The next launch reopens the
  tutorial at the step the learner was on, with the panel rebuilt to its start.
- **Finishing** (saving at the last step, or Finish there) or **Skip tutorial**
  ends it; a tutorial that was ended never starts by itself again. A tutorial
  still running at quit, including one restarted from Help → Tutorial, reopens
  at the next launch (builder's call). Skip asks once ("Skip the tutorial? You
  can start it again from Help → Tutorial.") and leaves the panel as it is, as
  an unsaved project: the undo history is emptied but the project still counts
  as unsaved (ADR 0031 reads "unsaved" from the undo stack, so the stack's clean
  state is reset after clearing it). Finish without saving does the same.
- **Help → Tutorial** (a new Help menu; F18 adds About to it) starts the
  tutorial from step 1, after the usual "Save changes?" if the current project
  has unsaved changes. While the tutorial runs it starts over from step 1.
- **The last step**: the Tutorial panel offers a Save button (File → Save and
  Ctrl+S work too). Saving opens the save dialog; once saved, the Tutorial
  panel closes and the panel stays open as the learner's project in the normal
  editor, clean, with an empty undo history. Next on the last step reads
  "Finish" and ends the tutorial without saving; the normal "Save changes?"
  then protects the panel on quit.

### The steps

Names: devices by designation and terminal (`QF1:1`), the supply's terminals
(`supply:L`), bar terminals (`nbar:2`, `pebar:2`), loads by caption and
terminal (`Lamp 1:L`). Terminal numbers as in the catalog: a 2P breaker has
`1` L in, `2` L out, `3` N in, `4` N out; the relay and the RCD have `1`, `N1`
on top and `2`, `N2` at the bottom; a 1P breaker has `1` top and `2` bottom.
Every wire inside the panel is 10 mm² (builder's call: one section for the
whole panel, so the learner changes the drop-down once; F10a's fixture used
6 mm² for the jumpers). Wires to loads are 15 m (ADR 0028's default).

| # | Title (working) | The learner does | It teaches |
|---|---|---|---|
| 1 | The panel | reads; Next | the enclosure, the DIN rail, the N and PE bars, the supply's L, N, PE |
| 2 | Main breaker | drags "Breaker 2P C40" to modules 0–1 → QF1 | what a breaker does; it switches off the whole apartment |
| 3 | Voltage relay | drags "Voltage relay 63 A" to modules 2–3 → KV1 | surges in Kazakh grids; the relay cuts the power and restores it |
| 4 | RCD | drags "RCD 40 A 30 mA" to modules 4–5 → QD1 | what leakage is; why 30 mA protects people |
| 5 | Line breakers | drags "Breaker 1P C10" to module 6, "Breaker 1P C16" to 7 and 8 → QF2, QF3, QF4 | one breaker per line; the rating matches the wire |
| 6 | Wire the feed | chooses 10 mm²; wires `supply:L→QF1:1`, `supply:N→QF1:3`, `supply:PE→pebar:1` | L, N and PE; the feed section; PE never goes through a switch |
| 7 | Through the relay | wires `QF1:2→KV1:1`, `QF1:4→KV1:N1`, `KV1:2→QD1:1`, `KV1:N2→QD1:N1` | the order main breaker → relay → RCD |
| 8 | To the lines | wires `QD1:2→QF2:1`, jumpers `QF2:1→QF3:1`, `QF3:1→QF4:1`, then `QD1:N2→nbar:1` | jumpers; at most two wires on a terminal; N of every line comes from behind the RCD |
| 9 | Lighting line | chooses 1.5 mm²; drags two ceiling lamps to their spots; wires `QF2:2→Lamp 1:L`, `nbar:2→Lamp 1:N`, `pebar:2→Lamp 1:PE`, then `Lamp 1→Lamp 2` L, N, PE | a line: L from its breaker, N from the N bar, PE from the PE bar; chaining the second load from the first |
| 10 | Socket lines | the tutorial places Sockets 1–4 and wires both socket lines at 2.5 mm² (QF3: Sockets 1, 2; QF4: Sockets 3, 4), saying so; the learner plugs the TV into Socket 1, the air conditioner into Socket 2, the kettle and the microwave into Socket 3 | sockets take 2.5 mm² on C16; a double socket takes two plugs |
| 11 | Power on | flips QF1; waits for KV1 to switch on (5 s); flips QD1, QF2, QF3, QF4; switches on both lamps, the TV, the air conditioner, the kettle and the microwave | the relay's start-up delay; currents add up on the lines |
| 12 | Overload | drags a washing machine into Socket 4 and switches it on; waits (text suggests ×60) until QF4 switches off on overload; switches the washing machine off; resets QF4 | too much on one line heats the breaker, which switches off after a while; the fix is less load or its own line |
| 13 | Short circuit | right-clicks Socket 1 → Short circuit; QF3 switches off at once; right-click → Remove fault; resets QF3 | a short is switched off instantly |
| 14 | Leakage | right-clicks the kettle → Leakage; QD1 switches off; Remove fault; resets QD1 | the RCD protects people from leakage |
| 15 | Bypassed relay | chooses 10 mm²; wires `QF1:2→QD1:1` (the bypass); presses Voltage surge; both lamps, the TV, the air conditioner and the microwave burn out, the kettle keeps working | why a relay must never be bypassed; which appliances a surge kills |
| 16 | Repair | deletes the bypass wire; right-clicks the TV → Replace; the tutorial replaces the rest, saying so | Replace; the relay is back in the circuit |
| 17 | Relay at work | waits for KV1 to be back on; presses Voltage surge; KV1 switches off at once, nothing burns; waits until KV1 switches back on by itself | the relay saves everything and restores the power 15 s after the voltage is normal |
| 18 | Done | reads the summary; saves | what each device did; the project is theirs |

Notes on the steps:

- **Placing.** A drop on the ringed place puts the device or lamp exactly
  there; a drop elsewhere is refused. While a preset is dragged over a slot that
  isn't the ringed one, its preview is tinted as refused (builder's call). For a
  lamp, the ringed place is an area around its spot, and a drop anywhere in it
  puts the lamp exactly on the spot, so a learner never has to hit a grid
  point. Lamp and socket spots are those of the existing test fixture
  (`addTutorialLoads`: lamps at (0, 270) and (45, 270), sockets at 94.5,
  175.5, 256.5 and 337.5 along y = 270), adjustable by the builder.
- **Wiring.** If the Wire tool is off, the ring is on the Wire button. When the
  next action isn't a wire, the tutorial turns the Wire tool off, since the tool
  takes every left click and would swallow clicks on handles and buttons
  (builder's call). If the
  section drop-down holds the wrong section, the first terminal click is
  refused with "Choose 10 mm² first" and the ring moves to the drop-down. A
  click on a terminal that isn't an end of the next wire is refused.
- **Waiting.** A wait (KV1 switching on, QF4 tripping, the surge passing) has
  no ring; the instruction says what to wait for. If time is paused, it says
  "Time is paused: press ×10". Next performs a wait by running simulated time
  until it happens.
- **Overload.** The washing machine is switched off rather than unplugged
  (builder's call; ADR 0017 said unplug): one click, and it stays in Socket 4
  as part of the saved apartment. Switched off, it doesn't burn in step 15.
- **The bypass.** `QF1:2` and `QD1:1` each carry one wire before the bypass,
  so the two-wire limit allows it. The relay's N passes straight through
  (ADR 0032), so one L wire is a complete bypass.
- **Repair order.** The bypass goes first, so the TV replaced while the surge
  may still last is behind the relay again and doesn't burn.
- Step 9 of ADR 0017's outline becomes steps 9 and 10, so there are 18 steps,
  not the 17 shown in the conversation (builder's call: the socket lines
  appearing need their own text).

## Non-goals

- A list of steps to jump to; other tutorials (three-phase, cooktop, an
  engineer example); quizzes or scores.
- Checking a learner's own free design, or teaching through mistakes inside
  the tutorial (wrong actions are refused, not simulated).
- An animated hand or pointer showing the drag; voice, video or images beyond
  the ring.
- Editing tutorials inside the app.
- The parts-list step (F13 adds it before Save).

## Anti-goals

- A step the learner can't get past.
- A refused action with no word on why.
- A text that needs electrical background to follow.
- Next or Back leaving the panel or the simulation in a state the step doesn't
  expect.
- A tutorial that leaves the editor restricted, or the undo history full of
  the tutorial's steps, after it ends.
- An appliance behind the relay burning in step 17, or the kettle burning in
  step 15: the lesson must stay true.
- Existing GUI tests meeting the tutorial: they construct the main window
  directly, so the tutorial starts from the app's launch path (`main`, beside
  `askLanguageOnFirstLaunch`), never from the window's constructor.

## Constraints

- Step data and its logic (actions, matching, replay) in `panelcore`, with no
  GUI (ADR 0006); the Tutorial panel, the ring and the hooks into the editor
  in the app.
- Steps in `resources/tutorial/apartment.json`, embedded (ADR 0017).
- Every step text registered for translation in context "Tutorial", the way
  catalog texts are (`catalogTranslationSources`), with a test that every text
  in the file is registered; ru, kk and en complete (ADR 0012, 0022). Kazakh to
  be reviewed by a native speaker when possible.
- One gate in front of every place the user can change the panel or the
  simulation (roadmap F11 bullets): palette drops and device moves, load drops
  and moves (`EditorScene`); delete (`MainWindow`); device and load edits
  (`PropertiesPanel`); handle clicks and load buttons; the load menu's fault
  actions and Replace; the RCD test button; the surge button; File → New,
  Open…, Open Recent; Undo and Redo. Normal use passes everything.
- Tutorial progress (the current step, done) in `QSettings` (ADR 0017).
- Simulated time is deterministic (ADR 0008), so replaying a step's actions
  always gives the same state.
- Red/green TDD; a GUI scenario test by real clicks and drags with screenshots;
  full suite and quality gates green (CLAUDE.md, ADR 0018).

## Approaches

**What the surge step does** (owner's choice A, 2026-11-26):
- *The learner bypasses the relay* — **chosen**: real wiring on their own
  panel, ends on the relay saving everything, teaches deleting a wire and
  Replace; two extra steps.
- *The tutorial swaps in a copy without the relay* — no extra wiring, but the
  learner's panel changes under them and back.
- *One surge with the relay; the text names what would have burned* —
  shortest, but nothing visibly burns, against F10a's choice that the lesson
  leaves something to repair.

**A stuck learner** (owner's choice, 2026-11-26):
- *Next always works and does the step* — **chosen**: getting stuck never ends
  the tutorial; clicking through is possible, as Skip already allows.
- *Next only after the step is done* — every wire by hand, ring and hint only.
- *Next only on explanation and demo steps*.

**How steps are built** (builder's call; the owner delegates code design):
- *Each step lists the actions it expects* — **chosen**. One ordered list per
  step serves as the filter (only the next action passes), the completion
  check (the step is done when every action has happened) and Next (the
  tutorial performs what is left). A step's starting state is a replay of every
  earlier step's actions on a fresh project and simulation, so Back and resume
  always land on a real state, trips, faults and burns included. Refines ADR
  0017 with a new ADR.
- *ADR 0017 as written*: an allow rule, a named condition and a fixture file
  per step. Three descriptions per step that must agree; 18 fixture files that
  go stale when the catalog changes; a fixture stores only which switches are
  on, so Back can't rebuild trips, faults and burns.
- *Steps written in C++*: free translation, but every wording change touches
  logic; ADR 0017 rejected it.

## The action list (builder's guide)

Each kind of action defines three things: the attempt the gate lets through,
the state that means it happened, and how the tutorial performs it for Next
and for replay. Kinds the 18 steps need:

| Kind | Lets through | Happened when | Performed by |
|---|---|---|---|
| place preset at slot | a drop of that preset on that slot | a device of that type and parameters is there | adding the device |
| place load at spot | a drop of that load type in the ringed area (lands on the spot) | a load of that type is on the spot | adding the load |
| wire | the two terminals, either order, at the section | the wire exists | adding the wire (15 m to a load) |
| plug | a drop of that appliance on that socket | it is in that socket | adding it in a free place |
| switch | a click on that handle or load button, to that setting | the setting is on/off | setting it |
| fault / remove fault | that menu entry on that load | the fault is set / cleared | setting it |
| delete wire | Delete on that wire | it is gone | removing it |
| replace | Replace on that load | it isn't burned | replacing it |
| surge | the surge button | a surge is running | starting it |
| wait for | nothing | a simulation state: KV1 closed, QF4 tripped with cause overload, loads burned, surge over | running simulated time until it holds |
| tutorial does | nothing | at once | the tutorial performs it when the step reaches it (socket lines, the other replacements) |

Devices and loads are named in the file by designation and caption; the
tutorial resolves them to ids at run time, since ids depend on placement order
(ADR 0024).

## Decided by the owner

- F11 as in the roadmap and ADR 0017, with the relay (read back on
  2026-11-26; not corrected).
- The surge lesson: the learner bypasses the relay (A).
- Next always works and does the step for them.
- The second playback ("looks right", 2026-11-26): the Tutorial panel docked
  right above Properties with step, text, instruction, Back, Next, Skip; the
  ring; exact modules and terminals; wrong attempts refused with a hint;
  10 mm² inside the panel and 1.5 mm² for lighting; Back to the start of the
  previous step; what stays allowed and what is refused; ×60 suggested in the
  overload step; first launch, resume at the step left, done on finish or Skip,
  Help → Tutorial from step 1 after "Save changes?", Save at the end closing
  the tutorial and leaving the panel as their project.

## Builder's calls

- Steps as expected actions, replayed for Back and resume (new ADR).
- 18 steps: the socket lines get their own step.
- Next on an unfinished step completes it and shows the result; a second Next
  goes on.
- A result text per step, shown when it is done.
- The tutorial replaces the burned appliances other than the TV; the learner
  replaces one.
- The washing machine is switched off, not unplugged, after the overload.
- Every wire inside the panel 10 mm².
- A lamp dropped anywhere in its ringed area lands on its spot.
- No "Save changes?" when quitting midway; the undo history is emptied when
  the tutorial starts, goes back, resumes and ends.
- Help → Tutorial while it runs starts over; Skip asks once.
- A tutorial running at quit reopens at the next launch, even one restarted
  after it was ended.
- After Skip or Finish without saving, the project still counts as unsaved.
- The tutorial turns the Wire tool off when the next action isn't a wire.
- Save button in the Tutorial panel on the last step; Next there reads Finish.
- The tutorial starts from the launch path, not the window's constructor.

## Left to the builder

Every text and its translations; the ring's look and animation; the Tutorial
panel's look and object names; where the result text goes; the JSON layout;
how the gate is shaped in code and how each entry point asks it; refusal
wording; how long a "wait for" may run before it gives up; lamp and socket
spots; the exact hint when time is paused.

## Tests

Core (`tst_tutorial`):
- The embedded file loads; every preset, load type, designation and terminal
  it names exists in the catalog or after the replay of the steps before it.
- Replaying all 18 steps gives the ADR 0032 panel: QF1 C40 at 0, KV1 63 A at
  2, QD1 at 4, QF2 C10, QF3 C16, QF4 C16 at 6, 7, 8, the eleven panel wires at
  10 mm², the lighting line at 1.5 mm², the socket lines at 2.5 mm², the
  washing machine in Socket 4 switched off, no bypass, nothing burned.
- Each step's replay reaches its done state; the demo facts hold: QF4 trips
  on overload (≈ 163 s, F09's figure), QF3 trips at once on the short, QD1
  on leakage; with the bypass the surge burns both lamps, the TV, the air
  conditioner and the microwave and not the kettle; in step 17 KV1 cuts off,
  nothing burns, and KV1 closes again after the surge.
- Matching: the right drop, wire (both directions) or click passes; a wrong
  slot, terminal, section, preset or order is refused with its reason.
- A wait performs by running time; a wait with nothing to wait for gives up
  (builder's limit) instead of hanging.
- Every text in the file is registered for translation.

GUI scenario (`tst_tutorial`), by real clicks and drags, screenshots at every
step in Russian:
1. First launch: the language chooser, then the tutorial at step 1.
2. Walk all 18 steps by real drags and clicks, asserting each step's
   completion in the model and simulation; save at the end into a temp file;
   the tutorial closes and the editor allows everything again.
3. A refused drop, a refused wire (wrong section) with its hint.
4. Next on an unfinished wiring step draws the wires; Back rebuilds the
   previous step's start (trips and burns included, from step 16 back to 15).
5. Quit at step 12, relaunch: step 12 with its panel.
6. Skip: marked done; the next launch doesn't start it; Help → Tutorial
   starts it at step 1.
7. The gate refuses at each entry point listed under Constraints.
8. Kazakh and English screenshots of a few steps.

Smoke test of the real binary under Xvfb on first launch with the tutorial
visible.

## Roadmap and ADR changes with this design

- New ADR: tutorial steps as expected actions with replay, refining 0017;
  records the 18-step outline, refining 0017's outline, 0016's demonstrations
  (washing machine switched off) and 0032's panel (10 mm² jumpers).
- Roadmap F11: 18 steps; the tutorial ends with Save, and F13 adds the parts
  list step before it.
