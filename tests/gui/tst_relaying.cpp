// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/propertiespanel.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/project.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPalette>
#include <QRegularExpression>
#include <QStatusBar>
#include <QTest>
#include <QToolBar>
#include <QUndoStack>

#include <memory>

class TestRelaying : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void simulationToolBarHoldsTimeAndSurge();
    void surgeButtonRaisesSupplyForTenSeconds();
    void newDuringSurgeResetsTheToolbar();
    void readoutFollowsLanguageDuringSurge();
    void relayFromPalette();
    void relayHasNoHandle();
    void displayFollowsTheRelay();
    void surgeBurnsUnprotectedElectronics();
    void menuOffersReplaceOnlyWhenBurned();
    void replaceRepairs();
    void burnIsNotAnEdit();
    void burnSurvivesDeleteAndUndo();
    void burnMarkKeepsTerminalsAndButtonClear();
    void buttonFollowsTheLoadsOpacity();
    void roadmapScenarioPlacesTheRelay();
    void roadmapScenarioRelayCutsTheSurge();
    void roadmapScenarioSurgeBurnsAndReplaceRepairs();
    void scenarioInRussianAndKazakh();

private:
    void chooseLanguage(const char *actionName);
    // Replaces the window with a fresh one, as at the start of a test.
    void restartWindow();

    // Clicks the toolbar button of the action.
    void clickToolButton(const char *name);
    // Verifies that the relay's limits text is as tall as its lines need at its width.
    void checkLimitsShowWhole();
    [[nodiscard]] QString supplyText() const;
    [[nodiscard]] DeviceItem *deviceItem(const QString &id) const;
    // The viewport point over the middle of the rect of the device's item.
    [[nodiscard]] QPoint onRect(const QString &id, const QRectF &rect) const;
    void clickHandle(const QString &id);
    void useRelayPanel();
    [[nodiscard]] LoadItem *loadItem(const QString &id) const;
    [[nodiscard]] QPoint onLoad(const QString &id, const QRectF &rect) const;
    // The plain tutorial panel, zoomed out, paused, with QF1 to QF4 and the lamps, the TV, the
    // air conditioner, the kettle and the microwave switched on by clicks.
    void useTutorialPanel();
    // useTutorialPanel() and a surge: the electronics burn.
    void burnElectronics();
    QMenu *openLoadMenu(const QString &id);
    // Clicks Replace in the open menu, dx off the middle of its row: a second click on the same
    // spot so soon would count as a double click, which a menu ignores.
    void chooseReplace(QMenu *menu, int dx);
    // 0..255: the alpha of the load's on/off button, between its symbol and its ring, with the
    // scene rendered onto a transparent image
    [[nodiscard]] int buttonAlpha(const LoadItem *item) const;
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
};

void TestRelaying::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestRelaying::init()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = named<CanvasView>("canvasView");
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
}

