// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

class Project;
class Tutorial;
struct Refusal;
struct TutorialAction;

// What the editor is set to, as far as an instruction depends on it.
struct EditorState
{
    bool wireMode = false;
    double section = 0; // the toolbar's
    bool paused = false;
};

// What to do next, e.g. "Click Supply L, then QF1 1."; terminals read "<name> <terminal>", with
// Supply, N bar, PE bar, a designation, "Lamp 1" or a plug-in's catalog name. A wait while time is
// paused says so.
QString instructionText(const Tutorial &tutorial, const Project &project,
                        const TutorialAction &action, const EditorState &state);
// instruction: the panel's current instruction or result text
QString refusalText(const Refusal &refusal, const QString &instruction);
