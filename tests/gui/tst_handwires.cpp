// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editcommands.h"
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
#include "editorhelpers.h"
#include "housepanel.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace {

bool orthogonal(const QPolygonF &route)
{
    for (qsizetype i = 1; i < route.size(); ++i) {
        if (route[i].x() != route[i - 1].x() && route[i].y() != route[i - 1].y())
            return false;
    }
    return route.size() >= 2;
}

// Whether a line of a runs along a line of b, parallel and nearer than distance.
bool runsAlong(const QPolygonF &a, const QPolygonF &b, double distance)
{
    for (qsizetype i = 1; i < a.size(); ++i) {
        const QRectF s = QRectF(a[i - 1], a[i]).normalized();
        for (qsizetype j = 1; j < b.size(); ++j) {
            const QRectF t = QRectF(b[j - 1], b[j]).normalized();
            if (s.height() == 0 && t.height() == 0 && std::abs(s.top() - t.top()) < distance
                && std::min(s.right(), t.right()) > std::max(s.left(), t.left()))
                return true;
            if (s.width() == 0 && t.width() == 0 && std::abs(s.left() - t.left()) < distance
                && std::min(s.bottom(), t.bottom()) > std::max(s.top(), t.top()))
                return true;
        }
    }
    return false;
}

// A wire's key in routesByEnds().
QString endsKey(const Wire &wire)
{
    return wire.from < wire.to ? wire.from + u'|' + wire.to : wire.to + u'|' + wire.from;
}

// The routes that differ between two layouts, other than the one under `except`.
int differing(const QMap<QString, QPolygonF> &a, const QMap<QString, QPolygonF> &b,
              const QString &except = {})
{
    int count = 0;
    for (auto it = a.cbegin(); it != a.cend(); ++it) {
        if (it.key() != except && b.value(it.key()) != it.value())
            ++count;
    }
    return count;
}

// 36 C10 breakers in enclosure-36, a lamp each: wires breaker to lamp L, between neighbouring
// breakers and between neighbouring lamps' N. Built with the signals held back, then shown at once.
void addFullPanel(Project &project)
{
    QVERIFY(project.setEnclosure(u"enclosure-36"_s));
    {
        const QSignalBlocker blocker(project);
        QStringList breakers;
        for (int row = 0; row < 3; ++row) {
            for (int module = 0; module < 12; ++module) {
                breakers << project.addDevice(
                        deviceFromPreset(preset(u"breaker-1p-c10"_s), row, module));
                QVERIFY(!breakers.last().isEmpty());
            }
        }
        const auto addWire = [&project](const QString &from, const QString &to, double section) {
            Wire wire{ {}, from, to, section, project.conductorFor(from, to) };
            wire.length = project.newWireLength(from, to);
            QVERIFY2(!project.addWire(wire).isEmpty(), qPrintable(from + u' ' + to));
        };
        const LoadType *lamp = project.catalog().loadType(u"ceiling-lamp"_s);
        QStringList lamps;
        for (int i = 0; i < breakers.size(); ++i) {
            const int lampRow = i / 12;
            const QPointF position(45.0 * (i % 12) - 45, 800 + 70.0 * lampRow);
            lamps << project.addLoad(loadFromType(*lamp, position));
            QVERIFY(!lamps.last().isEmpty());
            addWire(terminalId(breakers[i], u"2"_s), terminalId(lamps[i], u"L"_s), 1.5);
            if (i == 0)
                continue;
            addWire(terminalId(breakers[i - 1], u"1"_s), terminalId(breakers[i], u"1"_s), 6);
            addWire(terminalId(lamps[i - 1], u"N"_s), terminalId(lamps[i], u"N"_s), 1.5);
        }
    }
    emit project.changed();
}

}

class TestHandWires : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void freezingAWireMovesNothingTutorial() { freezingAWireMovesNothing(false); }
    void freezingAWireMovesNothingHouse() { freezingAWireMovesNothing(true); }
    void movingAWireMovesFewOthersTutorial() { movingAWireMovesFewOthers(false); }
    void movingAWireMovesFewOthersHouse() { movingAWireMovesFewOthers(true); }
    void newHandDrawnWireMovesOnlyWhatIsInItsWay();
    void movedDeviceKeepsThePoints();
    void reopenedPanelLooksTheSame();
    void enclosureChangeCarriesPoints();
    void handChangeSpeed();
    void drawsAWireByHand();
    void previewShowsTheCorner();
    void previewOfABlackWire();
    void rightClickTakesBackAPoint();
    void escDropsTheWireThenLeaves();
    void fullTerminalKeepsTheWireGoing();
    void startTerminalAgainKeepsThePoints();
    void doubleClickAddsOnePoint();
    void toolsExcludeEachOther();
    void undoOfTheStartDropsTheWire();
    void disabledInTheTutorial();
    void switchesDontReact();
    void toolbarFitsInEveryLanguage();