void TestRelaying::cleanup()
{
    window.reset();
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestRelaying::clickToolButton(const char *name)
{
    auto *action = named<QAction>(name);
    QVERIFY2(action, name);
    QWidget *button = named<QToolBar>("simulationToolBar")->widgetForAction(action);
    QVERIFY2(button, name);
    QTest::mouseClick(button, Qt::LeftButton);
}

void TestRelaying::checkLimitsShowWhole()
{
    const auto *limits = named<QLabel>("relayLimitsLabel");
    const int needed = limits->heightForWidth(limits->width());
    QVERIFY2(limits->height() >= needed,
             qPrintable(QStringLiteral("%1 high at width %2, needs %3")
                                .arg(limits->height())
                                .arg(limits->width())
                                .arg(needed)));
}

QString TestRelaying::supplyText() const
{
    return named<QLabel>("supplyVoltageLabel")->text();
}

void TestRelaying::simulationToolBarHoldsTimeAndSurge()
{
    auto *simulationBar = named<QToolBar>("simulationToolBar");
    auto *editBar = named<QToolBar>("editToolBar");
    QVERIFY(simulationBar);
    QVERIFY(editBar);
    for (const char *name :
         { "pauseAction", "speed1Action", "speed10Action", "speed60Action", "surgeAction" }) {
        auto *action = named<QAction>(name);
        QVERIFY2(action, name);
        QVERIFY2(simulationBar->widgetForAction(action), name);
        QVERIFY2(!editBar->widgetForAction(action), name);
    }
    QCOMPARE(supplyText(), QStringLiteral("Supply 230 V"));
    auto *surge = named<QAction>("surgeAction");
    QVERIFY(!surge->isChecked());
    QCOMPARE(surge->text(), QStringLiteral("Voltage surge"));
    QVERIFY(saveScreenshot(*window, "f10a", "toolbar"));
}

void TestRelaying::surgeButtonRaisesSupplyForTenSeconds()
{
    clickToolButton("pauseAction");
    clickToolButton("surgeAction");
    Simulation &simulation = window->simulation();
    auto *surge = named<QAction>("surgeAction");
    QVERIFY(simulation.isSurging());
    QCOMPARE(supplyText(), QStringLiteral("Supply 350 V"));
    QVERIFY(surge->isChecked());
    QCOMPARE(named<QLabel>("supplyVoltageLabel")->palette().color(QPalette::WindowText),
             QColor(Qt::red));
    QCOMPARE(window->statusBar()->currentMessage(), QStringLiteral("Voltage surge: 350 V"));
    QVERIFY(saveScreenshot(*window, "f10a", "surge"));

    const double elapsed = simulation.elapsed();
    clickToolButton("surgeAction");
    QVERIFY(surge->isChecked());
    QCOMPARE(simulation.elapsed(), elapsed);
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(!window->isWindowModified());

    simulation.step(10);
    QCOMPARE(supplyText(), QStringLiteral("Supply 230 V"));
    QVERIFY(!surge->isChecked());
    QCOMPARE(window->statusBar()->currentMessage(),
             QStringLiteral("Voltage back to normal: 230 V"));
}

void TestRelaying::newDuringSurgeResetsTheToolbar()
{
    clickToolButton("pauseAction");
    clickToolButton("surgeAction");
    QCOMPARE(supplyText(), QStringLiteral("Supply 350 V"));
    auto *fileMenu = named<QMenu>("fileMenu");
    clickMenuBarItem(*window, fileMenu);
    clickMenuItem(fileMenu, named<QAction>("newAction"));
    QCOMPARE(supplyText(), QStringLiteral("Supply 230 V"));
    QVERIFY(!named<QAction>("surgeAction")->isChecked());
}

void TestRelaying::readoutFollowsLanguageDuringSurge()
{
    clickToolButton("pauseAction");
    clickToolButton("surgeAction");
    auto *languageMenu = named<QMenu>("languageMenu");
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu, named<QAction>("languageAction_ru"));
    QCOMPARE(supplyText(), QStringLiteral("Ввод 350 В"));
    QCOMPARE(named<QAction>("surgeAction")->text(), QStringLiteral("Скачок напряжения"));
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu, named<QAction>("languageAction_en"));
    QCOMPARE(supplyText(), QStringLiteral("Supply 350 V"));
}

DeviceItem *TestRelaying::deviceItem(const QString &id) const
{
    return dynamic_cast<DeviceItem *>(sceneItem(scene, id));
}

QPoint TestRelaying::onRect(const QString &id, const QRectF &rect) const
{
    const DeviceItem *item = deviceItem(id);
    return viewportPoint(canvas, item->mapToScene(rect.center()));
}

void TestRelaying::clickHandle(const QString &id)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      onRect(id, deviceItem(id)->handleRect()));
}

void TestRelaying::useRelayPanel()
{
    addRelayTutorialPanel(window->project());
    canvas->setTransform(QTransform::fromScale(0.6, 0.6));
    canvas->centerOn(QPointF(140, 300));
}

