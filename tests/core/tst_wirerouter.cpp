// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/wirerouter.h"

#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <vector>

namespace {

// 2-module device bodies from y 48 to 138, with the 9-unit designation band above.
constexpr QRectF DeviceA(32, 39, 36, 99);
constexpr QRectF DeviceB(68, 39, 36, 99);
constexpr QRectF DeviceC(104, 39, 36, 99);
constexpr QRectF D1(32, 39, 18, 99); // 1-module body, terminal column 41 in its middle

RouteRequest request(QPointF from, Exit fromExit, QPointF to, Exit toExit)
{
    return { { from, fromExit }, { to, toExit } };
}

bool orthogonal(const QList<QPointF> &route)
{
    for (qsizetype i = 1; i < route.size(); ++i) {
        if (route[i].x() != route[i - 1].x() && route[i].y() != route[i - 1].y())
            return false;
    }
    return true;
}

// For orthogonal routes, where a segment's bounding rect is the segment itself. The first and the
// last segment are the stubs into the route's own terminals and are skipped.
bool crossesInside(const QList<QPointF> &route, const QRectF &rect)
{
    const QRectF inside = rect.adjusted(0.5, 0.5, -0.5, -0.5);
    for (qsizetype i = 2; i + 1 < route.size(); ++i) {
        const QRectF segment = QRectF(route[i - 1], route[i]).normalized();
        if (segment.left() < inside.right() && segment.right() > inside.left()
            && segment.top() < inside.bottom() && segment.bottom() > inside.top())
            return true;
    }
    return false;
}

bool overlaps(const QList<QPointF> &a, const QList<QPointF> &b)
{
    for (qsizetype i = 1; i < a.size(); ++i) {
        const QRectF s = QRectF(a[i - 1], a[i]).normalized();
        for (qsizetype j = 1; j < b.size(); ++j) {
            const QRectF t = QRectF(b[j - 1], b[j]).normalized();
            const bool sameRow = s.height() == 0 && t.height() == 0 && s.top() == t.top()
                    && std::min(s.right(), t.right()) > std::max(s.left(), t.left());
            const bool sameColumn = s.width() == 0 && t.width() == 0 && s.left() == t.left()
                    && std::min(s.bottom(), t.bottom()) > std::max(s.top(), t.top());
            if (sameRow || sameColumn)
                return true;
        }
    }
    return false;
}

// Pairs of perpendicular segments, one from each route, that meet at a point inside both, not at
// a segment's end.
int crossings(const QList<QPointF> &a, const QList<QPointF> &b)
{
    const auto meet = [](const QRectF &h, const QRectF &v) {
        return h.height() == 0 && v.width() == 0 && h.left() < v.left() && v.left() < h.right()
                && v.top() < h.top() && h.top() < v.bottom();
    };
    int count = 0;
    for (qsizetype i = 1; i < a.size(); ++i) {
        const QRectF s = QRectF(a[i - 1], a[i]).normalized();
        for (qsizetype j = 1; j < b.size(); ++j) {
            const QRectF t = QRectF(b[j - 1], b[j]).normalized();
            if (meet(s, t) || meet(t, s))
                ++count;
        }
    }
    return count;
}

// The least distance between two parallel segments, one from each route, whose runs overlap, or
// infinity.
double parallelGap(const QList<QPointF> &a, const QList<QPointF> &b)
{
    double gap = std::numeric_limits<double>::infinity();
    for (qsizetype i = 1; i < a.size(); ++i) {
        const QRectF s = QRectF(a[i - 1], a[i]).normalized();
        for (qsizetype j = 1; j < b.size(); ++j) {
            const QRectF t = QRectF(b[j - 1], b[j]).normalized();
            if (s.height() == 0 && t.height() == 0
                && std::min(s.right(), t.right()) > std::max(s.left(), t.left()))
                gap = std::min(gap, std::abs(s.top() - t.top()));
            if (s.width() == 0 && t.width() == 0
                && std::min(s.bottom(), t.bottom()) > std::max(s.top(), t.top()))
                gap = std::min(gap, std::abs(s.left() - t.left()));
        }
    }
    return gap;
}

// Three short wires stand between Top and Bottom; the fourth runs from Left to Right. Over Top
// is 45 longer with one more bend; across is three crossings.
QList<QList<QPointF>> groupAndCrossing(const QRectF &top)
{
    const QRectF bottom(90, 121.5, 36, 18), left(36, 103.5, 18, 27), right(162, 103.5, 18, 27);
    QList<RouteRequest> requests;
    for (double x : { 99.0, 108.0, 117.0 })
        requests << request({ x, top.bottom() }, Exit::Down, { x, 121.5 }, Exit::Up);
    requests << request({ 45, 103.5 }, Exit::Up, { 171, 103.5 }, Exit::Up);
    return routeWires({ top, bottom, left, right }, requests);
}

// From A's bottom-left terminal to B's top-left one: the route has to go around A.
QList<QPointF> bottomToTopRoute()
{
    return routeWires({ DeviceA, DeviceB },
                      { request({ 41, 130 }, Exit::Down, { 77, 56 }, Exit::Up) })
            .value(0);
}

// Three wires straight down, 45 apart.
QList<RouteRequest> threeDown()
{
    return { request({ 0, 0 }, Exit::Down, { 0, 200 }, Exit::Up),
             request({ 45, 0 }, Exit::Down, { 45, 200 }, Exit::Up),
             request({ 90, 0 }, Exit::Down, { 90, 200 }, Exit::Up) };
}

// Drawn by hand between the first two of them, with its inner line at x.
FixedRoute steppingTo(double x)
{
    return {
        { { 22.5, 0 }, { 22.5, 49.5 }, { x, 49.5 }, { x, 148.5 }, { 22.5, 148.5 }, { 22.5, 200 } }
    };
}

} // namespace

