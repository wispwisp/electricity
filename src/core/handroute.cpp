// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/handroute.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr double SnapReach = 3; // a point this close to level with another is put level with it

enum Axis : std::uint8_t { X, Y };

Axis other(Axis axis)
{
    return axis == X ? Y : X;
}

double coordinate(QPointF p, Axis axis)
{
    return axis == X ? p.x() : p.y();
}

void setCoordinate(QPointF &p, Axis axis, double value)
{
    if (axis == X)
        p.setX(value);
    else
        p.setY(value);
}

// A point of a wire in the middle of an edit. A straight point is only kept if keep is set.
struct Vertex
{
    QPointF point;
    bool keep;
};
using Vertices = QList<Vertex>;

Vertices vertices(const QList<QPointF> &points)
{
    const QList<bool> straight = straightPoints(points);
    Vertices result;
    for (qsizetype i = 0; i < points.size(); ++i)
        result.append({ points[i], straight[i] });
    return result;
}

QList<QPointF> pointsOf(const Vertices &list)
{
    QList<QPointF> result;
    for (const Vertex &vertex : list)
        result.append(vertex.point);
    return result;
}

// Drops the first point that doesn't belong: one on a terminal, a repeated one, one where the
// line runs back over itself, or a straight one that isn't kept. line has the ends at both ends.
bool dropOne(Vertices &line)
{
    const qsizetype last = line.size() - 1;
    for (qsizetype i = 1; i < last; ++i) {
        const Vertex b = line[i];
        const QPointF a = line[i - 1].point;
        const QPointF c = line[i + 1].point;
        const bool onTerminal = (b.point == a && i == 1) || (b.point == c && i + 1 == last);
        if (onTerminal) {
            line.remove(i);
            return true;
        }
        if (b.point == a || b.point == c) {
            Vertex &twin = b.point == a ? line[i - 1] : line[i + 1];
            twin.keep = twin.keep || b.keep;
            line.remove(i);
            return true;
        }
        const bool collinear = (a.x() == b.point.x() && b.point.x() == c.x())
                || (a.y() == b.point.y() && b.point.y() == c.y());
        const bool runsBack = QPointF::dotProduct(b.point - a, c - b.point) < 0;
        if (collinear && (runsBack || !b.keep)) {
            line.remove(i);
            return true;
        }
    }
    return false;
}

Vertices tidied(const HandEnd &from, const Vertices &middle, const HandEnd &to)
{
    Vertices line = Vertices{ { from.point, true } } + middle + Vertices{ { to.point, true } };
    while (dropOne(line)) { }
    return line.sliced(1, line.size() - 2);
}

// The points after an edit: tidied, and where the line would enter a terminal sideways, taken
// round by the lane outside it.
QList<QPointF> settled(const HandEnd &from, const Vertices &middle, const HandEnd &to)
{
    Vertices result = tidied(from, middle, to);
    // Where the line doubles back over a terminal, tidying takes the corners added there away
    // again, and some of the line's own points with them, so it ends after a few rounds. The limit
    // is for two terminals each level with the lane outside the other: that would never end.
    for (qsizetype i = 0; i <= middle.size(); ++i) {
        const qsizetype size = result.size();
        const QPointF afterFrom = result.isEmpty() ? to.point : result.first().point;
        if (afterFrom.x() != from.point.x()) {
            result = Vertices{ { { from.point.x(), from.outside }, false },
                               { { afterFrom.x(), from.outside }, false } }
                    + result;
        }
        const QPointF beforeTo = result.isEmpty() ? from.point : result.last().point;
        if (beforeTo.x() != to.point.x()) {
            result += { { { beforeTo.x(), to.outside }, false },
                        { { to.point.x(), to.outside }, false } };
        }
        if (result.size() == size)
            break;
        result = tidied(from, result, to);
    }
    return pointsOf(result);
}

// The two turns of a wire that is finished without any point.
QList<QPointF> defaultPoints(const HandEnd &from, const HandEnd &to)
{
    if (from.point.x() == to.point.x())
        return {};
    double y = from.outside;
    if (from.exit == to.exit) {
        y = from.exit == Exit::Up ? std::min(from.outside, to.outside)
                                  : std::max(from.outside, to.outside);
    } else {
        const HandEnd &down = from.exit == Exit::Down ? from : to;
        const HandEnd &up = from.exit == Exit::Down ? to : from;
        if (down.outside <= up.outside)
            y = std::round((down.outside + up.outside) / 2 / LaneWidth) * LaneWidth;
    }
    // The second turn is on its terminal if that is level with the lane outside the first one's.
    return settled(from, { { { from.point.x(), y }, false }, { { to.point.x(), y }, false } }, to);
}