void TestRelaying::relayFromPalette()
{
    auto *palette = named<PaletteWidget>("paletteTree");
    QVERIFY(palette);
    dropPreset(canvas, palette, "breaker-2p-c40",
               viewportPoint(canvas, scene->slotRect(0, 0, 2).center()));
    dropPreset(canvas, palette, "voltage-relay-63",
               viewportPoint(canvas, scene->slotRect(0, 2, 2).center()));
    Project &project = window->project();
    const PlacedDevice *relay = project.device(QStringLiteral("d2"));
    QVERIFY(relay);
    QCOMPARE(relay->type, QStringLiteral("voltage-relay"));
    QCOMPARE(project.designation(relay->id), QStringLiteral("KV1"));
    QCOMPARE(scene->selectedDeviceId(), relay->id);

    auto *rating = named<QComboBox>("ratingCombo");
    QCOMPARE(rating->currentText(), QStringLiteral("63 A"));
    QCOMPARE(named<QLabel>("relayLimitsLabel")->text(),
             QStringLiteral("Off above 250 V and below 170 V; back on 15 s after the voltage is "
                            "normal"));
    QVERIFY(named<QLabel>("relayLimitsLabel")->isVisibleTo(window.get()));
    QVERIFY(!named<QLabel>("curveValueLabel")->isVisibleTo(window.get()));
    QVERIFY(!named<QLabel>("residualValueLabel")->isVisibleTo(window.get()));
    checkLimitsShowWhole();
    QVERIFY(saveScreenshot(*window, "f10a", "properties"));

    chooseComboItem(rating, QStringLiteral("40 A"));
    QCOMPARE(project.device(relay->id)->parameters["ratedCurrent"].toInt(), 40);
    window->undoStack().undo();
    QCOMPARE(project.device(relay->id)->parameters["ratedCurrent"].toInt(), 63);
}

void TestRelaying::relayHasNoHandle()
{
    useRelayPanel();
    const DeviceItem *item = deviceItem(QStringLiteral("d6"));
    QVERIFY(item);
    QVERIFY(item->switchRect().isEmpty());
    const Simulation &simulation = window->simulation();
    const RelayState before = simulation.relayState(u"d6");
    QTest::mouseClick(
            canvas->viewport(), Qt::LeftButton, {},
            onRect(QStringLiteral("d6"),
                   QRectF(QPointF(), item->boundingRect().size()).adjusted(0, 20, 0, -20)));
    QCOMPARE(simulation.relayState(u"d6"), before);
    for (const char *id : { "d1", "d2", "d3", "d4", "d5" })
        QVERIFY(!simulation.isOn(QString::fromLatin1(id)));
}

void TestRelaying::displayFollowsTheRelay()
{
    useRelayPanel();
    clickToolButton("pauseAction");
    Simulation &simulation = window->simulation();
    const DeviceItem *item = deviceItem(QStringLiteral("d6"));
    QVERIFY(!item->displayRect().isEmpty());
    QCOMPARE(item->displayLook(), DeviceItem::DisplayLook::Dark);
    QCOMPARE(item->displayText(), QString());

    clickHandle(QStringLiteral("d1"));
    QCOMPARE(simulation.relayState(u"d6"), RelayState::Waiting);
    QCOMPARE(item->displayLook(), DeviceItem::DisplayLook::Waiting);
    const int shown = item->displayText().toInt();
    QVERIFY2(shown >= 220 && shown <= 231, qPrintable(item->displayText()));

    clickToolButton("speed10Action");
    QTRY_COMPARE(item->displayLook(), DeviceItem::DisplayLook::Passing);

    clickToolButton("pauseAction");
    clickToolButton("surgeAction");
    QCOMPARE(item->displayLook(), DeviceItem::DisplayLook::CutOff);
    QVERIFY2(item->displayText().toInt() >= 340, qPrintable(item->displayText()));
    QVERIFY(QRegularExpression(QStringLiteral("^KV1 switched off: \\d+ V, above 250 V$"))
                    .match(window->statusBar()->currentMessage())
                    .hasMatch());
    canvas->setTransform(QTransform::fromScale(2, 2)); // close enough to read the digits
    canvas->centerOn(deviceItem(QStringLiteral("d6"))->sceneBoundingRect().center());
    QVERIFY(saveScreenshot(*window, "f10a", "relay-cut-off"));

    simulation.step(10); // the surge ends, so the back-on delay starts
    QVERIFY(!simulation.isSurging());
    QCOMPARE(simulation.relayState(u"d6"), RelayState::CutOff);
    QCOMPARE(item->displayLook(), DeviceItem::DisplayLook::Waiting);
    const int normal = item->displayText().toInt();
    QVERIFY2(normal >= 220 && normal <= 240, qPrintable(item->displayText()));
    QVERIFY(saveScreenshot(*window, "f10a", "relay-back-on-delay"));

    clickToolButton("speed60Action");
    QTRY_VERIFY_WITH_TIMEOUT(window->statusBar()->currentMessage()
                                             == QStringLiteral("KV1 switched back on")
                                     && item->displayLook() == DeviceItem::DisplayLook::Passing,
                             5000);
}

