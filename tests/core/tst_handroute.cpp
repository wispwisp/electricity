// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/handroute.h"

#include <QRandomGenerator>
#include <QtTest>

namespace {

using Points = QList<QPointF>;

constexpr HandEnd A{ { 41, 130 }, Exit::Down, 144 };
constexpr HandEnd A59{ { 59, 130 }, Exit::Down, 144 };
constexpr HandEnd B{ { 200, 400 }, Exit::Up, 391.5 };
constexpr HandEnd C{ { 41, 400 }, Exit::Up, 391.5 };

Points four()
{
    return { { 41, 150 }, { 100, 150 }, { 100, 300 }, { 200, 300 } };
}

Points bar()
{
    return { { 41, 150 }, { 100, 150 }, { 200, 150 } };
}

Points six()
{
    return { { 41, 150 }, { 100, 150 }, { 100, 200 }, { 150, 200 }, { 150, 300 }, { 200, 300 } };
}

// The rules every wire keeps: right-angled, no repeated point, vertical at both ends, never back
// over itself.
bool keepsTheRules(const HandEnd &from, const Points &points, const HandEnd &to)
{
    const Points line = Points{ from.point } + points + Points{ to.point };
    if (line.first().x() != line[1].x() || line.last().x() != line[line.size() - 2].x())
        return false;
    for (qsizetype i = 1; i < line.size(); ++i) {
        if (line[i] == line[i - 1])
            return false;
        if (line[i].x() != line[i - 1].x() && line[i].y() != line[i - 1].y())
            return false;
        if (i + 1 == line.size())
            continue;
        const QPointF before = line[i] - line[i - 1];
        const QPointF after = line[i + 1] - line[i];
        if (before.x() * after.x() + before.y() * after.y() < 0)
            return false;
    }
    return true;
}

// A point on the lanes of the panel: x in step with the first terminal, y at multiples of 4.5.
QPointF randomLanePoint(QRandomGenerator &random)
{
    return { 41 + LaneWidth * random.bounded(-8, 21), LaneWidth * random.bounded(10, 66) };
}

} // namespace

class TestHandRoute : public QObject
{
    Q_OBJECT

private slots:
    void endOnTheBody_data();
    void endOnTheBody();
    void outsideLane();
    void joinsClicks();
    void joinsWithoutClicks();
    void joinsWithoutClicksToALevelTerminal();
    void goesRoundWhenLevelWithATerminal();
    void lastClicksTakeTheSecondEndsColumn();
    void clicksBackOverATerminal();
    void followsMovedTerminals();
    void straightensPointsThatAreNot();
    void dragsATurn();
    void dragsAStraightPoint();
    void removesPoints();
    void keepsTheTurnsItNeeds();
    void addsAPoint();
    void drawsTurnsOnly();
    void snaps();
    void keepsTheRulesOnRandomEdits();
    void earlierCornersStay();
};

void TestHandRoute::outsideLane()
{
    const QList<QRectF> bodies{ { 32, 39, 36, 99 }, { 0, 270, 45, 60 }, { 104, 168, 72, 40 } };
    const HandEnd down = handEnd({ { 41, 130 }, Exit::Down }, bodies);
    QCOMPARE(down.point, QPointF(41, 130));
    QCOMPARE(down.exit, Exit::Down);
    QCOMPARE(down.outside, 144);
    QCOMPARE(handEnd({ { 41, 56 }, Exit::Up }, bodies).outside, 36);
    QCOMPARE(handEnd({ { 9, 279 }, Exit::Up }, bodies).outside, 265.5);
    QCOMPARE(handEnd({ { 108.5, 176 }, Exit::Up }, bodies).outside, 162);
}

void TestHandRoute::joinsClicks()
{
    QCOMPARE(joinedPoints(A, { { 100, 150 } }), Points({ { 41, 150 }, { 100, 150 } }));
    QCOMPARE(joinedPoints(A, { { 100, 150 }, { 200, 300 } }, B),
             Points({ { 41, 150 }, { 100, 150 }, { 200, 150 }, { 200, 300 } }));
    // A click that would send the line back turns at the click instead of running back.
    QCOMPARE(joinedPoints(A, { { 41, 150 }, { 120.5, 150 }, { 80, 202.5 } }, B),
             Points({ { 41, 150 }, { 120.5, 150 }, { 120.5, 202.5 }, { 200, 202.5 } }));
    // A click back along the line shortens it.
    QCOMPARE(joinedPoints(A, { { 41, 150 }, { 120.5, 150 }, { 80, 150 } }, B),
             Points({ { 41, 150 }, { 80, 150 }, { 200, 150 } }));
}

