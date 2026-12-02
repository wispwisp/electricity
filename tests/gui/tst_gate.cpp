// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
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
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QStatusBar>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>

#include <functional>
#include <memory>

using Kind = UserAction::Kind;

namespace {
// A lamp's picture centre whose top-left, (202.5, 292.5), lies on the load grid.
constexpr QPointF kLampCursor(220.5, 310.5);
constexpr QPointF kLampTopLeft(202.5, 292.5);
// Another free place for a lamp.
constexpr QPointF kOtherLampCursor(310.5, 310.5);

// Records what it is asked and answers with answer: "" lets everything through.
class RecordingGate : public ActionGate
{
public:
    QString refusal(UserAction &action) override
    {
        asked << action;
        return answer;
    }
    QString answer;
    QList<UserAction> asked;
};

// Lets everything through and puts a dropped load that isn't plugged in at (0, 270).
class MovingGate : public RecordingGate
{
public:
    QString refusal(UserAction &action) override
    {
        const QString answer = RecordingGate::refusal(action);
        if (action.kind == Kind::PlaceLoad && action.socket.isEmpty())
            action.position = QPointF(0, 270);
        return answer;
    }
};

// The last action of that kind the gate was asked about, or nullptr.
const UserAction *lastAsked(const RecordingGate &gate, Kind kind)
{
    for (qsizetype i = gate.asked.size() - 1; i >= 0; --i) {
        if (gate.asked[i].kind == kind)
            return &gate.asked[i];
    }
    return nullptr;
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
} // namespace

class TestGate : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void dropDeviceAsks();
    void previewIsTintedWhenRefused();
    void dropLoadAsks();
    void gateMovesALoadDrop();
    void movesAsk();
    void busbarActionsAsk();
    void switchesAsk();
    void testButtonAsks();
    void wireAsksAtBothClicks();
    void faultAndReplaceAsk();
    void propertiesAsk_data();
    void propertiesAsk();
    void engineeringEditsAsk();
    void deleteAsks_data();
    void deleteAsks();
    void surgeAsks();
    void penBreakAsks();
    void fileAndUndoAsk_data();
    void fileAndUndoAsk();
    void openRecentAsks();
    void noGatePassesEverything();

private:
    void createWindow();
    [[nodiscard]] QPoint at(int row, int module, int modules = 1) const;
    void drop(const QString &presetId, int row, int module, int modules = 1);
    void dropLamp(QPointF cursor);
    // The area around the enclosure, where loads go.
    void zoomOut();
    QString addLoad(const QString &type, QPointF position);
    [[nodiscard]] QPointF pictureCentre(const QString &loadId) const;
    [[nodiscard]] DeviceItem *deviceItem(const QString &id) const;
    [[nodiscard]] LoadItem *loadItem(const QString &id) const;
    // The viewport point over the middle of a rect of the item, in item coordinates.
    [[nodiscard]] QPoint onItem(const QString &id, const QRectF &rect) const;
    void select(const QString &id);
    void clickToolButton(const char *toolBar, const char *action);
    void clickTerminal(const QString &terminalId);
    QMenu *openLoadMenu(const QString &id);
    // Clicks into the field, replaces its number with text and presses Enter.
    void typeInto(QAbstractSpinBox *spin, const QString &text);
    [[nodiscard]] QString message() const;
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    RecordingGate gate;
    MovingGate movingGate;
    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
};

void TestGate::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestGate::init()
{
    gate.answer.clear();
    gate.asked.clear();
    movingGate.asked.clear();
    createWindow();
}

void TestGate::cleanup()
{
    window.reset();
}

