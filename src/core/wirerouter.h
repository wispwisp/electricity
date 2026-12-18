// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QPointF>
#include <QRectF>

#include <cstdint>

// Wires run on lanes this far apart.
inline constexpr double LaneWidth = 4.5;
// From the middle of a 10 mm² wire to its painted edge.
inline constexpr double WireHalfWidth = 1.8;

enum class Exit : std::uint8_t { Up, Down };

struct RouteEnd
{
    QPointF point; // the terminal
    Exit exit;     // the side the wire leaves its own obstacle from
    friend bool operator==(const RouteEnd &, const RouteEnd &) = default;
};

struct RouteRequest
{
    RouteEnd from;
    RouteEnd to;
    friend bool operator==(const RouteRequest &, const RouteRequest &) = default;
};

// One polyline per request, in request order. Each starts at from.point, ends at to.point and
// has only horizontal and vertical segments. The routes don't depend on the order of the
// requests or on which end a request starts from. Routes are point lists, not QPolygonF: that is
// a Gui type, and panelcore links only Qt Core (ADR 0006).
[[nodiscard]] QList<QList<QPointF>> routeWires(const QList<QRectF> &obstacles,
                                               const QList<RouteRequest> &requests);