void TestHandRoute::joinsWithoutClicks()
{
    QVERIFY(joinedPoints(A, {}, C).isEmpty());
    QCOMPARE(joinedPoints(A, {}, B), Points({ { 41, 270 }, { 200, 270 } }));
    const HandEnd up1{ { 41, 56 }, Exit::Up, 36 };
    const HandEnd up2{ { 95, 56 }, Exit::Up, 36 };
    QCOMPARE(joinedPoints(up1, {}, up2), Points({ { 41, 36 }, { 95, 36 } }));
    QCOMPARE(joinedPoints(A, {}, up2), Points({ { 41, 144 }, { 95, 144 } }));
}

// The lamp beside the enclosure has its terminal on the lane outside the breaker's.
void TestHandRoute::joinsWithoutClicksToALevelTerminal()
{
    const HandEnd breaker{ { 113, 130 }, Exit::Down, 144 };
    const HandEnd lamp{ { -81, 144 }, Exit::Up, 135 };
    const Points points = joinedPoints(breaker, {}, lamp);
    QCOMPARE(points, Points({ { 113, 135 }, { -81, 135 } }));
    QVERIFY(keepsTheRules(breaker, points, lamp));
    QCOMPARE(followedPoints(breaker, points, lamp), points);
    QCOMPARE(joinedPoints(lamp, {}, breaker), Points({ { -81, 135 }, { 113, 135 } }));
}

void TestHandRoute::goesRoundWhenLevelWithATerminal()
{
    QCOMPARE(joinedPoints(A, { { 41, 400 }, { 100, 400 } }, B),
             Points({ { 41, 400 }, { 100, 400 }, { 100, 391.5 }, { 200, 391.5 } }));
    QCOMPARE(joinedPoints(A, { { 77, 130 } }, B),
             Points({ { 41, 144 }, { 77, 144 }, { 77, 130 }, { 200, 130 } }));
}

// Load terminals stand 0.5 beside the lanes.
void TestHandRoute::lastClicksTakeTheSecondEndsColumn()
{
    const HandEnd breaker{ { 149, 130 }, Exit::Down, 144 };
    const HandEnd lamp{ { 9, 279 }, Exit::Up, 265.5 };
    QCOMPARE(joinedPoints(breaker, { { 149, 148.5 }, { 9.5, 148.5 }, { 9.5, 256.5 } }, lamp),
             Points({ { 149, 148.5 }, { 9, 148.5 }, { 9, 256.5 } }));
    QCOMPARE(joinedPoints(breaker, { { 149, 148.5 }, { 9.5, 148.5 } }, lamp),
             Points({ { 149, 148.5 }, { 9, 148.5 } }));
    // Past the terminal: not back beside itself.
    QCOMPARE(joinedPoints(breaker, { { 149, 148.5 }, { 9.5, 148.5 }, { 9.5, 301.5 } }, lamp),
             Points({ { 149, 148.5 }, { 9, 148.5 } }));
    // The next lane is out of reach.
    QCOMPARE(joinedPoints(breaker, { { 149, 148.5 }, { 5, 148.5 }, { 5, 256.5 } }, lamp),
             Points({ { 149, 148.5 }, { 5, 148.5 }, { 5, 256.5 }, { 9, 256.5 } }));
    // Clicks in that column before the wire left it stay.
    QCOMPARE(joinedPoints(breaker,
                          { { 9.5, 148.5 },
                            { 9.5, 202.5 },
                            { 54.5, 202.5 },
                            { 54.5, 220.5 },
                            { 9.5, 220.5 } },
                          lamp),
             Points({ { 149, 148.5 },
                      { 9.5, 148.5 },
                      { 9.5, 202.5 },
                      { 54.5, 202.5 },
                      { 54.5, 220.5 },
                      { 9, 220.5 } }));
}

// Found by a random run: tidying takes away the corners just added by the terminal.
void TestHandRoute::clicksBackOverATerminal()
{
    QCOMPARE(joinedPoints(A, { { 200, 400 }, { 131, 391.5 }, { 86, 400 } }, B),
             Points({ { 41, 391.5 }, { 200, 391.5 } }));
    const HandEnd neighbour{ { 95, 130 }, Exit::Down, 144 };
    QCOMPARE(joinedPoints(A, { { 90.5, 130 }, { 95, 144 }, { 14, 130 } }, neighbour),
             Points({ { 41, 144 }, { 95, 144 } }));
}