private:
    void freezingAWireMovesNothing(bool house);
    void movingAWireMovesFewOthers(bool house);
    void addPanel(bool house);
    [[nodiscard]] WireItem *wireItem(const QString &id) const;
    [[nodiscard]] QString wireBetween(const QString &a, const QString &b) const;
    [[nodiscard]] QMap<QString, QPolygonF> routesByEnds() const;
    [[nodiscard]] QStringList wireIds() const;
    void setPoints(const QString &id, const QList<QPointF> &points, bool startedAutomatic);
    void makeAutomatic(const QString &id);
    // The wire's points with its longest inner line moved by 9; empty if it has none.
    [[nodiscard]] QList<QPointF> withLineMoved(const QString &id) const;
    // Points that run round the left of every wire, from the wire's first end to its second.
    [[nodiscard]] QList<QPointF> roundTheLeft(const QString &from, const QString &to) const;

    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }
    // The tutorial panel without the wire From–To, with the regime on.
    void startDrawing();
    void clickToolButton(const char *action);
    void clickMenuAction(const char *menuName, const char *actionName);
    void clickTerminal(const QString &id);
    void clickPlace(QPointF scenePos, Qt::MouseButton button = Qt::LeftButton);
    void hover(QPointF scenePos);
    // Sends Esc where the user's key press goes: to the focus widget.
    void pressEscape();
    // A place left of the enclosure near this y, on the lane that is column lanes further out.
    [[nodiscard]] QPointF leftOfPanel(int column, double y) const;
    // Where the cursor at scenePos puts the next point of a wire from From through the clicks.
    [[nodiscard]] QPointF snapped(QPointF scenePos, const QList<QPointF> &clicks = {}) const;
    // What a wire From–To through the clicks keeps.
    [[nodiscard]] QList<QPointF> joined(const QList<QPointF> &clicks) const;
    // The points of the wire From–To; empty if it is automatic or not there.
    [[nodiscard]] QList<QPointF> drawnPoints() const;
    // The vertices of the preview of the wire being drawn; empty while it isn't shown.
    [[nodiscard]] QPolygonF preview() const;
    [[nodiscard]] QString message() const { return window->statusBar()->currentMessage(); }

    const QString From = u"d3:2"_s;
    const QString To = u"l1:L"_s;
    const QString StartHint = u"Click a terminal to start a wire, or drag a point."_s;
    const QString DrawHint
            = u"Click to add points, then a terminal. Right-click takes back the last point."_s;

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
};

WireItem *TestHandWires::wireItem(const QString &id) const
{
    return dynamic_cast<WireItem *>(sceneItem(scene, id));
}

QString TestHandWires::wireBetween(const QString &a, const QString &b) const
{
    for (const Wire &w : window->project().wires()) {
        if ((w.from == a && w.to == b) || (w.from == b && w.to == a))
            return w.id;
    }
    return {};
}

QMap<QString, QPolygonF> TestHandWires::routesByEnds() const
{
    QMap<QString, QPolygonF> routes;
    for (const Wire &wire : window->project().wires()) {
        QPolygonF route = wireItem(wire.id)->route();
        if (wire.to < wire.from)
            std::reverse(route.begin(), route.end());
        routes.insert(endsKey(wire), route);
    }
    return routes;
}

QStringList TestHandWires::wireIds() const
{
    QStringList ids;
    for (const Wire &wire : window->project().wires())
        ids << wire.id;
    return ids;
}

void TestHandWires::setPoints(const QString &id, const QList<QPointF> &points,
                              bool startedAutomatic)
{
    Wire wire = *window->project().wire(id);
    wire.points = points;
    wire.startedAutomatic = startedAutomatic;
    QVERIFY(window->project().updateWire(wire));
}

void TestHandWires::makeAutomatic(const QString &id)
{
    Wire wire = *window->project().wire(id);
    wire.points.reset();
    wire.startedAutomatic = false;
    QVERIFY(window->project().updateWire(wire));
}

QList<QPointF> TestHandWires::withLineMoved(const QString &id) const
{
    const QPolygonF route = wireItem(id)->route();
    qsizetype longest = 0;
    double length = 0;
    for (qsizetype i = 2; i + 1 < route.size(); ++i) {
        if (QLineF(route[i - 1], route[i]).length() > length) {
            length = QLineF(route[i - 1], route[i]).length();
            longest = i;
        }
    }
    if (longest == 0)
        return {};
    const Wire &wire = *window->project().wire(id);
    const auto [from, to] = scene->handEnds(wire.from, wire.to);
    const QList<QPointF> points = scene->wirePoints(id);
    const bool horizontal = route[longest - 1].y() == route[longest].y();
    return movedPoint(from, points, to, longest - 2,
                      points[longest - 2] + (horizontal ? QPointF(0, 9) : QPointF(9, 0)));
}

