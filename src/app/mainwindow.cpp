// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/mainwindow.h"

#include "app/aboutdialog.h"
#include "app/actiongate.h"
#include "app/canvasview.h"
#include "app/currenttext.h"
#include "app/diagrampanel.h"
#include "app/editcommands.h"
#include "app/editorscene.h"
#include "app/eventtext.h"
#include "app/filesuffix.h"
#include "app/language.h"
#include "app/palettewidget.h"
#include "app/panelprint.h"
#include "app/partslistpanel.h"
#include "app/propertiespanel.h"
#include "app/resultspanel.h"
#include "app/sectiontext.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "app/tutorialcontroller.h"
#include "app/tutorialpanel.h"
#include "core/catalog.h"
#include "core/diagram.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/simulation.h"
#include "core/tutorial.h"

#include <QAction>
#include <QActionGroup>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QDockWidget>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QScreen>
#include <QStatusBar>
#include <QStatusTipEvent>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

#include <cmath>
#include <ranges>
#include <utility>

namespace {
constexpr QSize kDefaultSize(1280, 800);
constexpr QSize kFrameAllowance(20, 60);
constexpr int kPaletteWidth = 300;
constexpr int kPropertiesWidth = 230;
// The right docks while the tutorial runs; heights at the default size, in proportion otherwise.
constexpr int kTutorialWidth = 300;
constexpr int kTutorialHeight = 480;
constexpr int kTutorialPropertiesHeight = 240;
constexpr int kHintTimeout = 5000; // ms
constexpr int kTickInterval = 50;  // ms of real time between simulation steps (ADR 0008)
constexpr int kStartSpeed = 10;    // every launch, not saved
constexpr int kMaxRecentFiles = 8;

// The condition an event starts or ends: Tripped, Overloaded (any heat) or Dangerous.
SimulationEvent::Kind condition(const SimulationEvent &event)
{
    using Kind = SimulationEvent::Kind;
    if (event.kind == Kind::Cleared)
        return event.ends;
    return event.kind == Kind::Overheating ? Kind::Overloaded : event.kind;
}

// The theme's own colour without one.
void setTextColor(QLabel *label, const std::optional<QColor> &color)
{
    QPalette palette;
    if (color) {
        palette = label->palette();
        palette.setColor(QPalette::WindowText, *color);
    }
    label->setPalette(palette);
}
} // namespace

