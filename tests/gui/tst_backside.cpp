// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/handroute.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/simulation.h"
#include "core/useraction.h"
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
#include <QGraphicsPathItem>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>

using namespace Qt::StringLiterals;

// The back of the panel (F21): what the front shows of its wires, turning to it, and drawing there.
class LockedWires : public ActionGate
{
public:
    QString refusal(UserAction &action) override
    {
        return action.kind == UserAction::Kind::EditWire ? u"Locked"_s : QString();
    }
};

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
    void drawsOnTheBack();
    void eachSideShowsItsPoints();
    void editsPointsOnTheBack();
    void tabWhileDrawing();
    void drawingOverChangesTheSide();
    void wireToolHandsOver();
    void otherSidesWire();
    void backRefuses_data();
    void backRefuses();
    void backRefusesTheSwitches();
    void backRefusesThePenMenu();
    void backRefusesThePalette();
    void lockedWiresStay();
    void lostReleaseChangesNothing_data();
    void lostReleaseChangesNothing();
    void wiresThePanelFromBehind();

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
    void pressKey(Qt::Key key, Qt::KeyboardModifiers modifiers = {});
    void pressTab(Qt::KeyboardModifiers modifiers = {});
    // Clicks a File menu action and types the path into the dialog it opens.
    void chooseFile(const char *action, const QString &path);
    void clickMenuAction(const char *menuName, const char *actionName);
    void clickTerminal(const QString &id);
    // The menu a right-click there opens; nullptr if none.
    QMenu *menuAt(QPointF scenePos);
    [[nodiscard]] QMap<qsizetype, QPointF> dotsOf(const QString &id) const;
    // What a wire between these terminals keeps if it is drawn with a click at each of the places.
    [[nodiscard]] QList<QPointF> clicked(const QString &from, const QList<QPointF> &places,
                                         const QString &to) const;
    [[nodiscard]] QString message() const;
    // From QF2 to Lamp 1 by hand, on the side shown, along Behind.
    void drawBehind();

    // From QF2 to Lamp 1: down, behind the spare breaker's terminal, across every device's face at
    // y 99 and round the left of the enclosure.
    const QString From = u"d3:2"_s;
    const QString To = u"l1:L"_s;
    const QList<QPointF> Behind{ { 113, 144 }, { 221, 144 },   { 221, 99 },
                                 { -13, 99 },  { -13, 256.5 }, { 9, 256.5 } };

    // Clicks that draw Behind: its turns, but for those the ends make by themselves.
    const QList<QPointF> Places{ { 221, 144 }, { 221, 99 }, { -13, 99 }, { -13, 256.5 } };
    const QString FrontOnly = u"Devices are handled on the front. Tab turns the panel."_s;
    const QString OtherSide = u"This wire is on the other side. Tab turns the panel."_s;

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
    const QRectF viewport = canvas->viewport()->rect();
    for (int zoom = 0; zoom < 3; ++zoom) {
        for (int i = 0; zoom > 0 && i < 4; ++i)
            wheel(canvas->viewport(), onScreen(u"d1"_s) + QPoint(7, 3), 120);
        const QTransform front = canvas->viewportTransform();
        const QPointF middle = front.inverted().map(viewport.center());
        for (int turn = 0; turn < 5; ++turn) {
            scene->setBack(true);
            QVERIFY(canvas->transform().m11() < 0);
            const QPointF there = canvas->viewportTransform().map(middle);
            QVERIFY2(QLineF(there, viewport.center()).length() < 0.01,
                     qPrintable(QString("%1, %2").arg(there.x()).arg(there.y())));
            scene->setBack(false);
            QCOMPARE(canvas->viewportTransform(), front);
        }
    }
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
    QVERIFY(project.setEnclosure(u"enclosure-24"_s));
    const QList<QGraphicsItem *> rails = visibleItems(u"rail"_s);
    QCOMPARE(rails.size(), 2);
    for (const QGraphicsItem *rail : rails)
        QCOMPARE(rail->zValue(), RailItem::BackZ);
}

void TestBackSide::pressTab(Qt::KeyboardModifiers modifiers)
{
    pressKey(Qt::Key_Tab, modifiers);
}

