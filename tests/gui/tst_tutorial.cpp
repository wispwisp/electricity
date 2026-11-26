// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/ringoverlay.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "app/tutorialcontroller.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/tutorial.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDeadlineTimer>
#include <QDockWidget>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QUndoCommand>
#include <QUndoStack>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>

namespace {
constexpr int kModalTimeout = 5000; // ms

// Runs trigger, and callback on the first modal T of that object name that shows meanwhile
// (checked every 10 ms). Returns whether one showed. A modal the callback leaves open is closed;
// if none shows within kModalTimeout, whatever modal is open is closed instead, so a failed check
// cannot hang the test. As in tst_files.
template<typename T>
bool onModal(const std::function<void(T &)> &callback, const std::function<void()> &trigger,
             const char *name)
{
    bool found = false;
    QTimer timer;
    const QDeadlineTimer deadline(kModalTimeout);
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        QWidget *modal = QApplication::activeModalWidget();
        auto *dialog = qobject_cast<T *>(modal);
        if (dialog && dialog->objectName() == QLatin1String(name)) {
            timer.stop();
            found = true;
            callback(*dialog);
            if (dialog->isVisible())
                dialog->close();
        } else if (deadline.hasExpired()) {
            timer.stop();
            if (modal)
                modal->close();
        }
    });
    timer.start(10);
    trigger();
    return found;
}

// Runs trigger, closing every modal dialog that shows meanwhile; whether one showed.
bool opensDialog(const std::function<void()> &trigger)
{
    bool shown = false;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &timer, [&shown] {
        if (QWidget *modal = QApplication::activeModalWidget()) {
            shown = true;
            modal->close();
        }
    });
    timer.start(10);
    trigger();
    return shown;
}

// QTest::keyClicks handles ASCII only; as in tst_files.
void typeText(QWidget *widget, const QString &text)
{
    for (const QChar c : text) {
        if (c.unicode() < 0x80)
            QTest::keyClicks(widget, QString(c));
        else
            QTest::sendKeyEvent(QTest::Click, widget, Qt::Key_unknown, QString(c), Qt::NoModifier);
    }
}

// Types the path into the dialog's file name field and presses Enter, as a user does.
void typeInFileDialog(QFileDialog &dialog, const QString &path)
{
    QVERIFY(QTest::qWaitForWindowActive(&dialog));
    auto *edit = qobject_cast<QLineEdit *>(dialog.focusWidget());
    QVERIFY(edit);
    typeText(edit, path);
    QTest::keyClick(edit, Qt::Key_Return);
}

QString tutorialText(const QString &source)
{
    return QCoreApplication::translate("Tutorial", source.toUtf8().constData());
}
} // namespace

class TestTutorial : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void startShowsStepOne();
    void nextDoesTheStepThenGoesOn();
    void refusalsSayWhy();
    void nextDrawsWiresAndBackRebuildsBurns();
    void backDropsStaleConditions();
    void helpTutorialRestartsWhileRunning();
    void wireInstructionFollowsTheToolbar();
    void shortcutsAreLocked_data();
    void shortcutsAreLocked();
    void languageSwitchKeepsTheStep();
    void pausedWaitSaysSoAndNextStillWorks();
    void lastStepOffersSave();
    void quitDuringTutorialDoesNotAsk();
    void helpTutorialAsksFirst();
    void skipAsksAndEnds();
    void skipNoKeepsGoing();
    void finishWithoutSaving();
    void saveAtTheEnd();
    void progressIsSaved();
    void launchResumesAtTheSavedStep();
    void resumeOutOfRangeStartsOver();
    void launchStartsWhenNeverEnded();
    void launchDoesNothingWhenEnded();
    void helpTutorialCancelKeepsTheProject();
    void firstLaunchOpensTheTutorial();
    void refusalOnADoneStepPointsAtNext();
    void ringsFollowTheNextAction();
    void ringsMarkEachKind();
    void waitHasNoRing();
    void wireToolTurnsOffWhenNotWiring();
    void overlayLetsClicksThrough();
    void overlayRingsFollowTheirTargets();
    void ringsGoWithTheTutorial();
    void socketRingIsInView();
    void lampSpotRingIsInView();
    void wireToolRefusalSaysWhy();
    void sameRingsLeaveThePanAlone();
    void fitAfterTheTutorialFitsThePanel();

private:
    // startTutorial(step), 0-based; false if no controller came of it.
    [[nodiscard]] bool start(int step);
    [[nodiscard]] Tutorial &tutorial() const;
    // The id of a script reference: "QF1" → "d1".
    [[nodiscard]] QString id(const QString &reference) const;
    // Whether a wire joins the two terminal references, in either direction, at the section.
    [[nodiscard]] bool hasWire(const QString &from, const QString &to, double section) const;
    // The text of a label of the tutorial panel; "" if there is none.
    [[nodiscard]] QString text(const char *label) const;
    [[nodiscard]] QString instruction() const;
    [[nodiscard]] QString message() const;
    void click(const char *button);
    void clickToolButton(const char *toolBar, const char *action);
    // Help → Tutorial.
    void chooseTutorial();
    void chooseSection(double section);
    void drop(const QString &presetId, int module, int modules);
    void clickTerminal(const QString &terminalId);
    void clickHandle(const QString &deviceId);
    QMenu *openLoadMenu(const QString &loadId);
    // The area around the enclosure, where loads go.
    void zoomOut();
    // The window as f11-panel-<step>.png, after the posted relayouts.
    void screenshot(const QString &step);
    // The same in the light theme, as f11-panel-<step>-light.png; then dark again.
    void lightScreenshot(const QString &step);
    // The window as f11-rings-<step>.png, and in the light theme as f11-rings-<step>-light.png.
    void ringScreenshots(const QString &step);
    [[nodiscard]] QWidget *toolButton(const char *toolBar, const char *action) const;
    // The scene ring around a terminal reference: 12×12, centred on the terminal.
    [[nodiscard]] QRectF terminalSquare(const QString &terminal) const;
    // The window's rows, at column x of its grab, painted in the ring's colour.
    [[nodiscard]] QList<int> ringRows(int x) const;
    // Whether the overlay paints a ring just above and just below the rect, in window coordinates.
    [[nodiscard]] bool ringedAt(const QRect &rect) const;
    // Whether the one scene ring, stroke included, lies fully inside the canvas viewport.
    [[nodiscard]] bool sceneRingInView() const;
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
    TutorialController *controller = nullptr;
};