class TestWireRouter : public QObject
{
    Q_OBJECT
private slots:
    void endsOnTerminalsAndIsOrthogonal();
    void leavesDownwardFromBottomTerminals();
    void avoidsObstacles();
    void routesAroundOwnObstacle();
    void parallelWiresDoNotOverlap();
    void isDeterministic();
    void routesDoNotDependOnRequestOrder();
    void routeDoesNotDependOnDirection();
    void sharedTerminalKeepsRequestOrder();
    void noRequestsGiveNoRoutes();
    void fallsBackWhenBoxedIn();
    void keepsALaneFreeBetweenParallelWires();
    void goesAroundAGroupRatherThanAcross();
    void crossesRatherThanALongDetour();
    void aLongWireGetsTheChannelAShortOneCanLeave();
    void boxedInWireLeavesOthersAlone();
    void reachesAFarTerminal();
    void comesStraightToATerminalOffTheGrid();
    void aWireInTheWayMakesRoom();
    void keepsClearOfBodiesWhereThereIsRoom();
    void chainedJumpersKeepClearOfBodies();
    void aRunBetweenTwoOffGridTerminalsStaysOutOfBodies();
    void noFixedRoutesChangeNothing();
    void onlyTheWireInTheWayMoves();
    void crossingIsNotInTheWay();
    void movedWiresKeepOffTheOnesThatStay();
    void betweenLanesIsStillInTheWay();
    void sharedStubIsNotInTheWay();
    void aMovedWireMayUseItsOldLane();
    void movedWiresKeepOffEachOther();
    void fixedRouteTakesItsOwnPlace();
    void makingWayIgnoresTheOrder();
    void farPointsDontGrowTheGrid();
    void boxedInWireStaysPut();
};

void TestWireRouter::endsOnTerminalsAndIsOrthogonal()
{
    const QList<QList<QPointF>> routes = routeWires(
            { DeviceA, DeviceB }, { request({ 41, 56 }, Exit::Up, { 77, 56 }, Exit::Up) });
    QCOMPARE(routes.size(), 1);
    const QList<QPointF> &route = routes.first();
    QVERIFY(route.size() >= 3);
    QCOMPARE(route.first(), QPointF(41, 56));
    QCOMPARE(route.last(), QPointF(77, 56));
    QVERIFY(orthogonal(route));
    QVERIFY(route[1].y() < 56);
    QVERIFY(route[route.size() - 2].y() < 56);
}

void TestWireRouter::leavesDownwardFromBottomTerminals()
{
    const QList<QPointF> route = bottomToTopRoute();
    QVERIFY(route.size() >= 3);
    QVERIFY(route[1].y() > 130);
    QVERIFY(orthogonal(route));
}