void TestBackSide::pressKey(Qt::Key key, Qt::KeyboardModifiers modifiers)
{
    if (!window->isActiveWindow()) { // offscreen no window is, once a dialog or a menu has closed
        window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(window.get()));
    }
    QWidget *focus = QApplication::focusWidget();
    QVERIFY(focus);
    QTest::keyClick(focus, key, modifiers);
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

void TestBackSide::chooseFile(const char *action, const QString &path)
{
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
    clickMenuAction("fileMenu", action);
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
    chooseFile("openAction", path);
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
    struct Label
    {
        Language language;
        QString text;
        QString step;
    };
    const std::array languages{
        Label{ Language::Russian, u"Задняя сторона щита — Tab поворачивает"_s, u"back-ru"_s },
        Label{ Language::Kazakh, u"Қалқанның артқы жағы — Tab бұрады"_s, u"back-kk"_s },
        Label{ Language::English, u"Back of the panel — Tab turns it"_s, u"back-en"_s },
    };
    for (const auto &[language, text, step] : languages) {
        installLanguage(language);
        Theme::apply(language == Language::Kazakh ? Theme::Mode::Light : Theme::Mode::Dark);
        QCoreApplication::processEvents(); // both reach widgets through posted events
        QCoreApplication::processEvents(); // the toolbars' new layout
        QVERIFY(scene->isBack());
        QVERIFY(canvas->transform().m11() < 0);
        QCOMPARE(label->text(), text);
        QVERIFY(label->width() >= label->sizeHint().width());
        QVERIFY(canvas->viewport()->geometry().contains(label->geometry()));
        QVERIFY(saveScreenshot(*window, u"f21"_s, step));
    }
}

void TestBackSide::clickTerminal(const QString &id)
{
    clickPlace(scene->terminalPos(id));
}

QMenu *TestBackSide::menuAt(QPointF scenePos)
{
    // A menu ignores a click where the pointer was when it opened, so the pointer comes from aside.
    QTest::mouseMove(canvas->viewport(), QPoint(1, 1));
    clickPlace(scenePos, Qt::RightButton);
    auto *menu = named<QMenu>("deviceContextMenu");
    return menu && menu->isVisible() ? menu : nullptr;
}

QMap<qsizetype, QPointF> TestBackSide::dotsOf(const QString &id) const
{
    QMap<qsizetype, QPointF> places;
    for (const QGraphicsItem *item : scene->items()) {
        const auto *dot = dynamic_cast<const PointItem *>(item);
        if (dot && dot->wireId() == id)
            places.insert(dot->index(), dot->scenePos());
    }
    return places;
}

QList<QPointF> TestBackSide::clicked(const QString &from, const QList<QPointF> &places,
                                     const QString &to) const
{
    QList<QPointF> clicks;
    for (const QPointF place : places)
        clicks << snappedPoint(canvas->mapToScene(viewportPoint(canvas, place)),
                               QList<QPointF>{ scene->terminalPos(from) } + clicks, scene->laneX());
    const auto [first, last] = scene->handEnds(from, to);
    return joinedPoints(first, clicks, last);
}

QString TestBackSide::message() const
{
    return window->statusBar()->currentMessage();
}

void TestBackSide::drawBehind()
{
    clickTerminal(From);
    for (const QPointF place : Places)
        clickPlace(place);
    clickTerminal(To);
}

void TestBackSide::drawsOnTheBack()
{
    addPanel();
    QVERIFY(window->project().removeWire(wireBetween(From, To)));
    const QImage face = painted({ 33, 62, 34, 62 });
    clickToolButton("handAction");
    canvas->setFocus();
    pressTab();
    const QList<QPointF> points = clicked(From, Places, To);
    drawBehind();
    const QString id = wireBetween(From, To);
    QVERIFY(!id.isEmpty());
    const Wire drawn = *window->project().wire(id);
    QVERIFY(drawn.back);
    QVERIFY(!drawn.startedAutomatic);
    QCOMPARE(drawn.points, points);
    QVERIFY(!wireItem(id)->isBehind());
    QCOMPARE(scene->selectedWireId(), id);
    QVERIFY(scene->isHandMode());
    QCOMPARE(window->undoStack().count(), 1);
    QVERIFY(saveScreenshot(*window, u"f21"_s, u"drawn-on-the-back"_s));

    window->undoStack().undo();
    QVERIFY(wireBetween(From, To).isEmpty());
    window->undoStack().redo();
    QCOMPARE(*window->project().wire(id), drawn);
    pressTab();
    QVERIFY(wireItem(id)->isBehind());
    QTest::keyClick(canvas, Qt::Key_Escape); // the tool off, so without the points
    QVERIFY(!scene->isHandMode());
    QVERIFY(!scene->isBack());
    QCOMPARE(painted({ 33, 62, 34, 62 }), face);
}