void TestTutorial::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestTutorial::init()
{
    clearSettings();
    Settings::saveLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = named<CanvasView>("canvasView");
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
    palette = named<PaletteWidget>("paletteTree");
    QVERIFY(palette);
}

// Also when a test fails midway, the next one starts in English and in the dark theme.
void TestTutorial::cleanup()
{
    window.reset();
    controller = nullptr;
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

bool TestTutorial::start(int step)
{
    window->startTutorial(step);
    QCoreApplication::processEvents(); // the dock's layout is posted
    controller = window->findChild<TutorialController *>();
    return controller != nullptr;
}

Tutorial &TestTutorial::tutorial() const
{
    return controller->tutorial();
}

QString TestTutorial::id(const QString &reference) const
{
    return tutorial().objectId(reference);
}

bool TestTutorial::hasWire(const QString &from, const QString &to, double section) const
{
    const QString a = tutorial().terminalId(from);
    const QString b = tutorial().terminalId(to);
    return std::ranges::any_of(window->project().wires(), [&](const Wire &w) {
        return ((w.from == a && w.to == b) || (w.from == b && w.to == a)) && w.section == section;
    });
}

QString TestTutorial::text(const char *label) const
{
    const auto *widget = named<QLabel>(label);
    return widget ? widget->text() : QString();
}

QString TestTutorial::instruction() const
{
    return text("tutorialInstructionLabel");
}

QString TestTutorial::message() const
{
    return window->statusBar()->currentMessage();
}

void TestTutorial::click(const char *button)
{
    auto *widget = named<QPushButton>(button);
    QVERIFY2(widget, button);
    QTest::mouseClick(widget, Qt::LeftButton);
}

void TestTutorial::clickToolButton(const char *toolBar, const char *action)
{
    QWidget *button = named<QToolBar>(toolBar)->widgetForAction(named<QAction>(action));
    QVERIFY2(button, action);
    QTest::mouseClick(button, Qt::LeftButton);
}

void TestTutorial::chooseTutorial()
{
    auto *helpMenu = named<QMenu>("helpMenu");
    QVERIFY(helpMenu);
    clickMenuBarItem(*window, helpMenu);
    clickMenuItem(helpMenu, named<QAction>("tutorialAction"));
}

void TestTutorial::chooseSection(double section)
{
    auto *combo = named<QComboBox>("wireSectionCombo");
    chooseComboItem(combo, combo->itemText(combo->findData(section)));
}

void TestTutorial::drop(const QString &presetId, int module, int modules)
{
    dropPreset(canvas, palette, presetId,
               viewportPoint(canvas, scene->slotRect(0, module, modules).center()));
}

void TestTutorial::clickTerminal(const QString &terminalId)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->terminalPos(terminalId)));
}

void TestTutorial::clickHandle(const QString &deviceId)
{
    const auto *item = dynamic_cast<DeviceItem *>(sceneItem(scene, deviceId));
    QVERIFY2(item, qPrintable(deviceId));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, item->mapToScene(item->handleRect().center())));
}

QMenu *TestTutorial::openLoadMenu(const QString &loadId)
{
    const auto *item = dynamic_cast<LoadItem *>(sceneItem(scene, loadId));
    if (!item)
        return nullptr;
    QTest::mouseClick(
            canvas->viewport(), Qt::RightButton, {},
            viewportPoint(canvas, item->mapToScene(item->shape().boundingRect().center())));
    auto *menu = named<QMenu>("deviceContextMenu");
    if (menu)
        static_cast<void>(QTest::qWaitFor([menu] { return menu->isVisible(); }));
    return menu;
}

void TestTutorial::zoomOut()
{
    canvas->setTransform(QTransform::fromScale(0.6, 0.6));
    canvas->centerOn(QPointF(140, 300));
}

void TestTutorial::screenshot(const QString &step)
{
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, QStringLiteral("f11-panel"), step));
}

void TestTutorial::lightScreenshot(const QString &step)
{
    Theme::apply(Theme::Mode::Light);
    screenshot(step + QStringLiteral("-light"));
    Theme::apply(Theme::Mode::Dark);
}

void TestTutorial::ringScreenshots(const QString &step)
{
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, QStringLiteral("f11-rings"), step));
    Theme::apply(Theme::Mode::Light);
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, QStringLiteral("f11-rings"), step + QStringLiteral("-light")));
    Theme::apply(Theme::Mode::Dark);
}

QWidget *TestTutorial::toolButton(const char *toolBar, const char *action) const
{
    return named<QToolBar>(toolBar)->widgetForAction(named<QAction>(action));
}

QRectF TestTutorial::terminalSquare(const QString &terminal) const
{
    return { scene->terminalPos(tutorial().terminalId(terminal)) - QPointF(6, 6), QSizeF(12, 12) };
}

QList<int> TestTutorial::ringRows(int x) const
{
    const QImage image = window->grab().toImage();
    QList<int> rows;
    for (int y = 0; y < image.height(); ++y) {
        if (image.pixelColor(x, y) == Theme::ringColor())
            rows << y;
    }
    return rows;
}

bool TestTutorial::ringedAt(const QRect &rect) const
{
    constexpr int reach = 8; // from the rect to the far side of its ring
    const QList<int> rows = ringRows(rect.center().x());
    const auto near = [&rows](int from, int to) {
        return std::ranges::any_of(rows, [&](int y) { return y >= from && y <= to; });
    };
    return near(rect.top() - reach, rect.top() - 1)
            && near(rect.bottom() + 1, rect.bottom() + reach);
}