QList<QPointF> TestHandWires::roundTheLeft(const QString &from, const QString &to) const
{
    double left = scene->terminalPos(from).x();
    for (const QPolygonF &route : routesByEnds())
        left = std::min(left, route.boundingRect().left());
    const double laneX = scene->laneX();
    const double x = laneX + LaneWidth * std::floor((left - 45 - laneX) / LaneWidth);
    const auto [start, end] = scene->handEnds(from, to);
    return { { start.point.x(), start.outside },
             { x, start.outside },
             { x, end.outside },
             { end.point.x(), end.outside } };
}

void TestHandWires::addPanel(bool house)
{
    Project &project = window->project();
    if (house) {
        addHousePanel(project);
    } else {
        addRelayTutorialPanel(project);
        addTutorialLoads(project);
    }
    canvas->fitToPanel();
}

void TestHandWires::startDrawing()
{
    addPanel(false);
    QVERIFY(window->project().removeWire(wireBetween(From, To)));
    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
}

void TestHandWires::clickToolButton(const char *action)
{
    QWidget *button = named<QToolBar>("editToolBar")->widgetForAction(named<QAction>(action));
    QVERIFY2(button, action);
    QTest::mouseClick(button, Qt::LeftButton);
}

void TestHandWires::clickMenuAction(const char *menuName, const char *actionName)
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

void TestHandWires::clickTerminal(const QString &id)
{
    clickPlace(scene->terminalPos(id));
}

void TestHandWires::clickPlace(QPointF scenePos, Qt::MouseButton button)
{
    const QPoint pos = viewportPoint(canvas, scenePos);
    QVERIFY(canvas->viewport()->rect().contains(pos));
    QTest::mouseClick(canvas->viewport(), button, {}, pos);
}

// A move to where the pointer already is would not arrive, so the pointer steps aside first.
void TestHandWires::hover(QPointF scenePos)
{
    const QPoint pos = viewportPoint(canvas, scenePos);
    QVERIFY(canvas->viewport()->rect().contains(pos));
    QTest::mouseMove(canvas->viewport(), pos + QPoint(1, 0));
    QTest::mouseMove(canvas->viewport(), pos);
}

void TestHandWires::pressEscape()
{
    QWidget *focus = QApplication::focusWidget();
    QVERIFY(focus);
    QTest::keyClick(focus, Qt::Key_Escape);
}

QPointF TestHandWires::leftOfPanel(int column, double y) const
{
    const double left = roundTheLeft(From, To).at(1).x() + 36;
    return { left - column * LaneWidth + 1, y + 1 };
}

QPointF TestHandWires::snapped(QPointF scenePos, const QList<QPointF> &clicks) const
{
    return snappedPoint(canvas->mapToScene(viewportPoint(canvas, scenePos)),
                        QList<QPointF>{ scene->terminalPos(From) } + clicks, scene->laneX());
}

QList<QPointF> TestHandWires::joined(const QList<QPointF> &clicks) const
{
    const auto [from, to] = scene->handEnds(From, To);
    return joinedPoints(from, clicks, to);
}

QList<QPointF> TestHandWires::drawnPoints() const
{
    const Wire *wire = window->project().wire(wireBetween(From, To));
    return wire && wire->points ? *wire->points : QList<QPointF>();
}

QPolygonF TestHandWires::preview() const
{
    const auto *item = qgraphicsitem_cast<QGraphicsPathItem *>(sceneItem(scene, u"handPreview"_s));
    QPolygonF vertices;
    if (!item || !item->isVisible())
        return vertices;
    const QPainterPath path = item->path();
    for (int i = 0; i < path.elementCount(); ++i)
        vertices << QPointF(path.elementAt(i));
    return vertices;
}

void TestHandWires::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestHandWires::init()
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