void TestGate::createWindow()
{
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

QPoint TestGate::at(int row, int module, int modules) const
{
    return viewportPoint(canvas, scene->slotRect(row, module, modules).center());
}

void TestGate::drop(const QString &presetId, int row, int module, int modules)
{
    dropPreset(canvas, palette, presetId, at(row, module, modules));
}

void TestGate::dropLamp(QPointF cursor)
{
    dropLoad(canvas, palette, QStringLiteral("ceiling-lamp"), viewportPoint(canvas, cursor));
}

void TestGate::zoomOut()
{
    canvas->setTransform(QTransform::fromScale(0.6, 0.6));
    canvas->centerOn(QPointF(140, 300));
}

QString TestGate::addLoad(const QString &type, QPointF position)
{
    return window->project().addLoad(
            loadFromType(*window->project().catalog().loadType(type), position));
}

QPointF TestGate::pictureCentre(const QString &loadId) const
{
    const PlacedLoad *load = window->project().load(loadId);
    const QSizeF size = window->project().catalog().loadType(load->type)->size;
    return QRectF(window->project().loadPosition(*load), size).center();
}

DeviceItem *TestGate::deviceItem(const QString &id) const
{
    return dynamic_cast<DeviceItem *>(sceneItem(scene, id));
}

LoadItem *TestGate::loadItem(const QString &id) const
{
    return dynamic_cast<LoadItem *>(sceneItem(scene, id));
}

QPoint TestGate::onItem(const QString &id, const QRectF &rect) const
{
    return viewportPoint(canvas, sceneItem(scene, id)->mapToScene(rect.center()));
}

void TestGate::select(const QString &id)
{
    QGraphicsItem *item = sceneItem(scene, id);
    QVERIFY2(item, qPrintable(id));
    scene->clearSelection();
    item->setSelected(true);
}

void TestGate::clickToolButton(const char *toolBar, const char *action)
{
    QWidget *button = named<QToolBar>(toolBar)->widgetForAction(named<QAction>(action));
    QVERIFY2(button, action);
    QTest::mouseClick(button, Qt::LeftButton);
}

void TestGate::clickTerminal(const QString &terminalId)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->terminalPos(terminalId)));
}

QMenu *TestGate::openLoadMenu(const QString &id)
{
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {},
                      onItem(id, loadItem(id)->shape().boundingRect()));
    auto *menu = named<QMenu>("deviceContextMenu");
    if (menu)
        static_cast<void>(QTest::qWaitFor([menu] { return menu->isVisible(); }));
    return menu;
}

