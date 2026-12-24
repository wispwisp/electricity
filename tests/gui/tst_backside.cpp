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
#include "core/projectfile.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "housepanel.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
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
    void turnsTheView();
    void turningKeepsThePlaceInView();
    void backLook();
    void textIsUpright();
    void turningKeepsRoutes();
    void turningKeepsOnlyAWireSelected();
    void zoomsOnTheBack();
    void refitsMirrored();
    void undoOnTheBackKeepsTheBackLook();
    void tabTurns();
    void tabInAFieldKeepsTheValue();
    void tabElsewhere();
    void tutorialStaysOnTheFront();
    void newAndOpenShowTheFront();
    void resultsTurnToTheDevice();
    void printoutIsTheFront();
    void languageAndThemeOnTheBack();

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
    // Where the middle of an object is in the view.
    [[nodiscard]] QPoint onScreen(const QString &id) const;
    void clickToolButton(const char *action);
    void clickPlace(QPointF scenePos, Qt::MouseButton button = Qt::LeftButton);
    [[nodiscard]] QList<QGraphicsItem *> visibleItems(const QString &id) const;
    // Sends the key where the user's goes: to the focus widget.
    void pressTab(Qt::KeyboardModifiers modifiers = {});
    void clickMenuAction(const char *menuName, const char *actionName);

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
    scene->setBack(true);
    QVERIFY(saveScreenshot(*window, u"f21"_s, u"back-tutorial"_s));
    Theme::apply(Theme::Mode::Light);
    QCoreApplication::processEvents(); // the palette reaches widgets through posted events
    QVERIFY(saveScreenshot(*window, u"f21"_s, u"back-tutorial-light"_s));
    scene->setBack(false);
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
    scene->setBack(true);
    QVERIFY(saveScreenshot(*window, u"f21"_s, u"back-house"_s));
}

QPoint TestBackSide::onScreen(const QString &id) const
{
    return canvas->mapFromScene(scene->itemSceneRect(id).center());
}

void TestBackSide::turnsTheView()
{
    addPanel();
    const QTransform front = canvas->transform();
    QVERIFY(!scene->isBack());
    QVERIFY(onScreen(u"d1"_s).x() < onScreen(u"d5"_s).x());
    const QSignalSpy turned(scene, &EditorScene::backChanged);

    scene->setBack(true);
    QVERIFY(scene->isBack());
    QCOMPARE(turned.size(), 1);
    QCOMPARE(turned.first().first().toBool(), true);
    QVERIFY(onScreen(u"d1"_s).x() > onScreen(u"d5"_s).x());
    QVERIFY(onScreen(u"supply"_s).y() <= onScreen(u"d1"_s).y());
    QCOMPARE(canvas->transform().m11(), -front.m11());
    QCOMPARE(canvas->transform().m22(), front.m22());

    scene->setBack(true); // already there
    QCOMPARE(turned.size(), 1);
    scene->setBack(false);
    QCOMPARE(canvas->transform(), front);
    QVERIFY(onScreen(u"d1"_s).x() < onScreen(u"d5"_s).x());
}

void TestBackSide::turningKeepsThePlaceInView()
{
    addPanel();
    for (int i = 0; i < 5; ++i)
        wheel(canvas->viewport(), onScreen(u"d1"_s), 120);
    const QPoint middle = canvas->viewport()->rect().center();
    const QPointF seen = canvas->mapToScene(middle);
    const auto off = [&] { return (canvas->mapFromScene(seen) - middle).manhattanLength(); };
    scene->setBack(true);
    QVERIFY(canvas->transform().m11() < 0);
    QVERIFY2(off() <= 2, qPrintable(QString::number(off())));
    scene->setBack(false);
    QVERIFY2(off() <= 2, qPrintable(QString::number(off())));
}

