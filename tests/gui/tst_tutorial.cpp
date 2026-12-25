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
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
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
    QVERIFY(edit && QTest::qWaitFor([edit] { return edit->hasFocus(); }));
    typeText(edit, path);
    QTest::keyClick(edit, Qt::Key_Return);
}

// A group of the palette by its catalog name; nullptr if there is none.
QTreeWidgetItem *paletteGroup(const PaletteWidget *palette, const QString &name)
{
    for (int i = 0; i < palette->topLevelItemCount(); ++i) {
        if (palette->topLevelItem(i)->data(0, Qt::UserRole + 1).toString() == name)
            return palette->topLevelItem(i);
    }
    return nullptr;
}

// Folds or opens a palette group as a user does.
void clickHeading(PaletteWidget *palette, QTreeWidgetItem *group)
{
    palette->scrollToItem(group);
    QTest::mouseClick(palette->viewport(), Qt::LeftButton, {},
                      palette->visualItemRect(group).center());
    QCoreApplication::processEvents();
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
    void foldedGroupOpensForItsStep();
    void foldedGroupIsRingedAtItsHeading();
    void nextStepOpensAFoldedGroupAgain();
    void reopenedGroupShowsItsComponent();
    void ringFollowsWhenAGroupComesAndGoes_data();
    void ringFollowsWhenAGroupComesAndGoes();
    void ringsGoWithTheTutorial();
    void socketRingIsInView();
    void lampSpotRingIsInView();
    void wireToolRefusalSaysWhy();
    void lastWireLeavesNoToolHint();
    void nextCancelsAWireInProgress();
    void sameRingsLeaveThePanAlone();
    void plugKeepsTheSocketPlacesInView();
    void surgeKeepsTheLoadsInView();
    void ringsKeepTheirWidthZoomedOut();
    void fitAfterTheTutorialFitsThePanel();
    void partsListStepRingsItsButton();
    void partsListStepByViewMenu();
    void partsListStepWithListAlreadyOpen();
    void nextOnPartsListStepOpensTheList();
    void roadmapScenarioWalksTheTutorial();
    void busbarDropAsksTheTutorialFirst();
    void scenarioInKazakhAndEnglish();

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
    // A palette item's row, in window coordinates.
    [[nodiscard]] QRect paletteRow(const QTreeWidgetItem *item) const;
    // Whether the one scene ring, stroke included, lies fully inside the canvas viewport.
    [[nodiscard]] bool sceneRingInView() const;
    // Whether the scene rect, which mustn't be empty, lies fully inside the canvas viewport.
    [[nodiscard]] bool inView(const QRectF &sceneRect) const;
    // Every load of the apartment that a surge burns or spares lies fully inside the canvas
    // viewport.
    void checkLoadsInView();
    void chooseLanguage(const QString &code);
    // Clicks the canvas over the scene point, which must be in view: a learner acts on what they
    // see.
    void clickScene(QPointF scenePos, Qt::MouseButton button = Qt::LeftButton);
    // Drags the ringed palette entry onto the ringed place: at its centre, or at the point given,
    // which must lie in it.
    void dropOnRing(std::optional<QPointF> at = std::nullopt);
    // Draws the wires the step expects next by following the rings: the Wire button, the section
    // drop-down, then the two ringed terminals.
    void wireOnRings();
    // Clicks the ringed handle or load button.
    void switchOnRing();
    // Right-clicks the ringed load and chooses the menu entry.
    void chooseOnRing(const char *actionName);
    // Clicks the wire between the two ringed ends where no other wire runs, and presses Delete.
    void deleteWireOnRing();
    // Clicks the one ringed widget, which must be the one expected.
    void clickRingedWidget(QWidget *expected);
    // View → Parts list, by keyboard: a repeated click on one menu item can be ignored offscreen.
    void openPartsListFromViewMenu();
    // Every text of the panel shows whole: each label as tall as its wrapped lines and in view
    // without scrolling, each button as wide as its text.
    void checkTextsShowWhole();
    // The done step, 1-based, as f11-step-NN.png with its texts whole and the ring on Next; then
    // Next, to the start of the following step.
    void goOn(int number);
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
    QTemporaryDir qtSettings;
};

void TestTutorial::initTestCase()
{
    useTemporarySettings();
    // Qt's file dialog keeps its own state in the native settings, which stay out of the user's.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, qtSettings.path());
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

QRect TestTutorial::paletteRow(const QTreeWidgetItem *item) const
{
    return palette->visualItemRect(item).translated(
            palette->viewport()->mapTo(window.get(), QPoint()));
}

bool TestTutorial::sceneRingInView() const
{
    const QGraphicsItem *ring = sceneItem(scene, QStringLiteral("tutorialRing"));
    return ring && countItems(scene, QStringLiteral("tutorialRing")) == 1
            && canvas->viewport()->rect().contains(
                    canvas->mapFromScene(ring->sceneBoundingRect()).boundingRect());
}

bool TestTutorial::inView(const QRectF &sceneRect) const
{
    return !sceneRect.isEmpty()
            && canvas->viewport()->rect().contains(canvas->mapFromScene(sceneRect).boundingRect());
}

void TestTutorial::checkLoadsInView()
{
    for (const char *load : { "ceiling-lamp#1", "ceiling-lamp#2", "tv#1", "air-conditioner#1",
                              "kettle#1", "microwave#1" })
        QVERIFY2(inView(scene->itemSceneRect(id(QString::fromLatin1(load)))), load);
}

void TestTutorial::chooseLanguage(const QString &code)
{
    auto *languageMenu = named<QMenu>("languageMenu");
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu,
                  window->findChild<QAction *>(QStringLiteral("languageAction_") + code));
}