void TestWireRouter::avoidsObstacles()
{
    const QList<QPointF> route = bottomToTopRoute();
    QVERIFY(route.size() >= 3);
    QVERIFY(!crossesInside(route, DeviceA));
    QVERIFY(!crossesInside(route, DeviceB));
    // crossesInside skips the stubs, so check that they end outside their own bodies.
    QVERIFY(!DeviceA.contains(route[1]));
    QVERIFY(!DeviceB.contains(route[route.size() - 2]));
}

void TestWireRouter::routesAroundOwnObstacle()
{
    const QList<QList<QPointF>> routes
            = routeWires({ DeviceA }, { request({ 41, 56 }, Exit::Up, { 41, 130 }, Exit::Down) });
    QCOMPARE(routes.size(), 1);
    QVERIFY(routes.first().size() >= 3);
    QVERIFY(orthogonal(routes.first()));
    QVERIFY(!crossesInside(routes.first(), DeviceA));
    QVERIFY(!DeviceA.contains(routes.first()[1]));
    QVERIFY(!DeviceA.contains(routes.first()[routes.first().size() - 2]));
}

void TestWireRouter::parallelWiresDoNotOverlap()
{
    const QList<QList<QPointF>> routes
            = routeWires({ DeviceA, DeviceB, DeviceC },
                         { request({ 41, 56 }, Exit::Up, { 113, 56 }, Exit::Up),
                           request({ 59, 56 }, Exit::Up, { 131, 56 }, Exit::Up) });
    QCOMPARE(routes.size(), 2);
    QVERIFY(routes[0].size() >= 2);
    QVERIFY(routes[1].size() >= 2);
    QVERIFY(!overlaps(routes[0], routes[1]));
}

void TestWireRouter::isDeterministic()
{
    const QList<QRectF> obstacles{ DeviceA, DeviceB, DeviceC };
    const QList<RouteRequest> requests{
        request({ 41, 56 }, Exit::Up, { 113, 56 }, Exit::Up),
        request({ 59, 56 }, Exit::Up, { 131, 56 }, Exit::Up),
        request({ 41, 130 }, Exit::Down, { 95, 130 }, Exit::Down),
    };
    const QList<QList<QPointF>> first = routeWires(obstacles, requests);
    QCOMPARE(first.size(), 3);
    QCOMPARE(routeWires(obstacles, requests), first);
}

void TestWireRouter::routesDoNotDependOnRequestOrder()
{
    const QList<QRectF> obstacles{ DeviceA, DeviceB, DeviceC };
    const QList<RouteRequest> requests{
        request({ 41, 56 }, Exit::Up, { 113, 56 }, Exit::Up),
        request({ 59, 56 }, Exit::Up, { 131, 56 }, Exit::Up),
        request({ 41, 130 }, Exit::Down, { 95, 130 }, Exit::Down),
    };
    const QList<QList<QPointF>> forward = routeWires(obstacles, requests);
    QList<RouteRequest> reversed = requests;
    std::ranges::reverse(reversed);
    QList<QList<QPointF>> backward = routeWires(obstacles, reversed);
    std::ranges::reverse(backward);
    QCOMPARE(backward, forward);
}

void TestWireRouter::routeDoesNotDependOnDirection()
{
    const QList<QPointF> there
            = routeWires({ D1 }, { request({ 41, 56 }, Exit::Up, { 41, 130 }, Exit::Down) })
                      .value(0);
    QList<QPointF> back
            = routeWires({ D1 }, { request({ 41, 130 }, Exit::Down, { 41, 56 }, Exit::Up) })
                      .value(0);
    std::ranges::reverse(back);
    QCOMPARE(back, there);
}

void TestWireRouter::sharedTerminalKeepsRequestOrder() // guard
{
    const QList<RouteRequest> requests{
        request({ 41, 56 }, Exit::Up, { 113, 56 }, Exit::Up),
        request({ 77, 56 }, Exit::Up, { 41, 56 }, Exit::Up),
    };
    const QList<QList<QPointF>> routes = routeWires({ DeviceA, DeviceB, DeviceC }, requests);
    QCOMPARE(routes.size(), 2);
    QCOMPARE(routes[0].first(), QPointF(41, 56));
    QCOMPARE(routes[0].last(), QPointF(113, 56));
    QCOMPARE(routes[1].first(), QPointF(77, 56));
    QCOMPARE(routes[1].last(), QPointF(41, 56));
}