bool TestTutorial::sceneRingInView() const
{
    const QGraphicsItem *ring = sceneItem(scene, QStringLiteral("tutorialRing"));
    return ring && countItems(scene, QStringLiteral("tutorialRing")) == 1
            && canvas->viewport()->rect().contains(
                    canvas->mapFromScene(ring->sceneBoundingRect()).boundingRect());
}

void TestTutorial::startShowsStepOne()
{
    QVERIFY(!window->isTutorialRunning());
    QVERIFY(!named<QDockWidget>("tutorialDock"));
    QVERIFY(start(0));
    auto *dock = named<QDockWidget>("tutorialDock");
    QVERIFY(dock);
    QVERIFY(dock->isVisible());
    QCOMPARE(window->dockWidgetArea(dock), Qt::RightDockWidgetArea);
    QVERIFY(dock->geometry().bottom() <= named<QDockWidget>("propertiesDock")->geometry().top());
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 1 of 18"));
    QVERIFY(!named<QPushButton>("tutorialBackButton")->isEnabled());
    QCOMPARE(text("tutorialTitleLabel"), embeddedTutorial().at(0).title);
    QCOMPARE(text("tutorialTextLabel"), embeddedTutorial().at(0).text);
    QCOMPARE(instruction(), QStringLiteral("Done. Press Next to go on."));
    QCOMPARE(named<QPushButton>("tutorialNextButton")->text(), QStringLiteral("Next"));
    QVERIFY(!named<QPushButton>("tutorialSaveButton")->isVisible());
    QVERIFY(named<QPushButton>("tutorialSkipButton")->isVisible());
    QVERIFY(window->isTutorialRunning());
    QVERIFY(window->windowTitle().startsWith(QStringLiteral("Untitled[*]")));
    screenshot(QStringLiteral("step1"));
    lightScreenshot(QStringLiteral("step1"));
}

void TestTutorial::nextDoesTheStepThenGoesOn()
{
    Project &project = window->project();
    QVERIFY(start(0));
    click("tutorialNextButton");
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 2 of 18"));
    QVERIFY(project.devices().isEmpty());
    QCOMPARE(instruction(), QStringLiteral("Drag Breaker 2P C40 onto the ringed place."));

    click("tutorialNextButton");
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 2 of 18"));
    QCOMPARE(project.devices().size(), 1);
    QCOMPARE(project.designation(project.devices()[0].id), QStringLiteral("QF1"));
    QCOMPARE(project.devices()[0].module, 0);
    QCOMPARE(instruction(), tutorialText(embeddedTutorial().at(1).result));
    screenshot(QStringLiteral("result"));

    click("tutorialNextButton");
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 3 of 18"));
    QVERIFY(named<QPushButton>("tutorialBackButton")->isEnabled());
    // The learner places KV1, which the undo history records.
    drop("voltage-relay-63", 2, 2);
    QCOMPARE(project.devices().size(), 2);
    QCOMPARE(window->undoStack().count(), 1);

    click("tutorialBackButton");
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 2 of 18"));
    QVERIFY(project.devices().isEmpty());
    QCOMPARE(window->undoStack().count(), 0);
}

void TestTutorial::refusalsSayWhy()
{
    Project &project = window->project();
    QVERIFY(start(1));
    drop("breaker-1p-c10", 0, 1);
    QCOMPARE(message(), QStringLiteral("Not now: Drag Breaker 2P C40 onto the ringed place."));
    QVERIFY(project.devices().isEmpty());
    drop("breaker-2p-c40", 4, 2);
    QCOMPARE(message(), QStringLiteral("Put it on the ringed place."));
    QVERIFY(project.devices().isEmpty());
    drop("breaker-2p-c40", 0, 2);
    QCOMPARE(project.devices().size(), 1);
    QCOMPARE(project.devices()[0].module, 0);
    QVERIFY(tutorial().isStepDone());

    QVERIFY(start(5));
    clickToolButton("editToolBar", "wireAction");
    QVERIFY(scene->isWireMode());
    QCOMPARE(scene->wireSection(), 2.5);
    clickTerminal(QStringLiteral("supply:L"));
    QCOMPARE(message(), QStringLiteral("Choose 10 mm² first."));
    QVERIFY(scene->wireStart().isEmpty());
}

void TestTutorial::nextDrawsWiresAndBackRebuildsBurns()
{
    QVERIFY(start(5));
    QVERIFY(window->project().wires().isEmpty());
    click("tutorialNextButton");
    QCOMPARE(window->project().wires().size(), 3);
    QVERIFY(hasWire(QStringLiteral("supply:L"), QStringLiteral("QF1:1"), 10));
    QVERIFY(hasWire(QStringLiteral("supply:N"), QStringLiteral("QF1:3"), 10));
    QVERIFY(hasWire(QStringLiteral("supply:PE"), QStringLiteral("pebar:1"), 10));
    QVERIFY(tutorial().isStepDone());

    QVERIFY(start(16));
    click("tutorialBackButton");
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 16 of 18"));
    QVERIFY(hasWire(QStringLiteral("QF1:2"), QStringLiteral("QD1:1"), 10));
    for (const char *load :
         { "ceiling-lamp#1", "ceiling-lamp#2", "tv#1", "air-conditioner#1", "microwave#1" })
        QVERIFY2(window->simulation().isBurned(id(QString::fromLatin1(load))), load);
    QVERIFY(!window->simulation().isBurned(id(QStringLiteral("kettle#1"))));
    QCOMPARE(instruction(),
             QStringLiteral("Select the wire from QF1 2 to QD1 1 and press Delete."));
    screenshot(QStringLiteral("burned"));
}