void TestBackSide::backLook()
{
    addPanel();
    Project &project = window->project();
    const QString busbar = project.addBusbar({ {}, u"comb-1p"_s, 0, 8, 2 });
    QVERIFY(!busbar.isEmpty());
    const QString id = wireBetween(From, To);
    putOnTheBack(id, Behind);
    const QPointF label = scene->slotRect(0, 10, 1).topLeft() + QPointF(4, 26.5);
    const QPointF rail = scene->slotRect(0, 10, 1).topLeft() + QPointF(9, 36);
    const QRectF button = scene->switchSceneRect(u"l1"_s);
    QCOMPARE(colorAt(label), QColor(Qt::white));
    QVERIFY(!button.isEmpty());
    const QImage lampButton = painted(button);

    scene->setBack(true);
    QVERIFY(!sceneItem(scene, busbar)->isVisible());
    QVERIFY(colorAt(label) != QColor(Qt::white));
    QCOMPARE(colorAt(rail), QColor(0xc3, 0xc8, 0xce)); // it runs over the devices here
    QCOMPARE(visibleItems(u"rail"_s).size(), 1);
    QCOMPARE(visibleItems(u"rail"_s).first()->zValue(), RailItem::BackZ);
    QVERIFY(painted(button) != lampButton);
    QVERIFY(scene->switchSceneRect(u"l1"_s).isEmpty());
    for (const Wire &wire : project.wires())
        QCOMPARE(wireItem(wire.id)->isBehind(), wire.id != id);
    const QColor brown = Theme::conductorColor(Conductor::L);
    QCOMPARE(colorAt({ 50, 99 }), brown); // the back wire, over devices and rail
    QCOMPARE(colorAt({ 28, 99 }), brown);
    QCOMPARE(colorAt(scene->terminalPos(u"d1:2"_s)), brown); // a front wire's end

    scene->setBack(false);
    QVERIFY(sceneItem(scene, busbar)->isVisible());
    QCOMPARE(colorAt(label), QColor(Qt::white));
    QCOMPARE(painted(button), lampButton);
}

// Painted through a mirrored view, a text is the same as on the front, not its mirror image.
void TestBackSide::textIsUpright()
{
    const auto shot = [](QGraphicsScene &from, const QRectF &rect, bool mirrored) {
        QImage image((rect.size() * 8).toSize(), QImage::Format_RGB32);
        image.fill(Qt::darkGray);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        if (mirrored) {
            painter.translate(image.width(), 0);
            painter.scale(-1, 1);
        }
        from.render(&painter, QRectF(image.rect()), rect);
        return image;
    };
    const auto difference = [](const QImage &a, const QImage &b) {
        int count = 0;
        for (int y = 0; y < a.height(); ++y)
            for (int x = 0; x < a.width(); ++x)
                count += std::abs(qGray(a.pixel(x, y)) - qGray(b.pixel(x, y))) > 64;
        return double(count) / (a.width() * a.height());
    };
    const auto check = [&](QGraphicsScene &from, const QRectF &item, const char *what) {
        // Grown around its middle to whole pixels, or the mirrored picture is a fraction of one
        // off.
        const QSizeF size(std::ceil(item.width() * 8) / 8, std::ceil(item.height() * 8) / 8);
        const QRectF rect(item.center() - QPointF(size.width() / 2, size.height() / 2), size);
        const QImage front = shot(from, rect, false);
        const QImage back = shot(from, rect, true);
        QVERIFY2(difference(front, front.flipped(Qt::Horizontal)) > 0.05, what);
        QVERIFY2(difference(front, back) < 0.02, what);
    };

    QGraphicsScene plain;
    auto *text = new TextItem(8);
    text->setText(u"Supply"_s);
    text->setColor(Qt::white);
    plain.addItem(text);
    check(plain, text->sceneBoundingRect(), "text");
    delete text;
    auto *label = new CurrentLabelItem;
    label->setText(u"0.04 A"_s);
    plain.addItem(label);
    check(plain, label->sceneBoundingRect(), "current label");
    delete label;

    QCOMPARE(window->project().addDevice(deviceFromPreset(preset(u"breaker-1p-c16"_s), 0, 4)),
             u"d1"_s);
    const LoadType *lamp = window->project().catalog().loadType(u"ceiling-lamp"_s);
    QCOMPARE(window->project().addLoad(loadFromType(*lamp, { 0, 270 })), u"l1"_s);
    const auto *device = dynamic_cast<DeviceItem *>(sceneItem(scene, u"d1"_s));
    const auto *load = dynamic_cast<LoadItem *>(sceneItem(scene, u"l1"_s));
    QVERIFY(device && load);
    check(*scene, device->designationItem()->sceneBoundingRect(), "designation");
    check(*scene, load->mapRectToScene(load->captionRect()), "caption");
}