void TestWireRouter::noRequestsGiveNoRoutes() // guard
{
    QVERIFY(routeWires({ DeviceA }, {}).isEmpty());
}

void TestWireRouter::fallsBackWhenBoxedIn()
{
    // The from terminal sits in its own small body inside a closed ring of walls, with free room
    // between the body and the ring: its end node is found, but no path leads out of the ring.
    const QList<QRectF> obstacles{
        QRectF(36, 50, 10, 10), // the terminal's own body
        QRectF(10, 20, 62, 6),  // top wall
        QRectF(10, 84, 62, 6),  // bottom wall
        QRectF(10, 20, 6, 70),  // left wall
        QRectF(66, 20, 6, 70),  // right wall
    };
    const QList<QList<QPointF>> routes
            = routeWires(obstacles, { request({ 41, 56 }, Exit::Up, { 122, 110 }, Exit::Down) });
    const QList<QPointF> fallback{ QPointF(41, 56), QPointF(41, 110), QPointF(122, 110) };
    QCOMPARE(routes, QList<QList<QPointF>>{ fallback });
}

void TestWireRouter::keepsALaneFreeBetweenParallelWires()
{
    const QList<QList<QPointF>> routes
            = routeWires({ DeviceA, DeviceB, DeviceC },
                         { request({ 41, 56 }, Exit::Up, { 113, 56 }, Exit::Up),
                           request({ 59, 56 }, Exit::Up, { 131, 56 }, Exit::Up) });
    QVERIFY(parallelGap(routes[0], routes[1]) >= 9);
}

void TestWireRouter::goesAroundAGroupRatherThanAcross()
{
    const QList<QList<QPointF>> routes = groupAndCrossing(QRectF(90, 81, 36, 9));
    for (int i = 0; i < 3; ++i)
        QCOMPARE(crossings(routes[3], routes[i]), 0);
}

void TestWireRouter::crossesRatherThanALongDetour() // guard: over a tall Top is 207 longer
{
    const QList<QList<QPointF>> routes = groupAndCrossing(QRectF(90, 0, 36, 90));
    QVERIFY(std::ranges::all_of(routes[3], [](QPointF p) { return p.y() > 90 && p.y() < 121.5; }));
}

// One free lane, x 94.5, between two tall blocks. The short wire takes it alone but can go round
// the left block 54 longer; the long wire's way round is 108 longer with three bends.
void TestWireRouter::aLongWireGetsTheChannelAShortOneCanLeave()
{
    const QList<QRectF> obstacles{
        QRectF(45, 0, 45, 180),      QRectF(99, 0, 45, 180),        // the blocks
        QRectF(72, -27, 18, 13.5),   QRectF(72, 193.5, 18, 13.5),   // the short wire's bodies
        QRectF(85.5, -36, 18, 13.5), QRectF(85.5, 202.5, 18, 13.5), // the long wire's
    };
    const QList<QList<QPointF>> routes
            = routeWires(obstacles,
                         { request({ 81, -13.5 }, Exit::Down, { 81, 193.5 }, Exit::Up),
                           request({ 94.5, -22.5 }, Exit::Down, { 94.5, 202.5 }, Exit::Up) });
    QVERIFY(std::ranges::all_of(routes[1], [](QPointF p) { return p.x() == 94.5; }));
    QVERIFY(std::ranges::any_of(routes[0], [](QPointF p) { return p.x() < 45; }));
}

void TestWireRouter::boxedInWireLeavesOthersAlone() // guard
{
    // a copy of fallsBackWhenBoxedIn's five obstacles; that test stays as it is
    const QList<QRectF> obstacles{
        QRectF(36, 50, 10, 10), // the terminal's own body
        QRectF(10, 20, 62, 6),  // top wall
        QRectF(10, 84, 62, 6),  // bottom wall
        QRectF(10, 20, 6, 70),  // left wall
        QRectF(66, 20, 6, 70),  // right wall
    };
    const RouteRequest free = request({ 140, 140 }, Exit::Up, { 200, 140 }, Exit::Up);
    const QList<QList<QPointF>> routes = routeWires(
            obstacles, { request({ 41, 56 }, Exit::Up, { 122, 110 }, Exit::Down), free });
    QCOMPARE(routes[0], (QList<QPointF>{ { 41, 56 }, { 41, 110 }, { 122, 110 } }));
    QCOMPARE(routes[1], routeWires(obstacles, { free }).value(0));
}

