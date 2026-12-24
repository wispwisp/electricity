// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/project.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "housepanel.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QImage>
#include <QPainter>
#include <QTest>
#include <QToolBar>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

// The back of the panel (F21): what the front shows of its wires, turning to it, and drawing there.
class TestBackSide : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void backWireGoesBehindTheDevices();
    void endsReachTheScrews();
    void hiddenWireGetsNoPress();
    void visibleWireGetsThePress();
    void labelsOfBackWiresAreVisible();
    void frontWithoutBackWiresIsUnchanged();
    void biggerEnclosureCoversTheWires();
    void looksRightOnBothPanels();

private:
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }
    // The tutorial panel with a spare breaker, d6, wired to nothing.
    void addPanel();
    [[nodiscard]] WireItem *wireItem(const QString &id) const;
    [[nodiscard]] QString wireBetween(const QString &a, const QString &b) const;
    void putOnTheBack(const QString &id, const QList<QPointF> &points);
    // The scene as painted, 8 pixels to a unit.
    [[nodiscard]] QImage painted(const QRectF &rect) const;
    [[nodiscard]] QColor colorAt(QPointF scenePos) const;
    void clickToolButton(const char *action);
    void clickPlace(QPointF scenePos, Qt::MouseButton button = Qt::LeftButton);
    [[nodiscard]] QList<QGraphicsItem *> visibleItems(const QString &id) const;

    // From QF2 to Lamp 1: down, behind the spare breaker's terminal, across every device's face at
    // y 99 and round the left of the enclosure.
    const QString From = u"d3:2"_s;
    const QString To = u"l1:L"_s;
    const QList<QPointF> Behind{ { 113, 144 }, { 221, 144 },   { 221, 99 },
                                 { -13, 99 },  { -13, 256.5 }, { 9, 256.5 } };

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
};

void TestBackSide::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestBackSide::init()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = window->findChild<CanvasView *>(QStringLiteral("canvasView"));
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
}