void TestBackSide::turningKeepsRoutes()
{
    addPanel();
    putOnTheBack(wireBetween(From, To), Behind);
    const auto routes = [this] {
        QMap<QString, QPolygonF> all;
        for (const Wire &wire : window->project().wires())
            all.insert(wire.id, wireItem(wire.id)->route());
        return all;
    };
    const QList<Wire> wires = window->project().wires();
    const QMap<QString, QPolygonF> before = routes();
    scene->setBack(true);
    QVERIFY(canvas->transform().m11() < 0);
    QCOMPARE(routes(), before);
    scene->setBack(false);
    QCOMPARE(routes(), before);
    QCOMPARE(window->project().wires(), wires);
}

void TestBackSide::turningKeepsOnlyAWireSelected()
{
    addPanel();
    const QString id = wireBetween(From, To);
    scene->select(id);
    scene->setBack(true);
    QCOMPARE(scene->selectedWireId(), id);
    scene->setBack(false);
    QCOMPARE(scene->selectedWireId(), id);
    for (const QString &other : { u"d1"_s, u"l1"_s, u"enclosure"_s }) {
        scene->select(other);
        QCOMPARE(scene->selectedItems().size(), 1);
        scene->setBack(true);
        QVERIFY2(scene->selectedItems().isEmpty(), qPrintable(other));
        scene->setBack(false);
    }
}

void TestBackSide::zoomsOnTheBack()
{
    addPanel();
    scene->setBack(true);
    const double before = canvas->transform().m11();
    QVERIFY(before < 0);
    const QPoint cursor = onScreen(u"d1"_s);
    const QPointF under = canvas->mapToScene(cursor);
    wheel(canvas->viewport(), cursor, 120);
    QVERIFY(qFuzzyCompare(canvas->transform().m11(), before * 1.15));
    QVERIFY(QLineF(canvas->mapFromScene(under), cursor).length() <= 2);
    for (int i = 0; i < 40; ++i)
        wheel(canvas->viewport(), cursor, 120);
    QVERIFY(qFuzzyCompare(canvas->transform().m11(), -12.0));
    for (int i = 0; i < 60; ++i)
        wheel(canvas->viewport(), cursor, -120);
    QVERIFY(qFuzzyCompare(canvas->transform().m11(), -0.5));
    QVERIFY(qFuzzyCompare(canvas->transform().m22(), 0.5));
}

void TestBackSide::refitsMirrored()
{
    addPanel();
    scene->setBack(true);
    const double before = canvas->transform().m11();
    window->resize(1000, 640);
    QTRY_VERIFY(canvas->transform().m11() != before);
    QVERIFY(canvas->transform().m11() < 0);
    QVERIFY(fullyVisible(canvas, scene->panelRect()));
    canvas->fitToPanel();
    QVERIFY(canvas->transform().m11() < 0);
}