void TestWireRouter::reachesAFarTerminal() // guard
{
    const QList<QPointF> route
            = routeWires({ DeviceA }, { request({ 41, 56 }, Exit::Up, { 2000.5, 56 }, Exit::Up) })
                      .value(0);
    QVERIFY(orthogonal(route));
    QCOMPARE(route.last(), QPointF(2000.5, 56));
    QVERIFY(route[1].y() < 56);
    QVERIFY(!crossesInside(route, DeviceA));
}

// The device's terminals set the grid's columns, and the loads' terminals stand half a unit beside
// one, as on the canvas. The feed comes down to the first load, where the second wire starts.
void TestWireRouter::comesStraightToATerminalOffTheGrid()
{
    const QList<QRectF> obstacles{ DeviceA, QRectF(0, 200, 36, 45), QRectF(45, 200, 36, 45) };
    const QList<QList<QPointF>> routes
            = routeWires(obstacles,
                         { request({ 41, 56 }, Exit::Up, { 59, 56 }, Exit::Up),
                           request({ 41, 130 }, Exit::Down, { 18, 204.5 }, Exit::Up),
                           request({ 18, 204.5 }, Exit::Up, { 63, 204.5 }, Exit::Up) });
    for (const QList<QPointF> &route : routes) {
        QVERIFY(orthogonal(route));
        for (qsizetype i = 1; i < route.size(); ++i)
            QVERIFY(QLineF(route[i - 1], route[i]).length() >= 4);
    }
    QCOMPARE(routes[1].last(), QPointF(18, 204.5));
    QCOMPARE(routes[2].first(), QPointF(18, 204.5));
}

// Two ways lead down for the first wire: the lane x 94.5 between the blocks, and the gap x 40.5
// beside the wall, which the third wire fills. The second wire takes the lane too, but can go
// round the right block 36 longer. It shares with nobody once the first wire squeezes into the
// gap, and still has to make room.
void TestWireRouter::aWireInTheWayMakesRoom()
{
    const QList<QRectF> obstacles{
        QRectF(45, 0, 45, 180),        QRectF(99, 0, 63, 180),       // the blocks
        QRectF(-2000, 81, 2036, 13.5),                               // the wall
        QRectF(72, -20.5, 2000, 13.5), QRectF(72, 187, 2000, 13.5),  // the first two wires' bodies
        QRectF(31.5, 36, 13.5, 9),     QRectF(31.5, 130.5, 13.5, 9), // the third wire's
    };
    const QList<QList<QPointF>> routes
            = routeWires(obstacles,
                         { request({ 81, -7 }, Exit::Down, { 81, 187 }, Exit::Up),
                           request({ 121.5, -7 }, Exit::Down, { 121.5, 187 }, Exit::Up),
                           request({ 40.5, 45 }, Exit::Down, { 40.5, 130.5 }, Exit::Up) });
    QVERIFY(!overlaps(routes[0], routes[1]));
    QVERIFY(!overlaps(routes[0], routes[2]));
    QVERIFY(!overlaps(routes[1], routes[2]));
}

// Two bodies whose bottoms (y 386) leave a lane 1.0 below: a jumper keeps off it when the next
// lane is free.
void TestWireRouter::keepsClearOfBodiesWhereThereIsRoom()
{
    const QList<QPointF> route
            = routeWires({ QRectF(32, 287, 36, 99), QRectF(68, 287, 36, 99) },
                         { request({ 41, 378 }, Exit::Down, { 95, 378 }, Exit::Down) })
                      .value(0);
    QVERIFY(route.size() >= 4);
    for (qsizetype i = 1; i + 1 < route.size(); ++i)
        QVERIFY(route[i].y() >= 387.8);
}