// Back rebuilds the project like Open: a trip from before Back doesn't stay in the status bar,
// though QF3's id exists again after the replay.
void TestTutorial::backDropsStaleConditions()
{
    QVERIFY(start(12));
    zoomOut();
    QMenu *menu = openLoadMenu(id(QStringLiteral("socket#1")));
    QVERIFY(menu && menu->isVisible());
    clickMenuItem(menu, named<QAction>("shortCircuitAction"));
    QCOMPARE(window->simulation().tripCause(id(QStringLiteral("QF3"))), TripCause::ShortCircuit);
    QVERIFY2(message().startsWith(QStringLiteral("QF3 tripped")), qPrintable(message()));

    click("tutorialBackButton");
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 12 of 18"));
    QVERIFY2(!message().contains(QStringLiteral("QF3")), qPrintable(message()));
}

void TestTutorial::helpTutorialRestartsWhileRunning()
{
    Project &project = window->project();
    QVERIFY(start(6));
    // The learner draws the first wire, so there are unsaved changes.
    clickToolButton("editToolBar", "wireAction");
    chooseSection(10);
    clickTerminal(tutorial().terminalId(QStringLiteral("QF1:2")));
    clickTerminal(tutorial().terminalId(QStringLiteral("KV1:1")));
    QCOMPARE(project.wires().size(), 4);
    QVERIFY(window->isWindowModified());

    QVERIFY(!opensDialog([this] { chooseTutorial(); }));
    QVERIFY(window->isTutorialRunning());
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 1 of 18"));
    QVERIFY(project.devices().isEmpty());
    QVERIFY(project.wires().isEmpty());
    QVERIFY(project.loads().isEmpty());
}

void TestTutorial::wireInstructionFollowsTheToolbar()
{
    QVERIFY(start(5));
    QCOMPARE(instruction(), QStringLiteral("Turn on the Wire tool."));
    clickToolButton("editToolBar", "wireAction");
    QCOMPARE(instruction(), QStringLiteral("Choose 10 mm² in the toolbar."));
    chooseSection(10);
    QCOMPARE(instruction(), QStringLiteral("Click Supply L, then QF1 1."));
    screenshot(QStringLiteral("wire"));
    clickToolButton("editToolBar", "wireAction");
    QCOMPARE(instruction(), QStringLiteral("Turn on the Wire tool."));
}

void TestTutorial::shortcutsAreLocked_data()
{
    QTest::addColumn<Qt::Key>("key");
    QTest::newRow("Ctrl+Z") << Qt::Key_Z;
    QTest::newRow("Ctrl+Y") << Qt::Key_Y;
    QTest::newRow("Ctrl+N") << Qt::Key_N;
    QTest::newRow("Ctrl+O") << Qt::Key_O;
    QTest::newRow("Ctrl+S") << Qt::Key_S;
}

void TestTutorial::shortcutsAreLocked()
{
    QFETCH(Qt::Key, key);
    Project &project = window->project();
    QVERIFY(start(2));
    QCOMPARE(project.devices().size(), 1);
    // Something to undo and something to redo, so that both actions are enabled and their
    // shortcuts reach the gate; the tutorial leaves the history empty.
    window->undoStack().push(new QUndoCommand);
    window->undoStack().push(new QUndoCommand);
    window->undoStack().undo();
    QVERIFY(named<QAction>("undoAction")->isEnabled());
    QVERIFY(named<QAction>("redoAction")->isEnabled());
    window->statusBar()->clearMessage();

    QVERIFY(!opensDialog([&] { QTest::keyClick(window.get(), key, Qt::ControlModifier); }));
    QCOMPARE(message(), QStringLiteral("Not during the tutorial: finish or skip it first."));
    QCOMPARE(window->undoStack().index(), 1);
    QCOMPARE(project.devices().size(), 1);
    QCOMPARE(project.designation(project.devices()[0].id), QStringLiteral("QF1"));
    QVERIFY(window->isTutorialRunning());
}

void TestTutorial::languageSwitchKeepsTheStep()
{
    QVERIFY(start(5));
    auto *languageMenu = named<QMenu>("languageMenu");
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu, named<QAction>("languageAction_ru"));
    QCOMPARE(currentLanguage(), Language::Russian);
    QCOMPARE(tutorial().step(), 5);
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Шаг 6 из 18"));
    const TutorialStep &step = embeddedTutorial().at(5);
    QCOMPARE(text("tutorialTitleLabel"), tutorialText(step.title));
    QVERIFY(text("tutorialTitleLabel") != step.title);
    QCOMPARE(text("tutorialTextLabel"), tutorialText(step.text));
    QVERIFY2(instruction().startsWith(QStringLiteral("Выберите"))
                     || instruction().startsWith(QStringLiteral("Включите")),
             qPrintable(instruction()));
    QCOMPARE(named<QPushButton>("tutorialNextButton")->text(), QStringLiteral("Далее"));
    screenshot(QStringLiteral("ru"));
    lightScreenshot(QStringLiteral("ru"));
}

// Next on a step with a wait left performs the wait and the rest of the step, paused or not.
void TestTutorial::pausedWaitSaysSoAndNextStillWorks()
{
    QVERIFY(start(10));
    // At ×1, KV1's 5 s start-up delay outlasts the clicks below.
    clickToolButton("simulationToolBar", "speed1Action");
    const QString kv1 = id(QStringLiteral("KV1"));
    clickHandle(id(QStringLiteral("QF1")));
    QVERIFY(window->simulation().isOn(id(QStringLiteral("QF1"))));
    QCOMPARE(instruction(), QStringLiteral("Wait: KV1 switches on by itself."));
    clickToolButton("simulationToolBar", "pauseAction");
    QVERIFY(instruction().endsWith(QStringLiteral("Time is paused: press ×10.")));
    QCOMPARE(instruction(),
             QStringLiteral("Wait: KV1 switches on by itself. Time is paused: press ×10."));
    QVERIFY(window->simulation().relayState(kv1) != RelayState::Closed);
    screenshot(QStringLiteral("paused"));

    click("tutorialNextButton");
    QCOMPARE(window->simulation().relayState(kv1), RelayState::Closed);
    QVERIFY(window->simulation().isOn(id(QStringLiteral("QD1"))));
    QVERIFY(tutorial().isStepDone());
    QCOMPARE(instruction(), tutorialText(embeddedTutorial().at(10).result));
}

