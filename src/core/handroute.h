// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/wirerouter.h"

#include <QList>
#include <QPointF>
#include <QRectF>

#include <optional>

// The shape rules of hand-drawn wires: pure functions on point lists. A hand-drawn wire has only
// horizontal and vertical lines, meets its terminals vertically and never runs back over itself.

// A wire's end for the shape rules.
struct HandEnd
{
    QPointF point;
    Exit exit;
    double outside; // y of the first lane on the exit side whose wire clears the terminal's body
};
[[nodiscard]] HandEnd handEnd(const RouteEnd &end, const QList<QRectF> &obstacles);

// In all of these, points are what lies between the ends, in order: every turn, and the straight
// points the user placed. A straight point is one on a straight stretch; the first and the last
// stretch are vertical.
[[nodiscard]] QList<bool> straightPoints(const QList<QPointF> &points); // true where straight
// A wire being drawn through the clicks, without and with its second end.
[[nodiscard]] QList<QPointF> joinedPoints(const HandEnd &from, const QList<QPointF> &clicks);
[[nodiscard]] QList<QPointF> joinedPoints(const HandEnd &from, const QList<QPointF> &clicks,
                                          const HandEnd &to);
// Stored points where the terminals are now.
[[nodiscard]] QList<QPointF> followedPoints(const HandEnd &from, const QList<QPointF> &points,
                                            const HandEnd &to);
[[nodiscard]] QList<QPointF> movedPoint(const HandEnd &from, const QList<QPointF> &points,
                                        const HandEnd &to, qsizetype index, QPointF target);
// nullopt: the wire can't do without this turn
[[nodiscard]] std::optional<QList<QPointF>>
withoutPoint(const HandEnd &from, const QList<QPointF> &points, const HandEnd &to, qsizetype index);
// A straight point on the stretch nearest to at, on a lane; nullopt if there is no room for one.
[[nodiscard]] std::optional<QList<QPointF>> withPoint(const HandEnd &from,
                                                      const QList<QPointF> &points,
                                                      const HandEnd &to, QPointF at, double laneX);
// The line to draw: the ends and the turns.
[[nodiscard]] QList<QPointF> handRoute(const HandEnd &from, const QList<QPointF> &points,
                                       const HandEnd &to);
// Each coordinate level with the nearest of level within 3 units, else on the nearest lane.
[[nodiscard]] QPointF snappedPoint(QPointF p, const QList<QPointF> &level, double laneX);