void TestTutorial::clickScene(QPointF scenePos, Qt::MouseButton button)
{
    const QPoint at = viewportPoint(canvas, scenePos);
    QVERIFY2(canvas->viewport()->rect().contains(at), "out of view");
    QTest::mouseClick(canvas->viewport(), button, {}, at);
}

void TestTutorial::dropOnRing(std::optional<QPointF> at)
{
    const TutorialAction *action = tutorial().nextAction();
    QVERIFY(action);
    const RingTargets rings = controller->ringTargets();
    QVERIFY(!rings.paletteId.isEmpty());
    QCOMPARE(rings.scene.size(), 1);
    const QPointF scenePos = at.value_or(rings.scene[0].center());
    QVERIFY(rings.scene[0].contains(scenePos));
    const QPoint point = viewportPoint(canvas, scenePos);
    QVERIFY2(canvas->viewport()->rect().contains(point), "out of view");
    if (action->kind == TutorialAction::Kind::PlaceDevice)
        dropPreset(canvas, palette, rings.paletteId, point);
    else
        dropLoad(canvas, palette, rings.paletteId, point);
}

// Each branch checks that it moved on, so that a failed click can't loop.
void TestTutorial::wireOnRings()
{
    while (tutorial().nextAction() && tutorial().nextAction()->kind == TutorialAction::Kind::Wire) {
        const TutorialAction wire = *tutorial().nextAction();
        const RingTargets rings = controller->ringTargets();
        if (rings.widgets == QList<QWidget *>{ toolButton("editToolBar", "wireAction") }) {
            clickToolButton("editToolBar", "wireAction");
            QVERIFY(scene->isWireMode());
        } else if (rings.widgets == QList<QWidget *>{ named<QComboBox>("wireSectionCombo") }) {
            chooseSection(wire.section);
            QCOMPARE(scene->wireSection(), wire.section);
        } else {
            QCOMPARE(rings.scene.size(), 2);
            clickScene(rings.scene[0].center());
            clickScene(rings.scene[1].center());
            QVERIFY2(hasWire(wire.from, wire.to, wire.section),
                     qPrintable(wire.from + QStringLiteral(" → ") + wire.to));
        }
    }
}

void TestTutorial::switchOnRing()
{
    const TutorialAction *action = tutorial().nextAction();
    QVERIFY(action);
    QCOMPARE(action->kind, TutorialAction::Kind::Switch);
    const TutorialAction wanted = *action;
    const RingTargets rings = controller->ringTargets();
    QCOMPARE(rings.scene.size(), 1);
    clickScene(rings.scene[0].center());
    QVERIFY2(window->simulation().isOn(id(wanted.target)) == wanted.on, qPrintable(wanted.target));
}

void TestTutorial::chooseOnRing(const char *actionName)
{
    const RingTargets rings = controller->ringTargets();
    QCOMPARE(rings.scene.size(), 1);
    clickScene(rings.scene[0].center(), Qt::RightButton);
    auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(menu);
    QTRY_VERIFY(menu->isVisible());
    auto *action = named<QAction>(actionName);
    QVERIFY2(action && menu->actions().contains(action), actionName);
    clickMenuItem(menu, action);
    QTRY_VERIFY(!menu->isVisible());
}

void TestTutorial::deleteWireOnRing()
{
    const TutorialAction *action = tutorial().nextAction();
    QVERIFY(action);
    QCOMPARE(action->kind, TutorialAction::Kind::DeleteWire);
    const QString a = tutorial().terminalId(action->from);
    const QString b = tutorial().terminalId(action->to);
    const auto wire = std::ranges::find_if(window->project().wires(), [&](const Wire &w) {
        return (w.from == a && w.to == b) || (w.from == b && w.to == a);
    });
    QVERIFY(wire != window->project().wires().end());
    const QString wireId = wire->id;
    const RingTargets rings = controller->ringTargets();
    QCOMPARE(rings.scene,
             (QList<QRectF>{ terminalSquare(action->from), terminalSquare(action->to) }));
    const auto *item = dynamic_cast<WireItem *>(sceneItem(scene, wireId));
    QVERIFY(item);
    // The middle of the longest segment in view where the click hits this wire alone, as in
    // tst_wiring.
    const QPolygonF route = item->route();
    QList<QLineF> segments;
    for (qsizetype i = 1; i < route.size(); ++i)
        segments << QLineF(route[i - 1], route[i]);
    std::ranges::stable_sort(segments, std::ranges::greater{}, &QLineF::length);
    bool clicked = false;
    for (const QLineF &segment : segments) {
        const QPoint pos = viewportPoint(canvas, segment.center());
        if (!canvas->viewport()->rect().contains(pos))
            continue;
        const QRectF pixel = canvas->mapToScene(QRect(pos, QSize(1, 1))).boundingRect();
        QStringList wires;
        for (QGraphicsItem *hit : scene->items(pixel)) {
            if (dynamic_cast<WireItem *>(hit))
                wires << hit->data(EditorScene::IdKey).toString();
        }
        if (wires == QStringList{ wireId }) {
            clickScene(segment.center());
            clicked = true;
            break;
        }
    }
    QVERIFY2(clicked, "no segment in view free of other wires");
    QCOMPARE(scene->selectedWireId(), wireId);
    QCOMPARE(QApplication::focusWidget(), canvas);
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Delete);
    QVERIFY(!window->project().wire(wireId));
}

void TestTutorial::clickRingedWidget(QWidget *expected)
{
    QVERIFY(expected);
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ expected });
    QTest::mouseClick(expected, Qt::LeftButton);
}

