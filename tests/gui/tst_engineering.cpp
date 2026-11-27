// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/mainwindow.h"
#include "app/propertiespanel.h"
#include "app/sceneitems.h"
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
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGraphicsItem>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QSettings>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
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
    void wireRowsShowDefaults();
    void editsPanelWireLength();
    void basicViewKeepsAShortCableLength();
    void aluminiumOnTheSocketWire();
    void customRatingResetsOnSectionChange();
    void undoOfMaterialRestoresCustomRating();
    void shortHeatingConstantShowsTheNote();
    void loadRowsAndPowerFactor();
    void faultResistanceRowFollowsTheFault();
    void supplyBoxEdits();
    void russianAndKazakhCaptionsFit();
    void scenarioWeakSupplyAndCurve();

private:
    void createWindow();
    // The tutorial panel without KV1, or with it.
    void addPanel(bool relay = false);
    void select(const QString &id);
    // A click on the device's picture, away from its handle.
    void clickDevice(const QString &id);
    void clickSupply();
    // Selects the wire between two terminals, in either direction; returns its id.
    QString selectWire(const QString &a, const QString &b);
    [[nodiscard]] const Wire &wireBetween(const QString &a, const QString &b) const;
    void turnDetailsOn();
    // Right-clicks the load's picture and chooses the named action of the menu.
    void chooseFault(const QString &loadId, const char *action);
    // Clicks into the field and replaces its number with text; Enter only when asked.
    void typeInto(QAbstractSpinBox *spin, const QString &text, bool enter = true);
    // Clicks the File menu action and types path into the file dialog it opens.
    void chooseFile(const char *action, const QString &path);
    void clickHandle(const QString &id);
    void switchLanguage(const char *action);
    // After the retranslated layout settles: the text of a caption narrower than it needs.
    QString clippedCaption();
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    QTemporaryDir qtSettings;
};