LoadItem *TestRelaying::loadItem(const QString &id) const
{
    return dynamic_cast<LoadItem *>(sceneItem(scene, id));
}

QPoint TestRelaying::onLoad(const QString &id, const QRectF &rect) const
{
    return viewportPoint(canvas, loadItem(id)->mapToScene(rect.center()));
}

void TestRelaying::useTutorialPanel()
{
    Project &project = window->project();
    addTutorialDevices(project);
    addTutorialWires(project);
    addTutorialLoads(project);
    canvas->setTransform(QTransform::fromScale(0.6, 0.6));
    canvas->centerOn(QPointF(140, 300));
    clickToolButton("pauseAction");
    const Simulation &simulation = window->simulation();
    for (const char *name : { "d1", "d2", "d3", "d4", "d5" }) {
        const QString id = QString::fromLatin1(name);
        clickHandle(id);
        QVERIFY2(simulation.isOn(id), name);
    }
    for (const char *name : { "l1", "l2", "l7", "l8", "l9", "l10" }) {
        const QString id = QString::fromLatin1(name);
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                          onLoad(id, loadItem(id)->buttonRect()));
        QVERIFY2(simulation.isOn(id), name);
        QVERIFY2(simulation.isEnergized(id), name);
    }
}

void TestRelaying::burnElectronics()
{
    useTutorialPanel();
    clickToolButton("surgeAction");
}

QMenu *TestRelaying::openLoadMenu(const QString &id)
{
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {},
                      onLoad(id, loadItem(id)->shape().boundingRect()));
    auto *menu = named<QMenu>("deviceContextMenu");
    if (menu)
        static_cast<void>(QTest::qWaitFor([menu] { return menu->isVisible(); }));
    return menu;
}

void TestRelaying::chooseReplace(QMenu *menu, int dx)
{
    const QPoint point
            = menu->actionGeometry(named<QAction>("replaceAction")).center() + QPoint(dx, 0);
    QTest::mouseMove(menu, point);
    QTest::mouseClick(menu, Qt::LeftButton, {}, point);
    QCoreApplication::processEvents();
}

void TestRelaying::surgeBurnsUnprotectedElectronics()
{
    burnElectronics();
    const Simulation &simulation = window->simulation();
    for (const char *name : { "l1", "l2", "l7", "l8", "l10" }) {
        const QString id = QString::fromLatin1(name);
        QVERIFY2(simulation.isBurned(id), name);
        QVERIFY2(loadItem(id)->isBurned(), name);
        QVERIFY2(!loadItem(id)->isRunning(), name);
        QVERIFY2(!loadItem(id)->burnMarkRect().isEmpty(), name);
    }
    QVERIFY(!simulation.isBurned(u"l9"));
    QVERIFY(simulation.isEnergized(u"l9"));
    QVERIFY(loadItem(QStringLiteral("l9"))->isRunning());
    QVERIFY(!loadItem(QStringLiteral("l9"))->isBurned());
    QVERIFY(loadItem(QStringLiteral("l9"))->burnMarkRect().isEmpty());
    QVERIFY2(QRegularExpression(QStringLiteral("burned out at \\d+ V$"))
                     .match(window->statusBar()->currentMessage())
                     .hasMatch(),
             qPrintable(window->statusBar()->currentMessage()));
    canvas->setTransform(QTransform::fromScale(1.6, 1.6)); // close enough to see the marks
    canvas->centerOn(QPointF(110, 300));
    QVERIFY(saveScreenshot(*window, "f10a", "burned"));
}