void TestBackSide::eachSideShowsItsPoints()
{
    addPanel();
    const QString id = wireBetween(From, To);
    putOnTheBack(id, Behind);
    clickToolButton("handAction");
    const auto check = [&](bool back) {
        for (const Wire &wire : window->project().wires()) {
            const bool own = (wire.id == id) == back;
            const QList<QPointF> points = scene->wirePoints(wire.id);
            QCOMPARE(dotsOf(wire.id).values(), own ? points : QList<QPointF>());
        }
    };
    check(false);
    canvas->setFocus();
    pressTab();
    check(true);
    pressTab();
    check(false);
}

void TestBackSide::editsPointsOnTheBack()
{
    addPanel();
    const QString id = wireBetween(From, To);
    putOnTheBack(id, Behind);
    clickToolButton("handAction");
    canvas->setFocus();
    pressTab();
    QUndoStack &stack = window->undoStack();
    const auto undoneAndRedone = [&](const QList<QPointF> &before) {
        const QList<QPointF> after = scene->wirePoints(id);
        QVERIFY(after != before);
        QVERIFY(window->project().wire(id)->back);
        stack.undo();
        QCOMPARE(scene->wirePoints(id), before);
        QVERIFY(window->project().wire(id)->back);
        stack.redo();
        QCOMPARE(scene->wirePoints(id), after);
        QCOMPARE(dotsOf(id).values(), after);
    };

    // The turn at (-13, 99) two lanes to the scene's left, which is the screen's right here.
    QCOMPARE(dotsOf(id).value(3), QPointF(-13, 99));
    const QPoint from = viewportPoint(canvas, { -13, 99 });
    const QPoint to = viewportPoint(canvas, { -22, 99 });
    QVERIFY(to.x() > from.x());
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, {}, from);
    QTest::mouseMove(canvas->viewport(), (from + to) / 2);
    QTest::mouseMove(canvas->viewport(), to);
    QCOMPARE(dotsOf(id).value(3), QPointF(-22, 99)); // under the mouse
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, {}, to);
    QCOMPARE(scene->wirePoints(id).at(3), QPointF(-22, 99));
    undoneAndRedone(Behind);

    // A point on the stretch across QF1's back, added and removed again.
    const QList<QPointF> moved = scene->wirePoints(id);
    QMenu *menu = menuAt({ 50, 99 });
    QVERIFY(menu);
    clickMenuItem(menu, named<QAction>("addPointAction"));
    QCOMPARE(scene->wirePoints(id).size(), moved.size() + 1);
    undoneAndRedone(moved);
    const QList<QPointF> more = scene->wirePoints(id);
    const auto added
            = std::ranges::find_if(more, [&](QPointF point) { return !moved.contains(point); });
    QVERIFY(added != more.end());
    menu = menuAt(*added);
    QVERIFY(menu);
    clickMenuItem(menu, named<QAction>("removePointAction"));
    QCOMPARE(scene->wirePoints(id), moved);
    undoneAndRedone(more);
}