void TestBackSide::undoOnTheBackKeepsTheBackLook()
{
    addPanel();
    Project &project = window->project();
    const QString busbar = project.addBusbar({ {}, u"comb-1p"_s, 0, 8, 2 });
    const Busbar comb = *project.busbar(busbar);
    const PlacedDevice spare = *project.device(u"d6"_s);
    const PlacedLoad kettle = *project.load(u"l9"_s);
    QVERIFY(project.removeBusbar(busbar) && project.removeDevice(spare.id)
            && project.removeLoad(kettle.id));
    scene->setBack(true);
    QVERIFY(!project.addDevice(spare).isEmpty());
    QVERIFY(!project.addBusbar(comb).isEmpty());
    QVERIFY(!project.addLoad(kettle).isEmpty());
    QVERIFY(!sceneItem(scene, comb.id)->isVisible());
    QVERIFY(colorAt(scene->slotRect(0, 10, 1).topLeft() + QPointF(4, 26.5)) != QColor(Qt::white));
    QVERIFY(scene->switchSceneRect(kettle.id).isEmpty());
}

void TestBackSide::pressTab(Qt::KeyboardModifiers modifiers)
{
    if (!window->isActiveWindow()) { // offscreen no window is, once a dialog or a menu has closed
        window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(window.get()));
    }
    QWidget *focus = QApplication::focusWidget();
    QVERIFY(focus);
    QTest::keyClick(focus, Qt::Key_Tab, modifiers);
}

void TestBackSide::clickMenuAction(const char *menuName, const char *actionName)
{
    auto *menu = named<QMenu>(menuName);
    auto *action = named<QAction>(actionName);
    QVERIFY2(menu && action, actionName);
    // A menu ignores a click where the pointer was when it opened.
    QMenuBar *bar = window->menuBar();
    QTest::mouseMove(bar, bar->actionGeometry(menu->menuAction()).center());
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, action);
}

void TestBackSide::tabTurns()
{
    addPanel();
    auto *label = named<QLabel>("backLabel");
    auto *action = named<QAction>("backAction");
    QVERIFY(label && action);
    QCOMPARE(named<QMenu>("viewMenu")->actions().last(), action);
    QCOMPARE(action->text(), u"Back of the panel"_s);
    QCOMPARE(action->shortcut(), QKeySequence(Qt::Key_Tab));
    QVERIFY(!label->isVisible());
    QVERIFY(!action->isChecked());

    canvas->setFocus();
    pressTab();
    QVERIFY(scene->isBack());
    QVERIFY(canvas->hasFocus());
    QVERIFY(action->isChecked());
    QVERIFY(label->isVisible());
    QCOMPARE(label->text(), u"Back of the panel — Tab turns it"_s);
    QVERIFY(canvas->viewport()->geometry().contains(label->geometry()));
    QCOMPARE(canvas->childAt(label->geometry().center()), canvas->viewport()); // clicks go through
    const QPoint corner = label->pos();
    wheel(canvas->viewport(), onScreen(u"d1"_s), 120);
    QCOMPARE(label->pos(), corner);

    pressTab(Qt::ShiftModifier);
    QVERIFY(scene->isBack());
    canvas->setFocus();
    pressTab();
    QVERIFY(!scene->isBack());
    QVERIFY(!label->isVisible());
    QVERIFY(!action->isChecked());

    clickMenuAction("viewMenu", "backAction");
    QVERIFY(scene->isBack());
    QVERIFY(action->isChecked());
    clickMenuAction("viewMenu", "backAction");
    QVERIFY(!scene->isBack());
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(!window->isWindowModified());
}