bool startsMaximized(const QSize &availableScreenSize)
{
    const QSize needed = kDefaultSize + kFrameAllowance;
    return availableScreenSize.width() < needed.width()
            || availableScreenSize.height() < needed.height();
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setObjectName(QStringLiteral("mainWindow"));

    m_project = new Project(embeddedCatalog(), this);
    m_undoStack = new QUndoStack(this);
    // Before the scene's own connections, so that the solve after a change finds the new rating.
    connect(m_project, &Project::changed, this, &MainWindow::traceBalance);
    m_scene = new EditorScene(*m_project, *m_undoStack, this);
    auto *canvas = new CanvasView(m_scene, this);
    canvas->setObjectName(QStringLiteral("canvasView"));
    setCentralWidget(canvas);
    // After the scene's own connection, so the fit sees the new enclosure.
    connect(m_project, &Project::enclosureChanged, canvas, &CanvasView::fitToPanel);
    QStatusBar *bar = statusBar();
    connect(m_scene, &EditorScene::hint, bar,
            [bar](const QString &text) { bar->showMessage(text, kHintTimeout); });
    // A wire tool's hints don't outlive it.
    const auto dropHint = [bar](bool on) {
        if (!on)
            bar->clearMessage();
    };
    connect(m_scene, &EditorScene::wireModeChanged, bar, dropHint);
    connect(m_scene, &EditorScene::handModeChanged, bar, dropHint);
    connect(bar, &QStatusBar::messageChanged, this, [this](const QString &message) {
        if (message.isEmpty())
            showIdleText();
    });
    connect(&m_scene->simulation(), &Simulation::occurred, this, &MainWindow::onEvent);
    // A hint shown by the scene's reaction to the same change stays.
    connect(m_project, &Project::changed, this, [this] {
        if (statusBar()->currentMessage() == m_idleText)
            showIdleText();
    });

    m_dock = new QDockWidget(this);
    m_dock->setObjectName(QStringLiteral("paletteDock"));
    m_palette = new PaletteWidget(embeddedCatalog(), m_dock);
    m_dock->setWidget(m_palette);
    m_dock->setFeatures(QDockWidget::DockWidgetMovable);
    addDockWidget(Qt::LeftDockWidgetArea, m_dock);
    resizeDocks({ m_dock }, { kPaletteWidth }, Qt::Horizontal);

    m_propertiesDock = new QDockWidget(this);
    m_propertiesDock->setObjectName(QStringLiteral("propertiesDock"));
    m_properties = new PropertiesPanel(*m_project, *m_undoStack, *m_scene, m_propertiesDock);
    m_propertiesDock->setWidget(m_properties);
    m_propertiesDock->setFeatures(QDockWidget::DockWidgetMovable);
    addDockWidget(Qt::RightDockWidgetArea, m_propertiesDock);
    resizeDocks({ m_propertiesDock }, { kPropertiesWidth }, Qt::Horizontal);
    connect(m_properties, &PropertiesPanel::hint, bar,
            [bar](const QString &text) { bar->showMessage(text, kHintTimeout); });

    // Under the canvas only: the side docks keep the bottom corners.
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
    m_resultsDock = new QDockWidget(this);
    m_resultsDock->setObjectName(QStringLiteral("resultsDock"));
    m_results = new ResultsPanel(*m_project, simulation(), m_resultsDock);
    m_resultsDock->setWidget(m_results);
    m_resultsDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
    addDockWidget(Qt::BottomDockWidgetArea, m_resultsDock);
    m_resultsDock->toggleViewAction()->setObjectName(QStringLiteral("resultsAction"));
    m_partsListDock = new QDockWidget(this);
    m_partsListDock->setObjectName(QStringLiteral("partsListDock"));
    m_partsList = new PartsListPanel(*m_project, m_partsListDock);
    m_partsList->setObjectName(QStringLiteral("partsListPanel"));
    m_partsListDock->setWidget(m_partsList);
    m_partsListDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
    addDockWidget(Qt::BottomDockWidgetArea, m_partsListDock);
    tabifyDockWidget(m_resultsDock, m_partsListDock);
    m_partsListDock->hide();
    m_partsListDock->toggleViewAction()->setObjectName(QStringLiteral("partsListAction"));
    connect(m_partsListDock->toggleViewAction(), &QAction::triggered, this, [this](bool shown) {
        if (shown)
            m_partsListDock->raise();
    });
    connect(m_partsListDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible && m_tutorial)
            m_tutorial->tutorial().partsListOpened();
    });
    m_diagramDock = new QDockWidget(this);
    m_diagramDock->setObjectName(QStringLiteral("diagramDock"));
    m_diagram = new DiagramPanel(*m_project, m_diagramDock);
    m_diagram->setObjectName(QStringLiteral("diagramPanel"));
    m_diagramDock->setWidget(m_diagram);
    m_diagramDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable
                               | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::BottomDockWidgetArea, m_diagramDock);
    tabifyDockWidget(m_partsListDock, m_diagramDock);
    m_diagramDock->hide();
    m_diagramDock->toggleViewAction()->setObjectName(QStringLiteral("diagramAction"));
    connect(m_diagramDock->toggleViewAction(), &QAction::triggered, this, [this](bool shown) {
        if (shown)
            m_diagramDock->raise();
    });
    connect(m_results, &ResultsPanel::objectClicked, this, [this, canvas](const QString &id) {
        if (!m_project->wire(id))
            m_scene->setBack(false); // the back is for wires only
        m_scene->select(id);
        const QRectF rect = m_scene->itemSceneRect(id);
        if (!rect.isEmpty())
            canvas->ensureVisible(rect);
    });

    m_undoAction = new QAction(this);
    m_undoAction->setObjectName(QStringLiteral("undoAction"));
    m_undoAction->setIcon(svgIcon(QStringLiteral(":/svg/ui/undo.svg"), 24));
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setEnabled(false);
    connect(m_undoStack, &QUndoStack::cleanChanged, this,
            [this](bool clean) { setWindowModified(!clean); });
    connect(m_undoAction, &QAction::triggered, this, [this] {
        if (allows({ .kind = UserAction::Kind::Undo }))
            m_undoStack->undo();
    });
    connect(m_undoStack, &QUndoStack::canUndoChanged, m_undoAction, &QAction::setEnabled);
    m_redoAction = new QAction(this);
    m_redoAction->setObjectName(QStringLiteral("redoAction"));
    m_redoAction->setIcon(svgIcon(QStringLiteral(":/svg/ui/redo.svg"), 24));
    m_redoAction->setShortcuts(
            { QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), QKeySequence(Qt::CTRL | Qt::Key_Y) });
    m_redoAction->setEnabled(false);
    connect(m_redoAction, &QAction::triggered, this, [this] {
        if (allows({ .kind = UserAction::Kind::Redo }))
            m_undoStack->redo();
    });
    connect(m_undoStack, &QUndoStack::canRedoChanged, m_redoAction, &QAction::setEnabled);

    m_wireAction = new QAction(this);
    m_wireAction->setObjectName(QStringLiteral("wireAction"));
    m_wireAction->setIcon(svgIcon(QStringLiteral(":/svg/ui/wire.svg"), 24));
    m_wireAction->setCheckable(true);
    connect(m_wireAction, &QAction::toggled, m_scene, &EditorScene::setWireMode);
    connect(m_scene, &EditorScene::wireModeChanged, m_wireAction, &QAction::setChecked);
    m_handAction = new QAction(this);
    m_handAction->setObjectName(QStringLiteral("handAction"));
    m_handAction->setIcon(svgIcon(QStringLiteral(":/svg/ui/hand-wire.svg"), 24));
    m_handAction->setCheckable(true);
    connect(m_handAction, &QAction::toggled, m_scene, &EditorScene::setHandMode);
    connect(m_scene, &EditorScene::handModeChanged, m_handAction, &QAction::setChecked);
    // A window shortcut, so that Esc reaches the tool wherever the focus is, on a section drop-down
    // say. Only while a tool is on, so that otherwise Esc still cancels a device move.
    auto *wireEscapeAction = new QAction(this);
    wireEscapeAction->setObjectName(QStringLiteral("wireEscapeAction"));
    wireEscapeAction->setShortcut(Qt::Key_Escape);
    wireEscapeAction->setEnabled(false);
    addAction(wireEscapeAction);
    const auto enableEscape = [this, wireEscapeAction] {
        wireEscapeAction->setEnabled(m_scene->isWireMode() || m_scene->isHandMode());
    };
    connect(m_scene, &EditorScene::wireModeChanged, wireEscapeAction, enableEscape);
    connect(m_scene, &EditorScene::handModeChanged, wireEscapeAction, enableEscape);
    connect(wireEscapeAction, &QAction::triggered, m_scene, &EditorScene::escapeWireTool);
    m_wireSectionCombo = new QComboBox(this);
    m_wireSectionCombo->setObjectName(QStringLiteral("wireSectionCombo"));
    m_wireSectionCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    for (double section : WireSections)
        m_wireSectionCombo->addItem(QString(), section);
    m_wireSectionCombo->setCurrentIndex(m_wireSectionCombo->findData(m_scene->wireSection()));
    connect(m_wireSectionCombo, &QComboBox::activated, this, [this](int index) {
        m_scene->setWireSection(m_wireSectionCombo->itemData(index).toDouble());
    });

    m_deleteAction = new QAction(this);
    m_deleteAction->setObjectName(QStringLiteral("deleteAction"));
    m_deleteAction->setShortcut(QKeySequence::Delete);
    m_deleteAction->setShortcutContext(Qt::WidgetShortcut);
    m_deleteAction->setEnabled(false);
    canvas->addAction(m_deleteAction);
    m_scene->setDeviceContextActions({ m_deleteAction });
    const auto updateDelete = [this] {
        m_deleteAction->setEnabled(
                !m_scene->selectedDeviceId().isEmpty() || !m_scene->selectedBusbarId().isEmpty()
                || !m_scene->selectedWireId().isEmpty() || !m_scene->selectedLoadId().isEmpty());
    };
    connect(m_scene, &QGraphicsScene::selectionChanged, this, updateDelete);
    connect(m_project, &Project::changed, this, updateDelete);
    connect(m_deleteAction, &QAction::triggered, this, [this] {
        const QString wireId = m_scene->selectedWireId();
        const QString id = m_scene->selectedDeviceId();
        const QString loadId = m_scene->selectedLoadId();
        const QString busbarId = m_scene->selectedBusbarId();
        using Kind = UserAction::Kind;
        if (!wireId.isEmpty()) {
            if (allows({ .kind = Kind::DeleteWire, .id = wireId }))
                m_undoStack->push(new RemoveWireCommand(*m_project, wireId));
        } else if (!id.isEmpty()) {
            if (allows({ .kind = Kind::DeleteDevice, .id = id }))
                m_undoStack->push(new RemoveDeviceCommand(*m_project, id));
        } else if (!busbarId.isEmpty()) {
            if (allows({ .kind = Kind::DeleteBusbar, .id = busbarId }))
                m_undoStack->push(new RemoveBusbarCommand(*m_project, busbarId));
        } else if (!loadId.isEmpty() && allows({ .kind = Kind::DeleteLoad, .id = loadId })) {
            m_undoStack->push(new RemoveLoadCommand(*m_project, loadId));
        }
    });

    m_fitAction = new QAction(this);
    m_fitAction->setObjectName(QStringLiteral("fitAction"));
    m_fitAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    connect(m_fitAction, &QAction::triggered, canvas, &CanvasView::fitToPanel);

    m_showCurrentsAction = new QAction(this);
    m_showCurrentsAction->setObjectName(QStringLiteral("showCurrentsAction"));
    m_showCurrentsAction->setCheckable(true);
    m_showCurrentsAction->setChecked(Settings::savedShowCurrents());
    m_scene->setCurrentsShown(m_showCurrentsAction->isChecked());
    connect(m_showCurrentsAction, &QAction::toggled, this, [this](bool shown) {
        m_scene->setCurrentsShown(shown);
        Settings::saveShowCurrents(shown);
    });

    m_backAction = new QAction(this);
    m_backAction->setObjectName(QStringLiteral("backAction"));
    m_backAction->setCheckable(true);
    m_backAction->setShortcut(Qt::Key_Tab);
    m_backAction->setAutoRepeat(false);
    connect(m_backAction, &QAction::triggered, this, &MainWindow::turnPanel);
    connect(m_scene, &EditorScene::backChanged, m_backAction, &QAction::setChecked);
    connect(m_scene, &EditorScene::backChanged, m_wireAction, &QAction::setDisabled);
    m_backLabel = new QLabel(canvas); // not in the viewport, which scrolls its children
    m_backLabel->setObjectName(QStringLiteral("backLabel"));
    m_backLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_backLabel->setAutoFillBackground(true);
    m_backLabel->setFrameShape(QFrame::StyledPanel);
    m_backLabel->setMargin(4);
    m_backLabel->move(8, 8);
    m_backLabel->hide();
    connect(m_scene, &EditorScene::backChanged, m_backLabel, &QWidget::setVisible);

    m_fileMenu = menuBar()->addMenu(QString());
    m_fileMenu->setObjectName(QStringLiteral("fileMenu"));
    // Shortcuts are set explicitly, as Windows has no standard Save As or Quit key.
    const auto addFileAction = [this](const QString &name, const QKeySequence &shortcut) {
        auto *action = m_fileMenu->addAction(QString());
        action->setObjectName(name);
        action->setShortcut(shortcut);
        return action;
    };
    m_newAction = addFileAction(QStringLiteral("newAction"), QKeySequence(Qt::CTRL | Qt::Key_N));
    connect(m_newAction, &QAction::triggered, this, [this] {
        if (allows({ .kind = UserAction::Kind::New }))
            newProject();
    });
    m_newThreePhaseAction = addFileAction(QStringLiteral("newThreePhaseAction"), QKeySequence());
    connect(m_newThreePhaseAction, &QAction::triggered, this, [this] {
        if (allows({ .kind = UserAction::Kind::New }))
            newProject(true);
    });
    m_openAction = addFileAction(QStringLiteral("openAction"), QKeySequence(Qt::CTRL | Qt::Key_O));
    connect(m_openAction, &QAction::triggered, this, [this] {
        if (!allows({ .kind = UserAction::Kind::Open }) || !maybeSave())
            return;
        const QString path = chooseFile(false);
        if (!path.isEmpty())
            openFile(path);
    });
    m_recentMenu = m_fileMenu->addMenu(QString());
    m_recentMenu->setObjectName(QStringLiteral("recentMenu"));
    rebuildRecentMenu();
    m_fileMenu->addSeparator();
    m_saveAction = addFileAction(QStringLiteral("saveAction"), QKeySequence(Qt::CTRL | Qt::Key_S));
    connect(m_saveAction, &QAction::triggered, this, [this] {
        if (allows({ .kind = UserAction::Kind::Save }))
            save();
    });
    m_saveAsAction = addFileAction(QStringLiteral("saveAsAction"),
                                   QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    connect(m_saveAsAction, &QAction::triggered, this, [this] {
        if (allows({ .kind = UserAction::Kind::Save }))
            saveAs();
    });
    m_fileMenu->addSeparator();
    m_exportPictureAction = addFileAction(QStringLiteral("exportPictureAction"), QKeySequence());
    connect(m_exportPictureAction, &QAction::triggered, this, &MainWindow::chooseAndExportPicture);
    m_printAction
            = addFileAction(QStringLiteral("printAction"), QKeySequence(Qt::CTRL | Qt::Key_P));
    connect(m_printAction, &QAction::triggered, this, &MainWindow::printPanel);
    m_fileMenu->addSeparator();
    m_quitAction = addFileAction(QStringLiteral("quitAction"), QKeySequence(Qt::CTRL | Qt::Key_Q));
    connect(m_quitAction, &QAction::triggered, this, &QWidget::close);

    m_editMenu = menuBar()->addMenu(QString());
    m_editMenu->setObjectName(QStringLiteral("editMenu"));
    m_editMenu->addAction(m_undoAction);
    m_editMenu->addAction(m_redoAction);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_deleteAction);
    m_viewMenu = menuBar()->addMenu(QString());
    m_viewMenu->setObjectName(QStringLiteral("viewMenu"));
    m_viewMenu->addAction(m_fitAction);
    m_viewMenu->addAction(m_showCurrentsAction);
    m_viewMenu->addAction(m_resultsDock->toggleViewAction());
    m_viewMenu->addAction(m_partsListDock->toggleViewAction());
    m_viewMenu->addAction(m_diagramDock->toggleViewAction());
    m_viewMenu->addAction(m_backAction);

    m_editToolBar = addToolBar(QString());
    m_editToolBar->setObjectName(QStringLiteral("editToolBar"));
    m_editToolBar->setMovable(false);
    m_editToolBar->addAction(m_undoAction);
    m_editToolBar->addAction(m_redoAction);
    m_editToolBar->addSeparator();
    for (QAction *tool : { m_wireAction, m_handAction }) {
        m_editToolBar->addAction(tool);
        qobject_cast<QToolButton *>(m_editToolBar->widgetForAction(tool))
                ->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }
    m_editToolBar->addWidget(m_wireSectionCombo);
    m_simulationToolBar = addToolBar(QString());
    m_simulationToolBar->setObjectName(QStringLiteral("simulationToolBar"));
    m_simulationToolBar->setMovable(false);
    m_timeLabel = new QLabel(this);
    m_timeLabel->setObjectName(QStringLiteral("timeLabel"));
    m_simulationToolBar->addWidget(m_timeLabel);
    m_simulationTimer = new QTimer(this);
    m_simulationTimer->setObjectName(QStringLiteral("simulationTimer"));
    m_simulationTimer->setInterval(kTickInterval);
    connect(m_simulationTimer, &QTimer::timeout, this,
            [this] { simulation().step(kTickInterval / 1000.0 * m_speed); });
    auto *speedGroup = new QActionGroup(this);
    const auto addSpeedAction = [&](const QString &name, int speed) {
        auto *action = m_simulationToolBar->addAction(QString());
        action->setObjectName(name);
        action->setCheckable(true);
        speedGroup->addAction(action);
        connect(action, &QAction::toggled, this, [this, speed](bool checked) {
            if (!checked)
                return;
            m_speed = speed;
            if (speed > 0)
                m_simulationTimer->start();
            else
                m_simulationTimer->stop();
        });
        return action;
    };
    m_pauseAction = addSpeedAction(QStringLiteral("pauseAction"), 0);
    m_pauseAction->setIcon(svgIcon(QStringLiteral(":/svg/ui/pause.svg"), 24));
    for (int speed : { 1, 10, 60 }) {
        QAction *action = addSpeedAction(QStringLiteral("speed%1Action").arg(speed), speed);
        action->setText(QStringLiteral("×%1").arg(speed)); // not translated
        action->setChecked(speed == kStartSpeed);
    }
    m_simulationToolBar->addSeparator();
    m_supplyLabel = new QLabel(this);
    m_supplyLabel->setObjectName(QStringLiteral("supplyVoltageLabel"));
    m_supplyLabel->setForegroundRole(QPalette::WindowText); // a toolbar would draw it as ButtonText
    m_simulationToolBar->addWidget(m_supplyLabel);
    auto *supplyCurrents = new QWidget(this);
    auto *currentsLayout = new QHBoxLayout(supplyCurrents);
    currentsLayout->setContentsMargins(12, 0, 12, 0); // no higher than the toolbar without them
    currentsLayout->setSpacing(12);
    for (const auto &[conductor, name] : { std::pair{ Conductor::L1, "phaseCurrentL1" },
                                           std::pair{ Conductor::L2, "phaseCurrentL2" },
                                           std::pair{ Conductor::L3, "phaseCurrentL3" },
                                           std::pair{ Conductor::N, "neutralCurrent" } }) {
        auto *label = new QLabel(supplyCurrents);
        label->setObjectName(QLatin1String(name));
        label->setForegroundRole(QPalette::WindowText);
        currentsLayout->addWidget(label);
        m_supplyCurrents.insert(conductor, label);
    }
    m_supplyCurrentsAction = m_simulationToolBar->addWidget(supplyCurrents);
    m_surgeAction = m_simulationToolBar->addAction(QString());
    m_surgeAction->setObjectName(QStringLiteral("surgeAction"));
    m_surgeAction->setIcon(svgIcon(QStringLiteral(":/svg/ui/surge.svg"), 24));
    m_surgeAction->setCheckable(true);
    // updateSupply() sets the button to the simulation, so a refused surge leaves it unchecked.
    connect(m_surgeAction, &QAction::triggered, this, [this] {
        if (!simulation().isSurging() && allows({ .kind = UserAction::Kind::Surge }))
            simulation().startSurge();
        updateSupply();
    });
    connect(&simulation(), &Simulation::solved, this, &MainWindow::updateSupply);

    m_settingsMenu = menuBar()->addMenu(QString());
    m_settingsMenu->setObjectName(QStringLiteral("settingsMenu"));
    m_themeMenu = m_settingsMenu->addMenu(QString());
    m_themeMenu->setObjectName(QStringLiteral("themeMenu"));
    auto *themeGroup = new QActionGroup(this);
    const auto addThemeAction = [&](const QString &name, Theme::Mode mode) {
        auto *action = m_themeMenu->addAction(QString());
        action->setObjectName(QStringLiteral("themeAction_%1").arg(name));
        action->setCheckable(true);
        action->setChecked(Theme::currentMode() == mode);
        themeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [mode] {
            Theme::apply(mode);
            Settings::saveTheme(mode);
        });
        return action;
    };
    m_darkAction = addThemeAction(QStringLiteral("dark"), Theme::Mode::Dark);
    m_lightAction = addThemeAction(QStringLiteral("light"), Theme::Mode::Light);

    m_settingsMenu->addSeparator();
    m_engineeringDetailsAction = m_settingsMenu->addAction(QString());
    m_engineeringDetailsAction->setObjectName(QStringLiteral("engineeringDetailsAction"));
    m_engineeringDetailsAction->setCheckable(true);
    m_engineeringDetailsAction->setChecked(Settings::savedEngineeringDetails());
    m_properties->setEngineeringDetails(m_engineeringDetailsAction->isChecked());
    m_palette->setEngineeringDetails(m_engineeringDetailsAction->isChecked());
    m_scene->setSupplySelectable(m_engineeringDetailsAction->isChecked());
    showResults(m_engineeringDetailsAction->isChecked());
    connect(m_engineeringDetailsAction, &QAction::toggled, this, [this](bool shown) {
        Settings::saveEngineeringDetails(shown);
        m_scene->setSupplySelectable(shown);
        m_properties->setEngineeringDetails(shown);
        m_palette->setEngineeringDetails(shown);
        showResults(shown);
    });

    m_languageMenu = menuBar()->addMenu(QString());
    m_languageMenu->setObjectName(QStringLiteral("languageMenu"));
    auto *languageGroup = new QActionGroup(this);
    for (Language language : kAllLanguages) {
        auto *action = m_languageMenu->addAction(nativeLanguageName(language));
        action->setObjectName(QStringLiteral("languageAction_%1").arg(languageCode(language)));
        action->setCheckable(true);
        action->setChecked(currentLanguage() == language);
        languageGroup->addAction(action);
        connect(action, &QAction::triggered, this, [language] {
            installLanguage(language);
            Settings::saveLanguage(language);
        });
    }

    m_helpMenu = menuBar()->addMenu(QString());
    m_helpMenu->setObjectName(QStringLiteral("helpMenu"));
    m_tutorialAction = m_helpMenu->addAction(QString());
    m_tutorialAction->setObjectName(QStringLiteral("tutorialAction"));
    // While the tutorial runs, maybeSave() doesn't ask and the tutorial starts over.
    connect(m_tutorialAction, &QAction::triggered, this, [this] {
        if (maybeSave())
            startTutorial(0);
    });
    m_aboutAction = m_helpMenu->addAction(QString());
    m_aboutAction->setObjectName(QStringLiteral("aboutAction"));
    connect(m_aboutAction, &QAction::triggered, this, [this] {
        AboutDialog dialog(this);
        dialog.exec();
    });

    retranslateUi();

    resize(kDefaultSize);
    if (startsMaximized(screen()->availableGeometry().size()))
        setWindowState(Qt::WindowMaximized);
}