void TestTutorial::lastStepOffersSave()
{
    QVERIFY(start(17));
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 18 of 18"));
    QCOMPARE(named<QPushButton>("tutorialNextButton")->text(), QStringLiteral("Finish"));
    QVERIFY(named<QPushButton>("tutorialSaveButton")->isVisible());
    QCOMPARE(named<QPushButton>("tutorialSaveButton")->text(), QStringLiteral("Save…"));
    QCOMPARE(instruction(), QStringLiteral("Save the project."));
    screenshot(QStringLiteral("last"));
    lightScreenshot(QStringLiteral("last"));
}

void TestTutorial::quitDuringTutorialDoesNotAsk()
{
    QVERIFY(start(3));
    drop("rcd-2p-40-30", 4, 2);
    QCOMPARE(window->project().devices().size(), 3);
    QVERIFY(window->isWindowModified());
    bool closed = false;
    const bool asked = onModal<QMessageBox>([](QMessageBox &) {}, [&] { closed = window->close(); },
                                            "saveChangesBox");
    QVERIFY(!asked);
    QVERIFY(closed);
}

void TestTutorial::helpTutorialAsksFirst()
{
    drop("breaker-1p-c16", 4, 1);
    QCOMPARE(window->project().devices().size(), 1);
    QVERIFY(window->isWindowModified());
    QVERIFY(!window->isTutorialRunning());
    auto *helpMenu = named<QMenu>("helpMenu");
    QVERIFY(helpMenu);
    const QList<QAction *> menus = window->menuBar()->actions();
    QCOMPARE(menus.indexOf(helpMenu->menuAction()),
             menus.indexOf(named<QMenu>("languageMenu")->menuAction()) + 1);

    const bool asked = onModal<QMessageBox>(
            [](QMessageBox &box) {
                if (auto *b
                    = box.findChild<QAbstractButton *>(QStringLiteral("saveChangesDiscard")))
                    QTest::mouseClick(b, Qt::LeftButton);
            },
            [this] { chooseTutorial(); }, "saveChangesBox");
    QVERIFY(asked);
    QVERIFY(window->isTutorialRunning());
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 1 of 18"));
    QVERIFY(window->project().devices().isEmpty());
}

// A box with the button clicked while it shows; whether it showed.
static bool answerSkipBox(QMessageBox::StandardButton button, const std::function<void()> &trigger)
{
    return onModal<QMessageBox>(
            [&](QMessageBox &box) {
                if (QAbstractButton *b = box.button(button))
                    QTest::mouseClick(b, Qt::LeftButton);
            },
            trigger, "skipTutorialBox");
}

void TestTutorial::skipAsksAndEnds()
{
    QVERIFY(start(8));
    QCOMPARE(window->project().devices().size(), 6);
    const bool asked = answerSkipBox(QMessageBox::Yes, [this] { click("tutorialSkipButton"); });
    QVERIFY(asked);
    QTRY_VERIFY(!named<QDockWidget>("tutorialDock"));
    QVERIFY(!window->isTutorialRunning());
    QVERIFY(Settings::savedTutorialEnded());
    QVERIFY(!Settings::savedTutorialStep());
    QCOMPARE(window->project().devices().size(), 6);
    QVERIFY(!window->undoStack().isClean());
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(window->isWindowModified());
    drop("breaker-1p-c16", 10, 1);
    QCOMPARE(window->project().devices().size(), 7);
}

void TestTutorial::skipNoKeepsGoing()
{
    QVERIFY(start(8));
    const bool asked = answerSkipBox(QMessageBox::No, [this] { click("tutorialSkipButton"); });
    QVERIFY(asked);
    QVERIFY(window->isTutorialRunning());
    QCOMPARE(controller->tutorial().step(), 8);
    QVERIFY(!Settings::savedTutorialEnded());
}

void TestTutorial::finishWithoutSaving()
{
    QVERIFY(start(17));
    QCOMPARE(named<QPushButton>("tutorialNextButton")->text(), QStringLiteral("Finish"));
    click("tutorialNextButton");
    QTRY_VERIFY(!named<QDockWidget>("tutorialDock"));
    QVERIFY(!window->isTutorialRunning());
    QVERIFY(window->isWindowModified());
    QVERIFY(Settings::savedTutorialEnded());
}

void TestTutorial::saveAtTheEnd()
{
    QVERIFY(start(17));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("panel.panel"));
    const bool opened = onModal<QFileDialog>([&](QFileDialog &d) { typeInFileDialog(d, path); },
                                             [this] { click("tutorialSaveButton"); }, "saveDialog");
    QVERIFY(opened);
    QTRY_VERIFY(!named<QDockWidget>("tutorialDock"));
    QVERIFY(!window->isTutorialRunning());
    QVERIFY(!window->isWindowModified());
    QCOMPARE(window->filePath(), path);
    QVERIFY(Settings::savedTutorialEnded());
    QVERIFY(!Settings::savedTutorialStep());
    QCOMPARE(window->undoStack().count(), 0);
    QCoreApplication::processEvents();
    saveScreenshot(*window, "f11", "saved");
}

void TestTutorial::progressIsSaved()
{
    QVERIFY(start(0));
    for (int i = 0; i < 20 && controller->tutorial().step() < 4; ++i)
        click("tutorialNextButton");
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 5 of 18"));
    QCOMPARE(Settings::savedTutorialStep(), std::optional<int>(4));
}