void TestHandWires::cleanup()
{
    window.reset();
    Settings::saveEngineeringDetails(false);
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestHandWires::freezingAWireMovesNothing(bool house)
{
    addPanel(house);
    const QMap<QString, QPolygonF> before = routesByEnds();
    QCOMPARE(before.size(), house ? 46 : 29);
    for (const QString &id : wireIds()) {
        setPoints(id, scene->wirePoints(id), true);
        QVERIFY2(routesByEnds() == before, qPrintable(id));
        makeAutomatic(id);
        QVERIFY2(routesByEnds() == before, qPrintable(id));
    }
}

void TestHandWires::movingAWireMovesFewOthers(bool house)
{
    addPanel(house);
    const QMap<QString, QPolygonF> before = routesByEnds();
    int moved = 0, others = 0, most = 0;
    for (const QString &id : wireIds()) {
        const QList<QPointF> points = withLineMoved(id);
        if (points.isEmpty())
            continue;
        setPoints(id, points, true);
        const Wire &wire = *window->project().wire(id);
        const auto [from, to] = scene->handEnds(wire.from, wire.to);
        const QList<QPointF> route = handRoute(from, points, to);
        QCOMPARE(wireItem(id)->route(), QPolygonF(route));
        const int count = differing(routesByEnds(), before, endsKey(wire));
        QVERIFY2(count <= 4, qPrintable(u"%1 moved %2 others"_s.arg(id).arg(count)));
        ++moved;
        others += count;
        most = std::max(most, count);
        makeAutomatic(id);
    }
    QVERIFY(moved > 20);
    qInfo("%d wires moved, %.2f others on average, at most %d", moved,
          static_cast<double>(others) / moved, most);
    QVERIFY(static_cast<double>(others) / moved < 1.5);
}

void TestHandWires::newHandDrawnWireMovesOnlyWhatIsInItsWay()
{
    addPanel(false);
    Project &project = window->project();
    const QString from = u"d3:2"_s, to = u"l1:L"_s;
    Wire wire = *project.wire(wireBetween(from, to));
    QVERIFY(project.removeWire(wire.id));
    const QMap<QString, QPolygonF> before = routesByEnds();
    wire.id.clear();
    wire.points = roundTheLeft(wire.from, wire.to);
    QVERIFY(!project.addWire(wire).isEmpty());
    const QString id = wireBetween(from, to);
    const QPolygonF added = wireItem(id)->route();
    QVERIFY(orthogonal(added));
    QCOMPARE(added.first(), scene->terminalPos(wire.from));
    QCOMPARE(added.last(), scene->terminalPos(wire.to));
    for (const QPolygonF &route : before)
        QVERIFY(added.boundingRect().left() < route.boundingRect().left());
    const QMap<QString, QPolygonF> after = routesByEnds();
    int moved = 0;
    for (auto it = before.cbegin(); it != before.cend(); ++it) {
        if (after.value(it.key()) == it.value())
            continue;
        ++moved;
        QVERIFY2(runsAlong(it.value(), added, 3.6), qPrintable(it.key()));
    }
    qInfo("%d routes moved for the new wire", moved);
    canvas->fitToPanel();
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"model-tutorial"_s));
}

void TestHandWires::movedDeviceKeepsThePoints()
{
    addPanel(false);
    Project &project = window->project();
    QVERIFY(project.setEnclosure(u"enclosure-24"_s));
    const QString id = wireBetween(u"d3:2"_s, u"l1:L"_s);
    QVERIFY(!id.isEmpty());
    const QList<QPointF> stored = scene->wirePoints(id);
    setPoints(id, stored, false);
    const QMap<QString, QPolygonF> before = routesByEnds();
    QUndoStack &stack = window->undoStack();
    const Wire wire = *project.wire(id);
    const PlacedDevice d3 = *project.device(u"d3"_s);
    const QString onDevice = wire.from == u"d3:2"_s ? wire.from : wire.to;
    for (const auto &[row, module] : { std::pair(0, 10), std::pair(1, 3) }) {
        const QPointF terminal = scene->terminalPos(onDevice);
        PlacedDevice moved = d3;
        moved.row = row;
        moved.module = module;
        stack.push(new UpdateDeviceCommand(project, moved));
        QVERIFY(scene->terminalPos(onDevice) != terminal);
        const QPolygonF route = wireItem(id)->route();
        QVERIFY(orthogonal(route));
        QCOMPARE(route.first(), scene->terminalPos(wire.from));
        QCOMPARE(route.last(), scene->terminalPos(wire.to));
        for (const QPointF &point : stored) {
            if (point.x() != stored.first().x())
                QVERIFY2(route.contains(point),
                         qPrintable(u"row %1: %2"_s.arg(row).arg(point.x())));
        }
    }
    stack.undo();
    stack.undo();
    QVERIFY(routesByEnds() == before);
}

void TestHandWires::reopenedPanelLooksTheSame()
{
    addPanel(true);
    Project &project = window->project();
    QStringList withLine;
    for (const QString &id : wireIds()) {
        if (!withLineMoved(id).isEmpty())
            withLine << id;
    }
    QVERIFY(withLine.size() > 2);
    setPoints(withLine[0], withLineMoved(withLine[0]), true);
    Wire anew = *project.wire(withLine[2]);
    const QList<QPointF> points = withLineMoved(anew.id);
    QVERIFY(project.removeWire(anew.id));
    anew.id.clear();
    anew.points = points;
    QVERIFY(!project.addWire(anew).isEmpty());
    const QMap<QString, QPolygonF> before = routesByEnds();
    canvas->fitToPanel();
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"model-house"_s));

    Project reopened(project.catalog());
    QCOMPARE(readProject(writeProject(project, {}), reopened).status, OpenResult::Status::Opened);
    project.replace(reopened);
    QVERIFY(routesByEnds() == before);
}