void TestGate::typeInto(QAbstractSpinBox *spin, const QString &text)
{
    QTest::mouseClick(spin, Qt::LeftButton, {}, QPoint(spin->width() / 4, spin->height() / 2));
    QVERIFY(spin->hasFocus());
    QTest::keyClick(spin, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(spin, text);
    QTest::keyClick(spin, Qt::Key_Return);
}

QString TestGate::message() const
{
    return window->statusBar()->currentMessage();
}

void TestGate::dropDeviceAsks()
{
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");
    drop("breaker-2p-c40", 0, 4, 2);
    const UserAction *asked = lastAsked(gate, Kind::PlaceDevice);
    QVERIFY(asked);
    QCOMPARE(asked->preset, QStringLiteral("breaker-2p-c40"));
    QCOMPARE(asked->row, 0);
    QCOMPARE(asked->module, 4);
    QVERIFY(window->project().devices().isEmpty());
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(message(), QStringLiteral("refused"));
    QVERIFY(saveScreenshot(*window, "f11-gate", "refused"));

    gate.answer.clear();
    drop("breaker-2p-c40", 0, 4, 2);
    QCOMPARE(window->project().devices().size(), 1);
    QCOMPARE(window->project().devices()[0].module, 4);
}

void TestGate::previewIsTintedWhenRefused()
{
    window->setActionGate(&gate);
    const QPoint freeSlot = at(0, 4, 2);
    dragPresetOver(canvas, palette, "breaker-2p-c40", freeSlot);
    QVERIFY(deviceItem("preview"));
    QVERIFY(!deviceItem("preview")->isRefused());
    gate.answer = QStringLiteral("refused");
    dragPresetOver(canvas, palette, "breaker-2p-c40", freeSlot);
    QVERIFY(deviceItem("preview"));
    QVERIFY(deviceItem("preview")->isRefused());
    const UserAction *asked = lastAsked(gate, Kind::PlaceDevice);
    QVERIFY(asked);
    QCOMPARE(asked->module, 4);
    leaveDrag(canvas);

    zoomOut();
    dragLoadOver(canvas, palette, "ceiling-lamp", viewportPoint(canvas, kLampCursor));
    QVERIFY(loadItem("loadPreview"));
    QVERIFY(loadItem("loadPreview")->isRefused());
    QVERIFY(lastAsked(gate, Kind::PlaceLoad));
    gate.answer.clear();
    dragLoadOver(canvas, palette, "ceiling-lamp", viewportPoint(canvas, kLampCursor));
    QVERIFY(loadItem("loadPreview"));
    QVERIFY(!loadItem("loadPreview")->isRefused());
    leaveDrag(canvas);
    QVERIFY(message() != QStringLiteral("refused")); // asked silently
}

void TestGate::dropLoadAsks()
{
    Project &project = window->project();
    zoomOut();
    window->setActionGate(&gate);
    dropLamp(kLampCursor);
    const UserAction *asked = lastAsked(gate, Kind::PlaceLoad);
    QVERIFY(asked);
    QCOMPARE(asked->loadType, QStringLiteral("ceiling-lamp"));
    QCOMPARE(asked->position, kLampTopLeft);
    QVERIFY(asked->socket.isEmpty());
    QCOMPARE(project.loads().size(), 1);
    QCOMPARE(project.loads()[0].position, kLampTopLeft);

    const QString socket = addLoad("socket", QPointF(90, 270));
    QVERIFY(!socket.isEmpty());
    const QPointF placeOne = project.plugPlaceRect(*project.load(socket), 1).center();
    dropLoad(canvas, palette, "tv", viewportPoint(canvas, placeOne));
    asked = lastAsked(gate, Kind::PlaceLoad);
    QVERIFY(asked);
    QCOMPARE(asked->loadType, QStringLiteral("tv"));
    QCOMPARE(asked->socket, socket);
    QCOMPARE(asked->place, 1);
    QCOMPARE(project.loads().size(), 3);
    QCOMPARE(project.loads()[2].socket, socket);
    QCOMPARE(project.loads()[2].place, 1);

    gate.answer = QStringLiteral("refused");
    dropLamp(kOtherLampCursor);
    QCOMPARE(project.loads().size(), 3);
    QCOMPARE(message(), QStringLiteral("refused"));
}

void TestGate::gateMovesALoadDrop()
{
    Project &project = window->project();
    zoomOut();
    window->setActionGate(&movingGate);
    dropLamp(kLampCursor);
    QCOMPARE(project.loads().size(), 1);
    const QString lamp = project.loads()[0].id;
    QCOMPARE(project.load(lamp)->position, QPointF(0, 270));
    QCOMPARE(loadItem(lamp)->pos(), QPointF(0, 270));

    // The moved drop is still checked: (0, 270) is taken now.
    dropLamp(kOtherLampCursor);
    QCOMPARE(project.loads().size(), 1);
    QCOMPARE(message(), QStringLiteral("No room here: something is in the way."));
}

void TestGate::movesAsk()
{
    Project &project = window->project();
    const QString device = project.addDevice(deviceFromPreset(preset("breaker-1p-c16"), 0, 4));
    const QString lamp = addLoad("ceiling-lamp", QPointF(0, 270));
    QVERIFY(!device.isEmpty() && !lamp.isEmpty());
    zoomOut();
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");

    mouseDrag(canvas->viewport(), at(0, 4), at(0, 8));
    const UserAction *asked = lastAsked(gate, Kind::MoveDevice);
    QVERIFY(asked);
    QCOMPARE(asked->id, device);
    QCOMPARE(asked->row, 0);
    QCOMPARE(asked->module, 8);
    QCOMPARE(project.device(device)->module, 4);
    QCOMPARE(deviceItem(device)->pos(), scene->slotRect(0, 4, 1).topLeft());
    QCOMPARE(message(), QStringLiteral("refused"));

    mouseDrag(canvas->viewport(), viewportPoint(canvas, pictureCentre(lamp)),
              viewportPoint(canvas, kLampCursor));
    asked = lastAsked(gate, Kind::MoveLoad);
    QVERIFY(asked);
    QCOMPARE(asked->id, lamp);
    QCOMPARE(asked->position, kLampTopLeft);
    QVERIFY(asked->socket.isEmpty());
    QCOMPARE(project.load(lamp)->position, QPointF(0, 270));
    QCOMPARE(loadItem(lamp)->pos(), QPointF(0, 270));
    QCOMPARE(window->undoStack().count(), 0);

    gate.answer.clear();
    mouseDrag(canvas->viewport(), at(0, 4), at(0, 8));
    QCOMPARE(project.device(device)->module, 8);
    mouseDrag(canvas->viewport(), viewportPoint(canvas, pictureCentre(lamp)),
              viewportPoint(canvas, kLampCursor));
    QCOMPARE(project.load(lamp)->position, kLampTopLeft);
}

void TestGate::busbarActionsAsk()
{
    Project &project = window->project();
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");
    const QPoint freeSlot = at(0, 10);
    dragPresetOver(canvas, palette, "comb-busbar-1p", freeSlot);
    const auto *preview
            = dynamic_cast<BusbarItem *>(sceneItem(scene, QStringLiteral("busbarPreview")));
    QVERIFY(preview);
    QVERIFY(preview->isRefused());
    leaveDrag(canvas);
    drop("comb-busbar-1p", 0, 10);
    const UserAction *asked = lastAsked(gate, Kind::PlaceBusbar);
    QVERIFY(asked);
    QCOMPARE(asked->preset, QStringLiteral("comb-busbar-1p"));
    QCOMPARE(asked->row, 0);
    QCOMPARE(asked->module, 10);
    QVERIFY(project.busbars().isEmpty());
    QCOMPARE(message(), QStringLiteral("refused"));

    gate.answer.clear();
    drop("comb-busbar-1p", 0, 10);
    QCOMPARE(project.busbars().size(), 1);
    const QString id = project.busbars().first().id;
    QCOMPARE(project.busbar(id)->module, 10);

    zoomOut();
    gate.answer = QStringLiteral("refused");
    const QRectF bar = sceneItem(scene, id)->sceneBoundingRect();
    mouseDrag(canvas->viewport(), viewportPoint(canvas, bar.center()),
              viewportPoint(canvas, bar.center() - QPointF(3 * 18, 0)));
    asked = lastAsked(gate, Kind::MoveBusbar);
    QVERIFY(asked);
    QCOMPARE(asked->id, id);
    QCOMPARE(asked->row, 0);
    QCOMPARE(asked->module, 7);
    QCOMPARE(project.busbar(id)->module, 10);

    const auto *item = dynamic_cast<BusbarItem *>(sceneItem(scene, id));
    QVERIFY(item);
    mouseDrag(canvas->viewport(),
              viewportPoint(canvas, item->mapRectToScene(item->endRect(false)).center()),
              viewportPoint(canvas,
                            item->mapRectToScene(item->endRect(false)).center()
                                    - QPointF(2 * 18, 0)));
    asked = lastAsked(gate, Kind::EditBusbar);
    QVERIFY(asked);
    QCOMPARE(asked->id, id);
    QCOMPARE(project.busbar(id)->modules, 2);
    QCOMPARE(window->undoStack().count(), 1); // only the drop
}

void TestGate::switchesAsk()
{
    Project &project = window->project();
    const QString device = project.addDevice(deviceFromPreset(preset("breaker-1p-c16"), 0, 4));
    const QString lamp = addLoad("ceiling-lamp", QPointF(0, 270));
    zoomOut();
    const Simulation &simulation = window->simulation();
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");

    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      onItem(device, deviceItem(device)->handleRect()));
    const UserAction *asked = lastAsked(gate, Kind::Switch);
    QVERIFY(asked);
    QCOMPARE(asked->id, device);
    QVERIFY(asked->on);
    QVERIFY(!simulation.isOn(device));
    QCOMPARE(message(), QStringLiteral("refused"));

    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      onItem(lamp, loadItem(lamp)->buttonRect()));
    asked = lastAsked(gate, Kind::Switch);
    QVERIFY(asked);
    QCOMPARE(asked->id, lamp);
    QVERIFY(asked->on);
    QVERIFY(!simulation.isOn(lamp));

    gate.answer.clear();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      onItem(device, deviceItem(device)->handleRect()));
    QVERIFY(simulation.isOn(device));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      onItem(lamp, loadItem(lamp)->buttonRect()));
    QVERIFY(simulation.isOn(lamp));
}