void TestTutorial::launchResumesAtTheSavedStep()
{
    Settings::saveTutorialStep(11);
    startTutorialOnLaunch(*window);
    controller = window->findChild<TutorialController *>();
    QVERIFY(controller);
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 12 of 18"));
    QCOMPARE(window->project().devices().size(), 6);
    QCOMPARE(window->project().wires().size(), 29);
    for (const PlacedLoad &load : window->project().loads())
        QVERIFY(load.type != QLatin1String("washing-machine"));
    QCOMPARE(window->simulation().relayState(id(QStringLiteral("KV1"))), RelayState::Closed);
    for (const char *reference :
         { "QF1", "QD1", "QF2", "QF3", "QF4", "ceiling-lamp#1", "ceiling-lamp#2", "tv#1",
           "air-conditioner#1", "kettle#1", "microwave#1" })
        QVERIFY2(window->simulation().isOn(id(QString::fromLatin1(reference))), reference);
}

void TestTutorial::resumeOutOfRangeStartsOver()
{
    Settings::saveTutorialStep(99);
    startTutorialOnLaunch(*window);
    controller = window->findChild<TutorialController *>();
    QVERIFY(controller);
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 1 of 18"));
}

void TestTutorial::launchStartsWhenNeverEnded()
{
    startTutorialOnLaunch(*window);
    QVERIFY(window->isTutorialRunning());
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 1 of 18"));
}

void TestTutorial::launchDoesNothingWhenEnded()
{
    Settings::saveTutorialEnded(true);
    startTutorialOnLaunch(*window);
    QVERIFY(!window->isTutorialRunning());
}

void TestTutorial::helpTutorialCancelKeepsTheProject()
{
    drop("breaker-1p-c16", 4, 1);
    const bool asked = onModal<QMessageBox>(
            [](QMessageBox &box) {
                if (auto *b = box.findChild<QAbstractButton *>(QStringLiteral("saveChangesCancel")))
                    QTest::mouseClick(b, Qt::LeftButton);
            },
            // Not through the menu: after helpTutorialAsksFirst' box the offscreen menu click is
            // lost
            [this] { named<QAction>("tutorialAction")->trigger(); }, "saveChangesBox");
    QVERIFY(asked);
    QVERIFY(!window->isTutorialRunning());
    QCOMPARE(window->project().devices().size(), 1);
}

void TestTutorial::firstLaunchOpensTheTutorial()
{
    clearSettings();
    QTimer::singleShot(0, window.get(), [] {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            auto *dialog = qobject_cast<QDialog *>(widget);
            if (dialog && dialog->objectName() == QLatin1String("languageDialog")
                && dialog->isVisible()) {
                if (auto *b = dialog->findChild<QPushButton *>(QStringLiteral("languageButton_ru")))
                    QTest::mouseClick(b, Qt::LeftButton);
                return;
            }
        }
        if (QWidget *modal = QApplication::activeModalWidget())
            modal->close();
    });
    askLanguageOnFirstLaunch();
    startTutorialOnLaunch(*window);
    QVERIFY(window->isTutorialRunning());
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Шаг 1 из 18"));
    QCoreApplication::processEvents();
    saveScreenshot(*window, "f11", "first-launch");
}

void TestTutorial::refusalOnADoneStepPointsAtNext()
{
    QVERIFY(start(1));
    drop("breaker-2p-c40", 0, 2);
    QVERIFY(tutorial().isStepDone());
    drop("breaker-1p-c16", 10, 1);
    QCOMPARE(message(), QStringLiteral("Not now: Done. Press Next to go on."));
    QCOMPARE(window->project().devices().size(), 1);
}

void TestTutorial::ringsFollowTheNextAction()
{
    QVERIFY(start(1));
    RingTargets rings = controller->ringTargets();
    QCOMPARE(rings.paletteId, QStringLiteral("breaker-2p-c40"));
    QCOMPARE(rings.scene, QList<QRectF>{ scene->slotRect(0, 0, 2) });
    QVERIFY(rings.widgets.isEmpty());
    QCOMPARE(countItems(scene, QStringLiteral("tutorialRing")), 1);
    QVERIFY(sceneItem(scene, QStringLiteral("tutorialRing"))
                    ->sceneBoundingRect()
                    .contains(scene->slotRect(0, 0, 2)));
    auto *overlay = named<RingOverlay>("tutorialRingOverlay");
    QVERIFY(overlay);
    QVERIFY(overlay->isVisible());
    QCOMPARE(overlay->geometry(), window->rect());
    QVERIFY(!palette->entryRect(QStringLiteral("breaker-2p-c40")).isEmpty());
    QVERIFY(palette->entryRect(QStringLiteral("no-such-entry")).isEmpty());
    ringScreenshots(QStringLiteral("place"));

    drop("breaker-2p-c40", 0, 2);
    QVERIFY(tutorial().isStepDone());
    rings = controller->ringTargets();
    QCOMPARE(rings.widgets, QList<QWidget *>{ named<QPushButton>("tutorialNextButton") });
    QVERIFY(rings.scene.isEmpty());
    QVERIFY(rings.paletteId.isEmpty());
    QCOMPARE(countItems(scene, QStringLiteral("tutorialRing")), 0);
    ringScreenshots(QStringLiteral("next"));

    QVERIFY(start(5));
    QCOMPARE(controller->ringTargets().widgets,
             QList<QWidget *>{ toolButton("editToolBar", "wireAction") });
    QCOMPARE(countItems(scene, QStringLiteral("tutorialRing")), 0);
    ringScreenshots(QStringLiteral("tool"));
    clickToolButton("editToolBar", "wireAction");
    QCOMPARE(controller->ringTargets().widgets,
             QList<QWidget *>{ named<QComboBox>("wireSectionCombo") });
    ringScreenshots(QStringLiteral("section"));
    chooseSection(10);
    rings = controller->ringTargets();
    QVERIFY(rings.widgets.isEmpty());
    QCOMPARE(rings.scene,
             (QList<QRectF>{ terminalSquare(QStringLiteral("supply:L")),
                             terminalSquare(QStringLiteral("QF1:1")) }));
    QCOMPARE(countItems(scene, QStringLiteral("tutorialRing")), 2);
    ringScreenshots(QStringLiteral("wire"));

    QVERIFY(start(10));
    const QString qf1 = id(QStringLiteral("QF1"));
    const auto *item = dynamic_cast<DeviceItem *>(sceneItem(scene, qf1));
    QVERIFY(item);
    QVERIFY(!scene->switchSceneRect(qf1).isEmpty());
    QCOMPARE(scene->switchSceneRect(qf1), item->mapRectToScene(item->switchRect()));
    QCOMPARE(controller->ringTargets().scene, QList<QRectF>{ scene->switchSceneRect(qf1) });
    QCOMPARE(countItems(scene, QStringLiteral("tutorialRing")), 1);
    ringScreenshots(QStringLiteral("switch"));
}