void TestRelaying::menuOffersReplaceOnlyWhenBurned()
{
    burnElectronics();
    QMenu *menu = openLoadMenu(QStringLiteral("l9"));
    QVERIFY(menu && menu->isVisible());
    auto *replace = named<QAction>("replaceAction");
    QVERIFY(replace);
    QVERIFY(!menu->actions().contains(replace));
    menu->close();

    menu = openLoadMenu(QStringLiteral("l7"));
    QVERIFY(menu && menu->isVisible());
    QCOMPARE(menu->actions().first(), replace);
    QVERIFY(menu->actions().at(1)->isSeparator());
    QCOMPARE(replace->text(), QStringLiteral("Replace"));
}

void TestRelaying::replaceRepairs()
{
    burnElectronics();
    Simulation &simulation = window->simulation();
    QMenu *menu = openLoadMenu(QStringLiteral("l7"));
    QVERIFY(menu && menu->isVisible());
    chooseReplace(menu, -20);
    QVERIFY(simulation.isBurned(u"l7")); // the surge is still on
    QVERIFY(loadItem(QStringLiteral("l7"))->isBurned());

    simulation.step(10);
    QVERIFY(!simulation.isSurging());
    QVERIFY(simulation.isBurned(u"l7"));
    menu = openLoadMenu(QStringLiteral("l7"));
    QVERIFY(menu && menu->isVisible());
    chooseReplace(menu, 20);
    QVERIFY(!simulation.isBurned(u"l7"));
    QVERIFY(simulation.isEnergized(u"l7"));
    QVERIFY(!loadItem(QStringLiteral("l7"))->isBurned());
    QVERIFY(loadItem(QStringLiteral("l7"))->isRunning());
}

void TestRelaying::burnIsNotAnEdit()
{
    burnElectronics();
    QVERIFY(window->simulation().isBurned(u"l7"));
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(!window->isWindowModified());
}

void TestRelaying::burnSurvivesDeleteAndUndo()
{
    burnElectronics();
    QTest::mouseClick(
            canvas->viewport(), Qt::LeftButton, {},
            onLoad(QStringLiteral("l1"), loadItem(QStringLiteral("l1"))->shape().boundingRect()));
    QVERIFY(loadItem(QStringLiteral("l1"))->isSelected());
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!window->project().load(QStringLiteral("l1")));
    window->undoStack().undo();
    QVERIFY(window->project().load(QStringLiteral("l1")));
    QVERIFY(window->simulation().isBurned(u"l1"));
    QVERIFY(loadItem(QStringLiteral("l1"))->isBurned());
}

void TestRelaying::burnMarkKeepsTerminalsAndButtonClear()
{
    Project &project = window->project();
    addTutorialDevices(project);
    addTutorialWires(project);
    addTutorialLoads(project);
    const Catalog &catalog = project.catalog();
    for (const char *name : { "l1", "l2", "l7", "l8", "l10" }) {
        const QString id = QString::fromLatin1(name);
        LoadItem *item = loadItem(id);
        QVERIFY2(item, name);
        item->setFault(true, false);
        item->setBurned(true);
        const QRectF mark = item->burnMarkRect();
        QVERIFY2(!mark.isEmpty(), name);
        QVERIFY2(!mark.intersects(item->buttonRect()), name);
        QVERIFY2(!mark.intersects(item->faultMarkRect()), name);
        const LoadType *type = catalog.loadType(project.load(id)->type);
        for (const TerminalSpec &terminal : type->terminals) {
            const QRectF around(terminal.position - QPointF(3.6, 3.6), QSizeF(7.2, 7.2));
            QVERIFY2(!mark.intersects(around), qPrintable(id + QLatin1Char(':') + terminal.name));
        }
        item->setBurned(false);
        QVERIFY2(item->burnMarkRect().isEmpty(), name);
    }
}