void TestGate::testButtonAsks()
{
    const QString rcd = window->project().addDevice(deviceFromPreset(preset("rcd-2p-40-30"), 0, 4));
    QVERIFY(!rcd.isEmpty());
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      onItem(rcd, deviceItem(rcd)->testButtonRect()));
    const UserAction *asked = lastAsked(gate, Kind::PressTest);
    QVERIFY(asked);
    QCOMPARE(asked->id, rcd);
    QCOMPARE(message(), QStringLiteral("refused"));

    gate.answer.clear();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      onItem(rcd, deviceItem(rcd)->testButtonRect()));
    QCOMPARE(message(),
             QStringLiteral("The test button works only when the RCD is on and has power"));
}

void TestGate::wireAsksAtBothClicks()
{
    Project &project = window->project();
    addTutorialDevices(project);
    addTutorialWires(project);
    const QList<Wire> wires = project.wires();
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");
    clickToolButton("editToolBar", "wireAction");
    QVERIFY(scene->isWireMode());

    clickTerminal(QStringLiteral("d3:2"));
    const UserAction *asked = lastAsked(gate, Kind::StartWire);
    QVERIFY(asked);
    QCOMPARE(asked->from, QStringLiteral("d3:2"));
    QCOMPARE(asked->section, 2.5);
    QVERIFY(scene->wireStart().isEmpty());
    QCOMPARE(message(), QStringLiteral("refused"));
    // Asked before the full-terminal check: d3:1 already has two wires.
    clickTerminal(QStringLiteral("d3:1"));
    QCOMPARE(lastAsked(gate, Kind::StartWire)->from, QStringLiteral("d3:1"));
    QCOMPARE(message(), QStringLiteral("refused"));

    gate.answer.clear();
    clickTerminal(QStringLiteral("d3:2"));
    QCOMPARE(scene->wireStart(), QStringLiteral("d3:2"));
    gate.answer = QStringLiteral("refused");
    clickTerminal(QStringLiteral("d4:2"));
    asked = lastAsked(gate, Kind::AddWire);
    QVERIFY(asked);
    QCOMPARE(asked->from, QStringLiteral("d3:2"));
    QCOMPARE(asked->to, QStringLiteral("d4:2"));
    QCOMPARE(asked->section, 2.5);
    QCOMPARE(project.wires(), wires);
    QCOMPARE(scene->wireStart(), QStringLiteral("d3:2"));
    QCOMPARE(message(), QStringLiteral("refused"));

    gate.answer.clear();
    // A click away from terminals in between, so that the next one isn't a double click.
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->slotRect(0, 10, 1).center()));
    clickTerminal(QStringLiteral("d4:2"));
    QCOMPARE(project.wires().size(), wires.size() + 1);
    QVERIFY(scene->wireStart().isEmpty());
}