void TestBackSide::tabInAFieldKeepsTheValue()
{
    addPanel();
    const QString id = wireBetween(u"d4:2"_s, u"l3:L"_s);
    scene->select(id);
    auto *length = named<QDoubleSpinBox>("lengthSpin");
    QVERIFY(length->isVisible());
    QCOMPARE(window->project().wire(id)->length, 15);
    QTest::mouseClick(length, Qt::LeftButton, {},
                      QPoint(length->width() / 4, length->height() / 2));
    QVERIFY(length->hasFocus());
    QTest::keyClick(length, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(length, u"8"_s);
    pressTab();
    QVERIFY(scene->isBack());
    QCOMPARE(window->project().wire(id)->length, 8);
    QCOMPARE(scene->selectedWireId(), id);
}

void TestBackSide::tabElsewhere()
{
    addPanel();
    const auto *action = named<QAction>("backAction");
    QVERIFY(action);
    // A menu, a drop-down list and a dialog keep their own Tab.
    auto *menu = named<QMenu>("editMenu");
    clickMenuBarItem(*window, menu);
    QTest::keyClick(menu, Qt::Key_Tab);
    QVERIFY(!scene->isBack());
    menu->close();

    auto *combo = named<QComboBox>("wireSectionCombo");
    QTest::mouseClick(combo, Qt::LeftButton);
    QTRY_VERIFY(combo->view()->isVisible());
    QTest::keyClick(combo->view(), Qt::Key_Tab);
    QVERIFY(!scene->isBack());
    combo->hidePopup();

    bool asked = false;
    QTimer timer;
    connect(&timer, &QTimer::timeout, &timer, [&] {
        QWidget *dialog = QApplication::activeModalWidget();
        if (!dialog)
            return;
        timer.stop();
        asked = true;
        QWidget *focus = QApplication::focusWidget();
        QTest::keyClick(focus ? focus : dialog, Qt::Key_Tab);
        dialog->close();
    });
    timer.start(10);
    clickMenuAction("helpMenu", "aboutAction");
    QVERIFY(asked);
    QVERIFY(!scene->isBack());

    // A device move goes on.
    canvas->setFocus();
    const auto place = [this](int module) {
        return viewportPoint(canvas, scene->slotRect(0, module, 1).topLeft() + QPointF(9, 20));
    };
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, {}, place(10));
    QTest::mouseMove(canvas->viewport(), place(9));
    pressTab();
    QVERIFY(!scene->isBack());
    QVERIFY(!action->isChecked());
    QTest::mouseMove(canvas->viewport(), place(8));
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, {}, place(8));
    QCOMPARE(window->project().device(u"d6"_s)->module, 8);
    pressTab();
    QVERIFY(scene->isBack());
}

void TestBackSide::tutorialStaysOnTheFront()
{
    const auto *action = named<QAction>("backAction");
    QVERIFY(action);
    canvas->setFocus();
    pressTab();
    QVERIFY(scene->isBack());
    window->startTutorial(0);
    QVERIFY(!scene->isBack());
    QVERIFY(!action->isEnabled());
    pressTab();
    QVERIFY(!scene->isBack());

    QTimer timer;
    connect(&timer, &QTimer::timeout, &timer, [&timer] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            timer.stop();
            QTest::mouseClick(box->button(QMessageBox::Yes), Qt::LeftButton);
        }
    });
    timer.start(10);
    QTest::mouseClick(named<QAbstractButton>("tutorialSkipButton"), Qt::LeftButton);
    QVERIFY(!window->isTutorialRunning());
    QVERIFY(action->isEnabled());
    canvas->setFocus();
    pressTab();
    QVERIFY(scene->isBack());
}

void TestBackSide::newAndOpenShowTheFront()
{
    addPanel();
    const auto *label = named<QLabel>("backLabel");
    QVERIFY(label);
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"flat.panel"_s);
    QString error;
    QVERIFY(saveProject(path, window->project(), {}, error));
    for (const char *action : { "newAction", "newThreePhaseAction" }) {
        scene->setBack(true);
        clickMenuAction("fileMenu", action);
        QVERIFY2(!scene->isBack(), action);
        QVERIFY2(!label->isVisible(), action);
    }
    scene->setBack(true);
    QTimer timer;
    connect(&timer, &QTimer::timeout, &timer, [&timer, &path] {
        auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        timer.stop();
        auto *edit = dialog->findChild<QLineEdit *>(u"fileNameEdit"_s);
        if (edit && QTest::qWaitFor([edit] { return edit->hasFocus(); })) {
            QTest::keyClicks(edit, path);
            QTest::keyClick(edit, Qt::Key_Return);
        }
        if (dialog->isVisible())
            dialog->close();
    });
    timer.start(10);
    clickMenuAction("fileMenu", "openAction");
    QCOMPARE(window->filePath(), path);
    QVERIFY(!scene->isBack());
}