// The scene refers to the project, which as the older child would otherwise be deleted first. The
// properties and results panels refer to both.
MainWindow::~MainWindow()
{
    delete m_propertiesDock;
    delete m_resultsDock;
    delete m_partsListDock;
    delete m_diagramDock;
    delete m_scene;
}

Project &MainWindow::project()
{
    return *m_project;
}

QUndoStack &MainWindow::undoStack()
{
    return *m_undoStack;
}

Simulation &MainWindow::simulation()
{
    return m_scene->simulation();
}

QString MainWindow::filePath() const
{
    return m_filePath;
}

void MainWindow::setActionGate(ActionGate *gate)
{
    m_gate = gate;
    m_scene->setActionGate(gate);
    m_properties->setActionGate(gate);
}

void MainWindow::startTutorial(int step)
{
    // The tutorial teaches the Wire tool; drawing by hand would only get in its way.
    m_scene->setHandMode(false);
    m_handAction->setEnabled(false);
    m_scene->setBack(false);
    m_backAction->setEnabled(false);
    if (!m_tutorial) {
        m_tutorialDock = new QDockWidget(this);
        m_tutorialDock->setObjectName(QStringLiteral("tutorialDock"));
        m_tutorialDock->setFeatures(QDockWidget::DockWidgetMovable);
        auto *panel = new TutorialPanel(m_tutorialDock);
        m_tutorialDock->setWidget(panel);
        addDockWidget(Qt::RightDockWidgetArea, m_tutorialDock);
        splitDockWidget(m_tutorialDock, m_propertiesDock, Qt::Vertical);
        m_tutorialDock->show(); // the layout would show it later, and skips it until then
        resizeDocks({ m_tutorialDock }, { kTutorialWidth }, Qt::Horizontal);
        resizeDocks({ m_tutorialDock, m_propertiesDock },
                    { kTutorialHeight, kTutorialPropertiesHeight }, Qt::Vertical);
        m_tutorial = new TutorialController(
                { .project = *m_project,
                  .simulation = simulation(),
                  .scene = *m_scene,
                  .undoStack = *m_undoStack,
                  .panel = *panel,
                  .palette = *m_palette,
                  .wireButton = *m_editToolBar->widgetForAction(m_wireAction),
                  .sectionCombo = *m_wireSectionCombo,
                  .surgeButton = *m_simulationToolBar->widgetForAction(m_surgeAction),
                  .pauseAction = *m_pauseAction },
                this);
        // Events of the replay that follows still show.
        connect(m_tutorial, &TutorialController::rebuilding, this, [this] {
            clearTransientState();
            showIdleText();
        });
        connect(m_tutorial, &TutorialController::stepChanged, this, [this](int newStep) {
            Settings::saveTutorialStep(newStep);
            m_results->clearLog();
        });
        connect(m_tutorial, &TutorialController::skipRequested, this, [this] {
            QMessageBox box(QMessageBox::Question, QStringLiteral("Electricity"),
                            tr("Skip the tutorial? You can start it again from Help → Tutorial."),
                            QMessageBox::Yes | QMessageBox::No, this);
            box.setObjectName(QStringLiteral("skipTutorialBox"));
            box.setDefaultButton(QMessageBox::No);
            if (box.exec() == QMessageBox::Yes)
                endTutorial(false);
        });
        connect(m_tutorial, &TutorialController::finishRequested, this,
                [this] { endTutorial(false); });
        connect(m_tutorial, &TutorialController::saveRequested, this, [this] { save(); });
        connect(m_tutorial, &TutorialController::partsListRequested, this, [this] {
            m_partsListDock->show();
            m_partsListDock->raise();
            m_tutorial->tutorial().partsListOpened();
        });
        connect(m_tutorial, &TutorialController::hint, this,
                [this](const QString &text) { statusBar()->showMessage(text, kHintTimeout); });
        setActionGate(m_tutorial);
        m_tutorialDock->setWindowTitle(tr("Tutorial"));
    }
    setFilePath(QString());
    m_palette->setThreePhase(false); // before the tutorial rings an entry of it
    m_tutorial->start(step);
}

