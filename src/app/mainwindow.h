// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/simulation.h"

#include <QList>
#include <QMainWindow>
#include <QMap>
#include <QSize>

#include <optional>
#include <utility>

class ActionGate;
class EditorScene;
class PaletteWidget;
class DiagramPanel;
class PartsListPanel;
class Project;
class PropertiesPanel;
class QAction;
class QComboBox;
class QDockWidget;
class QLabel;
class QMenu;
class QTimer;
class QToolBar;
class QUndoStack;
class ResultsPanel;
class TutorialController;
struct UserAction;

// True when the screen is too small for the default window size plus its frame.
bool startsMaximized(const QSize &availableScreenSize);

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    Project &project();
    QUndoStack &undoStack();
    Simulation &simulation(); // the scene's
    // The current file; "" while untitled.
    [[nodiscard]] QString filePath() const;
    // Asked before every change the user tries, here, in the scene and in the properties panel;
    // nullptr lets everything through.
    void setActionGate(ActionGate *gate);
    // Starts the tutorial at the step on a new untitled project rebuilt to that step's start, or
    // restarts it there while it runs.
    void startTutorial(int step = 0);
    [[nodiscard]] bool isTutorialRunning() const;
    // Writes the printout to path, a PNG if its suffix is .png (case-insensitively), else a PDF;
    // false, after the file error box, if it can't.
    bool exportPanelPicture(const QString &path);

protected:
    bool event(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void retranslateUi();
    void onEvent(const SimulationEvent &event);
    void showIdleText();
    // The supply readout, a three-phase supply's currents and the surge button follow the
    // simulation.
    void updateSupply();
    // What a three-phase project's diagram says: its main breaker's rating and the balance hint.
    void traceBalance();
    // False if the user cancelled, or chose Save and it did not happen.
    bool maybeSave();
    // A three-phase one has the L1 L2 L3 N PE supply and the 24-module enclosure.
    void newProject(bool threePhase = false);
    void openFile(const QString &path);
    // The window's project takes the source's contents with these switches on, a fresh simulation
    // and no undo history or status-bar conditions; path is the file it came from, "" if none.
    void takeOver(const Project &source, const QStringList &on, const QString &path);
    // Before the project is replaced or rebuilt: drops the selection, a wire in progress and the
    // status-bar conditions, whose ids may come back.
    void clearTransientState();
    // The Results dock and its View menu item, which exist only with engineering details on.
    void showResults(bool shown);
    bool save();
    bool saveAs();
    bool saveTo(const QString &path);
    // Removes the tutorial; saved: the project was just saved, so it stays clean.
    void endTutorial(bool saved);
    void setFilePath(const QString &path);
    void updateTitle();
    // A file chosen in the open or save dialog; "" if cancelled.
    QString chooseFile(bool save);
    void showFileError(const QString &text);
    // The project's file name without its suffix, or "Untitled".
    [[nodiscard]] QString projectName() const;
    void chooseAndExportPicture();
    void printPanel();
    // To the back or the front, unless a mouse button is held: a move on the canvas would be cut in
    // half.
    void turnPanel(bool back);
    // Moves the file to the top of the recent list.
    void addRecentFile(const QString &path);
    void rebuildRecentMenu();
    // Whether the gate lets the action through; a refusal shows in the status bar.
    bool allows(UserAction action);

    Project *m_project = nullptr;
    QUndoStack *m_undoStack = nullptr;
    EditorScene *m_scene = nullptr;
    QDockWidget *m_dock = nullptr;
    PaletteWidget *m_palette = nullptr;
    QDockWidget *m_propertiesDock = nullptr;
    PropertiesPanel *m_properties = nullptr;
    QDockWidget *m_resultsDock = nullptr;
    QDockWidget *m_partsListDock = nullptr;
    PartsListPanel *m_partsList = nullptr;
    QDockWidget *m_diagramDock = nullptr;
    DiagramPanel *m_diagram = nullptr;
    ResultsPanel *m_results = nullptr;
    QMenu *m_fileMenu = nullptr;
    QAction *m_newAction = nullptr;
    QAction *m_newThreePhaseAction = nullptr;
    QAction *m_openAction = nullptr;
    QMenu *m_recentMenu = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_saveAsAction = nullptr;
    QAction *m_exportPictureAction = nullptr;
    QAction *m_printAction = nullptr;
    QAction *m_quitAction = nullptr;
    QMenu *m_editMenu = nullptr;
    QMenu *m_viewMenu = nullptr;
    QToolBar *m_editToolBar = nullptr;
    QAction *m_undoAction = nullptr;
    QAction *m_redoAction = nullptr;
    QAction *m_wireAction = nullptr;
    QAction *m_handAction = nullptr;
    QComboBox *m_wireSectionCombo = nullptr;
    QToolBar *m_simulationToolBar = nullptr;
    QLabel *m_timeLabel = nullptr;
    QAction *m_pauseAction = nullptr;
    QLabel *m_supplyLabel = nullptr;
    QAction *m_supplyCurrentsAction = nullptr;  // hides the labels in a single-phase project
    QMap<Conductor, QLabel *> m_supplyCurrents; // L1, L2, L3 and N
    QAction *m_surgeAction = nullptr;
    QTimer *m_simulationTimer = nullptr;
    int m_speed = 0; // simulated seconds per second
    QAction *m_deleteAction = nullptr;
    QAction *m_fitAction = nullptr;
    QAction *m_showCurrentsAction = nullptr;
    QAction *m_backAction = nullptr;
    QLabel *m_backLabel = nullptr; // in the canvas's corner while the back is shown
    QMenu *m_settingsMenu = nullptr;
    QMenu *m_themeMenu = nullptr;
    QAction *m_engineeringDetailsAction = nullptr;
    QMenu *m_languageMenu = nullptr;
    QAction *m_darkAction = nullptr;
    QAction *m_lightAction = nullptr;
    QMenu *m_helpMenu = nullptr;
    QAction *m_tutorialAction = nullptr;
    QAction *m_aboutAction = nullptr;
    QDockWidget *m_tutorialDock = nullptr;
    TutorialController *m_tutorial = nullptr;
    // The busiest and the quietest phase, if the balance hint is due.
    std::optional<std::pair<Conductor, Conductor>> m_imbalance;
    double m_mainRating = 0;             // A; of a three-phase project
    QString m_idleText;                  // the one shown last
    QList<SimulationEvent> m_conditions; // active, the newest last
    QString m_filePath;
    ActionGate *m_gate = nullptr;
};
