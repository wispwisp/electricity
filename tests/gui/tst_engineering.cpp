// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/mainwindow.h"
#include "app/settings.h"
#include "core/project.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractSpinBox>
#include <QAction>
#include <QComboBox>
#include <QGraphicsItem>
#include <QGroupBox>
#include <QLabel>
#include <QMenu>
#include <QSpinBox>
#include <QTest>
#include <QUndoStack>

#include <memory>

class TestEngineering : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void basicViewHidesEngineering();
    void settingShowsDeviceRows();
    void basicRowsStayAboveEngineering();
    void turningOffKeepsDeviceValues();
    void editsCurveAndTimeConstant();
    void editsRelaySettings();
    void typedTimeConstantGoesToItsDevice();
    void turningOffDeselectsTheSupply();
    void settingPersists();
    void clickOnTrippedSupplyStillResets();

private:
    void createWindow();
    // The tutorial panel without KV1, or with it.
    void addPanel(bool relay = false);
    void select(const QString &id);
    // A click on the device's picture, away from its handle.
    void clickDevice(const QString &id);
    void clickSupply();
    void turnDetailsOn();
    // Clicks into the field and replaces its number with text; Enter only when asked.
    void typeInto(QAbstractSpinBox *spin, const QString &text, bool enter = true);
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
};

void TestEngineering::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestEngineering::init()
{
    clearSettings();
    Settings::saveLanguage(Language::English);
    createWindow();
}

void TestEngineering::cleanup()
{
    window.reset();
}

void TestEngineering::createWindow()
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

void TestEngineering::addPanel(bool relay)
{
    Project &project = window->project();
    if (relay) {
        addRelayTutorialPanel(project);
    } else {
        addTutorialDevices(project);
        addTutorialWires(project);
    }
    addTutorialLoads(project);
}

void TestEngineering::select(const QString &id)
{
    QGraphicsItem *item = sceneItem(scene, id);
    QVERIFY2(item, qPrintable(id));
    scene->clearSelection();
    item->setSelected(true);
}

void TestEngineering::clickDevice(const QString &id)
{
    const QRectF rect = sceneItem(scene, id)->sceneBoundingRect();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, QPointF(rect.center().x(), rect.center().y() + 22)));
    QCOMPARE(scene->selectedDeviceId(), id);
}

void TestEngineering::clickSupply()
{
    const QGraphicsItem *supply = sceneItem(scene, QStringLiteral("supply"));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, supply->mapToScene(supply->boundingRect().center())));
}