int TestRelaying::buttonAlpha(const LoadItem *item) const
{
    constexpr int scale = 4;
    const QRectF button = item->buttonRect();
    QImage image((button.size() * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    scene->render(&painter, QRectF(image.rect()), item->mapRectToScene(button));
    painter.end();
    const QPointF face = button.center() - button.topLeft() + QPointF(0, 3);
    return qAlpha(image.pixel((face * scale).toPoint()));
}

// The burned look dims only the picture, and the button keeps the item's own opacity.
void TestRelaying::buttonFollowsTheLoadsOpacity()
{
    auto *palette = named<PaletteWidget>("paletteTree");
    QVERIFY(palette);
    dragLoadOver(canvas, palette, "ceiling-lamp", viewportPoint(canvas, QPointF(18, 288)));
    const LoadItem *preview = loadItem(QStringLiteral("loadPreview"));
    QVERIFY(preview);
    QCOMPARE(preview->opacity(), 0.6);
    const int previewAlpha = buttonAlpha(preview);
    QVERIFY2(previewAlpha < 255, qPrintable(QString::number(previewAlpha)));
    leaveDrag(canvas);

    burnElectronics();
    QVERIFY(loadItem(QStringLiteral("l1"))->isBurned());
    QCOMPARE(buttonAlpha(loadItem(QStringLiteral("l1"))), 255);
}

void TestRelaying::chooseLanguage(const char *actionName)
{
    auto *languageMenu = named<QMenu>("languageMenu");
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu, named<QAction>(actionName));
}

void TestRelaying::restartWindow()
{
    window.reset();
    init();
}

void TestRelaying::roadmapScenarioPlacesTheRelay()
{
    auto *palette = named<PaletteWidget>("paletteTree");
    QVERIFY(palette);
    dropPreset(canvas, palette, "breaker-2p-c40",
               viewportPoint(canvas, scene->slotRect(0, 0, 2).center()));
    dropPreset(canvas, palette, "rcd-2p-40-30",
               viewportPoint(canvas, scene->slotRect(0, 4, 2).center()));
    dropPreset(canvas, palette, "voltage-relay-63",
               viewportPoint(canvas, scene->slotRect(0, 2, 2).center()));
    Project &project = window->project();
    const PlacedDevice *relay = project.device(QStringLiteral("d3"));
    QVERIFY(relay);
    QCOMPARE(project.designation(relay->id), QStringLiteral("KV1"));
    QCOMPARE(named<QComboBox>("ratingCombo")->currentText(), QStringLiteral("63 A"));
    checkLimitsShowWhole();
    QVERIFY(saveScreenshot(*window, "f10a", "scenario-1"));
}

void TestRelaying::roadmapScenarioRelayCutsTheSurge()
{
    useRelayPanel();
    addTutorialLoads(window->project());
    clickToolButton("pauseAction");
    Simulation &simulation = window->simulation();
    for (const char *name : { "d1", "d2", "d3", "d4", "d5" })
        clickHandle(QString::fromLatin1(name));
    for (const char *name : { "l1", "l2", "l7", "l8", "l9", "l10" }) {
        const QString id = QString::fromLatin1(name);
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                          onLoad(id, loadItem(id)->buttonRect()));
    }
    const DeviceItem *relay = deviceItem(QStringLiteral("d6"));
    clickToolButton("speed10Action");
    QTRY_COMPARE_WITH_TIMEOUT(relay->displayLook(), DeviceItem::DisplayLook::Passing, 5000);
    for (const char *name : { "l1", "l2" })
        QVERIFY2(loadItem(QString::fromLatin1(name))->isRunning(), name);
    const int shown = relay->displayText().toInt();
    QVERIFY2(shown >= 220 && shown <= 240, qPrintable(relay->displayText()));
    QVERIFY(saveScreenshot(*window, "f10a", "scenario-2"));

    clickToolButton("pauseAction");
    clickToolButton("surgeAction");
    QCOMPARE(relay->displayLook(), DeviceItem::DisplayLook::CutOff);
    for (const char *name : { "l1", "l2", "l7", "l8", "l9", "l10" }) {
        const QString id = QString::fromLatin1(name);
        QVERIFY2(!simulation.isBurned(id), name);
        QVERIFY2(!loadItem(id)->isRunning(), name);
    }
    QVERIFY2(window->statusBar()->currentMessage().startsWith(QStringLiteral("KV1 switched off")),
             qPrintable(window->statusBar()->currentMessage()));
    QVERIFY(saveScreenshot(*window, "f10a", "scenario-3"));

    clickToolButton("speed60Action");
    QTRY_VERIFY_WITH_TIMEOUT(!simulation.isSurging(), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(relay->displayLook(), DeviceItem::DisplayLook::Passing, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(loadItem(QStringLiteral("l1"))->isRunning(), 5000);
    QVERIFY(loadItem(QStringLiteral("l2"))->isRunning());
    QVERIFY(saveScreenshot(*window, "f10a", "scenario-4"));
}

void TestRelaying::roadmapScenarioSurgeBurnsAndReplaceRepairs()
{
    burnElectronics();
    const Simulation &simulation = window->simulation();
    for (const char *name : { "l1", "l2", "l7", "l8", "l10" })
        QVERIFY2(simulation.isBurned(QString::fromLatin1(name)), name);
    QVERIFY(simulation.isEnergized(u"l9"));
    QVERIFY(loadItem(QStringLiteral("l9"))->isRunning());
    QMenu *menu = openLoadMenu(QStringLiteral("l7"));
    QVERIFY(menu && menu->isVisible());
    chooseReplace(menu, -20);
    QVERIFY(simulation.isBurned(u"l7")); // the surge is still on
    window->simulation().step(10);
    QVERIFY(!simulation.isSurging());
    menu = openLoadMenu(QStringLiteral("l7"));
    QVERIFY(menu && menu->isVisible());
    chooseReplace(menu, 20);
    QVERIFY(!simulation.isBurned(u"l7"));
    QVERIFY(loadItem(QStringLiteral("l7"))->isRunning());
    canvas->setTransform(QTransform::fromScale(1.6, 1.6));
    canvas->centerOn(QPointF(110, 300));
    QVERIFY(saveScreenshot(*window, "f10a", "scenario-5"));
}

void TestRelaying::scenarioInRussianAndKazakh()
{
    struct LanguageCase
    {
        const char *action;
        const char *code;
    };
    for (const LanguageCase &language :
         { LanguageCase{ "languageAction_ru", "ru" }, LanguageCase{ "languageAction_kk", "kk" } }) {
        restartWindow();
        chooseLanguage(language.action);
        burnElectronics();
        canvas->setTransform(QTransform::fromScale(1.6, 1.6));
        canvas->centerOn(QPointF(110, 300));
        QVERIFY(saveScreenshot(
                *window, "f10a",
                QStringLiteral("scenario-%1-burned").arg(language.code).toLatin1().constData()));

        restartWindow();
        chooseLanguage(language.action);
        useRelayPanel();
        clickToolButton("pauseAction");
        QTest::mouseClick(
                canvas->viewport(), Qt::LeftButton, {},
                onRect(QStringLiteral("d6"), deviceItem(QStringLiteral("d6"))->boundingRect()));
        QCOMPARE(scene->selectedDeviceId(), QStringLiteral("d6"));
        clickToolButton("surgeAction");
        checkLimitsShowWhole();
        QVERIFY(saveScreenshot(
                *window, "f10a",
                QStringLiteral("scenario-%1-relay").arg(language.code).toLatin1().constData()));
    }
    chooseLanguage("languageAction_en");
}

QTEST_MAIN(TestRelaying)
#include "tst_relaying.moc"