void TestGate::faultAndReplaceAsk()
{
    Project &project = window->project();
    addTutorialDevices(project);
    addTutorialWires(project);
    addTutorialLoads(project);
    zoomOut();
    clickToolButton("simulationToolBar", "pauseAction");
    Simulation &simulation = window->simulation();
    // A surge burns the TV (l7), and is over before Replace.
    for (const char *id : { "d1", "d2", "d3", "d4", "d5", "l7" })
        QVERIFY2(simulation.setOn(QString::fromLatin1(id), true), id);
    simulation.startSurge();
    simulation.step(10);
    QVERIFY(!simulation.isSurging());
    QVERIFY(simulation.isBurned(u"l7"));
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");

    QMenu *menu = openLoadMenu(QStringLiteral("l3"));
    QVERIFY(menu && menu->isVisible());
    clickMenuItem(menu, named<QAction>("shortCircuitAction"));
    const UserAction *asked = lastAsked(gate, Kind::SetFault);
    QVERIFY(asked);
    QCOMPARE(asked->id, QStringLiteral("l3"));
    QCOMPARE(asked->fault, Fault::ShortCircuit);
    QCOMPARE(simulation.fault(u"l3"), Fault::None);
    QCOMPARE(message(), QStringLiteral("refused"));

    QVERIFY(simulation.setFault(QStringLiteral("l3"), Fault::Leakage));
    menu = openLoadMenu(QStringLiteral("l3"));
    QVERIFY(menu && menu->isVisible());
    clickMenuItem(menu, named<QAction>("removeFaultAction"));
    asked = lastAsked(gate, Kind::SetFault);
    QCOMPARE(asked->id, QStringLiteral("l3"));
    QCOMPARE(asked->fault, Fault::None);
    QCOMPARE(simulation.fault(u"l3"), Fault::Leakage);

    menu = openLoadMenu(QStringLiteral("l7"));
    QVERIFY(menu && menu->isVisible());
    clickMenuItem(menu, named<QAction>("replaceAction"));
    asked = lastAsked(gate, Kind::Replace);
    QVERIFY(asked);
    QCOMPARE(asked->id, QStringLiteral("l7"));
    QVERIFY(simulation.isBurned(u"l7"));
}