// A lamp's spot, a socket to plug into, a load to right-click, a wire to delete, the surge button
// and Save.
void TestTutorial::ringsMarkEachKind()
{
    QVERIFY(start(8));
    RingTargets rings = controller->ringTargets();
    QCOMPARE(rings.paletteId, QStringLiteral("ceiling-lamp"));
    QCOMPARE(rings.scene, QList<QRectF>{ tutorial().spotArea(*tutorial().nextAction()) });

    QVERIFY(start(9));
    const QString socket = id(QStringLiteral("socket#1"));
    const QGraphicsItem *socketItem = sceneItem(scene, socket);
    QVERIFY(socketItem);
    QCOMPARE(scene->itemSceneRect(socket),
             socketItem->mapRectToScene(socketItem->shape().boundingRect()));
    QVERIFY(scene->switchSceneRect(socket).isEmpty());
    rings = controller->ringTargets();
    QCOMPARE(rings.paletteId, QStringLiteral("tv"));
    QCOMPARE(rings.scene, QList<QRectF>{ scene->itemSceneRect(socket) });

    QVERIFY(start(12));
    QCOMPARE(controller->ringTargets().scene, QList<QRectF>{ scene->itemSceneRect(socket) });

    QVERIFY(start(15));
    const QString qf1 = tutorial().terminalId(QStringLiteral("QF1:2"));
    const QString qd1 = tutorial().terminalId(QStringLiteral("QD1:1"));
    const auto bypass = std::ranges::find_if(window->project().wires(), [&](const Wire &w) {
        return (w.from == qf1 && w.to == qd1) || (w.from == qd1 && w.to == qf1);
    });
    QVERIFY(bypass != window->project().wires().end());
    QVERIFY(!scene->itemSceneRect(bypass->id).isEmpty());
    QCOMPARE(controller->ringTargets().scene, QList<QRectF>{ scene->itemSceneRect(bypass->id) });
    QVERIFY(scene->itemSceneRect(QStringLiteral("no-such-item")).isEmpty());

    QVERIFY(start(14));
    clickToolButton("editToolBar", "wireAction");
    chooseSection(10);
    clickTerminal(qf1);
    clickTerminal(qd1);
    QCOMPARE(tutorial().nextAction()->kind, TutorialAction::Kind::Surge);
    QCOMPARE(controller->ringTargets().widgets,
             QList<QWidget *>{ toolButton("simulationToolBar", "surgeAction") });

    QVERIFY(start(17));
    QCOMPARE(controller->ringTargets().widgets,
             QList<QWidget *>{ named<QPushButton>("tutorialSaveButton") });
}

void TestTutorial::waitHasNoRing()
{
    QVERIFY(start(10));
    // At ×1, KV1's 5 s start-up delay outlasts the checks below.
    clickToolButton("simulationToolBar", "speed1Action");
    clickHandle(id(QStringLiteral("QF1")));
    QVERIFY(window->simulation().isOn(id(QStringLiteral("QF1"))));
    QVERIFY(tutorial().nextAction());
    QCOMPARE(tutorial().nextAction()->kind, TutorialAction::Kind::Wait);
    const RingTargets rings = controller->ringTargets();
    QVERIFY(rings.scene.isEmpty());
    QVERIFY(rings.widgets.isEmpty());
    QVERIFY(rings.paletteId.isEmpty());
    QCOMPARE(countItems(scene, QStringLiteral("tutorialRing")), 0);
}

// The tool stays on across a done step, so that the next wiring step can go on with it.
void TestTutorial::wireToolTurnsOffWhenNotWiring()
{
    QVERIFY(start(7));
    clickToolButton("editToolBar", "wireAction");
    chooseSection(10);
    for (const TutorialAction &action : embeddedTutorial().at(7).actions) {
        clickTerminal(tutorial().terminalId(action.from));
        clickTerminal(tutorial().terminalId(action.to));
    }
    QVERIFY(tutorial().isStepDone());
    QVERIFY(scene->isWireMode());

    click("tutorialNextButton");
    QCOMPARE(tutorial().step(), 8);
    QCOMPARE(tutorial().nextAction()->kind, TutorialAction::Kind::PlaceLoad);
    QVERIFY(!scene->isWireMode());
    QVERIFY(!named<QAction>("wireAction")->isChecked());
}

// The click goes to the window, which hands it to the widget under it, as a real click does.
void TestTutorial::overlayLetsClicksThrough()
{
    QVERIFY(start(5));
    QWidget *button = toolButton("editToolBar", "wireAction");
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ button });
    auto *overlay = named<RingOverlay>("tutorialRingOverlay");
    QVERIFY(overlay);
    QVERIFY(overlay->isVisible());
    QWidget *top = nullptr;
    for (QObject *child : window->children()) {
        if (auto *widget = qobject_cast<QWidget *>(child);
            widget && !widget->isWindow() && widget->isVisible())
            top = widget;
    }
    QCOMPARE(top, overlay);
    const QPoint at = button->mapTo(window.get(), button->rect().center());
    QVERIFY(overlay->geometry().contains(at));
    QVERIFY(!scene->isWireMode());
    QTest::mouseClick(window->windowHandle(), Qt::LeftButton, {}, at);
    QVERIFY(scene->isWireMode());
}

