// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editcommands.h"
#include "app/editorscene.h"
#include "app/mainwindow.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/handroute.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "editorhelpers.h"
#include "housepanel.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QMap>
#include <QSignalBlocker>
#include <QTest>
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
    for (const auto &[row, module] : { std::pair(0, 10), std::pair(1, 3) }) {
        PlacedDevice moved = d3;
        moved.row = row;
        moved.module = module;
        stack.push(new UpdateDeviceCommand(project, moved));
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

QTEST_MAIN(TestHandWires)
#include "tst_handwires.moc"