// The clicks with the corners between them. Each click only adds to what is there.
Vertices joinClicks(const HandEnd &from, const QList<QPointF> &clicks)
{
    Vertices result;
    QPointF current = from.point;
    bool horizontal = false; // the direction the line goes in
    int heading = 0;         // the sign it goes in along that direction, 0 before the first turn
    for (const QPointF &click : clicks) {
        if (result.isEmpty() && click.y() == from.point.y() && click.x() != from.point.x()) {
            // Level with the terminal: go round by the lane outside.
            result += { { { from.point.x(), from.outside }, false },
                        { { click.x(), from.outside }, false } };
            current = { click.x(), from.outside };
            horizontal = true;
            heading = click.x() > from.point.x() ? 1 : -1;
        }
        if (click.x() != current.x() && click.y() != current.y()) {
            const double along = horizontal ? click.x() - current.x() : click.y() - current.y();
            // Going on would be going back: turn the other way.
            const bool goHorizontal
                    = (heading == 0 || along * heading > 0) ? horizontal : !horizontal;
            current = goHorizontal ? QPointF(click.x(), current.y())
                                   : QPointF(current.x(), click.y());
            result.append({ current, false });
        }
        if (click.x() == current.x() && click.y() != current.y()) {
            horizontal = false;
            heading = click.y() > current.y() ? 1 : -1;
        } else if (click.y() == current.y() && click.x() != current.x()) {
            horizontal = true;
            heading = click.x() > current.x() ? 1 : -1;
        }
        result.append({ click, true });
        current = click;
    }
    return result;
}

// A drag: the points as they are, and the corners it adds next to the terminals.
struct Drag
{
    QList<QPointF> original;
    QList<bool> straight;
    HandEnd from;
    HandEnd to;
    Vertices moved;
    Vertices before;
    Vertices after;

    // Gives the points beyond index on its line, up to and with the next turn, the value. If the
    // line goes on to a terminal, which can't slide, a step of two turns is added by it.
    void shift(qsizetype index, Axis shared, int step, double value)
    {
        const double line = coordinate(original[index], shared);
        qsizetype j = index + step;
        for (; j >= 0 && j < original.size() && coordinate(original[j], shared) == line;
             j += step) {
            setCoordinate(moved[j].point, shared, value);
            if (!straight[j])
                return;
        }
        const HandEnd &end = step < 0 ? from : to;
        if (value == coordinate(end.point, shared))
            return;
        const Vertex stub{ { end.point.x(), end.outside }, false };
        const Vertex turn{ { value, end.outside }, false };
        if (step < 0)
            before += { stub, turn };
        else
            after += { turn, stub };
    }
};

double distanceToLine(QPointF p, QPointF a, QPointF b)
{
    const QRectF box = QRectF(a, b).normalized();
    return std::hypot(std::max({ box.left() - p.x(), 0.0, p.x() - box.right() }),
                      std::max({ box.top() - p.y(), 0.0, p.y() - box.bottom() }));
}

double nearestLane(double value, double origin)
{
    return origin + LaneWidth * std::round((value - origin) / LaneWidth);
}

} // namespace

HandEnd handEnd(const RouteEnd &end, const QList<QRectF> &obstacles)
{
    const bool down = end.exit == Exit::Down;
    // The wire has to clear the body the terminal stands in.
    std::optional<double> edge;
    for (const QRectF &obstacle : obstacles) {
        if (!obstacle.contains(end.point))
            continue;
        const double candidate
                = down ? obstacle.bottom() + WireHalfWidth : obstacle.top() - WireHalfWidth;
        edge = !edge ? candidate : down ? std::max(*edge, candidate) : std::min(*edge, candidate);
    }
    double outside = 0;
    if (edge)
        outside = LaneWidth * (down ? std::ceil(*edge / LaneWidth) : std::floor(*edge / LaneWidth));
    else
        outside = LaneWidth
                * (down ? std::floor(end.point.y() / LaneWidth) + 1
                        : std::ceil(end.point.y() / LaneWidth) - 1);
    return { end.point, end.exit, outside };
}