void TestGate::propertiesAsk_data()
{
    QTest::addColumn<QString>("field");
    QTest::addColumn<QString>("choice"); // an item of a drop-down, or a number typed
    QTest::addColumn<Kind>("kind");
    QTest::newRow("rating") << QStringLiteral("ratingCombo") << QStringLiteral("16 A")
                            << Kind::EditDevice;
    QTest::newRow("enclosure size")
            << QStringLiteral("enclosureSizeCombo") << QStringLiteral("24") << Kind::EditEnclosure;
    QTest::newRow("wire section") << QStringLiteral("sectionCombo") << QStringLiteral("16 mm²")
                                  << Kind::EditWire;
    QTest::newRow("wire length") << QStringLiteral("lengthSpin") << QStringLiteral("8")
                                 << Kind::EditWire;
    QTest::newRow("load power") << QStringLiteral("powerSpin") << QStringLiteral("15")
                                << Kind::EditLoad;
}

// QF2 C10 (d3), the enclosure, the wire w1 at 10 mm², the lamp's L wire at 15 m and the lamp at
// 10 W.
void TestGate::propertiesAsk()
{
    QFETCH(QString, field);
    QFETCH(QString, choice);
    QFETCH(Kind, kind);
    Project &project = window->project();
    addTutorialDevices(project);
    addTutorialWires(project);
    const QString lamp = addLoad("ceiling-lamp", QPointF(0, 270));
    const QString from = QStringLiteral("d3:2");
    const QString to = lamp + QStringLiteral(":L");
    Wire lampWire{ {}, from, to, 1.5, project.conductorFor(from, to) };
    lampWire.length = project.newWireLength(lampWire.from, lampWire.to);
    const QString lampWireId = project.addWire(lampWire);
    QVERIFY(!lampWireId.isEmpty());
    zoomOut();
    QString id; // what the field edits
    if (field == u"ratingCombo")
        id = QStringLiteral("d3");
    else if (field == u"sectionCombo")
        id = QStringLiteral("w1");
    else if (field == u"lengthSpin")
        id = lampWireId;
    else if (field == u"powerSpin")
        id = lamp;
    select(id.isEmpty() ? QStringLiteral("enclosure") : id);
    auto *widget = window->findChild<QWidget *>(field);
    QVERIFY(widget && widget->isVisible());
    auto *combo = qobject_cast<QComboBox *>(widget);
    auto *spin = qobject_cast<QAbstractSpinBox *>(widget);
    const QString shown = combo ? combo->currentText() : spin->text();
    QVERIFY(shown != choice);

    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");
    if (combo)
        chooseComboItem(combo, choice);
    else
        typeInto(spin, choice);
    const UserAction *asked = lastAsked(gate, kind);
    QVERIFY(asked);
    QCOMPARE(asked->id, id);
    QCOMPARE(combo ? combo->currentText() : spin->text(), shown);
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(message(), QStringLiteral("refused"));
}

void TestGate::engineeringEditsAsk()
{
    Project &project = window->project();
    addTutorialDevices(project);
    addTutorialWires(project);
    zoomOut();
    select(QStringLiteral("d4"));
    window->findChild<QAction *>(QStringLiteral("engineeringDetailsAction"))->setChecked(true);
    auto *spin = named<QAbstractSpinBox>("timeConstantSpin");
    QVERIFY(spin && spin->isVisible());
    const QString shown = spin->text();

    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");
    typeInto(spin, QStringLiteral("40"));
    const UserAction *asked = lastAsked(gate, Kind::EditDevice);
    QVERIFY(asked);
    QCOMPARE(asked->id, QStringLiteral("d4"));
    QVERIFY(!project.device(QStringLiteral("d4"))->timeConstant);
    QCOMPARE(spin->text(), shown);
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(message(), QStringLiteral("refused"));

    // The supply's voltage.
    scene->clearSelection();
    sceneItem(scene, QStringLiteral("supply"))->setSelected(true);
    auto *voltage = named<QAbstractSpinBox>("supplyVoltageSpin");
    QVERIFY(voltage && voltage->isVisible());
    typeInto(voltage, QStringLiteral("210"));
    QVERIFY(lastAsked(gate, Kind::EditSupply));
    QCOMPARE(project.supplySettings().voltage, 230.0);
    QCOMPARE(window->undoStack().count(), 0);

    // A fault's resistance.
    addTutorialLoads(project);
    QVERIFY(window->simulation().setFault(QStringLiteral("l3"), Fault::ShortCircuit));
    select(QStringLiteral("l3"));
    auto *resistance = named<QAbstractSpinBox>("faultResistanceSpin");
    QVERIFY(resistance && resistance->isVisible());
    typeInto(resistance, QStringLiteral("5"));
    asked = lastAsked(gate, Kind::SetFaultResistance);
    QVERIFY(asked);
    QCOMPARE(asked->id, QStringLiteral("l3"));
    QCOMPARE(window->simulation().faultResistance(u"l3"), 0.001);
    window->findChild<QAction *>(QStringLiteral("engineeringDetailsAction"))->setChecked(false);
}