// The overlay paints where the targets are now: the palette entry after the palette scrolls, the
// Next button after the window shrinks.
void TestTutorial::overlayRingsFollowTheirTargets()
{
    QVERIFY(start(8));
    QCOMPARE(controller->ringTargets().paletteId, QStringLiteral("ceiling-lamp"));
    QTreeWidgetItem *lamp = loadItem(palette, QStringLiteral("ceiling-lamp"));
    QVERIFY(lamp);
    const auto entry = [this, lamp] {
        return palette->visualItemRect(lamp).translated(
                palette->viewport()->mapTo(window.get(), QPoint()));
    };
    const QRect before = entry();
    QVERIFY(ringedAt(before));
    wheel(palette->viewport(), palette->viewport()->rect().center(), -120);
    QCoreApplication::processEvents();
    QVERIFY(entry() != before);
    QVERIFY(ringedAt(entry()));
    QVERIFY(!ringedAt(before));

    QVERIFY(start(0));
    auto *next = named<QPushButton>("tutorialNextButton");
    const auto nextRect
            = [this, next] { return QRect(next->mapTo(window.get(), QPoint()), next->size()); };
    const QRect shown = nextRect();
    QVERIFY(ringedAt(shown));
    window->resize(window->width() - 100, window->height() - 150);
    QCoreApplication::processEvents();
    QVERIFY(nextRect() != shown);
    QVERIFY(ringedAt(nextRect()));
}

void TestTutorial::ringsGoWithTheTutorial()
{
    QVERIFY(start(1));
    QCOMPARE(countItems(scene, QStringLiteral("tutorialRing")), 1);
    QVERIFY(named<RingOverlay>("tutorialRingOverlay"));
    const bool asked = answerSkipBox(QMessageBox::Yes, [this] { click("tutorialSkipButton"); });
    QVERIFY(asked);
    QTRY_VERIFY(!named<RingOverlay>("tutorialRingOverlay"));
    QCOMPARE(countItems(scene, QStringLiteral("tutorialRing")), 0);
}

// Resumed at step 13 in the window as it opens, without zooming or scrolling.
void TestTutorial::socketRingIsInView()
{
    QVERIFY(start(12));
    const QString socket = id(QStringLiteral("socket#1"));
    QCOMPARE(controller->ringTargets().scene, QList<QRectF>{ scene->itemSceneRect(socket) });
    QVERIFY(sceneRingInView());
    ringScreenshots(QStringLiteral("socket"));
}

// Resumed at step 9, where the lamp's spot lies below the panel and no load is placed yet.
void TestTutorial::lampSpotRingIsInView()
{
    QVERIFY(start(8));
    QCOMPARE(controller->ringTargets().scene,
             QList<QRectF>{ tutorial().spotArea(*tutorial().nextAction()) });
    QVERIFY(sceneRingInView());
    ringScreenshots(QStringLiteral("lamp"));
}

// The tool springs back off when the next action isn't a wire, and says why; the tutorial turning
// it off at a step change says nothing.
void TestTutorial::wireToolRefusalSaysWhy()
{
    QVERIFY(start(1));
    clickToolButton("editToolBar", "wireAction");
    QVERIFY(!scene->isWireMode());
    QVERIFY(!named<QAction>("wireAction")->isChecked());
    QCOMPARE(message(), QStringLiteral("Not now: Drag Breaker 2P C40 onto the ringed place."));

    QVERIFY(start(7));
    click("tutorialNextButton");
    QVERIFY(tutorial().isStepDone());
    clickToolButton("editToolBar", "wireAction");
    QVERIFY(scene->isWireMode());
    click("tutorialNextButton");
    QCOMPARE(tutorial().step(), 8);
    QVERIFY(!scene->isWireMode());
    QVERIFY2(!message().startsWith(QStringLiteral("Not now")), qPrintable(message()));
}

// A refresh that rings the same things doesn't pull back a learner who panned away.
void TestTutorial::sameRingsLeaveThePanAlone()
{
    QVERIFY(start(12));
    QVERIFY(sceneRingInView());
    const QPoint from = canvas->viewport()->rect().center();
    mouseDrag(canvas->viewport(), from, from + QPoint(0, 300), Qt::MiddleButton);
    QVERIFY(!sceneRingInView());
    const auto scrolled = [this] {
        return QPoint(canvas->horizontalScrollBar()->value(), canvas->verticalScrollBar()->value());
    };
    const QPoint panned = scrolled();
    clickToolButton("simulationToolBar", "pauseAction");
    QCOMPARE(controller->ringTargets().scene,
             QList<QRectF>{ scene->itemSceneRect(id(QStringLiteral("socket#1"))) });
    QCOMPARE(scrolled(), panned);
}

// A ring that is gone no longer counts in the fit: the lamp's empty spot below the panel stays out
// of view.
void TestTutorial::fitAfterTheTutorialFitsThePanel()
{
    QVERIFY(start(8));
    const QRectF spot = tutorial().spotArea(*tutorial().nextAction());
    QVERIFY(sceneRingInView());
    const bool asked = answerSkipBox(QMessageBox::Yes, [this] { click("tutorialSkipButton"); });
    QVERIFY(asked);
    QTRY_VERIFY(!named<RingOverlay>("tutorialRingOverlay"));
    named<QAction>("fitAction")->trigger();
    QVERIFY(!canvas->viewport()->rect().contains(canvas->mapFromScene(spot).boundingRect()));
}

QTEST_MAIN(TestTutorial)
#include "tst_tutorial.moc"