// Both wires on the middle terminal go down until they are clear of the bodies, then part.
void TestWireRouter::chainedJumpersKeepClearOfBodies()
{
    const QList<QList<QPointF>> routes
            = routeWires({ QRectF(32, 287, 36, 99), QRectF(68, 287, 36, 99) },
                         { request({ 41, 378 }, Exit::Down, { 59, 378 }, Exit::Down),
                           request({ 59, 378 }, Exit::Down, { 95, 378 }, Exit::Down) });
    for (const QList<QPointF> &route : routes) {
        QVERIFY(route.size() >= 4);
        for (qsizetype i = 1; i + 1 < route.size(); ++i)
            QVERIFY(route[i].y() >= 387.8);
    }
}

// The first wire sets the grid. Both terminals of the second stand beside its column x 45, 1 and 2
// to the right, and a body starts just right of the first. The run between them is drawn at one
// terminal's x at most Clearance from the column, so it stays left of the body.
void TestWireRouter::aRunBetweenTwoOffGridTerminalsStaysOutOfBodies()
{
    const QRectF body(46.05, 43, 18, 4);
    const QList<QPointF> route
            = routeWires({ body },
                         { request({ 90, 0 }, Exit::Up, { 99, 0 }, Exit::Up),
                           request({ 46, 18 }, Exit::Down, { 47, 72 }, Exit::Up) })
                      .value(1);
    QCOMPARE(route.first(), QPointF(46, 18));
    QCOMPARE(route.last(), QPointF(47, 72));
    QVERIFY(orthogonal(route));
    for (qsizetype i = 1; i < route.size(); ++i) {
        const QRectF segment = QRectF(route[i - 1], route[i]).normalized();
        QVERIFY(segment.right() <= body.left() || segment.left() >= body.right()
                || segment.bottom() <= body.top() || segment.top() >= body.bottom());
    }
}

void TestWireRouter::noFixedRoutesChangeNothing()
{
    const QList<QList<QPointF>> routes = routeWires({}, threeDown());
    QCOMPARE(makeWay({}, threeDown(), routes, {}), routes);
}

void TestWireRouter::onlyTheWireInTheWayMoves()
{
    const QList<QList<QPointF>> routes = routeWires({}, threeDown());
    const FixedRoute fixed = steppingTo(45);
    const QList<QList<QPointF>> result = makeWay({}, threeDown(), routes, { fixed });
    QCOMPARE(result.size(), 3);
    QCOMPARE(result[0], routes[0]);
    QCOMPARE(result[2], routes[2]);
    QVERIFY(result[1] != routes[1]);
    QVERIFY(orthogonal(result[1]));
    QCOMPARE(result[1].first(), QPointF(45, 0));
    QCOMPARE(result[1].last(), QPointF(45, 200));
    QVERIFY(!overlaps(result[1], fixed.route));
    QVERIFY(!overlaps(result[1], result[0]));
    QVERIFY(!overlaps(result[1], result[2]));
}

void TestWireRouter::movedWiresKeepOffTheOnesThatStay()
{
    const QList<RouteRequest> requests{ request({ 45, 0 }, Exit::Down, { 45, 200 }, Exit::Up),
                                        request({ 49.5, 0 }, Exit::Down, { 49.5, 200 }, Exit::Up) };
    const QList<QList<QPointF>> routes = routeWires({}, requests);
    const QList<QList<QPointF>> result = makeWay({}, requests, routes, { steppingTo(45) });
    QCOMPARE(result[1], routes[1]);
    QVERIFY(!overlaps(result[0], result[1]));
}

void TestWireRouter::crossingIsNotInTheWay()
{
    const QList<QList<QPointF>> routes = routeWires({}, threeDown());
    const FixedRoute across{ { { -45, 0 }, { -45, 99 }, { 135, 99 }, { 135, 200 } } };
    QCOMPARE(makeWay({}, threeDown(), routes, { across }), routes);
}

// The painted wires overlap when their middles are nearer than 3.6. From x 47 the lane of the
// wire, x 45, is 2 away and the next one 2.5; from x 48 they are 3 and 1.5 away, from x 48.7 they
// are 3.7 and 0.8.
void TestWireRouter::betweenLanesIsStillInTheWay()
{
    const QList<QList<QPointF>> routes = routeWires({}, threeDown());
    for (double x : { 47.0, 48.0 }) {
        const FixedRoute fixed = steppingTo(x);
        const QList<QList<QPointF>> result = makeWay({}, threeDown(), routes, { fixed });
        QCOMPARE(result.size(), 3);
        QVERIFY(result[1] != routes[1]);
        QVERIFY(parallelGap(result[1], fixed.route) >= 3.6);
    }
    QCOMPARE(makeWay({}, threeDown(), routes, { steppingTo(48.7) }), routes);
}