void TestBackSide::tabWhileDrawing()
{
    addPanel();
    QVERIFY(window->project().removeWire(wireBetween(From, To)));
    clickToolButton("handAction");
    canvas->setFocus();
    clickTerminal(From);
    clickPlace(Places.first());
    const QPoint cursor = viewportPoint(canvas, Places.first()) + QPoint(0, 40);
    QTest::mouseMove(canvas->viewport(), cursor);
    const auto previewEnd = [this] {
        const auto *preview = dynamic_cast<QGraphicsPathItem *>(sceneItem(scene, u"handPreview"_s));
        return preview && preview->isVisible() ? preview->path().currentPosition() : QPointF();
    };
    const auto underCursor
            = [&] { return QLineF(previewEnd(), canvas->mapToScene(cursor)).length() < LaneWidth; };
    QVERIFY(underCursor());
    pressTab();
    QVERIFY(scene->isBack());
    QVERIFY(scene->isHandMode());
    QCOMPARE(scene->wireStart(), From);
    QVERIFY(underCursor());

    const QList<QPointF> points = clicked(From, Places, To);
    for (const QPointF place : Places.sliced(1))
        clickPlace(place);
    clickTerminal(To);
    const QString id = wireBetween(From, To);
    QVERIFY(!id.isEmpty());
    QVERIFY(window->project().wire(id)->back);
    QCOMPARE(window->project().wire(id)->points, points);
    QCOMPARE(window->undoStack().count(), 1);
}

void TestBackSide::drawingOverChangesTheSide()
{
    addPanel();
    const QString id = wireBetween(From, To);
    const Wire automatic = *window->project().wire(id);
    QVERIFY(!automatic.points);
    QUndoStack &stack = window->undoStack();
    clickToolButton("handAction");
    canvas->setFocus();
    pressTab();
    const QList<QPointF> points = clicked(From, Places, To);
    drawBehind();
    Wire expected = automatic;
    expected.points = points;
    expected.startedAutomatic = true;
    expected.back = true;
    QCOMPARE(*window->project().wire(id), expected);
    QCOMPARE(stack.count(), 1);
    stack.undo();
    QCOMPARE(*window->project().wire(id), automatic);
    stack.redo();
    QCOMPARE(*window->project().wire(id), expected);

    // The same path on the front brings it to the front.
    pressTab();
    drawBehind();
    Wire front = expected;
    front.back = false;
    QCOMPARE(*window->project().wire(id), front);
    QCOMPARE(stack.count(), 2);
    QVERIFY(!wireItem(id)->isBehind());
    stack.undo();
    QCOMPARE(*window->project().wire(id), expected);
}

void TestBackSide::wireToolHandsOver()
{
    addPanel();
    auto *wireAction = named<QAction>("wireAction");
    auto *handAction = named<QAction>("handAction");
    clickToolButton("wireAction");
    canvas->setFocus();
    pressTab();
    QVERIFY(scene->isHandMode());
    QVERIFY(handAction->isChecked());
    QVERIFY(!wireAction->isChecked());
    QVERIFY(!wireAction->isEnabled());
    QCOMPARE(scene->wireStart(), QString());
    pressTab();
    QVERIFY(scene->isHandMode());
    QVERIFY(wireAction->isEnabled());

    clickToolButton("wireAction");
    QVERIFY(scene->isWireMode());
    canvas->setFocus();
    clickTerminal(u"d6:2"_s);
    QCOMPARE(scene->wireStart(), u"d6:2"_s);
    pressTab();
    QVERIFY(scene->isHandMode());
    QCOMPARE(scene->wireStart(), u"d6:2"_s);
    QCOMPARE(message(),
             u"Click to add points, then a terminal. Right-click takes back the last point."_s);
    clickPlace({ 221, 243 });
    clickTerminal(u"l4:L"_s);
    const QString id = wireBetween(u"d6:2"_s, u"l4:L"_s);
    QVERIFY(!id.isEmpty());
    QVERIFY(window->project().wire(id)->back);
}