QLineF endOnBody(const RouteEnd &end, QPointF next, const QRectF &body)
{
    QPointF last = end.point;
    if (end.exit == Exit::Down)
        last.setY(std::max(last.y(), std::min(next.y(), body.bottom())));
    else
        last.setY(std::min(last.y(), std::max(next.y(), body.top())));
    return { end.point, last };
}

QList<bool> straightPoints(const QList<QPointF> &points)
{
    QList<bool> result;
    for (qsizetype i = 0; i < points.size(); ++i) {
        const bool verticalBefore = i == 0 || points[i - 1].x() == points[i].x();
        const bool verticalAfter = i + 1 == points.size() || points[i + 1].x() == points[i].x();
        result.append(verticalBefore == verticalAfter);
    }
    return result;
}

QList<QPointF> joinedPoints(const HandEnd &from, const QList<QPointF> &clicks)
{
    return pointsOf(joinClicks(from, clicks));
}

QList<QPointF> joinedPoints(const HandEnd &from, const QList<QPointF> &clicks, const HandEnd &to)
{
    if (clicks.isEmpty())
        return defaultPoints(from, to);
    // The second end wasn't known at the last clicks: they snap level with it now.
    QList<QPointF> levelled = clicks;
    const double column = clicks.last().x();
    if (std::abs(column - to.point.x()) <= SnapReach) {
        for (qsizetype i = clicks.size() - 1; i >= 0 && clicks[i].x() == column; --i)
            levelled[i].setX(to.point.x());
    }
    Vertices result = joinClicks(from, levelled);
    const QPointF last = result.last().point;
    if (last.x() != to.point.x())
        result.append({ { to.point.x(), last.y() }, false });
    return settled(from, result, to);
}

QList<QPointF> followedPoints(const HandEnd &from, const QList<QPointF> &points, const HandEnd &to)
{
    if (points.isEmpty())
        return defaultPoints(from, to);
    Vertices result = vertices(points);
    const qsizetype count = result.size();
    // The points in the first point's column take the first terminal's, those in the last
    // point's column the second's.
    qsizetype firstEnd = 0;
    while (firstEnd < count && points[firstEnd].x() == points.first().x())
        ++firstEnd;
    qsizetype lastStart = count;
    while (lastStart > 0 && points[lastStart - 1].x() == points.last().x())
        --lastStart;
    if (firstEnd == count) {
        // One column holds them all.
        const double y = points.first().y();
        for (Vertex &vertex : result)
            vertex.point.setX(from.point.x() == to.point.x() ? from.point.x() : to.point.x());
        if (from.point.x() != to.point.x())
            result.prepend({ { from.point.x(), y }, false });
    } else {
        for (qsizetype i = 0; i < firstEnd; ++i)
            result[i].point.setX(from.point.x());
        for (qsizetype i = lastStart; i < count; ++i)
            result[i].point.setX(to.point.x());
    }
    // Whatever is still not right-angled gets a corner.
    Vertices squared;
    QPointF current = from.point;
    for (const Vertex &vertex : std::as_const(result)) {
        if (vertex.point.x() != current.x() && vertex.point.y() != current.y())
            squared.append({ { current.x(), vertex.point.y() }, false });
        squared.append(vertex);
        current = vertex.point;
    }
    if (current.x() != to.point.x())
        squared.append({ { to.point.x(), current.y() }, false });
    return settled(from, squared, to);
}

QList<QPointF> movedPoint(const HandEnd &from, const QList<QPointF> &points, const HandEnd &to,
                          qsizetype index, QPointF target)
{
    Q_ASSERT(index >= 0 && index < points.size());
    Drag drag{ points, straightPoints(points), from, to, vertices(points), {}, {} };
    // The coordinate shared along the line that leads to the point.
    const Axis inShared = index == 0 || points[index - 1].x() == points[index].x() ? X : Y;
    if (!drag.straight[index]) {
        const Axis outShared = other(inShared);
        drag.shift(index, inShared, -1, coordinate(target, inShared));
        drag.shift(index, outShared, 1, coordinate(target, outShared));
        drag.moved[index].point = target;
        return settled(from, drag.before + drag.moved + drag.after, to);
    }

    const Axis across = inShared;
    const Axis along = other(inShared);
    const QList<QPointF> line = QList<QPointF>{ from.point } + points + QList<QPointF>{ to.point };
    const double previous = coordinate(line[index], along);
    const double next = coordinate(line[index + 2], along);
    if (coordinate(target, across) == coordinate(points[index], across)) {
        // Along the line it only slides, between its neighbours.
        const auto [low, high] = std::minmax(previous, next);
        setCoordinate(drag.moved[index].point, along,
                      std::clamp(coordinate(target, along), low, high));
        return settled(from, drag.moved, to);
    }
    // Off the line: the wire steps aside where the point was, and the part on the side of the
    // drag moves.
    const int direction = next > previous ? 1 : -1;
    const int side = (coordinate(target, along) - coordinate(points[index], along)) * direction >= 0
            ? 1
            : -1;
    drag.shift(index, inShared, side, coordinate(target, across));
    const Vertex corner{ points[index], false };
    Vertex shifted = corner;
    setCoordinate(shifted.point, across, coordinate(target, across));
    const Vertices step = side > 0 ? Vertices{ corner, shifted } : Vertices{ shifted, corner };
    return settled(from,
                   drag.before + drag.moved.first(index) + step + drag.moved.sliced(index + 1)
                           + drag.after,
                   to);
}