void TestWireRouter::sharedStubIsNotInTheWay()
{
    const QList<RouteRequest> requests{ request({ 41, 130 }, Exit::Down, { 41, 400 }, Exit::Up) };
    const QList<QList<QPointF>> routes = routeWires({ D1 }, requests);
    const FixedRoute fixed{ { { 41, 130 }, { 41, 144 }, { 95, 144 }, { 95, 400 } } };
    QCOMPARE(makeWay({ D1 }, requests, routes, { fixed }), routes);

    // This one also crosses the wire, between lanes and so often that a wire looking for a way
    // would go round it.
    const FixedRoute winding{ { { 41, 130 },
                                { 41, 144 },
                                { 95, 144 },
                                { 95, 187 },
                                { 36.5, 187 },
                                { 36.5, 232 },
                                { 95, 232 },
                                { 95, 277 },
                                { 36.5, 277 },
                                { 36.5, 322 },
                                { 95, 322 },
                                { 95, 400 } } };
    QCOMPARE(makeWay({ D1 }, requests, routes, { winding }), routes);
}

// Two blocks leave the wire a single lane, x 45, above a line drawn over it. It moves beside that
// line and keeps the lane between the blocks: its own old route is not in its way.
void TestWireRouter::aMovedWireMayUseItsOldLane()
{
    const QList<QRectF> obstacles{ QRectF(0, 45, 40, 45), QRectF(50, 45, 40, 45) };
    const QList<RouteRequest> requests{ request({ 45, 0 }, Exit::Down, { 45, 200 }, Exit::Up) };
    const QList<QList<QPointF>> routes = routeWires(obstacles, requests);
    const FixedRoute fixed{ { { 0, 117 }, { 45, 117 }, { 45, 148.5 }, { 0, 148.5 } } };
    const QList<QPointF> route = makeWay(obstacles, requests, routes, { fixed }).value(0);
    QVERIFY(!overlaps(route, fixed.route));
    QVERIFY(overlaps(route, { { 45, 45 }, { 45, 90 } }));
}

// Between two blocks, a line is drawn over each of two wires. Both have to move to the three lanes
// left between them, and the middle one, x 54, is the best for both.
void TestWireRouter::movedWiresKeepOffEachOther()
{
    const QList<QRectF> obstacles{ QRectF(0, 60, 41, 80), QRectF(67, 60, 41, 80) };
    const QList<RouteRequest> requests{ request({ 45, 0 }, Exit::Down, { 45, 200 }, Exit::Up),
                                        request({ 63, 0 }, Exit::Down, { 63, 200 }, Exit::Up) };
    const FixedRoute left{ { { 0, 49.5 }, { 45, 49.5 }, { 45, 148.5 }, { 0, 148.5 } } };
    const FixedRoute right{ { { 108, 49.5 }, { 63, 49.5 }, { 63, 148.5 }, { 108, 148.5 } } };
    const QList<QList<QPointF>> result
            = makeWay(obstacles, requests, routeWires(obstacles, requests), { left, right });
    QCOMPARE(result.size(), 2);
    QVERIFY(!overlaps(result[0], left.route));
    QVERIFY(!overlaps(result[1], right.route));
    QVERIFY(!overlaps(result[0], result[1]));
}

void TestWireRouter::fixedRouteTakesItsOwnPlace()
{
    const QList<QList<QPointF>> routes = routeWires({}, threeDown());
    const FixedRoute own{
        { { 45, 0 }, { 45, 49.5 }, { 63, 49.5 }, { 63, 148.5 }, { 45, 148.5 }, { 45, 200 } }, 1
    };
    const QList<QList<QPointF>> result = makeWay({}, threeDown(), routes, { own });
    QCOMPARE(result, (QList<QList<QPointF>>{ routes[0], own.route, routes[2] }));
}