void TestBackSide::otherSidesWire()
{
    addPanel();
    const QString back = wireBetween(From, To);
    const QString front = wireBetween(u"supply:PE"_s, u"pebar:1"_s);
    putOnTheBack(back, Behind);
    clickToolButton("handAction");
    canvas->setFocus();
    struct Side
    {
        bool back;
        QString id;
        QPointF place;
    };
    const std::array sides{ Side{ false, back, { 14, 99 } }, Side{ true, front, { -4, 150 } } };
    for (const auto &side : sides) {
        scene->setBack(side.back);
        scene->clearSelection();
        clickPlace(side.place);
        QCOMPARE(scene->selectedWireId(), side.id);
        const Wire before = *window->project().wire(side.id);
        window->statusBar()->clearMessage();
        QMenu *menu = menuAt(side.place);
        QVERIFY(menu);
        QCOMPARE(menu->actions(), QList<QAction *>{ named<QAction>("deleteAction") });
        QCOMPARE(message(), OtherSide);
        QCOMPARE(*window->project().wire(side.id), before);
        clickMenuItem(menu, named<QAction>("deleteAction"));
        QVERIFY(!window->project().wire(side.id));
        window->undoStack().undo();
        QCOMPARE(*window->project().wire(side.id), before);
    }
}

void TestBackSide::backRefuses_data()
{
    QTest::addColumn<QPointF>("place");
    QTest::addColumn<Qt::MouseButton>("button");
    QTest::addColumn<bool>("byHand");
    // Places in the scene of addPanel() with no wire near.
    const QList<std::pair<const char *, QPointF>> places{
        { "device", { 221, 74 } }, { "load", { 9, 292 } },        { "bar", { 171.5, 176 } },
        { "supply", { 50, -20 } }, { "enclosure", { 230, 200 } },
    };
    for (const auto &[name, place] : places) {
        QTest::addRow("%s, left", name) << place << Qt::LeftButton << false;
        QTest::addRow("%s, right", name) << place << Qt::RightButton << false;
        QTest::addRow("%s, right, by hand", name) << place << Qt::RightButton << true;
    }
}

void TestBackSide::backRefuses()
{
    QFETCH(QPointF, place);
    QFETCH(Qt::MouseButton, button);
    QFETCH(bool, byHand);
    addPanel();
    if (byHand)
        clickToolButton("handAction");
    scene->setBack(true);
    QCOMPARE(scene->wireAt(place), QString());
    window->statusBar()->clearMessage();
    clickPlace(place, button);
    QCOMPARE(message(), FrontOnly);
    QVERIFY(scene->selectedItems().isEmpty());
    const auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(!menu || !menu->isVisible());
    QCOMPARE(scene->isHandMode(), byHand);
}

// A handle and an on/off button don't switch here, nor by a double click, nor does the handle move.
void TestBackSide::backRefusesTheSwitches()
{
    addPanel();
    const QPointF handle = scene->switchSceneRect(u"d6"_s).center();
    const QPointF button = scene->switchSceneRect(u"l1"_s).center();
    scene->setBack(true);
    for (const QPointF place : { handle, button }) {
        window->statusBar()->clearMessage();
        clickPlace(place);
        QCOMPARE(message(), FrontOnly);
        QTest::mouseDClick(canvas->viewport(), Qt::LeftButton, {}, viewportPoint(canvas, place));
        QVERIFY(scene->selectedItems().isEmpty());
    }
    QVERIFY(!window->simulation().isOn(u"d6"_s));
    QVERIFY(!window->simulation().isOn(u"l1"_s));
    const QPointF body = scene->slotRect(0, 10, 1).topLeft() + QPointF(9, 20);
    mouseDrag(canvas->viewport(), viewportPoint(canvas, body),
              viewportPoint(canvas, body - QPointF(36, 0)));
    QCOMPARE(window->project().device(u"d6"_s)->module, 10);
}

void TestBackSide::backRefusesThePenMenu()
{
    addHousePanel(window->project());
    canvas->fitToPanel();
    const QPointF supply = scene->terminalPos(u"supply:L1"_s) + QPointF(9, 10);
    scene->setSupplySelectable(true);
    QMenu *menu = menuAt(supply);
    QVERIFY(menu);
    QVERIFY(menu->actions().contains(named<QAction>("penAction")));
    menu->close();
    scene->clearSelection();
    scene->setBack(true);
    window->statusBar()->clearMessage();
    QVERIFY(!menuAt(supply));
    QCOMPARE(message(), FrontOnly);
    QVERIFY(!scene->isSupplySelected());
    QVERIFY(!window->simulation().isPenBroken());
}

