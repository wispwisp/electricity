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
#include <QLabel>
#include <QMenu>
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

private:
    // Clicks the toolbar button of the action.
    void clickToolButton(const char *name);
    [[nodiscard]] QString supplyText() const;
    [[nodiscard]] DeviceItem *deviceItem(const QString &id) const;
    // The viewport point over the middle of the rect of the device's item.
    [[nodiscard]] QPoint onRect(const QString &id, const QRectF &rect) const;
    void clickHandle(const QString &id);
    void useRelayPanel();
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
    QTest::qWait(50); // the wrapped label's height settles after the event loop runs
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

    clickToolButton("speed60Action");
    QTRY_VERIFY_WITH_TIMEOUT(window->statusBar()->currentMessage()
                                             == QStringLiteral("KV1 switched back on")
                                     && item->displayLook() == DeviceItem::DisplayLook::Passing,
                             5000);
}

QTEST_MAIN(TestRelaying)
#include "tst_relaying.moc"