void TestEngineering::turnDetailsOn()
{
    auto *settingsMenu = named<QMenu>("settingsMenu");
    clickMenuBarItem(*window, settingsMenu);
    // By keyboard: the offscreen mouse leaves a menu ignoring clicks that come where the last
    // test's was.
    QTest::keyClick(settingsMenu, Qt::Key_Down);
    QTest::keyClick(settingsMenu, Qt::Key_Down);
    QCOMPARE(settingsMenu->activeAction(), named<QAction>("engineeringDetailsAction"));
    QTest::keyClick(settingsMenu, Qt::Key_Return);
    // The closed menu stays the active window offscreen, and then no field can take the focus.
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

void TestEngineering::typeInto(QAbstractSpinBox *spin, const QString &text, bool enter)
{
    QTest::mouseClick(spin, Qt::LeftButton, {}, QPoint(spin->width() / 4, spin->height() / 2));
    QVERIFY(spin->hasFocus());
    QTest::keyClick(spin, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(spin, text);
    if (enter)
        QTest::keyClick(spin, Qt::Key_Return);
}

void TestEngineering::basicViewHidesEngineering()
{
    addPanel();
    select(QStringLiteral("d4"));
    QVERIFY(named<QLabel>("curveValueLabel")->isVisible());
    QCOMPARE(named<QLabel>("curveValueLabel")->text(), QStringLiteral("C"));
    QVERIFY(!named<QComboBox>("curveCombo")->isVisible());
    QVERIFY(!named<QSpinBox>("timeConstantSpin")->isVisible());
    QVERIFY(!named<QLabel>("deviceEngineeringLabel")->isVisible());
    QVERIFY(saveScreenshot(*window, "f12", "basic"));

    clickSupply();
    QVERIFY(!scene->isSupplySelected());
    QVERIFY(!named<QWidget>("supplyBox")->isVisible());
}

void TestEngineering::settingShowsDeviceRows()
{
    addPanel(true);
    turnDetailsOn();
    auto *action = named<QAction>("engineeringDetailsAction");
    QVERIFY(action->isChecked());
    QVERIFY(Settings::savedEngineeringDetails());

    select(QStringLiteral("d4"));
    auto *curve = named<QComboBox>("curveCombo");
    QVERIFY(curve->isVisible());
    QStringList curves;
    for (int i = 0; i < curve->count(); ++i)
        curves << curve->itemText(i);
    QCOMPARE(curves, (QStringList{ "B", "C", "D" }));
    QCOMPARE(curve->currentText(), QStringLiteral("C"));
    QVERIFY(!named<QLabel>("curveValueLabel")->isVisible());
    auto *timeConstant = named<QSpinBox>("timeConstantSpin");
    QVERIFY(timeConstant->isVisible());
    QCOMPARE(timeConstant->value(), 73);
    QCOMPARE(timeConstant->suffix(), QStringLiteral(" s"));
    QVERIFY(named<QLabel>("deviceEngineeringLabel")->isVisible());

    select(QStringLiteral("d6"));
    QCOMPARE(named<QSpinBox>("relayUpperSpin")->value(), 250);
    QCOMPARE(named<QSpinBox>("relayLowerSpin")->value(), 170);
    QCOMPARE(named<QSpinBox>("reconnectDelaySpin")->value(), 15);
    QVERIFY(saveScreenshot(*window, "f12", "device"));
}

void TestEngineering::basicRowsStayAboveEngineering()
{
    addPanel(true);
    turnDetailsOn();
    auto *panel = named<QWidget>("propertiesPanel");
    const auto top
            = [&](const char *name) { return named<QWidget>(name)->mapTo(panel, QPoint()).y(); };
    select(QStringLiteral("d6"));
    QVERIFY(top("relayLimitsLabel") < top("deviceEngineeringLabel"));
    select(QStringLiteral("d4"));
    QVERIFY(top("curveCombo") < top("deviceEngineeringLabel"));
}

void TestEngineering::turningOffKeepsDeviceValues()
{
    addPanel();
    turnDetailsOn();
    select(QStringLiteral("d4"));
    typeInto(named<QSpinBox>("timeConstantSpin"), QStringLiteral("40"));
    turnDetailsOn(); // the same menu item, now off
    QVERIFY(!named<QAction>("engineeringDetailsAction")->isChecked());
    QVERIFY(!named<QSpinBox>("timeConstantSpin")->isVisible());
    QVERIFY(!named<QLabel>("deviceEngineeringLabel")->isVisible());
    QCOMPARE(window->project().device(QStringLiteral("d4"))->timeConstant,
             std::optional<double>(40));
}

void TestEngineering::editsCurveAndTimeConstant()
{
    addPanel();
    turnDetailsOn();
    Project &project = window->project();
    select(QStringLiteral("d4"));
    const int undoCount = window->undoStack().count();
    chooseComboItem(named<QComboBox>("curveCombo"), QStringLiteral("B"));
    QCOMPARE(project.device(QStringLiteral("d4"))->parameters["curve"].toString(),
             QStringLiteral("B"));
    QCOMPARE(window->undoStack().count(), undoCount + 1);

    // Typing the shown value is no edit.
    auto *spin = named<QSpinBox>("timeConstantSpin");
    typeInto(spin, QStringLiteral("73"));
    QVERIFY(!project.device(QStringLiteral("d4"))->timeConstant);
    QCOMPARE(window->undoStack().count(), undoCount + 1);

    typeInto(spin, QStringLiteral("40"));
    QCOMPARE(project.device(QStringLiteral("d4"))->timeConstant, std::optional<double>(40));
    QCOMPARE(window->undoStack().count(), undoCount + 2);

    window->undoStack().undo();
    window->undoStack().undo();
    QCOMPARE(project.device(QStringLiteral("d4"))->parameters["curve"].toString(),
             QStringLiteral("C"));
    QVERIFY(!project.device(QStringLiteral("d4"))->timeConstant);
}

void TestEngineering::editsRelaySettings()
{
    addPanel(true);
    turnDetailsOn();
    select(QStringLiteral("d6"));
    typeInto(named<QSpinBox>("relayUpperSpin"), QStringLiteral("260"));
    typeInto(named<QSpinBox>("relayLowerSpin"), QStringLiteral("150"));
    typeInto(named<QSpinBox>("reconnectDelaySpin"), QStringLiteral("30"));
    const PlacedDevice *relay = window->project().device(QStringLiteral("d6"));
    QCOMPARE(relay->relayUpper, std::optional<double>(260));
    QCOMPARE(relay->relayLower, std::optional<double>(150));
    QCOMPARE(relay->relayReconnectDelay, std::optional<double>(30));
    QCOMPARE(named<QLabel>("relayLimitsLabel")->text(),
             QStringLiteral("Off above 260 V and below 150 V; back on 30 s after the voltage is "
                            "normal"));
}

void TestEngineering::typedTimeConstantGoesToItsDevice()
{
    addPanel();
    turnDetailsOn();
    clickDevice(QStringLiteral("d4"));
    typeInto(named<QSpinBox>("timeConstantSpin"), QStringLiteral("50"), false);
    clickDevice(QStringLiteral("d5"));
    const Project &project = window->project();
    QCOMPARE(project.device(QStringLiteral("d4"))->timeConstant, std::optional<double>(50));
    QVERIFY(!project.device(QStringLiteral("d5"))->timeConstant);
}

void TestEngineering::turningOffDeselectsTheSupply()
{
    turnDetailsOn();
    clickSupply();
    QVERIFY(scene->isSupplySelected());
    QVERIFY(named<QWidget>("supplyBox")->isVisible());
    QVERIFY(saveScreenshot(*window, "f12", "supply"));

    turnDetailsOn(); // the same menu item, now off
    QVERIFY(!named<QAction>("engineeringDetailsAction")->isChecked());
    QVERIFY(!scene->isSupplySelected());
    QVERIFY(named<QLabel>("propertiesHint")->isVisible());
}

void TestEngineering::settingPersists()
{
    turnDetailsOn();
    window.reset();
    createWindow();
    QVERIFY(named<QAction>("engineeringDetailsAction")->isChecked());
    addPanel();
    select(QStringLiteral("d4"));
    QVERIFY(named<QComboBox>("curveCombo")->isVisible());
}

void TestEngineering::clickOnTrippedSupplyStillResets()
{
    turnDetailsOn();
    Project &project = window->project();
    const QString lamp = project.addLoad(loadFromType(
            *project.catalog().loadType(QStringLiteral("ceiling-lamp")), QPointF(0, 270)));
    QVERIFY(!lamp.isEmpty());
    for (const char *terminal : { "L", "N" }) {
        const bool phase = QLatin1String(terminal) == QLatin1String("L");
        const QString supply = QStringLiteral("supply:") + QLatin1String(terminal);
        const QString load = lamp + QLatin1Char(':') + QLatin1String(terminal);
        Wire wire{ {}, phase ? supply : load, phase ? load : supply, 2.5 };
        wire.conductor = project.conductorFor(wire.from, wire.to);
        wire.length = 0.3;
        QVERIFY(!project.addWire(wire).isEmpty());
    }
    QVERIFY(window->simulation().setFault(lamp, Fault::ShortCircuit));
    QCOMPARE(window->simulation().tripCause(SupplyBreakerId), TripCause::ShortCircuit);
    QVERIFY(window->simulation().setFault(lamp, Fault::None));
    QCOMPARE(window->simulation().tripCause(SupplyBreakerId), TripCause::ShortCircuit);

    clickSupply();
    QCOMPARE(window->simulation().tripCause(SupplyBreakerId), TripCause::None);
    QVERIFY(!scene->isSupplySelected());
}

QTEST_MAIN(TestEngineering)
#include "tst_engineering.moc"