// Called from the panel's own signals, so the controller and the dock go when control returns to
// the event loop.
void MainWindow::endTutorial(bool saved)
{
    setActionGate(nullptr);
    m_tutorial->deleteLater();
    m_tutorial = nullptr;
    m_tutorialDock->deleteLater();
    m_tutorialDock = nullptr;
    m_handAction->setEnabled(true);
    m_backAction->setEnabled(true);
    Settings::saveTutorialStep(std::nullopt);
    Settings::saveTutorialEnded(true);
    m_undoStack->clear();
    if (!saved
        && !(m_project->devices().isEmpty() && m_project->wires().isEmpty()
             && m_project->loads().isEmpty()))
        m_undoStack->resetClean();
}

void MainWindow::turnPanel(bool back)
{
    if (QGuiApplication::mouseButtons() == Qt::NoButton) {
        m_properties->sendTypedValues(); // Tab leaves the focus in the field; the value counts
        m_scene->setBack(back);
    }
    m_backAction->setChecked(m_scene->isBack());
}

bool MainWindow::isTutorialRunning() const
{
    return m_tutorial != nullptr;
}

bool MainWindow::event(QEvent *event)
{
    // Menu items without a status tip would otherwise clear the status message.
    if (event->type() == QEvent::StatusTip
        && static_cast<QStatusTipEvent *>(event)->tip().isEmpty())
        return true;
    return QMainWindow::event(event);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (maybeSave())
        event->accept();
    else
        event->ignore();
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    QMainWindow::changeEvent(event);
}