void TestBackSide::backRefusesThePalette()
{
    addPanel();
    auto *palette = named<PaletteWidget>("paletteTree");
    QVERIFY(palette);
    scene->setBack(true);
    const QPoint place = viewportPoint(canvas, scene->slotRect(0, 8, 1).center());
    const qsizetype items = scene->items().size();
    for (const QString &id : { u"breaker-1p-c16"_s, u"comb-busbar-1p"_s }) {
        window->statusBar()->clearMessage();
        dragPresetOver(canvas, palette, id, place);
        QCOMPARE(scene->items().size(), items); // no preview
        leaveDrag(canvas);
        dropPreset(canvas, palette, id, place);
        QCOMPARE(message(), FrontOnly);
    }
    const QPoint below = viewportPoint(canvas, { 230, 200 });
    window->statusBar()->clearMessage();
    dragLoadOver(canvas, palette, u"ceiling-lamp"_s, below);
    QCOMPARE(scene->items().size(), items);
    leaveDrag(canvas);
    dropLoad(canvas, palette, u"ceiling-lamp"_s, below);
    QCOMPARE(message(), FrontOnly);
    QCOMPARE(window->project().devices().size(), 6);
    QCOMPARE(window->project().loads().size(), 10);
    QVERIFY(window->project().busbars().isEmpty());
    QCOMPARE(window->undoStack().count(), 0);
}

void TestBackSide::lockedWiresStay()
{
    addPanel();
    const Wire before = *window->project().wire(wireBetween(From, To));
    LockedWires locked;
    window->setActionGate(&locked);
    clickToolButton("handAction");
    canvas->setFocus();
    pressTab();
    drawBehind();
    QCOMPARE(*window->project().wire(before.id), before);
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(message(), u"Locked"_s);
    window->setActionGate(nullptr);
}

void TestBackSide::lostReleaseChangesNothing_data()
{
    QTest::addColumn<bool>("onHandle");
    QTest::newRow("a press that moves") << false;
    QTest::newRow("a press that switches") << true;
}

// A popup can take the release of a press on a device. The next one on the back isn't that release.
void TestBackSide::lostReleaseChangesNothing()
{
    QFETCH(bool, onHandle);
    addPanel();
    const QPointF body = scene->slotRect(0, 10, 1).topLeft() + QPointF(9, 20);
    const QPointF place = onHandle ? scene->switchSceneRect(u"d6"_s).center() : body;
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, {}, viewportPoint(canvas, place));
    scene->setBack(true);
    const QPoint empty = viewportPoint(canvas, { -60, 0 });
    if (onHandle)
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, empty);
    else
        mouseDrag(canvas->viewport(), empty,
                  viewportPoint(canvas, scene->slotRect(0, 8, 1).center()));
    QCOMPARE(window->project().device(u"d6"_s)->module, 10);
    QVERIFY(!window->simulation().isOn(u"d6"_s));
    QCOMPARE(window->undoStack().count(), 0);
}