void TestHandWires::enclosureChangeCarriesPoints()
{
    addPanel(false);
    Project &project = window->project();
    const QString id = wireBetween(u"pebar:2"_s, u"l1:PE"_s);
    QVERIFY(!id.isEmpty());
    setPoints(id, scene->wirePoints(id), false);
    const QMap<QString, QPolygonF> before = routesByEnds();
    const Wire wire = *project.wire(id);
    window->undoStack().push(new SetEnclosureCommand(project, u"enclosure-24"_s));
    const QPolygonF route = wireItem(id)->route();
    QVERIFY(orthogonal(route));
    QCOMPARE(route.first(), scene->terminalPos(wire.from));
    QCOMPARE(route.last(), scene->terminalPos(wire.to));
    QRectF bars;
    for (const QGraphicsItem *item : scene->items()) {
        if (item->data(0).toString() == u"nbar"_s || item->data(0).toString() == u"pebar"_s)
            bars |= item->sceneBoundingRect();
    }
    QVERIFY(!bars.isEmpty());
    QVERIFY(!crossesInside(route, bars));
    window->undoStack().undo();
    QVERIFY(routesByEnds() == before);
}

void TestHandWires::handChangeSpeed()
{
    Project &project = window->project();
    addFullPanel(project);
    QString id;
    QList<QPointF> there, back;
    for (const QString &candidate : wireIds()) {
        there = withLineMoved(candidate);
        if (!there.isEmpty()) {
            id = candidate;
            break;
        }
    }
    QVERIFY(!id.isEmpty());
    back = scene->wirePoints(id);
    setPoints(id, back, true);
    bool toggle = false;
    QBENCHMARK
    {
        setPoints(id, toggle ? back : there, true);
        toggle = !toggle;
    }
}

// The same wire as the Wire tool's, but through the points that were clicked.
void TestHandWires::drawsAWireByHand()
{
    addPanel(false);
    Project &project = window->project();
    QUndoStack &stack = window->undoStack();
    QVERIFY(project.removeWire(wireBetween(From, To)));
    auto *button = qobject_cast<QToolButton *>(
            named<QToolBar>("editToolBar")->widgetForAction(named<QAction>("handAction")));
    QVERIFY(button);
    QCOMPARE(button->text(), u"Draw by hand"_s);
    QCOMPARE(button->toolTip(), u"Draw a wire point by point, or move the points of any wire."_s);
    QCOMPARE(button->toolButtonStyle(), Qt::ToolButtonTextBesideIcon);

    clickToolButton("wireAction");
    clickTerminal(From);
    clickTerminal(To);
    QVERIFY(!wireBetween(From, To).isEmpty());
    Wire expected = *project.wire(wireBetween(From, To));
    QVERIFY(!expected.points);
    stack.undo();
    const QList<Wire> others = project.wires();

    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
    QVERIFY(button->isChecked());
    QCOMPARE(message(), StartHint);
    const QPointF start = scene->terminalPos(From);
    const QPointF end = scene->terminalPos(To);
    const QPointF first = leftOfPanel(0, start.y() + 18);
    const QPointF second = leftOfPanel(0, end.y() - 18);
    clickTerminal(From);
    QCOMPARE(scene->wireStart(), From);
    QCOMPARE(message(), DrawHint);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);
    const QPointF secondPoint = snapped(second, { firstPoint });
    clickPlace(second);
    QCOMPARE(project.wires(), others);
    clickTerminal(To);

    QCOMPARE(project.wires().size(), others.size() + 1);
    const Wire drawn = project.wires().last();
    expected.id = drawn.id;
    expected.points = joined({ firstPoint, secondPoint });
    const QList<QPointF> points = drawnPoints();
    // Out to the left, down and back in, with a corner under one terminal and over the other.
    QCOMPARE(points,
             (QList<QPointF>{ { start.x(), firstPoint.y() },
                              firstPoint,
                              secondPoint,
                              { end.x(), secondPoint.y() } }));
    QVERIFY(!drawn.startedAutomatic);
    QVERIFY(drawn == expected);
    QCOMPARE(scene->selectedWireId(), drawn.id);
    QCOMPARE(scene->selectedItems().size(), 1);
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QVERIFY(scene->isHandMode());
    QCOMPARE(message(), StartHint);

    stack.undo();
    QCOMPARE(project.wires(), others);
    stack.redo();
    QCOMPARE(project.wires(), others + QList<Wire>{ drawn });
    QCOMPARE(wireItem(drawn.id)->route(),
             QPolygonF(QList<QPointF>{ start } + points + QList<QPointF>{ end }));

    // Without a click between the terminals it is drawn by hand too.
    stack.undo();
    clickTerminal(From);
    clickTerminal(To);
    const Wire direct = *project.wire(wireBetween(From, To));
    QCOMPARE(drawnPoints(), joined({}));
    QVERIFY(!direct.startedAutomatic);
}