void MainWindow::retranslateUi()
{
    m_fileMenu->setTitle(tr("File"));
    m_newAction->setText(tr("New"));
    m_newThreePhaseAction->setText(tr("New three-phase panel"));
    m_openAction->setText(tr("Open…"));
    m_recentMenu->setTitle(tr("Open Recent"));
    m_saveAction->setText(tr("Save"));
    m_saveAsAction->setText(tr("Save As…"));
    m_exportPictureAction->setText(tr("Export panel picture…"));
    m_printAction->setText(tr("Print…"));
    m_quitAction->setText(tr("Quit"));
    updateTitle();
    m_editMenu->setTitle(tr("Edit"));
    m_editToolBar->setWindowTitle(tr("Edit"));
    m_undoAction->setText(tr("Undo"));
    m_redoAction->setText(tr("Redo"));
    m_wireAction->setText(tr("Wire"));
    m_wireAction->setToolTip(tr("Draw wires: click one terminal, then another."));
    m_handAction->setText(tr("Draw by hand"));
    m_handAction->setToolTip(tr("Draw a wire point by point, or move the points of any wire."));
    m_wireSectionCombo->setToolTip(tr("Section of new wires"));
    for (int i = 0; i < m_wireSectionCombo->count(); ++i) {
        const double section = m_wireSectionCombo->itemData(i).toDouble();
        m_wireSectionCombo->setItemText(i, sectionChoiceText(m_project->catalog(), section));
    }
    m_simulationToolBar->setWindowTitle(tr("Simulation"));
    m_timeLabel->setText(tr("Time"));
    m_pauseAction->setText(tr("Pause"));
    m_surgeAction->setText(tr("Voltage surge"));
    updateSupply();
    m_deleteAction->setText(tr("Delete"));
    m_viewMenu->setTitle(tr("View"));
    m_fitAction->setText(tr("Fit to window"));
    m_showCurrentsAction->setText(tr("Show currents"));
    m_backAction->setText(tr("Back of the panel"));
    m_backLabel->setText(tr("Back of the panel — Tab turns it"));
    m_backLabel->adjustSize();
    m_settingsMenu->setTitle(tr("Settings"));
    m_themeMenu->setTitle(tr("Theme"));
    m_darkAction->setText(tr("Dark"));
    m_lightAction->setText(tr("Light"));
    m_engineeringDetailsAction->setText(tr("Show engineering details"));
    m_languageMenu->setTitle(tr("Language"));
    m_helpMenu->setTitle(tr("Help"));
    m_tutorialAction->setText(tr("Tutorial"));
    m_aboutAction->setText(tr("About"));
    m_dock->setWindowTitle(tr("Components"));
    m_propertiesDock->setWindowTitle(tr("Properties"));
    m_resultsDock->setWindowTitle(tr("Results"));
    m_partsListDock->setWindowTitle(tr("Parts list"));
    m_diagramDock->setWindowTitle(tr("Single-line diagram"));
    m_scene->retranslate();
    if (m_tutorial) {
        m_tutorialDock->setWindowTitle(tr("Tutorial"));
        m_tutorial->refresh();
    }
    showIdleText();
}