void TestBackSide::resultsTurnToTheDevice()
{
    addPanel();
    named<QAction>("engineeringDetailsAction")->trigger();
    named<QTabWidget>("resultsTabs")->setCurrentIndex(1);
    auto *table = named<QTableWidget>("currentsTable");
    const auto clickRow = [table](const QString &id) {
        for (int row = 0; row < table->rowCount(); ++row) {
            const QTableWidgetItem *item = table->item(row, 1);
            if (table->item(row, 0)->data(Qt::UserRole).toString() != id)
                continue;
            table->scrollToItem(item);
            QTest::mouseClick(table->viewport(), Qt::LeftButton, {},
                              table->visualItemRect(item).center());
            return true;
        }
        return false;
    };
    scene->setBack(true);
    const QString wire = wireBetween(From, To);
    QVERIFY(clickRow(wire));
    QVERIFY(scene->isBack());
    QCOMPARE(scene->selectedWireId(), wire);
    QVERIFY(clickRow(u"d5"_s));
    QVERIFY(!scene->isBack());
    QCOMPARE(scene->selectedDeviceId(), u"d5"_s);
    scene->setBack(true);
    QVERIFY(clickRow(u"l9"_s));
    QVERIFY(!scene->isBack());
    QCOMPARE(scene->selectedLoadId(), u"l9"_s);
}

void TestBackSide::printoutIsTheFront()
{
    addPanel();
    putOnTheBack(wireBetween(From, To), Behind);
    const QTemporaryDir folder;
    const QString front = folder.filePath(u"front.png"_s);
    const QString back = folder.filePath(u"back.png"_s);
    QVERIFY(window->exportPanelPicture(front));
    canvas->setFocus();
    pressTab();
    QVERIFY(scene->isBack());
    QVERIFY(window->exportPanelPicture(back));
    QVERIFY(!QImage(front).isNull());
    QCOMPARE(QImage(back), QImage(front));
}

void TestBackSide::languageAndThemeOnTheBack()
{
    addPanel();
    putOnTheBack(wireBetween(From, To), Behind);
    canvas->setFocus();
    pressTab();
    const auto *label = named<QLabel>("backLabel");
    QVERIFY(label);
    const struct
    {
        Language language;
        QString text;
        QString step;
    } languages[] = {
        { Language::Russian, u"Задняя сторона щита — Tab поворачивает"_s, u"back-ru"_s },
        { Language::Kazakh, u"Қалқанның артқы жағы — Tab бұрады"_s, u"back-kk"_s },
        { Language::English, u"Back of the panel — Tab turns it"_s, u"back-en"_s },
    };
    for (const auto &[language, text, step] : languages) {
        installLanguage(language);
        Theme::apply(language == Language::Kazakh ? Theme::Mode::Light : Theme::Mode::Dark);
        QCoreApplication::processEvents(); // both reach widgets through posted events
        QVERIFY(scene->isBack());
        QVERIFY(canvas->transform().m11() < 0);
        QCOMPARE(label->text(), text);
        QVERIFY(label->width() >= label->sizeHint().width());
        QVERIFY(canvas->viewport()->geometry().contains(label->geometry()));
        QVERIFY(saveScreenshot(*window, u"f21"_s, step));
    }
}

QTEST_MAIN(TestBackSide)
#include "tst_backside.moc"