void TestHandWires::previewShowsTheCorner()
{
    startDrawing();
    QVERIFY(preview().isEmpty());
    const QPointF start = scene->terminalPos(From);
    const QPointF end = scene->terminalPos(To);
    clickTerminal(From);
    const QPointF first = leftOfPanel(0, start.y() + 18);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);

    const QPointF offLevel = leftOfPanel(4, end.y() - 18);
    const QPointF cursor = snapped(offLevel, { firstPoint });
    QVERIFY(cursor.x() != firstPoint.x() && cursor.y() != firstPoint.y());
    hover(offLevel);
    const QPolygonF before = preview();
    QVERIFY(orthogonal(before));
    const QPointF corner(cursor.x(), firstPoint.y());
    QCOMPARE(before,
             (QPolygonF{ { start, { start.x(), firstPoint.y() }, firstPoint, corner, cursor } }));
    const auto *item = qgraphicsitem_cast<QGraphicsPathItem *>(sceneItem(scene, u"handPreview"_s));
    QCOMPARE(item->zValue(), 3.0);
    QCOMPARE(item->pen().style(), Qt::DashLine);
    QCOMPARE(item->pen().color(), Theme::conductorColor(Conductor::L));
    QCOMPARE(item->brush().style(), Qt::NoBrush);
    QVERIFY(!sceneItem(scene, u"handPreviewCore"_s)->isVisible());
    QVERIFY(!sceneItem(scene, u"wirePreview"_s)->isVisible());
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"drawing"_s));

    clickPlace(offLevel);
    const QPointF beside = leftOfPanel(4, end.y() - 45);
    hover(beside);
    QCOMPARE(preview().first(5), before);

    // Over a terminal that can take the wire, the preview is the wire as it would be.
    hover(end);
    const QPolygonF finished = preview();
    QVERIFY(orthogonal(finished));
    QCOMPARE(finished.first(), start);
    QCOMPARE(finished.last(), end);
    clickTerminal(To);
    const QString id = wireBetween(From, To);
    QCOMPARE(wireItem(id)->route(), finished);
    QVERIFY(drawnPoints().contains(corner));
}

// A black wire's preview has the light edge of the Wire tool's.
void TestHandWires::previewOfABlackWire()
{
    QVERIFY(window->project().setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    canvas->fitToPanel();
    const QPointF aside = scene->terminalPos(u"supply:L2"_s) + QPointF(60, 60);
    clickToolButton("wireAction");
    clickTerminal(u"supply:L2"_s);
    const auto *line = qgraphicsitem_cast<QGraphicsLineItem *>(sceneItem(scene, u"wirePreview"_s));
    const auto *lineCore
            = qgraphicsitem_cast<QGraphicsLineItem *>(sceneItem(scene, u"wirePreviewCore"_s));
    QVERIFY(line->isVisible() && lineCore->isVisible());

    clickToolButton("handAction");
    clickTerminal(u"supply:L2"_s);
    hover(aside);
    const auto *path = qgraphicsitem_cast<QGraphicsPathItem *>(sceneItem(scene, u"handPreview"_s));
    const auto *core
            = qgraphicsitem_cast<QGraphicsPathItem *>(sceneItem(scene, u"handPreviewCore"_s));
    QVERIFY(path && core);
    QVERIFY(path->isVisible() && core->isVisible());
    QVERIFY(!line->isVisible() && !lineCore->isVisible());
    QCOMPARE(path->pen(), line->pen());
    QCOMPARE(core->pen(), lineCore->pen());
    QCOMPARE(core->path(), path->path());
    QVERIFY(path->path().elementCount() > 2);
    pressEscape();
    QVERIFY(!path->isVisible() && !core->isVisible());
}

void TestHandWires::rightClickTakesBackAPoint()
{
    startDrawing();
    const QPointF start = scene->terminalPos(From);
    const QPointF first = leftOfPanel(0, start.y() + 18);
    const QPointF second = leftOfPanel(4, scene->terminalPos(To).y() - 18);
    clickTerminal(From);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);
    clickPlace(second);
    QVERIFY(joined({ firstPoint }) != joined({ firstPoint, snapped(second, { firstPoint }) }));
    clickPlace(second, Qt::RightButton);
    QCOMPARE(scene->wireStart(), From);
    clickTerminal(To);
    QCOMPARE(drawnPoints(), joined({ firstPoint }));
    window->undoStack().undo();

    // With no points left the wire goes, without the editor's menu.
    clickTerminal(From);
    clickPlace(first);
    clickPlace(second, Qt::RightButton);
    QCOMPARE(scene->wireStart(), From);
    clickPlace(second, Qt::RightButton);
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QVERIFY(scene->isHandMode());
    QCOMPARE(message(), StartHint);
    const auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(!menu || !menu->isVisible());
    QVERIFY(wireBetween(From, To).isEmpty());
}