// A condition per object and kind (trip, heat, danger), as an RCD can be tripped and overloaded at
// once; a new one replaces the object's old one of that kind and is the newest.
void MainWindow::onEvent(const SimulationEvent &event)
{
    m_conditions.removeIf([&event](const SimulationEvent &c) {
        return c.id == event.id && condition(c) == condition(event);
    });
    if (event.kind != SimulationEvent::Kind::Cleared)
        m_conditions.append(event);
    showIdleText();
    if (event.kind == SimulationEvent::Kind::Cleared) {
        const QString text = clearedText(*m_project, event);
        if (!text.isEmpty())
            statusBar()->showMessage(text, kHintTimeout);
    }
}

void MainWindow::updateSupply()
{
    const Simulation &live = simulation();
    QString text = tr("Supply %1 V").arg(std::lround(live.supplyVoltage()));
    if (live.isPenBroken()) {
        QStringList phases;
        for (Conductor phase : Phases)
            phases << phaseName(phase) + u' '
                            + QCoreApplication::translate("ResultsPanel", "%1 V")
                                      .arg(std::lround(live.supplyPhaseVoltage(phase)));
        text = phases.join(QStringLiteral("  "));
    }
    m_supplyLabel->setText(text);
    setTextColor(m_supplyLabel, live.isSurging() ? std::optional<QColor>(Qt::red) : std::nullopt);
    m_surgeAction->setChecked(live.isSurging());

    m_supplyCurrentsAction->setVisible(m_project->threePhase());
    const QString surgeTip = tr(
            "Raises the supply to 350 V for 10 s, as when the neutral breaks in the building.");
    // The currents of three phases leave no room for the button's text in a 1280 px window, so its
    // tooltip says it.
    qobject_cast<QToolButton *>(m_simulationToolBar->widgetForAction(m_surgeAction))
            ->setToolButtonStyle(m_project->threePhase() ? Qt::ToolButtonIconOnly
                                                         : Qt::ToolButtonTextBesideIcon);
    m_surgeAction->setToolTip(m_project->threePhase() ? m_surgeAction->text() + u'\n' + surgeTip
                                                      : surgeTip);
    if (!m_project->threePhase())
        return;
    for (const auto &[conductor, label] : std::as_const(m_supplyCurrents).asKeyValueRange()) {
        const double current = live.supplyCurrent(conductor);
        label->setText(conductorLetter(conductor) + u' ' + currentText(current));
        const bool over = isPhase(conductor) && current > m_mainRating;
        setTextColor(label, over ? std::optional(Theme::overloadedColor()) : std::nullopt);
    }
}