void TestTutorial::openPartsListFromViewMenu()
{
    auto *viewMenu = named<QMenu>("viewMenu");
    clickMenuBarItem(*window, viewMenu);
    auto *action = named<QAction>("partsListAction");
    for (int i = 0; i < 5 && viewMenu->activeAction() != action; ++i)
        QTest::keyClick(viewMenu, Qt::Key_Down);
    QCOMPARE(viewMenu->activeAction(), action);
    QTest::keyClick(viewMenu, Qt::Key_Return);
}

void TestTutorial::checkTextsShowWhole()
{
    QCoreApplication::processEvents(); // the panel's relayout is posted
    const auto *scroll = named<QWidget>("tutorialPanel")->findChild<QScrollArea *>();
    QVERIFY(scroll);
    for (const char *name : { "tutorialStepLabel", "tutorialTitleLabel", "tutorialTextLabel",
                              "tutorialInstructionLabel" }) {
        const auto *label = named<QLabel>(name);
        QVERIFY2(label->height() >= label->heightForWidth(label->width()), name);
        const QRect shown(label->mapTo(scroll->viewport(), QPoint()), label->size());
        QVERIFY2(scroll->viewport()->rect().contains(shown), name);
    }
    for (const char *name : { "tutorialBackButton", "tutorialNextButton", "tutorialSaveButton",
                              "tutorialSkipButton" }) {
        const auto *button = named<QPushButton>(name);
        if (button->isVisible())
            QVERIFY2(button->width() >= button->sizeHint().width(), name);
    }
}

void TestTutorial::goOn(int number)
{
    QCOMPARE(tutorial().step(), number - 1);
    QVERIFY(tutorial().isStepDone());
    auto *next = named<QPushButton>("tutorialNextButton");
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ next });
    checkTextsShowWhole();
    if (QTest::currentTestFailed())
        return;
    QVERIFY(saveScreenshot(*window, QStringLiteral("f11"),
                           QStringLiteral("step-%1").arg(number, 2, 10, QLatin1Char('0'))));
    QTest::mouseClick(next, Qt::LeftButton);
    QCOMPARE(tutorial().step(), number);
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
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 1 of 19"));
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
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 2 of 19"));
    QVERIFY(project.devices().isEmpty());
    QCOMPARE(instruction(), QStringLiteral("Drag Breaker 2P C40 onto the ringed place."));

    click("tutorialNextButton");
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 2 of 19"));
    QCOMPARE(project.devices().size(), 1);
    QCOMPARE(project.designation(project.devices()[0].id), QStringLiteral("QF1"));
    QCOMPARE(project.devices()[0].module, 0);
    QCOMPARE(instruction(), tutorialText(embeddedTutorial().at(1).result));
    screenshot(QStringLiteral("result"));

    click("tutorialNextButton");
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 3 of 19"));
    QVERIFY(named<QPushButton>("tutorialBackButton")->isEnabled());
    // The learner places KV1, which the undo history records.
    drop("voltage-relay-63", 2, 2);
    QCOMPARE(project.devices().size(), 2);
    QCOMPARE(window->undoStack().count(), 1);

    click("tutorialBackButton");
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 2 of 19"));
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
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 16 of 19"));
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
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 12 of 19"));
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
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 1 of 19"));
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
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Шаг 6 из 19"));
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
    QVERIFY(start(18));
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 19 of 19"));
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
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 1 of 19"));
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
    QVERIFY(start(18));
    QCOMPARE(named<QPushButton>("tutorialNextButton")->text(), QStringLiteral("Finish"));
    click("tutorialNextButton");
    QTRY_VERIFY(!named<QDockWidget>("tutorialDock"));
    QVERIFY(!window->isTutorialRunning());
    QVERIFY(window->isWindowModified());
    QVERIFY(Settings::savedTutorialEnded());
}

void TestTutorial::saveAtTheEnd()
{
    QVERIFY(start(18));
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
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 5 of 19"));
    QCOMPARE(Settings::savedTutorialStep(), std::optional<int>(4));
}

void TestTutorial::launchResumesAtTheSavedStep()
{
    Settings::saveTutorialStep(11);
    startTutorialOnLaunch(*window);
    controller = window->findChild<TutorialController *>();
    QVERIFY(controller);
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 12 of 19"));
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
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 1 of 19"));
}

void TestTutorial::launchStartsWhenNeverEnded()
{
    startTutorialOnLaunch(*window);
    QVERIFY(window->isTutorialRunning());
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 1 of 19"));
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
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Шаг 1 из 19"));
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
    // The wire's two ends: its route's bounds would enclose half the panel.
    QCOMPARE(controller->ringTargets().scene,
             (QList<QRectF>{ terminalSquare(QStringLiteral("QF1:2")),
                             terminalSquare(QStringLiteral("QD1:1")) }));
    QCOMPARE(countItems(scene, QStringLiteral("tutorialRing")), 2);
    QVERIFY(scene->itemSceneRect(QStringLiteral("no-such-item")).isEmpty());

    QVERIFY(start(14));
    clickToolButton("editToolBar", "wireAction");
    chooseSection(10);
    clickTerminal(qf1);
    clickTerminal(qd1);
    QCOMPARE(tutorial().nextAction()->kind, TutorialAction::Kind::Surge);
    QCOMPARE(controller->ringTargets().widgets,
             QList<QWidget *>{ toolButton("simulationToolBar", "surgeAction") });

    QVERIFY(start(18));
    QCOMPARE(controller->ringTargets().widgets,
             QList<QWidget *>{ named<QPushButton>("tutorialSaveButton") });
}

void TestTutorial::partsListStepRingsItsButton()
{
    QVERIFY(start(17));
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Step 18 of 19"));
    auto *button = named<QPushButton>("tutorialPartsListButton");
    QVERIFY(button && button->isVisible());
    QCOMPARE(button->text(), QStringLiteral("Parts list"));
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ button });
    QCOMPARE(instruction(), QStringLiteral("Open the parts list."));
    screenshot(QStringLiteral("parts-list"));
    QTest::mouseClick(button, Qt::LeftButton);
    QVERIFY(named<QDockWidget>("partsListDock")->isVisible());
    QVERIFY(tutorial().isStepDone());
}