std::optional<QList<QPointF>> withoutPoint(const HandEnd &from, const QList<QPointF> &points,
                                           const HandEnd &to, qsizetype index)
{
    Q_ASSERT(index >= 0 && index < points.size());
    const QList<bool> straight = straightPoints(points);
    if (straight[index]) {
        QList<QPointF> result = points;
        result.remove(index);
        return result;
    }
    QList<qsizetype> turns;
    for (qsizetype i = 0; i < points.size(); ++i) {
        if (!straight[i])
            turns.append(i);
    }
    if (turns.size() <= 2)
        return std::nullopt;
    // The turn next to a terminal goes with the same two turns as the one after it.
    const qsizetype k = std::clamp<qsizetype>(turns.indexOf(index), 1, turns.size() - 2);
    const qsizetype a = turns[k - 1];
    const qsizetype b = turns[k];
    const qsizetype c = turns[k + 1];
    // The corner on the other side of the one that goes.
    const QPointF corner = points[b] == QPointF(points[c].x(), points[a].y())
            ? QPointF(points[a].x(), points[c].y())
            : QPointF(points[c].x(), points[a].y());
    Vertices result = vertices(points).first(a + 1);
    result.append({ corner, false });
    result += vertices(points).sliced(c);
    return settled(from, result, to);
}

std::optional<QList<QPointF>> withPoint(const HandEnd &from, const QList<QPointF> &points,
                                        const HandEnd &to, QPointF at, double laneX)
{
    const QList<QPointF> line = QList<QPointF>{ from.point } + points + QList<QPointF>{ to.point };
    qsizetype nearest = 0;
    double best = std::numeric_limits<double>::max();
    for (qsizetype i = 0; i + 1 < line.size(); ++i) {
        const double distance = distanceToLine(at, line[i], line[i + 1]);
        if (distance <= best) {
            best = distance;
            nearest = i;
        }
    }
    const QPointF start = line[nearest];
    const QPointF end = line[nearest + 1];
    const Axis along = start.x() == end.x() ? Y : X;
    QPointF added = start;
    setCoordinate(added, along, nearestLane(coordinate(at, along), along == X ? laneX : 0));
    const double low = std::min(coordinate(start, along), coordinate(end, along));
    const double high = std::max(coordinate(start, along), coordinate(end, along));
    if (coordinate(added, along) <= low || coordinate(added, along) >= high)
        return std::nullopt;
    QList<QPointF> result = points;
    result.insert(nearest, added);
    return result;
}

QList<QPointF> handRoute(const HandEnd &from, const QList<QPointF> &points, const HandEnd &to)
{
    const QList<bool> straight = straightPoints(points);
    QList<QPointF> route{ from.point };
    for (qsizetype i = 0; i < points.size(); ++i) {
        if (!straight[i])
            route.append(points[i]);
    }
    route.append(to.point);
    return route;
}

QPointF snappedPoint(QPointF p, const QList<QPointF> &level, double laneX)
{
    QPointF result = p;
    for (const Axis axis : { X, Y }) {
        std::optional<double> nearest;
        for (const QPointF &levelPoint : level) {
            const double distance = std::abs(coordinate(levelPoint, axis) - coordinate(p, axis));
            if (distance <= SnapReach
                && (!nearest || distance < std::abs(*nearest - coordinate(p, axis))))
                nearest = coordinate(levelPoint, axis);
        }
        setCoordinate(result, axis,
                      nearest ? *nearest : nearestLane(coordinate(p, axis), axis == X ? laneX : 0));
    }
    return result;
}