void TestEngineering::initTestCase()
{
    useTemporarySettings();
    // Qt's file dialog keeps its own state in the native settings, which stay out of the user's.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, qtSettings.path());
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

const Wire &TestEngineering::wireBetween(const QString &a, const QString &b) const
{
    for (const Wire &wire : window->project().wires()) {
        if ((wire.from == a && wire.to == b) || (wire.from == b && wire.to == a))
            return wire;
    }
    qFatal("no wire between %s and %s", qPrintable(a), qPrintable(b));
}

QString TestEngineering::selectWire(const QString &a, const QString &b)
{
    const QString id = wireBetween(a, b).id;
    select(id);
    return id;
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

void TestEngineering::chooseFault(const QString &loadId, const char *action)
{
    const auto *item = dynamic_cast<LoadItem *>(sceneItem(scene, loadId));
    QVERIFY(item);
    QTest::mouseClick(
            canvas->viewport(), Qt::RightButton, {},
            viewportPoint(canvas, item->mapToScene(item->shape().boundingRect().center())));
    auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(menu);
    QVERIFY(QTest::qWaitFor([menu] { return menu->isVisible(); }));
    clickMenuItem(menu, named<QAction>(action));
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
    QVERIFY(saveScreenshot(*window, "f12", "supply-selected"));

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

void TestEngineering::wireRowsShowDefaults()
{
    addPanel();
    turnDetailsOn();
    selectWire(QStringLiteral("d4:2"), QStringLiteral("l3:L"));
    auto *material = named<QComboBox>("materialCombo");
    QVERIFY(material->isVisible());
    QCOMPARE(material->currentText(), QStringLiteral("Copper"));
    auto *ampacity = named<QSpinBox>("ampacitySpin");
    QVERIFY(ampacity->isVisible());
    QCOMPARE(ampacity->value(), 27);
    QCOMPARE(ampacity->suffix(), QStringLiteral(" A"));
    QCOMPARE(named<QSpinBox>("wireTimeConstantSpin")->value(), 120);
    QVERIFY(!named<QLabel>("wireTimeConstantNote")->isVisible());
    QVERIFY(named<QLabel>("wireEngineeringLabel")->isVisible());
    QVERIFY(named<QDoubleSpinBox>("lengthSpin")->isVisible());
    QCOMPARE(named<QDoubleSpinBox>("lengthSpin")->minimum(), 0.1);
    QVERIFY(saveScreenshot(*window, "f12", "wire"));

    selectWire(QStringLiteral("d3:1"), QStringLiteral("d4:1"));
    auto *length = named<QDoubleSpinBox>("lengthSpin");
    QVERIFY(length->isVisible());
    QCOMPARE(length->value(), 0.3);
    QCOMPARE(length->minimum(), 0.1);

    turnDetailsOn(); // the same menu item, now off
    QVERIFY(!named<QSpinBox>("ampacitySpin")->isVisible());
    QVERIFY(!named<QLabel>("wireEngineeringLabel")->isVisible());
    QVERIFY(!length->isVisible());
    selectWire(QStringLiteral("d4:2"), QStringLiteral("l3:L"));
    QVERIFY(length->isVisible());
    QCOMPARE(length->minimum(), 0.5);
}

void TestEngineering::editsPanelWireLength()
{
    addPanel();
    turnDetailsOn();
    const QString id = selectWire(QStringLiteral("d3:1"), QStringLiteral("d4:1"));
    const int undoCount = window->undoStack().count();
    typeInto(named<QDoubleSpinBox>("lengthSpin"), QStringLiteral("0.8"));
    const Project &project = window->project();
    QCOMPARE(project.wire(id)->length, 0.8);
    QCOMPARE(wireBetween(QStringLiteral("d4:1"), QStringLiteral("d5:1")).length, 0.3);
    QCOMPARE(window->undoStack().count(), undoCount + 1);
    window->undoStack().undo();
    QCOMPARE(project.wire(id)->length, 0.3);
}

void TestEngineering::basicViewKeepsAShortCableLength()
{
    addPanel();
    turnDetailsOn();
    const QString id = selectWire(QStringLiteral("d4:2"), QStringLiteral("l3:L"));
    typeInto(named<QDoubleSpinBox>("lengthSpin"), QStringLiteral("0.2"));
    QCOMPARE(window->project().wire(id)->length, 0.2);

    turnDetailsOn(); // the same menu item, now off
    select(id);
    QCOMPARE(named<QDoubleSpinBox>("lengthSpin")->value(), 0.2);
    QCOMPARE(window->project().wire(id)->length, 0.2);
}

void TestEngineering::aluminiumOnTheSocketWire()
{
    addPanel();
    turnDetailsOn();
    const QString id = selectWire(QStringLiteral("d4:2"), QStringLiteral("l3:L"));
    const Project &project = window->project();
    auto *panel = named<PropertiesPanel>("propertiesPanel");
    QSignalSpy hints(panel, &PropertiesPanel::hint);
    chooseComboItem(named<QComboBox>("materialCombo"), QStringLiteral("Aluminium"));
    QCOMPARE(project.wire(id)->material, Material::Aluminium);
    QCOMPARE(named<QSpinBox>("ampacitySpin")->value(), 20);

    chooseComboItem(named<QComboBox>("sectionCombo"), QStringLiteral("1.5 mm\u00b2"));
    QCOMPARE(project.wire(id)->section, 2.5);
    QCOMPARE(named<QComboBox>("sectionCombo")->currentText(), QStringLiteral("2.5 mm\u00b2"));
    QVERIFY(!hints.isEmpty());
    QCOMPARE(hints.last().first().toString(),
             QStringLiteral("Aluminium wire starts at 2.5 mm\u00b2."));

    const QString lamp = selectWire(QStringLiteral("d3:2"), QStringLiteral("l1:L"));
    QCOMPARE(project.wire(lamp)->section, 1.5);
    hints.clear();
    chooseComboItem(named<QComboBox>("materialCombo"), QStringLiteral("Aluminium"));
    QCOMPARE(project.wire(lamp)->material, Material::Copper);
    QCOMPARE(named<QComboBox>("materialCombo")->currentText(), QStringLiteral("Copper"));
    QCOMPARE(hints.last().first().toString(),
             QStringLiteral("Aluminium wire starts at 2.5 mm\u00b2."));
}

void TestEngineering::customRatingResetsOnSectionChange()
{
    addPanel();
    turnDetailsOn();
    const QString id = selectWire(QStringLiteral("d4:2"), QStringLiteral("l3:L"));
    const Project &project = window->project();
    typeInto(named<QSpinBox>("ampacitySpin"), QStringLiteral("24"));
    QCOMPARE(project.wire(id)->ampacity, std::optional<double>(24));
    chooseComboItem(named<QComboBox>("sectionCombo"), QStringLiteral("4 mm\u00b2"));
    QVERIFY(!project.wire(id)->ampacity);
    QCOMPARE(named<QSpinBox>("ampacitySpin")->value(), 38);
}

void TestEngineering::undoOfMaterialRestoresCustomRating()
{
    addPanel();
    turnDetailsOn();
    const QString id = selectWire(QStringLiteral("d4:2"), QStringLiteral("l3:L"));
    const Project &project = window->project();
    typeInto(named<QSpinBox>("ampacitySpin"), QStringLiteral("24"));
    chooseComboItem(named<QComboBox>("materialCombo"), QStringLiteral("Aluminium"));
    QVERIFY(!project.wire(id)->ampacity);
    QCOMPARE(named<QSpinBox>("ampacitySpin")->value(), 20);
    window->undoStack().undo();
    QCOMPARE(project.wire(id)->material, Material::Copper);
    QCOMPARE(project.wire(id)->ampacity, std::optional<double>(24));
}

void TestEngineering::shortHeatingConstantShowsTheNote()
{
    addPanel();
    turnDetailsOn();
    const QString id = selectWire(QStringLiteral("d4:2"), QStringLiteral("l3:L"));
    auto *note = named<QLabel>("wireTimeConstantNote");
    auto *spin = named<QSpinBox>("wireTimeConstantSpin");
    typeInto(spin, QStringLiteral("60"));
    QCOMPARE(window->project().wire(id)->timeConstant, std::optional<double>(60));
    QVERIFY(note->isVisible());
    QCOMPARE(note->text(),
             QStringLiteral("Shorter than a breaker's (73 s): this wire can overheat before an "
                            "overload trips the breaker."));
    typeInto(spin, QStringLiteral("80"));
    QVERIFY(!note->isVisible());
}

void TestEngineering::loadRowsAndPowerFactor()
{
    addPanel();
    turnDetailsOn();
    select(QStringLiteral("l9")); // the kettle
    auto *spin = named<QDoubleSpinBox>("powerFactorSpin");
    QVERIFY(spin->isVisible());
    QCOMPARE(spin->value(), 1.0);
    QVERIFY(!named<QDoubleSpinBox>("faultResistanceSpin")->isVisible());
    const int undoCount = window->undoStack().count();
    typeInto(spin, QStringLiteral("0.8"));
    QCOMPARE(window->project().load(u"l9")->powerFactor, 0.8);
    QCOMPARE(window->undoStack().count(), undoCount + 1);

    select(QStringLiteral("l3")); // Socket 1
    QVERIFY(!spin->isVisible());
}

void TestEngineering::faultResistanceRowFollowsTheFault()
{
    addPanel();
    turnDetailsOn();
    select(QStringLiteral("l3"));
    auto *spin = named<QDoubleSpinBox>("faultResistanceSpin");
    QVERIFY(!spin->isVisible());
    chooseFault(QStringLiteral("l3"), "shortCircuitAction");
    QCOMPARE(scene->selectedLoadId(), QStringLiteral("l3"));
    QVERIFY(spin->isVisible());
    QCOMPARE(spin->value(), 0.001);
    QCOMPARE(spin->suffix(), QStringLiteral(" \u03a9"));

    Simulation &simulation = window->simulation();
    const int undoCount = window->undoStack().count();
    typeInto(spin, QStringLiteral("5"));
    QCOMPARE(simulation.faultResistance(u"l3"), 5.0);
    QCOMPARE(window->undoStack().count(), undoCount);

    chooseFault(QStringLiteral("l3"), "leakageAction");
    QCOMPARE(spin->value(), 1000.0);
    QVERIFY(saveScreenshot(*window, "f12", "load"));

    chooseFault(QStringLiteral("l3"), "removeFaultAction");
    QVERIFY(!spin->isVisible());
}

void TestEngineering::supplyBoxEdits()
{
    addPanel();
    turnDetailsOn();
    clickSupply();
    QVERIFY(scene->isSupplySelected());
    auto *voltage = named<QSpinBox>("supplyVoltageSpin");
    auto *impedance = named<QDoubleSpinBox>("loopImpedanceSpin");
    auto *curve = named<QComboBox>("upstreamCurveCombo");
    auto *rating = named<QComboBox>("upstreamRatingCombo");
    QCOMPARE(voltage->value(), 230);
    QCOMPARE(impedance->value(), 0.4);
    QCOMPARE(curve->currentText(), QStringLiteral("C"));
    QCOMPARE(rating->currentText(), QStringLiteral("50 A"));

    const Project &project = window->project();
    const SupplySettings defaults = project.supplySettings();
    const int undoCount = window->undoStack().count();
    typeInto(voltage, QStringLiteral("210"));
    QCOMPARE(project.supplySettings().voltage, 210.0);
    QCOMPARE(named<QLabel>("supplyVoltageLabel")->text(), QStringLiteral("Supply 210 V"));
    typeInto(impedance, QStringLiteral("2"));
    QCOMPARE(project.supplySettings().impedance, 2.0);
    chooseComboItem(curve, QStringLiteral("B"));
    chooseComboItem(rating, QStringLiteral("25 A"));
    QCOMPARE(project.supplySettings().upstreamCurve, QStringLiteral("B"));
    QCOMPARE(project.supplySettings().upstreamRating, 25.0);
    QCOMPARE(window->undoStack().count(), undoCount + 4);
    QVERIFY(saveScreenshot(*window, "f12", "supply"));

    while (window->undoStack().canUndo())
        window->undoStack().undo();
    QCOMPARE(project.supplySettings(), defaults);
}

void TestEngineering::chooseFile(const char *action, const QString &path)
{
    auto *menu = named<QMenu>("fileMenu");
    auto *item = named<QAction>(action);
    QVERIFY2(menu && item, action);
    bool typed = false;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        timer.stop();
        auto *edit = dialog->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
        if (QTest::qWaitForWindowActive(dialog) && edit && edit->hasFocus()) {
            edit->setText(path);
            typed = true;
            QTest::keyClick(edit, Qt::Key_Return);
        }
        if (dialog->isVisible())
            dialog->close();
    });
    timer.start(10);
    QMenuBar *bar = window->menuBar();
    QTest::mouseMove(bar, bar->actionGeometry(menu->menuAction()).center());
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, item);
    QVERIFY2(typed, action);
}