void TestHandWires::escDropsTheWireThenLeaves()
{
    startDrawing();
    const QList<Wire> wires = window->project().wires();
    const double y = scene->terminalPos(From).y();
    clickTerminal(From);
    clickPlace(leftOfPanel(0, y + 18));
    clickPlace(leftOfPanel(4, y + 90));
    pressEscape();
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QVERIFY(scene->isHandMode());
    QCOMPARE(message(), StartHint);
    QCOMPARE(window->project().wires(), wires);
    // Its points went with it.
    clickTerminal(From);
    clickTerminal(To);
    QCOMPARE(drawnPoints(), joined({}));

    pressEscape();
    QVERIFY(!scene->isHandMode());
    QVERIFY(!named<QAction>("handAction")->isChecked());
    QCOMPARE(message(), u"Ready"_s);
    QVERIFY(!sceneItem(scene, u"terminalHighlight"_s)->isVisible());
}

void TestHandWires::fullTerminalKeepsTheWireGoing()
{
    startDrawing();
    const QPointF first = leftOfPanel(0, scene->terminalPos(From).y() + 18);
    const QPointF second = leftOfPanel(4, scene->terminalPos(To).y() - 18);
    clickTerminal(From);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);
    const QPointF secondPoint = snapped(second, { firstPoint });
    clickPlace(second);

    const QPointF full = scene->terminalPos(u"d4:1"_s);
    hover(full);
    QVERIFY(orthogonal(preview()));
    QCOMPARE(preview().last(), snapped(full, { firstPoint, secondPoint }));
    const qsizetype count = window->project().wires().size();
    clickPlace(full);
    QCOMPARE(message(), u"This terminal already has two wires."_s);
    QCOMPARE(scene->wireStart(), From);
    QCOMPARE(window->project().wires().size(), count);
    clickTerminal(To);
    QCOMPARE(drawnPoints(), joined({ firstPoint, secondPoint }));
}

void TestHandWires::startTerminalAgainKeepsThePoints()
{
    startDrawing();
    clickTerminal(From);
    clickTerminal(From);
    QVERIFY(scene->wireStart().isEmpty());
    QCOMPARE(message(), StartHint);

    const QPointF first = leftOfPanel(0, scene->terminalPos(From).y() + 18);
    clickTerminal(From);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);
    clickTerminal(From);
    QCOMPARE(scene->wireStart(), From);
    clickTerminal(To);
    QCOMPARE(drawnPoints(), joined({ firstPoint }));
}

// A double click and a second click on the same place each leave one point to take back.
void TestHandWires::doubleClickAddsOnePoint()
{
    startDrawing();
    QWidget *viewport = canvas->viewport();
    const QPointF place = leftOfPanel(0, scene->terminalPos(From).y() + 18);
    const QPoint pos = viewportPoint(canvas, place);
    const QPoint beside = pos + QPoint(0, 5); // as far as a second click still counts as double
    QVERIFY(snapped(canvas->mapToScene(beside), { snapped(place) }) != snapped(place));
    clickTerminal(From);
    QTest::mousePress(viewport, Qt::LeftButton, {}, pos);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, pos);
    QTest::mouseDClick(viewport, Qt::LeftButton, {}, beside);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, beside);
    clickPlace(place, Qt::RightButton);
    QCOMPARE(scene->wireStart(), From);
    clickPlace(place, Qt::RightButton);
    QVERIFY(scene->wireStart().isEmpty());

    clickTerminal(From);
    clickPlace(place);
    clickPlace(place);
    clickPlace(place, Qt::RightButton);
    QCOMPARE(scene->wireStart(), From);
    clickPlace(place, Qt::RightButton);
    QVERIFY(scene->wireStart().isEmpty());
}

void TestHandWires::toolsExcludeEachOther()
{
    startDrawing();
    const auto *wireAction = named<QAction>("wireAction");
    const auto *handAction = named<QAction>("handAction");
    clickTerminal(From);
    clickPlace(leftOfPanel(0, scene->terminalPos(From).y() + 18));
    QVERIFY(!preview().isEmpty());

    clickToolButton("wireAction");
    QVERIFY(scene->isWireMode() && wireAction->isChecked());
    QVERIFY(!scene->isHandMode() && !handAction->isChecked());
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QCOMPARE(message(), u"Click a terminal to start a wire."_s);

    auto *combo = named<QComboBox>("wireSectionCombo");
    chooseComboItem(combo, combo->itemText(combo->findData(4.0)));
    clickTerminal(From);
    QCOMPARE(scene->wireStart(), From);
    clickToolButton("handAction");
    QVERIFY(scene->isHandMode() && handAction->isChecked());
    QVERIFY(!scene->isWireMode() && !wireAction->isChecked());
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(!sceneItem(scene, u"wirePreview"_s)->isVisible());
    QCOMPARE(message(), StartHint);

    clickTerminal(From);
    clickTerminal(To);
    QCOMPARE(window->project().wire(wireBetween(From, To))->section, 4.0);
    chooseComboItem(combo, combo->itemText(combo->findData(6.0)));
    window->undoStack().undo();
    clickTerminal(From);
    clickTerminal(To);
    QCOMPARE(window->project().wire(wireBetween(From, To))->section, 6.0);

    // Esc still leaves after the switch, and the button turns the regime off too.
    pressEscape();
    QVERIFY(!scene->isHandMode() && !scene->isWireMode());
    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
    clickToolButton("handAction");
    QVERIFY(!scene->isHandMode());
    QCOMPARE(message(), u"Ready"_s);
}