void MainWindow::traceBalance()
{
    m_imbalance.reset();
    if (!m_project->threePhase())
        return;
    const Diagram diagram = traceDiagram(*m_project);
    m_imbalance = phaseImbalance(diagram);
    m_mainRating = mainRating(*m_project, diagram);
}

// The newest condition whose object still exists, else the balance hint, else "Ready".
void MainWindow::showIdleText()
{
    QString text = m_imbalance
            ? tr("%1 has the most connected. Move a line to %2.")
                      .arg(phaseName(m_imbalance->first), phaseName(m_imbalance->second))
            : tr("Ready");
    for (const auto &condition : std::views::reverse(std::as_const(m_conditions))) {
        const QString id = condition.id;
        if (id == SupplyBreakerId || m_project->device(id) || m_project->wire(id)
            || m_project->load(id)) {
            text = eventText(*m_project, condition);
            break;
        }
    }
    m_idleText = text;
    statusBar()->showMessage(text);
}

// While the tutorial runs, its project is rebuilt at every step: there is nothing to lose yet.
bool MainWindow::maybeSave()
{
    if (isTutorialRunning())
        return true;
    // A shortcut leaves the focus in the field where a value may still be typed; it counts.
    m_properties->sendTypedValues();
    if (m_undoStack->isClean())
        return true;
    const QString text = m_filePath.isEmpty()
            ? tr("Save changes to the new project?")
            : tr("Save changes to %1?").arg(QFileInfo(m_filePath).fileName());
    QMessageBox box(QMessageBox::Question, QStringLiteral("Electricity"), text,
                    QMessageBox::NoButton, this);
    box.setObjectName(QStringLiteral("saveChangesBox"));
    QAbstractButton *saveButton = box.addButton(tr("Save"), QMessageBox::AcceptRole);
    saveButton->setObjectName(QStringLiteral("saveChangesSave"));
    QAbstractButton *discardButton = box.addButton(tr("Don't Save"), QMessageBox::DestructiveRole);
    discardButton->setObjectName(QStringLiteral("saveChangesDiscard"));
    QAbstractButton *cancelButton = box.addButton(tr("Cancel"), QMessageBox::RejectRole);
    cancelButton->setObjectName(QStringLiteral("saveChangesCancel"));
    box.setDefaultButton(qobject_cast<QPushButton *>(saveButton));
    box.setEscapeButton(cancelButton);
    box.exec();
    if (box.clickedButton() == saveButton)
        return save();
    return box.clickedButton() == discardButton;
}

void MainWindow::newProject(bool threePhase)
{
    if (!maybeSave())
        return;
    Project project(m_project->catalog());
    if (threePhase) {
        [[maybe_unused]] const bool supplied
                = project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId));
        Q_ASSERT(supplied);
        [[maybe_unused]] const bool enclosed
                = project.setEnclosure(QString::fromLatin1(Project::ThreePhaseEnclosureId));
        Q_ASSERT(enclosed);
    }
    takeOver(project, {}, QString());
}

// A file that can't be opened leaves the window's project as it was.
void MainWindow::openFile(const QString &path)
{
    Project opened(m_project->catalog());
    const OpenResult result = openProject(path, opened);
    const QString name = QFileInfo(path).fileName();
    switch (result.status) {
    case OpenResult::Status::Opened:
        break;
    case OpenResult::Status::NewerVersion:
        showFileError(tr("%1 was saved by a newer version of Electricity. Update the app to open "
                         "it.")
                              .arg(name));
        return;
    case OpenResult::Status::NotPanelFile:
    case OpenResult::Status::Refused:
        showFileError(tr("%1 is not an Electricity panel file, or it is damaged.").arg(name));
        return;
    }
    Settings::saveFileFolder(QFileInfo(path).absolutePath());
    addRecentFile(path);
    takeOver(opened, result.on, path);
}

// The old conditions go before the new contents arrive, whose solve may trip a device at once. The
// scene keeps items whose ids come back, and a wire start whose terminal does, so the selection and
// a wire in progress go first too.
void MainWindow::takeOver(const Project &source, const QStringList &on, const QString &path)
{
    clearTransientState();
    m_scene->setBack(false);
    simulation().reset(on);
    m_project->replace(source);
    m_palette->setThreePhase(m_project->threePhase());
    m_undoStack->clear();
    setFilePath(path);
    showIdleText();
    updateSupply();
}

void MainWindow::clearTransientState()
{
    m_scene->clearSelection();
    if (!m_scene->wireStart().isEmpty())
        m_scene->escapeWireTool(); // the tool stays on
    m_conditions.clear();
    m_results->clearLog();
}

void MainWindow::showResults(bool shown)
{
    m_resultsDock->setVisible(shown);
    m_resultsDock->toggleViewAction()->setVisible(shown);
}

bool MainWindow::save()
{
    return m_filePath.isEmpty() ? saveAs() : saveTo(m_filePath);
}