void TestGate::deleteAsks_data()
{
    QTest::addColumn<QString>("id");
    QTest::addColumn<Kind>("kind");
    QTest::newRow("device") << QStringLiteral("d5") << Kind::DeleteDevice;
    QTest::newRow("wire") << QStringLiteral("w9") << Kind::DeleteWire;
    QTest::newRow("load") << QStringLiteral("l1") << Kind::DeleteLoad;
    QTest::newRow("busbar") << QStringLiteral("b1") << Kind::DeleteBusbar;
}

void TestGate::deleteAsks()
{
    QFETCH(QString, id);
    QFETCH(Kind, kind);
    Project &project = window->project();
    addTutorialDevices(project);
    addTutorialWires(project);
    QCOMPARE(addLoad("ceiling-lamp", QPointF(0, 270)), QStringLiteral("l1"));
    QCOMPARE(project.addBusbar(Busbar{ {}, QStringLiteral("comb-1p"), 0, 10, 2 }),
             QStringLiteral("b1"));
    zoomOut();
    select(id);
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    const UserAction *asked = lastAsked(gate, kind);
    QVERIFY(asked);
    QCOMPARE(asked->id, id);
    QVERIFY(project.device(id) || project.wire(id) || project.load(id) || project.busbar(id));
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(message(), QStringLiteral("refused"));
}

void TestGate::surgeAsks()
{
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");
    clickToolButton("simulationToolBar", "surgeAction");
    QVERIFY(lastAsked(gate, Kind::Surge));
    QVERIFY(!window->simulation().isSurging());
    QVERIFY(!named<QAction>("surgeAction")->isChecked());
    QCOMPARE(message(), QStringLiteral("refused"));

    gate.answer.clear();
    clickToolButton("simulationToolBar", "surgeAction");
    QVERIFY(window->simulation().isSurging());
    QVERIFY(named<QAction>("surgeAction")->isChecked());
}

void TestGate::penBreakAsks()
{
    named<QAction>("newThreePhaseAction")->trigger();
    named<QAction>("engineeringDetailsAction")->setChecked(true);
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");
    Simulation &simulation = window->simulation();
    const QPoint supply = onItem(QStringLiteral("supply"),
                                 sceneItem(scene, QStringLiteral("supply"))->boundingRect());
    const auto choose = [&] {
        QTest::mouseClick(canvas->viewport(), Qt::RightButton, {}, supply);
        auto *menu = named<QMenu>("deviceContextMenu");
        QVERIFY(menu && menu->isVisible());
        // By keyboard: the menu ignores a click where the last time's was.
        QTest::keyClick(menu, Qt::Key_Down);
        QTest::keyClick(menu, Qt::Key_Return);
    };
    choose();
    const UserAction *asked = lastAsked(gate, Kind::SetPenBreak);
    QVERIFY(asked);
    QCOMPARE(asked->on, true);
    QVERIFY(!simulation.isPenBroken());
    QCOMPARE(message(), QStringLiteral("refused"));
    QCOMPARE(named<QLabel>("supplyVoltageLabel")->text(), QStringLiteral("Supply 230 V"));
    QCOMPARE(window->undoStack().count(), 0);

    QVERIFY(simulation.setPenBroken(true));
    choose();
    asked = lastAsked(gate, Kind::SetPenBreak);
    QCOMPARE(asked->on, false);
    QVERIFY(simulation.isPenBroken());

    gate.answer.clear();
    choose();
    QVERIFY(!simulation.isPenBroken());
    named<QAction>("engineeringDetailsAction")->setChecked(false);
}

