// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/actiongate.h"

#include <QObject>
#include <QString>

class EditorScene;
class PaletteWidget;
class Project;
class QAction;
class QComboBox;
class QUndoStack;
class QWidget;
class Simulation;
class Tutorial;
class TutorialPanel;

// What the tutorial works with in the main window.
struct TutorialParts
{
    Project &project;
    Simulation &simulation;
    EditorScene &scene;
    QUndoStack &undoStack;
    TutorialPanel &panel;
    PaletteWidget &palette;
    QWidget &wireButton;
    QComboBox &sectionCombo;
    QWidget &surgeButton;
    QAction &pauseAction;
};

// Runs the embedded tutorial in the window: shows its steps on the panel, answers Back and Next,
// and is the gate that lets through only the next expected action (ADR 0033).
class TutorialController : public QObject, public ActionGate
{
    Q_OBJECT
public:
    explicit TutorialController(const TutorialParts &parts, QObject *parent = nullptr);
    void start(int step); // goTo, empties the undo history, shows the step
    [[nodiscard]] Tutorial &tutorial();
    [[nodiscard]] QString instruction() const; // as shown now
    QString refusal(UserAction &action) override;
    void refresh(); // the panel's texts, after a language change too

signals:
    // Right before the project and the simulation are rebuilt to a step's start.
    void rebuilding();
    void stepChanged(int step); // after start, Back or Next moved to it
    void skipRequested();
    void finishRequested(); // Next on the last step
    void saveRequested();

private:
    void next();

    TutorialParts m_parts;
    Tutorial *m_tutorial;
};