bool MainWindow::saveAs()
{
    QString path = chooseFile(true);
    if (path.isEmpty())
        return false;
    path = withSuffix(this, path, QStringLiteral("panel"));
    if (path.isEmpty())
        return false;
    return saveTo(path);
}

bool MainWindow::saveTo(const QString &path)
{
    m_properties->sendTypedValues(); // see maybeSave()
    QString error;
    if (!saveProject(path, *m_project, simulation().switchedOn(), error)) {
        showFileError(tr("Can't save %1: %2").arg(QFileInfo(path).fileName(), error));
        return false;
    }
    m_undoStack->setClean();
    Settings::saveFileFolder(QFileInfo(path).absolutePath());
    addRecentFile(path);
    setFilePath(path);
    if (m_tutorial)
        endTutorial(true);
    return true;
}

bool MainWindow::exportPanelPicture(const QString &path)
{
    PanelPrint print(*m_project, projectName(), QDate::currentDate());
    const QString error = path.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)
            ? print.writePng(path)
            : print.writePdf(path);
    if (!error.isEmpty())
        showFileError(tr("Can't save %1: %2").arg(QFileInfo(path).fileName(), error));
    return error.isEmpty();
}

void MainWindow::chooseAndExportPicture()
{
    const QString pdfFilter = tr("PDF files (*.pdf)");
    const QString pngFilter = tr("PNG images (*.png)");
    QFileDialog dialog(this, tr("Export panel picture"),
                       Settings::savedFileFolder() + QLatin1Char('/')
                               + tr("%1 - panel").arg(projectName()) + QStringLiteral(".pdf"));
    dialog.setObjectName(QStringLiteral("exportPictureDialog"));
    dialog.setNameFilters({ pdfFilter, pngFilter });
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    // No default suffix: filterSelected comes only from the user's choice, not selectNameFilter(),
    // so the suffix is settled below from the typed name and the selected filter.
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString typed = dialog.selectedFiles().value(0);
    // A typed .pdf or .png decides; anything else takes the selected filter's.
    const QString typedSuffix = QFileInfo(typed).suffix().toLower();
    const QString suffix
            = typedSuffix == QStringLiteral("pdf") || typedSuffix == QStringLiteral("png")
            ? typedSuffix
            : (dialog.selectedNameFilter() == pngFilter ? QStringLiteral("png")
                                                        : QStringLiteral("pdf"));
    const QString path = withSuffix(this, typed, suffix);
    if (path.isEmpty())
        return;
    if (exportPanelPicture(path))
        Settings::saveFileFolder(QFileInfo(path).absolutePath());
}

void MainWindow::printPanel()
{
    PanelPrint print(*m_project, projectName(), QDate::currentDate());
    QPrinter printer(QPrinter::HighResolution);
    printer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), print.orientation(),
                                      QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter));
    printer.setDocName(tr("%1 - panel").arg(projectName()));
    QPrintDialog dialog(&printer, this);
    dialog.setObjectName(QStringLiteral("printDialog"));
    if (dialog.exec() == QDialog::Accepted && !print.print(printer))
        showFileError(tr("Couldn't print the panel."));
}

QString MainWindow::projectName() const
{
    return m_filePath.isEmpty() ? tr("Untitled") : QFileInfo(m_filePath).completeBaseName();
}

void MainWindow::setFilePath(const QString &path)
{
    m_filePath = path;
    const QString name = path.isEmpty() ? QString() : QFileInfo(path).completeBaseName();
    m_partsList->setProjectName(name);
    m_diagram->setProjectName(name);
    updateTitle();
}

void MainWindow::updateTitle()
{
    const QString name = m_filePath.isEmpty() ? tr("Untitled") : QFileInfo(m_filePath).fileName();
    setWindowTitle(name + QStringLiteral("[*] — Electricity"));
}

// The system's dialog where there is one; with the default suffix the dialog itself adds .panel
// before it asks whether to replace a file.
QString MainWindow::chooseFile(bool save)
{
    QFileDialog dialog(this, save ? tr("Save As") : tr("Open"), Settings::savedFileFolder(),
                       tr("Panel projects (*.panel)"));
    if (save) {
        dialog.setObjectName(QStringLiteral("saveDialog"));
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix(QStringLiteral("panel"));
    } else {
        dialog.setObjectName(QStringLiteral("openDialog"));
        dialog.setFileMode(QFileDialog::ExistingFile);
    }
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.selectedFiles().value(0);
}

void MainWindow::showFileError(const QString &text)
{
    QMessageBox box(QMessageBox::Warning, QStringLiteral("Electricity"), text, QMessageBox::Ok,
                    this);
    box.setObjectName(QStringLiteral("fileErrorBox"));
    box.exec();
}

void MainWindow::addRecentFile(const QString &path)
{
    const QString absolute = QFileInfo(path).absoluteFilePath();
    QStringList files = Settings::savedRecentFiles();
    files.removeAll(absolute);
    files.prepend(absolute);
    while (files.size() > kMaxRecentFiles)
        files.removeLast();
    Settings::saveRecentFiles(files);
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
    m_recentMenu->clear();
    const QStringList files = Settings::savedRecentFiles();
    for (const QString &path : files) {
        QAction *action = m_recentMenu->addAction(QFileInfo(path).fileName());
        action->setStatusTip(QDir::toNativeSeparators(path));
        connect(action, &QAction::triggered, this, [this, path] {
            if (!allows({ .kind = UserAction::Kind::Open }))
                return;
            if (!QFileInfo::exists(path)) {
                showFileError(tr("Can't find %1; it was moved or deleted.")
                                      .arg(QFileInfo(path).fileName()));
                QStringList left = Settings::savedRecentFiles();
                left.removeAll(path);
                Settings::saveRecentFiles(left);
                rebuildRecentMenu();
                return;
            }
            if (maybeSave())
                openFile(path);
        });
    }
    m_recentMenu->setEnabled(!files.isEmpty());
}

bool MainWindow::allows(UserAction action)
{
    const QString refusal = m_gate ? m_gate->refusal(action) : QString();
    if (!refusal.isEmpty())
        statusBar()->showMessage(refusal, kHintTimeout);
    return refusal.isEmpty();
}