void TestEngineering::clickHandle(const QString &id)
{
    const auto *item = dynamic_cast<DeviceItem *>(sceneItem(scene, id));
    QVERIFY2(item, qPrintable(id));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, item->mapToScene(item->handleRect().center())));
}

void TestEngineering::switchLanguage(const char *action)
{
    auto *languageMenu = named<QMenu>("languageMenu");
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu, named<QAction>(action));
}

QString TestEngineering::clippedCaption()
{
    QTest::qWait(50);
    for (const QLabel *label : named<QWidget>("propertiesPanel")->findChildren<QLabel *>()) {
        if (label->isVisible() && !label->wordWrap() && label->width() < label->sizeHint().width())
            return label->text();
    }
    return QString();
}

void TestEngineering::russianAndKazakhCaptionsFit()
{
    addPanel();
    turnDetailsOn();
    const auto checkBoth = [this](const char *language) {
        chooseFault(QStringLiteral("l3"), "shortCircuitAction");
        QCOMPARE(scene->selectedLoadId(), QStringLiteral("l3"));
        QVERIFY(named<QDoubleSpinBox>("faultResistanceSpin")->isVisible());
        QCOMPARE(clippedCaption(), QString());
        QVERIFY(saveScreenshot(*window, "f12", QStringLiteral("load-") + QLatin1String(language)));
        clickSupply();
        QVERIFY(scene->isSupplySelected());
        QCOMPARE(clippedCaption(), QString());
        QVERIFY(saveScreenshot(*window, "f12",
                               QStringLiteral("supply-") + QLatin1String(language)));
    };
    switchLanguage("languageAction_ru");
    checkBoth("ru");
    switchLanguage("languageAction_kk");
    checkBoth("kk");
}

