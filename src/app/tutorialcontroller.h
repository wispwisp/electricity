// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/actiongate.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QString>

class EditorScene;
class PaletteWidget;
class Project;
class QAction;
class QComboBox;
class QUndoStack;
class QWidget;
class RingItem;
class RingOverlay;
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

// What the rings mark: the one thing to act on next.
struct RingTargets
{
    QList<QRectF> scene; // scene rects
    QList<QWidget *> widgets;
    QString paletteId; // "" if none
    QRectF view;       // scene rect kept in view without a ring; empty if none
};

// Runs the embedded tutorial in the window: shows its steps on the panel, answers Back and Next,
// and is the gate that lets through only the next expected action (ADR 0033).
class TutorialController : public QObject, public ActionGate
{
    Q_OBJECT
public:
    explicit TutorialController(const TutorialParts &parts, QObject *parent = nullptr);
    ~TutorialController() override;
    void start(int step); // goTo, empties the undo history, shows the step
    [[nodiscard]] Tutorial &tutorial();
    [[nodiscard]] QString instruction() const; // as shown now
    QString refusal(UserAction &action) override;
    [[nodiscard]] RingTargets ringTargets() const;
    // the panel's texts and the rings, after a language change too; turns the Wire tool off when
    // the next action isn't a wire
    void refresh();

signals:
    // Right before the project and the simulation are rebuilt to a step's start.
    void rebuilding();
    void stepChanged(int step); // after start, Back or Next moved to it
    void skipRequested();
    void finishRequested(); // Next on the last step
    void saveRequested();
    void partsListRequested();      // the panel's Parts list button
    void hint(const QString &text); // for the status bar

private:
    void next();
    void wireToolSwitched(bool on);
    // Replaces the rings with those of ringTargets().
    void layRings();
    // Whether the step has a surge at or before its next action: its result is being shown.
    [[nodiscard]] bool surgeShown() const;
    // CanvasView::keepInView on the scene's canvas.
    void keepInView(const QRectF &area);
    // The next wire's end: a square around the terminal.
    [[nodiscard]] QRectF terminalRing(const QString &terminal) const;

    TutorialParts m_parts;
    Tutorial *m_tutorial;
    QList<RingItem *> m_rings;
    QList<QRectF> m_ringRects;         // the scene targets the rings were laid for
    QRectF m_viewRect;                 // and the view they kept
    QPointer<EditorScene> m_ringScene; // null once the scene, and the rings with it, are gone
    QPointer<RingOverlay> m_overlay;
};