void TestHandRoute::followsMovedTerminals()
{
    QCOMPARE(followedPoints(A, four(), B), four());
    QCOMPARE(followedPoints(A, bar(), B), bar());
    QCOMPARE(followedPoints(A59, four(), B),
             Points({ { 59, 150 }, { 100, 150 }, { 100, 300 }, { 200, 300 } }));
    const HandEnd a100{ { 100, 130 }, Exit::Down, 144 };
    QCOMPARE(followedPoints(a100, four(), B), Points({ { 100, 300 }, { 200, 300 } }));
    QCOMPARE(followedPoints(A59, { { 41, 148.5 }, { 41, 160 }, { 200, 160 } }, B),
             Points({ { 59, 148.5 }, { 59, 160 }, { 200, 160 } }));
    QCOMPARE(followedPoints(A59, { { 41, 200 } }, C), Points({ { 59, 200 }, { 41, 200 } }));
    QCOMPARE(followedPoints(A59, {}, C), Points({ { 59, 270 }, { 41, 270 } }));
}

void TestHandRoute::straightensPointsThatAreNot()
{
    QCOMPARE(followedPoints(A, { { 41, 150 }, { 90, 170 }, { 200, 300 } }, B),
             Points({ { 41, 170 }, { 90, 170 }, { 90, 300 }, { 200, 300 } }));
}

void TestHandRoute::dragsATurn()
{
    QCOMPARE(movedPoint(A, four(), B, 1, { 120, 170 }),
             Points({ { 41, 170 }, { 120, 170 }, { 120, 300 }, { 200, 300 } }));
    // Onto the next line.
    QCOMPARE(movedPoint(A, four(), B, 1, { 200, 150 }), Points({ { 41, 150 }, { 200, 150 } }));
    // A step by the terminal.
    QCOMPARE(movedPoint(A, four(), B, 0, { 60, 170 }),
             Points({ { 41, 144 },
                      { 60, 144 },
                      { 60, 170 },
                      { 100, 170 },
                      { 100, 300 },
                      { 200, 300 } }));
    QCOMPARE(movedPoint(A, four(), B, 0, { 41, 170 }),
             Points({ { 41, 170 }, { 100, 170 }, { 100, 300 }, { 200, 300 } }));
    QCOMPARE(movedPoint(A, four(), B, 3, { 180, 310 }),
             Points({ { 41, 150 },
                      { 100, 150 },
                      { 100, 310 },
                      { 180, 310 },
                      { 180, 391.5 },
                      { 200, 391.5 } }));
    // The straight point rides along.
    QCOMPARE(movedPoint(A, bar(), B, 2, { 220, 170 }),
             Points({ { 41, 170 }, { 100, 170 }, { 220, 170 }, { 220, 391.5 }, { 200, 391.5 } }));
}

void TestHandRoute::dragsAStraightPoint()
{
    QCOMPARE(movedPoint(A, bar(), B, 1, { 100, 180 }),
             Points({ { 41, 150 }, { 100, 150 }, { 100, 180 }, { 200, 180 } }));
    QCOMPARE(movedPoint(A, bar(), B, 1, { 90, 180 }),
             Points({ { 41, 180 }, { 100, 180 }, { 100, 150 }, { 200, 150 } }));
    QCOMPARE(movedPoint(A, bar(), B, 1, { 120, 150 }),
             Points({ { 41, 150 }, { 120, 150 }, { 200, 150 } }));
    QCOMPARE(movedPoint(A, bar(), B, 1, { 300, 150 }), Points({ { 41, 150 }, { 200, 150 } }));
    QCOMPARE(movedPoint(A, { { 41, 200 } }, C, 0, { 60, 210 }),
             Points({ { 41, 200 }, { 60, 200 }, { 60, 391.5 }, { 41, 391.5 } }));
}

void TestHandRoute::removesPoints()
{
    const Points flat{ { 41, 300 }, { 200, 300 } };
    QCOMPARE(withoutPoint(A, four(), B, 0), flat);
    QCOMPARE(withoutPoint(A, four(), B, 1), flat);
    const Points high{ { 41, 150 }, { 200, 150 } };
    QCOMPARE(withoutPoint(A, four(), B, 2), high);
    QCOMPARE(withoutPoint(A, four(), B, 3), high);
    QCOMPARE(withoutPoint(A, six(), B, 2),
             Points({ { 41, 150 }, { 150, 150 }, { 150, 300 }, { 200, 300 } }));
    QCOMPARE(withoutPoint(A, bar(), B, 1), high);
}

void TestHandRoute::keepsTheTurnsItNeeds()
{
    const Points two{ { 41, 150 }, { 200, 150 } };
    QVERIFY(!withoutPoint(A, two, B, 0));
    QVERIFY(!withoutPoint(A, two, B, 1));
    QVERIFY(!withoutPoint(A, bar(), B, 0));
}

void TestHandRoute::addsAPoint()
{
    QCOMPARE(withPoint(A, four(), B, { 70, 152 }, 0.5),
             Points({ { 41, 150 }, { 68, 150 }, { 100, 150 }, { 100, 300 }, { 200, 300 } }));
    QCOMPARE(withPoint(A, four(), B, { 101, 200 }, 0.5),
             Points({ { 41, 150 }, { 100, 150 }, { 100, 198 }, { 100, 300 }, { 200, 300 } }));
    QVERIFY(!withPoint(A, four(), B, { 41, 150 }, 0.5));
}