void TestHandWires::undoOfTheStartDropsTheWire()
{
    startDrawing();
    dropPreset(canvas, named<PaletteWidget>("paletteTree"), u"breaker-1p-c16"_s,
               viewportPoint(canvas, scene->slotRect(0, 10, 1).center()));
    const PlacedDevice dropped = window->project().devices().last();
    QCOMPARE(dropped.module, 10);
    clickTerminal(dropped.id + u":2"_s);
    clickPlace(leftOfPanel(0, scene->terminalPos(From).y() + 18));
    QCOMPARE(scene->wireStart(), dropped.id + u":2"_s);
    QVERIFY(!preview().isEmpty());

    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(!window->project().device(dropped.id));
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QVERIFY(scene->isHandMode());
    QCOMPARE(message(), StartHint);
}

void TestHandWires::disabledInTheTutorial()
{
    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
    const auto *handAction = named<QAction>("handAction");
    clickMenuAction("helpMenu", "tutorialAction");
    QVERIFY(window->isTutorialRunning());
    QVERIFY(!scene->isHandMode());
    QVERIFY(!handAction->isChecked());
    QVERIFY(!handAction->isEnabled());
    clickToolButton("handAction");
    QVERIFY(!scene->isHandMode());

    bool answered = false;
    QTimer::singleShot(100, window.get(), [&answered] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box)
            return;
        answered = box->objectName() == u"skipTutorialBox"_s;
        QTest::mouseClick(box->button(QMessageBox::Yes), Qt::LeftButton);
    });
    QTest::mouseClick(named<QPushButton>("tutorialSkipButton"), Qt::LeftButton);
    QVERIFY(answered);
    QVERIFY(!window->isTutorialRunning());
    QVERIFY(handAction->isEnabled());
    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
}

// Under the regime a left press is never the editor's: no switching, selecting or moving.
void TestHandWires::switchesDontReact()
{
    addPanel(false);
    Simulation &simulation = window->simulation();
    const bool on = simulation.isOn(u"d3"_s);
    clickPlace(scene->switchSceneRect(u"d3"_s).center());
    QCOMPARE(simulation.isOn(u"d3"_s), !on);
    QCOMPARE(scene->selectedDeviceId(), u"d3"_s);

    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
    const bool other = simulation.isOn(u"d4"_s);
    window->statusBar()->clearMessage();
    QVERIFY(message() != StartHint);
    clickPlace(scene->switchSceneRect(u"d4"_s).center());
    QCOMPARE(message(), StartHint);
    QCOMPARE(simulation.isOn(u"d4"_s), other);
    QCOMPARE(scene->selectedDeviceId(), u"d3"_s);
    QCOMPARE(scene->selectedItems().size(), 1);

    mouseDrag(canvas->viewport(), viewportPoint(canvas, scene->slotRect(0, 8, 1).center()),
              viewportPoint(canvas, scene->slotRect(0, 10, 1).center()));
    QCOMPARE(window->project().device(u"d5"_s)->module, 8);
    QCOMPARE(window->undoStack().count(), 0);
}

// With everything on that takes room: engineering details and the currents of three phases.
void TestHandWires::toolbarFitsInEveryLanguage()
{
    addPanel(true);
    for (const QString &id : housePanelOn())
        window->simulation().setOn(id, true);
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    QCOMPARE(window->width(), 1280);
    for (const char *language : { "ru", "kk", "en" }) {
        clickMenuAction("languageMenu", qPrintable(u"languageAction_"_s + QLatin1String(language)));
        QCoreApplication::sendPostedEvents(); // the toolbars' new layout
        for (const char *name : { "editToolBar", "simulationToolBar" }) {
            auto *bar = named<QToolBar>(name);
            const QString where = QLatin1String(language) + u' ' + QLatin1String(name);
            QVERIFY2(bar->width() >= bar->sizeHint().width(), qPrintable(where));
            for (QAction *action : bar->actions()) {
                const QWidget *widget = bar->widgetForAction(action);
                QVERIFY2(widget->isVisible(), qPrintable(where + u' ' + action->objectName()));
                QVERIFY2(bar->rect().contains(widget->geometry()),
                         qPrintable(where + u' ' + action->objectName()));
            }
        }
        QVERIFY(saveScreenshot(*window, u"f20-toolbar"_s, QLatin1String(language)));
    }
}

QTEST_MAIN(TestHandWires)
#include "tst_handwires.moc"