// The whole feature as the user meets it: by keys and clicks, in one window.
void TestBackSide::wiresThePanelFromBehind()
{
    addPanel();
    Project &project = window->project();
    const QRectF face(33, 62, 34, 62); // QF1 between its terminals
    const QImage clear = painted(face);
    QList<QList<Wire>> wiresAfter{ project.wires() };
    // Each edit is one step, undone and redone by its keys.
    const auto edited = [&] {
        QVERIFY(project.wires() != wiresAfter.last());
        wiresAfter << project.wires();
        QCOMPARE(window->undoStack().count(), wiresAfter.size() - 1);
        const bool back = scene->isBack();
        pressKey(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(project.wires(), wiresAfter.at(wiresAfter.size() - 2));
        pressKey(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(project.wires(), wiresAfter.last());
        QCOMPARE(scene->isBack(), back);
    };
    const auto shot = [this](const QString &step) {
        return saveScreenshot(*window, u"f21-scenario"_s, step);
    };

    // The wire that runs in front of the breakers goes.
    const QPolygonF route = wireItem(wireBetween(From, To))->route();
    clickPlace((route.at(1) + route.at(2)) / 2);
    QCOMPARE(scene->selectedWireId(), wireBetween(From, To));
    pressKey(Qt::Key_Delete);
    QVERIFY(wireBetween(From, To).isEmpty());
    edited();

    // Its place is taken by one behind them.
    pressTab();
    QVERIFY(scene->isBack());
    clickToolButton("handAction");
    const QList<QPointF> points = clicked(From, Places, To);
    drawBehind();
    const QString behind = wireBetween(From, To);
    QVERIFY(!behind.isEmpty());
    QVERIFY(project.wire(behind)->back);
    QCOMPARE(project.wire(behind)->points, points);
    edited();
    QVERIFY(shot(u"1-drawn-behind"_s));
    pressTab();
    QVERIFY(!scene->isBack());
    QCOMPARE(painted(face), clear);
    const QColor brown = Theme::conductorColor(Conductor::L);
    QCOMPARE(colorAt(scene->terminalPos(From)), brown);
    QCOMPARE(colorAt(scene->terminalPos(To)), brown);
    QVERIFY(shot(u"2-from-the-front"_s));

    // Started on the front, finished on the back.
    clickTerminal(u"d6:2"_s);
    clickPlace({ 221, 162 });
    pressTab();
    clickPlace({ 212, 243 });
    clickTerminal(u"l4:L"_s);
    const QString started = wireBetween(u"d6:2"_s, u"l4:L"_s);
    QVERIFY(!started.isEmpty());
    QVERIFY(project.wire(started)->back);
    edited();

    // An automatic wire drawn over here comes to the back.
    const QString neutral = wireBetween(u"d1:4"_s, u"d2:N1"_s);
    clickTerminal(u"d1:4"_s);
    clickPlace({ 77, 153 });
    clickPlace({ 77, 36 });
    clickTerminal(u"d2:N1"_s);
    QCOMPARE(wireBetween(u"d1:4"_s, u"d2:N1"_s), neutral);
    QVERIFY(project.wire(neutral)->back);
    QVERIFY(project.wire(neutral)->startedAutomatic);
    edited();
    QVERIFY(shot(u"3-three-behind"_s));

    // A point moved, added and removed.
    QCOMPARE(dotsOf(behind).value(3), QPointF(-13, 99));
    mouseDrag(canvas->viewport(), viewportPoint(canvas, { -13, 99 }),
              viewportPoint(canvas, { -22, 99 }));
    QCOMPARE(dotsOf(behind).value(3), QPointF(-22, 99));
    edited();
    const QList<QPointF> moved = scene->wirePoints(behind);
    QMenu *menu = menuAt({ 50, 99 });
    QVERIFY(menu);
    clickMenuItem(menu, named<QAction>("addPointAction"));
    QCOMPARE(scene->wirePoints(behind).size(), moved.size() + 1);
    edited();
    menu = menuAt({ 50, 99 });
    QVERIFY(menu);
    clickMenuItem(menu, named<QAction>("removePointAction"));
    QCOMPARE(scene->wirePoints(behind), moved);
    edited();

    pressKey(Qt::Key_Escape);
    QVERIFY(!scene->isHandMode());
    QVERIFY(scene->isBack());
    QVERIFY(shot(u"4-back-done"_s));
    pressTab();
    QVERIFY(shot(u"5-front-done"_s));

    // Saved from the back, the panel opens on the front with every wire where it was.
    pressTab();
    const auto routes = [&] {
        QMap<QString, QPolygonF> all;
        for (const Wire &wire : project.wires())
            all.insert(wire.id, wireItem(wire.id)->route());
        return all;
    };
    const QList<Wire> wires = project.wires();
    const QMap<QString, QPolygonF> before = routes();
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"behind.panel"_s);
    chooseFile("saveAsAction", path);
    QCOMPARE(window->filePath(), path);
    clickMenuAction("fileMenu", "newAction");
    QVERIFY(project.wires().isEmpty());
    chooseFile("openAction", path);
    QCOMPARE(window->filePath(), path);
    QVERIFY(!scene->isBack());
    QCOMPARE(project.wires(), wires);
    QCOMPARE(routes(), before);
    QVERIFY(wireItem(behind)->isBehind());
}

QTEST_MAIN(TestBackSide)
#include "tst_backside.moc"