void TestEngineering::scenarioWeakSupplyAndCurve()
{
    const QString folder = qtSettings.path();
    Settings::saveFileFolder(folder);
    addPanel();
    canvas->setTransform(QTransform::fromScale(0.6, 0.6));
    canvas->centerOn(QPointF(140, 300));
    Project &project = window->project();
    Simulation &simulation = window->simulation();

    // 1. Details off.
    select(QStringLiteral("d4"));
    QVERIFY(!named<QSpinBox>("timeConstantSpin")->isVisible());
    QVERIFY(!named<QComboBox>("curveCombo")->isVisible());
    select(QStringLiteral("l3"));
    QVERIFY(!named<QDoubleSpinBox>("powerFactorSpin")->isVisible());
    selectWire(QStringLiteral("d4:2"), QStringLiteral("l3:L"));
    QVERIFY(!named<QComboBox>("materialCombo")->isVisible());
    QVERIFY(!named<QSpinBox>("ampacitySpin")->isVisible());
    QVERIFY(!named<QSpinBox>("wireTimeConstantSpin")->isVisible());
    clickSupply();
    QVERIFY(!scene->isSupplySelected());
    QVERIFY(saveScreenshot(*window, "f12", "1-basic"));

    // 2. Details on.
    turnDetailsOn();
    select(QStringLiteral("d4"));
    QVERIFY(named<QComboBox>("curveCombo")->isVisible());
    QVERIFY(named<QSpinBox>("timeConstantSpin")->isVisible());
    QVERIFY(saveScreenshot(*window, "f12", "2-details"));

    // 3. A weak supply: C16 does not trip on the short circuit.
    auto *pause = named<QAction>("pauseAction");
    QTest::mouseClick(named<QToolBar>("simulationToolBar")->widgetForAction(pause), Qt::LeftButton);
    QVERIFY(pause->isChecked());
    for (const char *id : { "d1", "d2", "d3", "d4", "d5" })
        clickHandle(QString::fromLatin1(id));
    clickSupply();
    QVERIFY(scene->isSupplySelected());
    typeInto(named<QDoubleSpinBox>("loopImpedanceSpin"), QStringLiteral("2"));
    QCOMPARE(project.supplySettings().impedance, 2.0);
    chooseFault(QStringLiteral("l3"), "shortCircuitAction");
    QCOMPARE(simulation.tripCause(u"d4"), TripCause::None);
    const double current = simulation.deviceCurrent(u"d4");
    QVERIFY2(current > 80 && current < 160, qPrintable(QString::number(current)));
    QVERIFY(saveScreenshot(*window, "f12", "3-weak-supply"));
    chooseFault(QStringLiteral("l3"), "removeFaultAction");

    // 4. Curve B trips at once.
    select(QStringLiteral("d4"));
    chooseComboItem(named<QComboBox>("curveCombo"), QStringLiteral("B"));
    QCOMPARE(project.device(QStringLiteral("d4"))->parameters["curve"].toString(),
             QStringLiteral("B"));
    chooseFault(QStringLiteral("l3"), "shortCircuitAction");
    QCOMPARE(simulation.tripCause(u"d4"), TripCause::ShortCircuit);
    QVERIFY(saveScreenshot(*window, "f12", "4-curve-b"));
    chooseFault(QStringLiteral("l3"), "removeFaultAction");

    // 5. Undo the curve, save, New, Open.
    window->undoStack().undo();
    QCOMPARE(project.device(QStringLiteral("d4"))->parameters["curve"].toString(),
             QStringLiteral("C"));
    const QString path = folder + QStringLiteral("/f12.panel");
    chooseFile("saveAsAction", path);
    QVERIFY(QFileInfo::exists(path));
    auto *newAction = named<QAction>("newAction");
    newAction->trigger();
    QCOMPARE(window->project().supplySettings().impedance, 0.4);
    chooseFile("openAction", path);
    QCOMPARE(window->project().supplySettings().impedance, 2.0);
    QCOMPARE(window->project().device(QStringLiteral("d4"))->parameters["curve"].toString(),
             QStringLiteral("C"));

    // 6. Russian and Kazakh.
    select(QStringLiteral("d4"));
    switchLanguage("languageAction_ru");
    const auto hasCaption = [this](const QString &text) {
        for (const QLabel *label : window->findChildren<QLabel *>()) {
            if (label->isVisible() && label->text() == text)
                return true;
        }
        return false;
    };
    // The retranslated layout settles, then every caption shows whole.
    const auto clippedLabel = [this] {
        QTest::qWait(50);
        for (const QLabel *label : named<QWidget>("propertiesPanel")->findChildren<QLabel *>()) {
            if (label->isVisible() && !label->wordWrap()
                && label->width() < label->sizeHint().width())
                return label->text();
        }
        return QString();
    };
    QVERIFY(hasCaption(QString::fromUtf8("Тепловая постоянная времени")));
    QVERIFY(hasCaption(QString::fromUtf8("Инженерные параметры")));
    QCOMPARE(clippedLabel(), QString());
    QVERIFY(saveScreenshot(*window, "f12", "6-ru"));
    switchLanguage("languageAction_kk");
    QVERIFY(hasCaption(QString::fromUtf8("Жылулық уақыт тұрақтысы")));
    QCOMPARE(clippedLabel(), QString());
    QVERIFY(saveScreenshot(*window, "f12", "6-kk"));
}

QTEST_MAIN(TestEngineering)
#include "tst_engineering.moc"