void TestHandRoute::drawsTurnsOnly()
{
    QCOMPARE(handRoute(A, bar(), B),
             Points({ { 41, 130 }, { 41, 150 }, { 200, 150 }, { 200, 400 } }));
    QCOMPARE(handRoute(A, four(), B), Points({ { 41, 130 } }) + four() + Points({ { 200, 400 } }));
    QCOMPARE(handRoute(A, {}, C), Points({ { 41, 130 }, { 41, 400 } }));
}

void TestHandRoute::snaps()
{
    QCOMPARE(snappedPoint({ 43, 151 }, {}, 0.5), QPointF(41, 153));
    QCOMPARE(snappedPoint({ 43, 151 }, { { 45, 0 } }, 0.5), QPointF(45, 153));
    QCOMPARE(snappedPoint({ 43, 151 }, { { 100, 152 } }, 0.5), QPointF(41, 152));
}

void TestHandRoute::keepsTheRulesOnRandomEdits()
{
    QRandomGenerator random(1);
    for (int sequence = 0; sequence < 5000; ++sequence) {
        const bool fromDown = random.bounded(2) == 0;
        HandEnd from = fromDown ? A : HandEnd{ { 41, 56 }, Exit::Up, 36 };
        HandEnd to{ { 4.5 * random.bounded(0, 30), 279 }, Exit::Up, 265.5 };
        Points clicks;
        for (int n = random.bounded(6); n > 0; --n)
            clicks.append(randomLanePoint(random));
        Points points = joinedPoints(from, clicks, to);
        QVERIFY2(keepsTheRules(from, points, to), qPrintable(QString::number(sequence)));
        for (int edit = 0; edit < 4; ++edit) {
            const int kind = random.bounded(3);
            if (kind == 2) {
                (random.bounded(2) == 0 ? from : to)
                        .point.setX((random.bounded(2) == 0 ? 41 : 0)
                                    + LaneWidth * random.bounded(0, 25));
                points = followedPoints(from, points, to);
            } else if (points.isEmpty()) {
                continue;
            } else if (kind == 0) {
                points = movedPoint(from, points, to, random.bounded(points.size()),
                                    randomLanePoint(random));
            } else if (const auto fewer
                       = withoutPoint(from, points, to, random.bounded(points.size()))) {
                points = *fewer;
            }
            QVERIFY2(keepsTheRules(from, points, to),
                     qPrintable(QString("%1, edit %2").arg(sequence).arg(edit)));
        }
    }
}

void TestHandRoute::earlierCornersStay()
{
    QRandomGenerator random(2);
    for (int round = 0; round < 1000; ++round) {
        Points clicks;
        for (int n = 0; n < 5; ++n)
            clicks.append(randomLanePoint(random));
        for (int k = 1; k < clicks.size(); ++k) {
            const Points shorter = joinedPoints(A, clicks.first(k));
            const Points longer = joinedPoints(A, clicks.first(k + 1));
            QVERIFY(longer.first(shorter.size()) == shorter);
        }
    }
}

void TestHandRoute::endOnTheBody_data()
{
    QTest::addColumn<QPointF>("terminal");
    QTest::addColumn<bool>("down");
    QTest::addColumn<QPointF>("next");
    QTest::addColumn<QPointF>("end");
    QTest::newRow("up to the edge") << QPointF(9, 8) << false << QPointF(9, -20) << QPointF(9, 0);
    QTest::newRow("up to a turn") << QPointF(9, 8) << false << QPointF(9, 4) << QPointF(9, 4);
    QTest::newRow("leaves the other way")
            << QPointF(9, 8) << false << QPointF(9, 50) << QPointF(9, 8);
    QTest::newRow("down to the edge")
            << QPointF(9, 82) << true << QPointF(9, 120) << QPointF(9, 90);
    QTest::newRow("down to a turn") << QPointF(9, 82) << true << QPointF(9, 86) << QPointF(9, 86);
    QTest::newRow("down, the other way")
            << QPointF(9, 82) << true << QPointF(9, 50) << QPointF(9, 82);
}

void TestHandRoute::endOnTheBody()
{
    QFETCH(QPointF, terminal);
    QFETCH(bool, down);
    QFETCH(QPointF, next);
    QFETCH(QPointF, end);
    QCOMPARE(endOnBody({ terminal, down ? Exit::Down : Exit::Up }, next, { 0, 0, 18, 90 }),
             QLineF(terminal, end));
}

QTEST_APPLESS_MAIN(TestHandRoute)
#include "tst_handroute.moc"