// Three devices in a row and two loads below. The first hand-drawn wire is one of the requests and
// lies on wire 3, the second is not and lies on wire 4, which runs from right to left.
void TestWireRouter::makingWayIgnoresTheOrder()
{
    const QList<QRectF> obstacles{ DeviceA, DeviceB, DeviceC, QRectF(22.5, 300, 36, 45),
                                   QRectF(90, 300, 36, 45) };
    const QList<RouteRequest> requests{
        request({ 41, 56 }, Exit::Up, { 113, 56 }, Exit::Up),
        request({ 131, 56 }, Exit::Up, { 59, 56 }, Exit::Up),
        request({ 77, 56 }, Exit::Up, { 95, 56 }, Exit::Up),
        request({ 41, 130 }, Exit::Down, { 95, 130 }, Exit::Down),
        request({ 113, 130 }, Exit::Down, { 59, 130 }, Exit::Down),
        request({ 77, 130 }, Exit::Down, { 131, 130 }, Exit::Down),
        request({ 95, 130 }, Exit::Down, { 40.5, 304.5 }, Exit::Up),
        request({ 108, 304.5 }, Exit::Up, { 131, 130 }, Exit::Down),
    };
    const FixedRoute own{ { { 77, 130 }, { 77, 148.5 }, { 131, 148.5 }, { 131, 130 } }, 5 };
    const FixedRoute other{ { { 50, 270 }, { 50, 157.5 }, { 122, 157.5 }, { 122, 270 } } };
    const QList<QList<QPointF>> routes = routeWires(obstacles, requests);
    QVERIFY(overlaps(routes[3], own.route));
    QVERIFY(overlaps(routes[4], other.route));
    const QList<QList<QPointF>> expected = makeWay(obstacles, requests, routes, { own, other });
    QCOMPARE(expected.size(), 8);
    QVERIFY(!overlaps(expected[3], own.route));
    QVERIFY(!overlaps(expected[4], other.route));
    QCOMPARE(expected[4].first(), QPointF(113, 130));
    QCOMPARE(expected[4].last(), QPointF(59, 130));

    QRandomGenerator random(1);
    for (int n = 0; n < 20; ++n) {
        std::vector<int> order(requests.size());
        std::iota(order.begin(), order.end(), 0);
        std::ranges::shuffle(order, random);
        QList<RouteRequest> shuffled;
        for (int i : order)
            shuffled << requests[i];
        QList<FixedRoute> fixed{
            { own.route, std::ranges::find(order, int(own.request)) - order.begin() }, other
        };
        std::ranges::shuffle(fixed, random);
        const QList<QList<QPointF>> result
                = makeWay(obstacles, shuffled, routeWires(obstacles, shuffled), fixed);
        QCOMPARE(result.size(), 8);
        for (qsizetype k = 0; k < result.size(); ++k)
            QCOMPARE(result[k], expected[order[k]]);
    }
}

void TestWireRouter::farPointsDontGrowTheGrid()
{
    const QList<QList<QPointF>> routes = routeWires({}, threeDown());
    const FixedRoute distant{ { { -45, 0 }, { -45, 9999 }, { 9999.5, 9999 }, { 9999.5, 0 } } };
    QElapsedTimer timer;
    timer.start();
    QCOMPARE(makeWay({}, threeDown(), routes, { distant }), routes);
    QVERIFY(timer.elapsed() < 1000);
}

void TestWireRouter::boxedInWireStaysPut()
{
    // a copy of fallsBackWhenBoxedIn's obstacles; that test stays as it is
    const QList<QRectF> obstacles{
        QRectF(36, 50, 10, 10), // the terminal's own body
        QRectF(10, 20, 62, 6),  // top wall
        QRectF(10, 84, 62, 6),  // bottom wall
        QRectF(10, 20, 6, 70),  // left wall
        QRectF(66, 20, 6, 70),  // right wall
    };
    // Its request, and one whose fallback ends level with the first free node of its far terminal.
    for (double y : { 110.0, 112.0 }) {
        const QList<RouteRequest> requests{ request({ 41, 56 }, Exit::Up, { 122, y }, Exit::Down) };
        const QList<QList<QPointF>> routes = routeWires(obstacles, requests);
        const FixedRoute over{ { { 41, 56 }, { 41, y }, { 122, y } } };
        QCOMPARE(makeWay(obstacles, requests, routes, { over }), routes);
    }
}

QTEST_APPLESS_MAIN(TestWireRouter)
#include "tst_wirerouter.moc"