void TestGate::fileAndUndoAsk_data()
{
    QTest::addColumn<Qt::Key>("key");
    QTest::addColumn<Qt::KeyboardModifiers>("modifiers");
    QTest::addColumn<Kind>("kind");
    const Qt::KeyboardModifiers ctrl = Qt::ControlModifier;
    const Qt::KeyboardModifiers ctrlShift = Qt::ControlModifier | Qt::ShiftModifier;
    QTest::newRow("Ctrl+N") << Qt::Key_N << ctrl << Kind::New;
    QTest::newRow("Ctrl+O") << Qt::Key_O << ctrl << Kind::Open;
    QTest::newRow("Ctrl+S") << Qt::Key_S << ctrl << Kind::Save;
    QTest::newRow("Ctrl+Shift+S") << Qt::Key_S << ctrlShift << Kind::Save;
    QTest::newRow("Ctrl+Z") << Qt::Key_Z << ctrl << Kind::Undo;
    QTest::newRow("Ctrl+Y") << Qt::Key_Y << ctrl << Kind::Redo;
    QTest::newRow("Ctrl+Shift+Z") << Qt::Key_Z << ctrlShift << Kind::Redo;
}

// With an unsaved device, so that New and Open would ask about it, something to undo, and for
// Redo something to redo, all made with the gate letting everything through.
void TestGate::fileAndUndoAsk()
{
    QFETCH(Qt::Key, key);
    QFETCH(Qt::KeyboardModifiers, modifiers);
    QFETCH(Kind, kind);
    window->setActionGate(&gate);
    drop("breaker-1p-c16", 0, 4);
    QCOMPARE(window->project().devices().size(), 1);
    if (kind == Kind::Redo) {
        QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(window->project().devices().isEmpty());
        QVERIFY(named<QAction>("redoAction")->isEnabled());
    } else {
        QVERIFY(named<QAction>("undoAction")->isEnabled());
    }
    const int index = window->undoStack().index();

    gate.asked.clear();
    gate.answer = QStringLiteral("refused");
    QVERIFY(!opensDialog([&] { QTest::keyClick(window.get(), key, modifiers); }));
    QCOMPARE(window->undoStack().index(), index);
    QVERIFY(lastAsked(gate, kind));
    QCOMPARE(message(), QStringLiteral("refused"));
}

// The file is gone: let through, the item would say so and leave the list.
void TestGate::openRecentAsks()
{
    const QString missing = QDir::temp().absoluteFilePath(QStringLiteral("gone-gate.panel"));
    QVERIFY(!QFileInfo::exists(missing));
    Settings::saveRecentFiles({ missing });
    createWindow(); // reads the list
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");
    auto *fileMenu = named<QMenu>("fileMenu");
    auto *recentMenu = named<QMenu>("recentMenu");
    clickMenuBarItem(*window, fileMenu);
    openSubmenu(fileMenu, recentMenu);
    QVERIFY(!opensDialog([&] { clickMenuItem(recentMenu, recentMenu->actions().value(0)); }));
    QVERIFY(lastAsked(gate, Kind::Open));
    QCOMPARE(Settings::savedRecentFiles(), QStringList{ missing });
    QCOMPARE(message(), QStringLiteral("refused"));
    Settings::saveRecentFiles({});
}

void TestGate::noGatePassesEverything()
{
    window->setActionGate(&gate);
    gate.answer = QStringLiteral("refused");
    window->setActionGate(nullptr);
    drop("breaker-1p-c16", 0, 4);
    QCOMPARE(window->project().devices().size(), 1);
    chooseComboItem(named<QComboBox>("ratingCombo"), QStringLiteral("25 A"));
    QCOMPARE(window->project().devices()[0].parameters["ratedCurrent"].toInt(), 25);
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(window->project().devices()[0].parameters["ratedCurrent"].toInt(), 16);
    QVERIFY(gate.asked.isEmpty());
}

QTEST_MAIN(TestGate)
#include "tst_gate.moc"