void TestBackSide::cleanup()
{
    window.reset();
    Settings::saveEngineeringDetails(false);
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestBackSide::addPanel()
{
    Project &project = window->project();
    addTutorialDevices(project);
    addTutorialWires(project);
    addTutorialLoads(project);
    QCOMPARE(project.addDevice(deviceFromPreset(preset(u"breaker-1p-c16"_s), 0, 10)), u"d6"_s);
    canvas->fitToPanel();
}

WireItem *TestBackSide::wireItem(const QString &id) const
{
    return dynamic_cast<WireItem *>(sceneItem(scene, id));
}

QString TestBackSide::wireBetween(const QString &a, const QString &b) const
{
    for (const Wire &w : window->project().wires()) {
        if ((w.from == a && w.to == b) || (w.from == b && w.to == a))
            return w.id;
    }
    return {};
}

void TestBackSide::putOnTheBack(const QString &id, const QList<QPointF> &points)
{
    const Wire *old = window->project().wire(id);
    QVERIFY2(old, qPrintable(id));
    Wire wire = *old;
    wire.startedAutomatic = wire.startedAutomatic || !wire.points;
    wire.points = points;
    wire.back = true;
    QVERIFY(window->project().updateWire(wire));
}

QImage TestBackSide::painted(const QRectF &rect) const
{
    QImage image((rect.size() * 8).toSize(), QImage::Format_RGB32);
    image.fill(Qt::magenta);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    scene->render(&painter, QRectF(image.rect()), rect);
    return image;
}

QColor TestBackSide::colorAt(QPointF scenePos) const
{
    return painted({ scenePos - QPointF(0.5, 0.5), QSizeF(1, 1) }).pixelColor(4, 4);
}

void TestBackSide::clickToolButton(const char *action)
{
    QWidget *button = named<QToolBar>("editToolBar")->widgetForAction(named<QAction>(action));
    QVERIFY2(button, action);
    QTest::mouseClick(button, Qt::LeftButton);
}

void TestBackSide::clickPlace(QPointF scenePos, Qt::MouseButton button)
{
    const QPoint pos = viewportPoint(canvas, scenePos);
    QVERIFY(canvas->viewport()->rect().contains(pos));
    QTest::mouseClick(canvas->viewport(), button, {}, pos);
}

QList<QGraphicsItem *> TestBackSide::visibleItems(const QString &id) const
{
    QList<QGraphicsItem *> found;
    for (QGraphicsItem *item : scene->items()) {
        if (item->isVisible() && item->data(EditorScene::IdKey).toString() == id)
            found << item;
    }
    return found;
}

void TestBackSide::backWireGoesBehindTheDevices()
{
    addPanel();
    const QRectF face(33, 62, 34, 62); // QF1 between its terminals
    const QImage before = painted(face);
    const QString id = wireBetween(From, To);
    putOnTheBack(id, Behind);
    QCOMPARE(wireItem(id)->route(),
             QPolygonF(QList<QPointF>{ scene->terminalPos(From) } + Behind
                       + QList<QPointF>{ scene->terminalPos(To) }));
    QVERIFY(wireItem(id)->isBehind());

    const QColor brown = Theme::conductorColor(Conductor::L);
    QCOMPARE(painted(face), before);
    QVERIFY(colorAt({ 190, 99 }) != brown); // behind the rail, where no device stands
    QCOMPARE(colorAt({ 14, 99 }), brown);   // between the rail and the enclosure's edge
    QCOMPARE(colorAt({ -13, 200 }), brown);

    Wire front = *window->project().wire(id);
    front.back = false;
    QVERIFY(window->project().updateWire(front));
    QVERIFY(!wireItem(id)->isBehind());
    QCOMPARE(colorAt({ 50, 99 }), brown); // as F20 has it
    QCOMPARE(colorAt({ 190, 99 }), brown);
}

void TestBackSide::endsReachTheScrews()
{
    addPanel();
    const QImage spare = painted({ 212, 120, 18, 18 }); // d6's bottom terminal
    const QString id = wireBetween(From, To);
    putOnTheBack(id, Behind);
    const QColor brown = Theme::conductorColor(Conductor::L);
    QCOMPARE(colorAt(scene->terminalPos(From)), brown);
    QCOMPARE(colorAt(scene->terminalPos(From) + QPointF(0, 5)), brown);
    QCOMPARE(colorAt(scene->terminalPos(To)), brown);
    QCOMPARE(colorAt(scene->terminalPos(To) - QPointF(0, 5)), brown);
    QCOMPARE(painted({ 212, 120, 18, 18 }), spare); // it only passes here

    // From a bar's hole, and from a terminal it leaves across the body.
    const QString neutral = wireBetween(u"nbar:2"_s, u"l1:N"_s);
    const QPointF hole = scene->terminalPos(u"nbar:2"_s);
    const QPointF lamp = scene->terminalPos(u"l1:N"_s);
    const QRectF belowTheHole(hole + QPointF(-4, 5), QSizeF(8, 3)); // of the bar, itself blue
    const QImage bar = painted(belowTheHole);
    putOnTheBack(neutral, { { hole.x(), 252 }, { lamp.x(), 252 } });
    const QColor blue = Theme::conductorColor(Conductor::N);
    QCOMPARE(wireItem(neutral)->route().value(1), QPointF(hole.x(), 252));
    QCOMPARE(colorAt(hole), blue);
    QCOMPARE(painted(belowTheHole), bar);
    Wire front = *window->project().wire(neutral);
    front.back = false;
    QVERIFY(window->project().updateWire(front));
    QVERIFY(painted(belowTheHole) != bar);
}

void TestBackSide::hiddenWireGetsNoPress()
{
    addPanel();
    putOnTheBack(wireBetween(From, To), Behind);
    const QRectF handle = scene->switchSceneRect(u"d1"_s);
    const QPointF onHandle(handle.center().x(), 99);
    QVERIFY(handle.contains(onHandle));
    QVERIFY(!window->simulation().isOn(u"d1"_s));
    clickPlace(onHandle);
    QVERIFY(window->simulation().isOn(u"d1"_s));
    QCOMPARE(scene->selectedWireId(), QString());
    QCOMPARE(scene->wireAt(onHandle), QString());
    QCOMPARE(scene->wireAt({ 190, 99 }), QString()); // behind the rail

    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
    scene->clearSelection();
    clickPlace(onHandle);
    QCOMPARE(scene->selectedWireId(), QString());
}

void TestBackSide::visibleWireGetsThePress()
{
    addPanel();
    const QString id = wireBetween(From, To);
    putOnTheBack(id, Behind);
    clickPlace({ 14, 99 });
    QCOMPARE(scene->selectedWireId(), id);
    scene->clearSelection();
    clickPlace(scene->terminalPos(From) + QPointF(0, 5)); // its end on QF2
    QCOMPARE(scene->selectedWireId(), id);
    QCOMPARE(scene->selectedDeviceId(), QString());

    // Above the spare breaker, where its designation stands but its body doesn't.
    QList<QPointF> above = Behind;
    above[2].setY(45);
    above[3].setY(45);
    putOnTheBack(id, above);
    QCOMPARE(scene->wireAt({ 215, 45 }), id);
    scene->clearSelection();
    clickPlace({ 215, 45 });
    QCOMPARE(scene->selectedWireId(), id);
}

void TestBackSide::labelsOfBackWiresAreVisible()
{
    addPanel();
    const QString id = wireBetween(From, To);
    putOnTheBack(id, Behind);
    Simulation &simulation = window->simulation();
    for (const char *on : { "d1", "d2", "d3", "l1" })
        simulation.setOn(QString::fromLatin1(on), true);
    const CurrentLabelItem *label = wireItem(id)->currentLabel();
    QVERIFY(label->isVisible());
    const QRectF rect = label->sceneBoundingRect();
    for (const PlacedDevice &device : window->project().devices())
        QVERIFY(!rect.intersects(
                scene->slotRect(device.row, device.module, window->project().moduleWidth(device))));
    const QList<QGraphicsItem *> rails = visibleItems(u"rail"_s);
    QCOMPARE(rails.size(), 1);
    QVERIFY(!rect.intersects(rails.first()->sceneBoundingRect()));
}

void TestBackSide::frontWithoutBackWiresIsUnchanged()
{
    addPanel();
    QVERIFY(visibleItems(u"rail"_s).isEmpty());
    QVERIFY(visibleItems(u"wireEnds"_s).isEmpty());
    for (const Wire &wire : window->project().wires()) {
        QVERIFY(!wireItem(wire.id)->isBehind());
        QCOMPARE(wireItem(wire.id)->zValue(), WireItem::WireZ);
    }
}

void TestBackSide::biggerEnclosureCoversTheWires()
{
    addPanel();
    putOnTheBack(wireBetween(From, To), Behind);
    QCOMPARE(visibleItems(u"rail"_s).size(), 1);
    QVERIFY(window->project().setEnclosure(u"enclosure-24"_s));
    const QList<QGraphicsItem *> rails = visibleItems(u"rail"_s);
    QCOMPARE(rails.size(), 2);
    for (const QGraphicsItem *rail : rails)
        QCOMPARE(rail->zValue(), RailItem::FrontZ);
}

// For looking at: both panels with a few wires on the back, in both themes.
void TestBackSide::looksRightOnBothPanels()
{
    addPanel();
    putOnTheBack(wireBetween(From, To), Behind);
    QVERIFY(saveScreenshot(*window, u"f21"_s, u"front-tutorial"_s));
    Theme::apply(Theme::Mode::Light);
    QVERIFY(saveScreenshot(*window, u"f21"_s, u"front-tutorial-light"_s));
    Theme::apply(Theme::Mode::Dark);

    window = std::make_unique<MainWindow>();
    init();
    addHousePanel(window->project());
    // Every wire between two devices, as it runs now.
    for (const Wire &wire : QList<Wire>(window->project().wires())) {
        if (wire.from.startsWith(u'd') && wire.to.startsWith(u'd'))
            putOnTheBack(wire.id, scene->wirePoints(wire.id));
    }
    canvas->fitToPanel();
    QVERIFY(saveScreenshot(*window, u"f21"_s, u"front-house"_s));
}

QTEST_MAIN(TestBackSide)
#include "tst_backside.moc"