void TestTutorial::partsListStepByViewMenu()
{
    QVERIFY(start(17));
    QVERIFY(!tutorial().isStepDone());
    openPartsListFromViewMenu();
    QVERIFY(tutorial().isStepDone());
}

void TestTutorial::partsListStepWithListAlreadyOpen()
{
    openPartsListFromViewMenu();
    auto *dock = named<QDockWidget>("partsListDock");
    QVERIFY(dock->isVisible());
    QVERIFY(start(17));
    QVERIFY(!tutorial().isStepDone());
    clickRingedWidget(named<QPushButton>("tutorialPartsListButton"));
    QVERIFY(tutorial().isStepDone());
    QVERIFY(dock->isVisible());
}

void TestTutorial::nextOnPartsListStepOpensTheList()
{
    QVERIFY(start(17));
    auto *dock = named<QDockWidget>("partsListDock");
    QVERIFY(!dock->isVisible());
    click("tutorialNextButton");
    QVERIFY(dock->isVisible());
    QVERIFY(tutorial().isStepDone());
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

void TestTutorial::foldedGroupOpensForItsStep()
{
    QTreeWidgetItem *protection = paletteGroup(palette, QStringLiteral("Protection"));
    QTreeWidgetItem *loads = paletteGroup(palette, QStringLiteral("Loads"));
    QVERIFY(protection && loads);
    clickHeading(palette, loads);
    clickHeading(palette, protection);
    QVERIFY(!loads->isExpanded());
    QVERIFY(!protection->isExpanded());

    QVERIFY(start(8));
    QVERIFY(loads->isExpanded());
    QVERIFY(!protection->isExpanded());
    QCOMPARE(Settings::savedFoldedGroups(), QStringList{ QStringLiteral("Protection") });
    QTreeWidgetItem *lamp = loadItem(palette, QStringLiteral("ceiling-lamp"));
    QVERIFY(lamp);
    QVERIFY(ringedAt(paletteRow(lamp)));
}

// Also after a refresh of the same step, as the Pause button brings: the group stays folded.
void TestTutorial::foldedGroupIsRingedAtItsHeading()
{
    QVERIFY(start(8));
    QTreeWidgetItem *loads = paletteGroup(palette, QStringLiteral("Loads"));
    QTreeWidgetItem *lamp = loadItem(palette, QStringLiteral("ceiling-lamp"));
    QVERIFY(loads && lamp);
    const QRect lampRow = paletteRow(lamp);
    QVERIFY(ringedAt(lampRow));

    clickHeading(palette, loads);
    QVERIFY(!loads->isExpanded());
    QVERIFY(ringedAt(paletteRow(loads)));
    // Folding takes the scroll bar away: the ring takes the width the heading gains.
    const QRect heading = paletteRow(loads);
    QVERIFY(ringedAt(QRect(heading.right() - 6, heading.top(), 1, heading.height())));
    QVERIFY(!ringedAt(lampRow));
    QVERIFY(saveScreenshot(*window, QStringLiteral("f22-tutorial"), QStringLiteral("folded")));

    clickToolButton("simulationToolBar", "pauseAction");
    QCoreApplication::processEvents();
    QVERIFY(!loads->isExpanded());
    QVERIFY(ringedAt(paletteRow(loads)));

    clickHeading(palette, loads);
    QVERIFY(loads->isExpanded());
    QVERIFY(ringedAt(paletteRow(lamp)));
}

void TestTutorial::nextStepOpensAFoldedGroupAgain()
{
    QVERIFY(start(1));
    QTreeWidgetItem *protection = paletteGroup(palette, QStringLiteral("Protection"));
    QVERIFY(protection);
    clickHeading(palette, protection);
    QVERIFY(!protection->isExpanded());

    QVERIFY(start(0));
    QVERIFY(!protection->isExpanded());
    QVERIFY(start(1));
    QVERIFY(protection->isExpanded());
    QTreeWidgetItem *breaker = presetItem(palette, QStringLiteral("breaker-2p-c40"));
    QVERIFY(breaker);
    QVERIFY(ringedAt(paletteRow(breaker)));
}

// Opening the ringed heading brings the component back, though its row lies below the list.
void TestTutorial::reopenedGroupShowsItsComponent()
{
    QVERIFY(start(9));
    QCOMPARE(controller->ringTargets().paletteId, QStringLiteral("tv"));
    QTreeWidgetItem *protection = paletteGroup(palette, QStringLiteral("Protection"));
    QTreeWidgetItem *loads = paletteGroup(palette, QStringLiteral("Loads"));
    QTreeWidgetItem *tv = loadItem(palette, QStringLiteral("tv"));
    QVERIFY(protection && loads && tv);
    QVERIFY(ringedAt(paletteRow(tv)));

    clickHeading(palette, loads);
    QVERIFY(!loads->isExpanded());
    QVERIFY(ringedAt(paletteRow(loads)));
    clickHeading(palette, loads);
    QTest::qWait(1000); // past Qt's delayed scroll to a pressed item
    QVERIFY(loads->isExpanded());
    QVERIFY(palette->viewport()->rect().contains(palette->visualItemRect(tv)));
    QVERIFY(ringedAt(paletteRow(tv)));
    QVERIFY(saveScreenshot(*window, QStringLiteral("f22-tutorial"), QStringLiteral("reopened")));

    // Another group opening leaves the list where it is.
    palette->verticalScrollBar()->setValue(0);
    clickHeading(palette, protection);
    clickHeading(palette, protection);
    QVERIFY(protection->isExpanded());
    QCOMPARE(palette->verticalScrollBar()->value(), 0);
}

void TestTutorial::ringFollowsWhenAGroupComesAndGoes_data()
{
    QTest::addColumn<bool>("folded");
    QTest::newRow("More folded") << true;
    QTest::newRow("More open") << false;
}

// Engineering details switched during a palette step move the ringed row.
void TestTutorial::ringFollowsWhenAGroupComesAndGoes()
{
    QFETCH(bool, folded);
    if (folded)
        Settings::saveFoldedGroups({ QStringLiteral("More") });
    QVERIFY(start(8));
    QCOMPARE(controller->ringTargets().paletteId, QStringLiteral("ceiling-lamp"));
    QTreeWidgetItem *lamp = loadItem(palette, QStringLiteral("ceiling-lamp"));
    auto *details = named<QAction>("engineeringDetailsAction");
    QVERIFY(lamp && details);
    QVERIFY(ringedAt(paletteRow(lamp)));

    details->trigger();
    QCoreApplication::processEvents();
    QTreeWidgetItem *more = paletteGroup(palette, QStringLiteral("More"));
    QVERIFY(more);
    QCOMPARE(more->isExpanded(), !folded);
    const QRect row = paletteRow(lamp);
    if (palette->viewport()->rect().contains(palette->visualItemRect(lamp)))
        QVERIFY(ringedAt(row));
    for (const int y : ringRows(row.center().x()))
        QVERIFY2(y >= row.top() - 8 && y <= row.bottom() + 8, qPrintable(QString::number(y)));

    details->trigger();
    QCoreApplication::processEvents();
    QVERIFY(!paletteGroup(palette, QStringLiteral("More")));
    QVERIFY(ringedAt(paletteRow(lamp)));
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

// The step's last wire turns the tool off as it lands, and the tool's hint goes with it.
void TestTutorial::lastWireLeavesNoToolHint()
{
    QVERIFY(start(14));
    wireOnRings();
    QCOMPARE(tutorial().nextAction()->kind, TutorialAction::Kind::Surge);
    QVERIFY(!scene->isWireMode());
    QVERIFY2(message() != QStringLiteral("Click a terminal to start a wire."),
             qPrintable(message()));
}

// Next on a wiring step with the first terminal clicked draws the wires and drops the wire in
// progress; the tool stays on, as after the learner's own last wire.
void TestTutorial::nextCancelsAWireInProgress()
{
    QVERIFY(start(5));
    clickToolButton("editToolBar", "wireAction");
    chooseSection(10);
    const QString supplyL = tutorial().terminalId(QStringLiteral("supply:L"));
    clickTerminal(supplyL);
    QCOMPARE(scene->wireStart(), supplyL);
    const auto *preview = qgraphicsitem_cast<QGraphicsLineItem *>(
            sceneItem(scene, QStringLiteral("wirePreview")));
    QVERIFY(preview);
    QVERIFY(preview->isVisible());
    click("tutorialNextButton");
    QVERIFY(tutorial().isStepDone());
    QCOMPARE(window->project().wires().size(), 3);
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(!preview->isVisible());
    QVERIFY(scene->isWireMode());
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

// Resumed at step 10 without zooming or scrolling: the socket to plug into is in view with its plug
// places, where the appliance will hang.
void TestTutorial::plugKeepsTheSocketPlacesInView()
{
    QVERIFY(start(9));
    QCOMPARE(tutorial().nextAction()->kind, TutorialAction::Kind::Plug);
    const PlacedLoad *socket = window->project().load(id(QStringLiteral("socket#1")));
    QVERIFY(socket);
    QVERIFY(inView(window->project().loadOutline(*socket)));
    QVERIFY(sceneRingInView());
}

// Resumed at steps 15 and 17 without zooming or scrolling: from the moment the surge is next until
// the step is done, every load is in view, so that what burns and what survives are seen.
void TestTutorial::surgeKeepsTheLoadsInView()
{
    QWidget *surgeButton = toolButton("simulationToolBar", "surgeAction");
    QVERIFY(start(14));
    wireOnRings();
    QCOMPARE(tutorial().nextAction()->kind, TutorialAction::Kind::Surge);
    checkLoadsInView();
    if (QTest::currentTestFailed())
        return;
    clickRingedWidget(surgeButton);
    QTRY_VERIFY(tutorial().isStepDone());
    checkLoadsInView();
    if (QTest::currentTestFailed())
        return;
    // Step 16 in the view the surge left: the bypass's two ends are ringed.
    click("tutorialNextButton");
    QCOMPARE(tutorial().step(), 15);
    QCOMPARE(countItems(scene, QStringLiteral("tutorialRing")), 2);
    ringScreenshots(QStringLiteral("delete"));

    QVERIFY(start(16));
    clickToolButton("simulationToolBar", "speed60Action");
    QTRY_VERIFY_WITH_TIMEOUT(tutorial().nextAction()->kind == TutorialAction::Kind::Surge, 20000);
    checkLoadsInView();
    if (QTest::currentTestFailed())
        return;
    clickRingedWidget(surgeButton);
    checkLoadsInView();
    if (QTest::currentTestFailed())
        return;
    QTRY_VERIFY_WITH_TIMEOUT(tutorial().isStepDone(), 20000);
    checkLoadsInView();
}

// The view zooms out to show the whole panel for the surge; a scene ring keeps its width in pixels
// at any zoom, so that it doesn't thin out to a hairline.
void TestTutorial::ringsKeepTheirWidthZoomedOut()
{
    QVERIFY(start(15));
    const QList<QRectF> rings = controller->ringTargets().scene;
    QCOMPARE(rings.size(), 2);
    // The rows just above the first ringed terminal, in the middle of it, painted in the ring's
    // colour or close to it.
    const auto amberRows = [&] {
        const QPointF top(rings[0].center().x(), rings[0].top());
        const QPoint at = canvas->viewport()->mapTo(window.get(), viewportPoint(canvas, top));
        const QImage image = window->grab().toImage();
        const QColor amber = Theme::ringColor();
        int count = 0;
        for (int y = at.y() - 16; y < at.y(); ++y) {
            const QColor c = image.pixelColor(at.x(), y);
            if (qAbs(c.red() - amber.red()) + qAbs(c.green() - amber.green())
                        + qAbs(c.blue() - amber.blue())
                < 90)
                ++count;
        }
        return count;
    };
    const int shown = amberRows();
    QVERIFY2(shown >= 2, qPrintable(QString::number(shown)));
    const qreal zoom = canvas->transform().m11();
    for (int notch = 0; notch < 9; ++notch)
        wheel(canvas->viewport(), viewportPoint(canvas, rings[0].center()), -120);
    QVERIFY(canvas->transform().m11() < zoom / 3);
    QVERIFY(inView(rings[0]));
    QVERIFY2(amberRows() >= shown - 1, qPrintable(QString::number(amberRows())));
    ringScreenshots(QStringLiteral("zoomed-out"));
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

// All 19 steps in Russian by the learner's own drags and clicks, following the rings; Next only
// once a step is done. Each step's actions and facts are a function, so that a failed check stops
// the walk.
void TestTutorial::roadmapScenarioWalksTheTutorial()
{
    Project &project = window->project();
    const Simulation &simulation = window->simulation();
    chooseLanguage(QStringLiteral("ru"));
    QCOMPARE(currentLanguage(), Language::Russian);
    chooseTutorial();
    controller = window->findChild<TutorialController *>();
    QVERIFY(controller);
    QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Шаг 1 из 19"));

    const auto placedAt = [&](const char *designation, int module) {
        const PlacedDevice *device = project.device(id(QString::fromLatin1(designation)));
        return device && device->row == 0 && device->module == module;
    };
    const auto socketOf = [&](const char *type) {
        const auto load
                = std::ranges::find(project.loads(), QString::fromLatin1(type), &PlacedLoad::type);
        return load == project.loads().end() ? QString() : load->socket;
    };
    const auto loads = { "ceiling-lamp#1",    "ceiling-lamp#2", "tv#1",
                         "air-conditioner#1", "kettle#1",       "microwave#1" };
    const auto electronics
            = { "ceiling-lamp#1", "ceiling-lamp#2", "tv#1", "air-conditioner#1", "microwave#1" };
    QWidget *surgeButton = toolButton("simulationToolBar", "surgeAction");

    const QList<std::function<void()>> steps = {
        // 1 The panel: there is nothing to do.
        [&] { QVERIFY(project.devices().isEmpty()); },
        // 2 Main breaker
        [&] {
            dropOnRing();
            QVERIFY(placedAt("QF1", 0));
        },
        // 3 Voltage relay
        [&] {
            dropOnRing();
            QVERIFY(placedAt("KV1", 2));
        },
        // 4 RCD
        [&] {
            dropOnRing();
            QVERIFY(placedAt("QD1", 4));
        },
        // 5 Line breakers
        [&] {
            for (int i = 0; i < 3; ++i)
                dropOnRing();
            QVERIFY(placedAt("QF2", 6));
            QVERIFY(placedAt("QF3", 7));
            QVERIFY(placedAt("QF4", 8));
            QCOMPARE(project.devices().size(), 6);
        },
        // 6 Wire the feed
        [&] {
            wireOnRings();
            QVERIFY(hasWire(QStringLiteral("supply:L"), QStringLiteral("QF1:1"), 10));
            QVERIFY(hasWire(QStringLiteral("supply:N"), QStringLiteral("QF1:3"), 10));
            QVERIFY(hasWire(QStringLiteral("supply:PE"), QStringLiteral("pebar:1"), 10));
            QCOMPARE(project.wires().size(), 3);
        },
        // 7 Through the relay
        [&] {
            wireOnRings();
            QVERIFY(hasWire(QStringLiteral("QF1:2"), QStringLiteral("KV1:1"), 10));
            QVERIFY(hasWire(QStringLiteral("QF1:4"), QStringLiteral("KV1:N1"), 10));
            QVERIFY(hasWire(QStringLiteral("KV1:2"), QStringLiteral("QD1:1"), 10));
            QVERIFY(hasWire(QStringLiteral("KV1:N2"), QStringLiteral("QD1:N1"), 10));
            QCOMPARE(project.wires().size(), 7);
        },
        // 8 To the lines
        [&] {
            wireOnRings();
            QVERIFY(hasWire(QStringLiteral("QD1:2"), QStringLiteral("QF2:1"), 10));
            QVERIFY(hasWire(QStringLiteral("QF2:1"), QStringLiteral("QF3:1"), 10));
            QVERIFY(hasWire(QStringLiteral("QF3:1"), QStringLiteral("QF4:1"), 10));
            QVERIFY(hasWire(QStringLiteral("QD1:N2"), QStringLiteral("nbar:1"), 10));
            QCOMPARE(project.wires().size(), 11);
        },
        // 9 Lighting line
        [&] {
            dropOnRing();
            dropOnRing();
            wireOnRings();
            const PlacedLoad *lamp1 = project.load(id(QStringLiteral("ceiling-lamp#1")));
            const PlacedLoad *lamp2 = project.load(id(QStringLiteral("ceiling-lamp#2")));
            QVERIFY(lamp1 && lamp2);
            QCOMPARE(lamp1->position, QPointF(0, 270));
            QCOMPARE(lamp2->position, QPointF(45, 270));
            QVERIFY(hasWire(QStringLiteral("QF2:2"), QStringLiteral("ceiling-lamp#1:L"), 1.5));
            QVERIFY(hasWire(QStringLiteral("nbar:2"), QStringLiteral("ceiling-lamp#1:N"), 1.5));
            QVERIFY(hasWire(QStringLiteral("pebar:2"), QStringLiteral("ceiling-lamp#1:PE"), 1.5));
            for (const char *terminal : { "L", "N", "PE" }) {
                QVERIFY2(hasWire(QStringLiteral("ceiling-lamp#1:") + QLatin1String(terminal),
                                 QStringLiteral("ceiling-lamp#2:") + QLatin1String(terminal), 1.5),
                         terminal);
            }
            QCOMPARE(project.wires().size(), 17);
        },
        // 10 Socket lines: the tutorial has placed and wired the sockets; the learner plugs in.
        [&] {
            QCOMPARE(project.wires().size(), 29);
            const PlacedLoad *socket1 = project.load(id(QStringLiteral("socket#1")));
            QVERIFY(socket1);
            QVERIFY2(inView(project.loadOutline(*socket1)), "the TV's socket with its plug places");
            dropOnRing();
            dropOnRing();
            QVERIFY(project.load(id(QStringLiteral("socket#3"))));
            const PlacedLoad socket3 = *project.load(id(QStringLiteral("socket#3")));
            // On the ringed socket, above each plug place: it goes into the place nearest.
            for (int place = 1; place <= 2; ++place) {
                dropOnRing(QPointF(project.plugPlaceRect(socket3, place).center().x(),
                                   controller->ringTargets().scene.value(0).center().y()));
            }
            QCOMPARE(socketOf("tv"), id(QStringLiteral("socket#1")));
            QCOMPARE(socketOf("air-conditioner"), id(QStringLiteral("socket#2")));
            QCOMPARE(project.pluggedInto(socket3.id),
                     (QStringList{ id(QStringLiteral("kettle#1")),
                                   id(QStringLiteral("microwave#1")) }));
        },
        // 11 Power on
        [&] {
            clickToolButton("simulationToolBar", "speed10Action");
            switchOnRing(); // QF1
            QCOMPARE(tutorial().nextAction()->kind, TutorialAction::Kind::Wait);
            QTRY_VERIFY_WITH_TIMEOUT(tutorial().nextAction()->kind == TutorialAction::Kind::Switch,
                                     20000);
            while (tutorial().nextAction() && !QTest::currentTestFailed())
                switchOnRing();
            QCOMPARE(simulation.relayState(id(QStringLiteral("KV1"))), RelayState::Closed);
            for (const char *device : { "QF1", "QD1", "QF2", "QF3", "QF4" })
                QVERIFY2(simulation.isOn(id(QString::fromLatin1(device))), device);
            for (const char *load : loads) {
                QVERIFY2(simulation.isOn(id(QString::fromLatin1(load))), load);
                QVERIFY2(simulation.isEnergized(id(QString::fromLatin1(load))), load);
            }
        },
        // 12 Overload, at ×60 as the text suggests
        [&] {
            dropOnRing();
            QCOMPARE(socketOf("washing-machine"), id(QStringLiteral("socket#4")));
            switchOnRing();
            clickToolButton("simulationToolBar", "speed60Action");
            const QString qf4 = id(QStringLiteral("QF4"));
            QTRY_COMPARE_WITH_TIMEOUT(simulation.tripCause(qf4), TripCause::Overload, 30000);
            switchOnRing(); // the washing machine off
            switchOnRing(); // QF4
            QVERIFY(!simulation.isOn(id(QStringLiteral("washing-machine#1"))));
            QVERIFY(simulation.isOn(qf4));
            QVERIFY(simulation.isEnergized(id(QStringLiteral("kettle#1"))));
        },
        // 13 Short circuit
        [&] {
            chooseOnRing("shortCircuitAction");
            const QString qf3 = id(QStringLiteral("QF3"));
            QTRY_COMPARE(simulation.tripCause(qf3), TripCause::ShortCircuit);
            chooseOnRing("removeFaultAction");
            switchOnRing();
            QCOMPARE(simulation.fault(id(QStringLiteral("socket#1"))), Fault::None);
            QVERIFY(simulation.isOn(qf3));
            QVERIFY(simulation.isEnergized(id(QStringLiteral("tv#1"))));
        },
        // 14 Leakage
        [&] {
            chooseOnRing("leakageAction");
            const QString qd1 = id(QStringLiteral("QD1"));
            QTRY_COMPARE(simulation.tripCause(qd1), TripCause::Leakage);
            chooseOnRing("removeFaultAction");
            switchOnRing();
            QCOMPARE(simulation.fault(id(QStringLiteral("kettle#1"))), Fault::None);
            QVERIFY(simulation.isOn(qd1));
            QVERIFY(simulation.isEnergized(id(QStringLiteral("kettle#1"))));
        },
        // 15 Bypassed relay
        [&] {
            wireOnRings();
            QVERIFY(hasWire(QStringLiteral("QF1:2"), QStringLiteral("QD1:1"), 10));
            checkLoadsInView();
            clickRingedWidget(surgeButton);
            QVERIFY(simulation.isSurging());
            for (const char *load : electronics)
                QTRY_VERIFY2(simulation.isBurned(id(QString::fromLatin1(load))), load);
            QVERIFY(!simulation.isBurned(id(QStringLiteral("kettle#1"))));
            checkLoadsInView();
        },
        // 16 Repair
        [&] {
            deleteWireOnRing();
            chooseOnRing("replaceAction"); // the TV; the tutorial replaces the rest
            QVERIFY(!hasWire(QStringLiteral("QF1:2"), QStringLiteral("QD1:1"), 10));
            for (const char *load : loads)
                QVERIFY2(!simulation.isBurned(id(QString::fromLatin1(load))), load);
        },
        // 17 Relay at work
        [&] {
            QTRY_VERIFY_WITH_TIMEOUT(tutorial().nextAction()->kind == TutorialAction::Kind::Surge,
                                     20000);
            checkLoadsInView();
            clickRingedWidget(surgeButton);
            QCOMPARE(simulation.relayState(id(QStringLiteral("KV1"))), RelayState::CutOff);
            checkLoadsInView();
            QTRY_VERIFY_WITH_TIMEOUT(tutorial().isStepDone(), 20000);
            checkLoadsInView();
            QVERIFY(!simulation.isSurging());
            QCOMPARE(simulation.relayState(id(QStringLiteral("KV1"))), RelayState::Closed);
            for (const char *load : loads)
                QVERIFY2(!simulation.isBurned(id(QString::fromLatin1(load))), load);
        },
        // 18 Parts list
        [&] {
            auto *dock = named<QDockWidget>("partsListDock");
            clickRingedWidget(named<QPushButton>("tutorialPartsListButton"));
            QVERIFY(dock->isVisible());
            QVERIFY(tutorial().isStepDone());
            checkTextsShowWhole();
        },
    };
    for (int number = 1; number <= steps.size(); ++number) {
        steps.at(number - 1)();
        if (QTest::currentTestFailed())
            return;
        goOn(number);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(text("tutorialStepLabel"), QStringLiteral("Шаг %1 из 19").arg(number + 1));
    }

    // 19 Done: saving ends the tutorial.
    auto *save = named<QPushButton>("tutorialSaveButton");
    QCOMPARE(named<QPushButton>("tutorialNextButton")->text(), QStringLiteral("Завершить"));
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ save });
    checkTextsShowWhole();
    if (QTest::currentTestFailed())
        return;
    QVERIFY(saveScreenshot(*window, "f11", "step-19"));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("panel.panel"));
    // A learner types once the caret shows in the file name field: the dialog can report itself
    // active before its field has the focus, and keys sent before then leave "/" selected.
    const bool opened = onModal<QFileDialog>(
            [&](QFileDialog &d) {
                QTRY_VERIFY(d.focusWidget() && d.focusWidget()->hasFocus());
                typeInFileDialog(d, path);
            },
            [&] { clickRingedWidget(save); }, "saveDialog");
    QVERIFY(opened);
    QTRY_VERIFY(!named<QDockWidget>("tutorialDock"));
    controller = nullptr;
    QVERIFY(!window->isTutorialRunning());
    QVERIFY(Settings::savedTutorialEnded());
    QVERIFY(QFileInfo::exists(path));
    QCOMPARE(window->filePath(), path);
    QVERIFY(!window->isWindowModified());
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(countItems(scene, QStringLiteral("tutorialRing")), 0);

    // The editor allows everything again: a drop on a free slot places a device.
    const QPoint freeSlot = viewportPoint(canvas, scene->slotRect(0, 10, 1).center());
    QVERIFY(canvas->viewport()->rect().contains(freeSlot));
    dropPreset(canvas, palette, "breaker-1p-c16", freeSlot);
    QCOMPARE(project.devices().size(), 7);
    QCOMPARE(project.designation(project.devices().last().id), QStringLiteral("QF5"));
    QCOMPARE(project.devices().last().module, 10);
    QVERIFY(window->isWindowModified());
    QVERIFY(saveScreenshot(*window, "f11", "scenario-end"));
}

// The tutorial refuses a comb busbar before the placement is looked at: on the jumpered breakers
// the user reads its refusal, not the jumper hint.
void TestTutorial::busbarDropAsksTheTutorialFirst()
{
    QVERIFY(start(16));
    Project &project = window->project();
    const PlacedDevice *qf2 = project.device(id(QStringLiteral("QF2")));
    QVERIFY(qf2);
    QVERIFY(hasWire(QStringLiteral("QF2:1"), QStringLiteral("QF3:1"), 10));
    const int wires = int(project.wires().size());
    dropPreset(canvas, palette, "comb-busbar-1p",
               viewportPoint(canvas, scene->slotRect(qf2->row, qf2->module, 1).center()));
    QVERIFY(project.busbars().isEmpty());
    QCOMPARE(project.wires().size(), wires);
    QVERIFY(!message().isEmpty());
    QVERIFY(!message().contains(QStringLiteral("jumpers")));
    QVERIFY(saveScreenshot(*window, "f16-tutorial", "busbar-refused"));
}

// Steps 6, 11, 15 and 17 at their start in Kazakh and in English, with every text whole.
void TestTutorial::scenarioInKazakhAndEnglish()
{
    struct Case
    {
        const char *code;
        const char *stepLabel; // of step 6
    };
    for (const Case &language : { Case{ "kk", "Қадам 6 / 19" }, Case{ "en", "Step 6 of 19" } }) {
        const QString code = QString::fromLatin1(language.code);
        chooseLanguage(code);
        for (const int number : { 6, 11, 15, 17 }) {
            QVERIFY(start(number - 1));
            QCOMPARE(tutorial().step(), number - 1);
            if (number == 6)
                QCOMPARE(text("tutorialStepLabel"), QString::fromUtf8(language.stepLabel));
            checkTextsShowWhole();
            if (QTest::currentTestFailed())
                return;
            QVERIFY(saveScreenshot(
                    *window, "f11",
                    QStringLiteral("%1-%2").arg(code).arg(number, 2, 10, QLatin1Char('0'))));
        }
    }
}

QTEST_MAIN(TestTutorial)
#include "tst_tutorial.moc"
