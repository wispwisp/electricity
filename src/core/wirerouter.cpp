// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/wirerouter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <numeric>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace {

constexpr double Pitch = LaneWidth; // grid spacing, so neighbouring wires run 4.5 apart
constexpr double Clearance = 1.0;   // kept free around every obstacle
constexpr double HalfWidth = WireHalfWidth;
constexpr int MinPadding = 10; // pitches of free room around everything, at least
constexpr int MaxPadding = 30; // and at most

// What a wire pays besides its length. Like all route costs, in whole pitches.
constexpr int BendCost = 3;
constexpr int CrossingCost = 6;    // straight across a node another wire runs along
constexpr int AdjacentCost = 1;    // a step beside another wire's parallel lane
constexpr int NearBodyCost = 8;    // a step so close to an obstacle that a wire is drawn over it
constexpr int SharedLaneCost = 40; // the most sharing a node with another wire costs
constexpr int MaxRounds = 8;

enum Axis : std::uint8_t { Horizontal, Vertical };

struct Node
{
    bool blocked = false;
    bool nearBody = false; // closer than HalfWidth to an obstacle
    int horizontal = 0;    // how many wires run along each axis here
    int vertical = 0;
    int history = 0; // how many rounds found it contested
    int toll = 0;    // extra cost this round, for every wire

    [[nodiscard]] bool used() const { return horizontal + vertical > 0; }
    [[nodiscard]] bool contested() const { return horizontal >= 2 || vertical >= 2; }
};

// Grid nodes are numbered row by row from 0; node n is column n % columns, row n / columns.
struct Grid
{
    double x0 = 0;
    int firstColumn = 0; // grid line index of column 0: x = x0 + (firstColumn + column) * Pitch
    int firstRow = 0;    // grid line index of row 0: y = (firstRow + row) * Pitch
    int columns = 0;
    int rows = 0;
    std::vector<Node> nodes;

    [[nodiscard]] int nodeCount() const { return columns * rows; }
    [[nodiscard]] bool contains(int column, int row) const
    {
        return column >= 0 && column < columns && row >= 0 && row < rows;
    }
    [[nodiscard]] int node(int column, int row) const { return row * columns + column; }
    // The nearest column and row may lie off the grid.
    [[nodiscard]] int nearestColumn(double x) const
    {
        return int(std::lround((x - x0) / Pitch)) - firstColumn;
    }
    [[nodiscard]] int nearestRow(double y) const { return int(std::lround(y / Pitch)) - firstRow; }
    [[nodiscard]] QPointF point(int node) const
    {
        const int column = node % columns;
        const int row = node / columns;
        return { x0 + (firstColumn + column) * Pitch, (firstRow + row) * Pitch };
    }
    [[nodiscard]] Axis axisBetween(int a, int b) const
    {
        return a / columns == b / columns ? Horizontal : Vertical;
    }
};

// Whether a request starts from its larger end (x, then y). Every wire is routed from its smaller
// one.
bool flipped(const RouteRequest &r)
{
    return std::pair(r.to.point.x(), r.to.point.y())
            < std::pair(r.from.point.x(), r.from.point.y());
}

// Each request is routed from its smaller end, and the requests in order of length, so neither the
// input order nor a wire's direction changes the routes. Returns the indexes of the requests in
// that order, and the requests themselves, turned round where needed.
std::pair<std::vector<int>, QList<RouteRequest>> canonicalOrder(const QList<RouteRequest> &requests)
{
    const auto key = [](const RouteRequest &r) {
        return std::make_tuple(std::abs(r.to.point.x() - r.from.point.x())
                                       + std::abs(r.to.point.y() - r.from.point.y()),
                               r.from.point.x(), r.from.point.y(), r.to.point.x(), r.to.point.y());
    };
    QList<RouteRequest> normalised;
    for (const RouteRequest &request : requests)
        normalised << (flipped(request) ? RouteRequest{ request.to, request.from } : request);
    std::vector<int> order(requests.size());
    std::iota(order.begin(), order.end(), 0);
    std::ranges::stable_sort(order, {}, [&](int i) { return key(normalised[i]); });
    QList<RouteRequest> ordered;
    for (int i : order)
        ordered << normalised[i];
    return { order, ordered };
}

bool strictlyInside(const QRectF &rect, QPointF p)
{
    return rect.left() < p.x() && p.x() < rect.right() && rect.top() < p.y()
            && p.y() < rect.bottom();
}

Grid makeGrid(const QList<QRectF> &obstacles, const QList<RouteRequest> &requests)
{
    const QPointF first = requests.first().from.point;
    QRectF bounds(first, first);
    const auto include = [&](QPointF p) {
        bounds.setLeft(std::min(bounds.left(), p.x()));
        bounds.setRight(std::max(bounds.right(), p.x()));
        bounds.setTop(std::min(bounds.top(), p.y()));
        bounds.setBottom(std::max(bounds.bottom(), p.y()));
    };
    for (const QRectF &obstacle : obstacles) {
        include(obstacle.topLeft());
        include(obstacle.bottomRight());
    }
    for (const RouteRequest &request : requests) {
        include(request.from.point);
        include(request.to.point);
    }
    // Room for every wire to run round the outside with a free lane beside it, up to MaxPadding: a
    // wider border changes no route on full panels, but a search that finds no free way floods all
    // of it.
    const double padding = std::clamp(2 * int(requests.size()) + 2, MinPadding, MaxPadding) * Pitch;
    bounds.adjust(-padding, -padding, padding, padding);

    Grid grid;
    grid.x0 = std::fmod(first.x(), Pitch);
    grid.firstColumn = int(std::ceil((bounds.left() - grid.x0) / Pitch));
    grid.firstRow = int(std::ceil(bounds.top() / Pitch));
    grid.columns = int(std::floor((bounds.right() - grid.x0) / Pitch)) - grid.firstColumn + 1;
    grid.rows = int(std::floor(bounds.bottom() / Pitch)) - grid.firstRow + 1;
    grid.nodes.assign(grid.nodeCount(), {});
    // The edge is blocked, so a search never has to check that a neighbour is on the grid.
    for (int column = 0; column < grid.columns; ++column) {
        grid.nodes[grid.node(column, 0)].blocked = true;
        grid.nodes[grid.node(column, grid.rows - 1)].blocked = true;
    }
    for (int row = 0; row < grid.rows; ++row) {
        grid.nodes[grid.node(0, row)].blocked = true;
        grid.nodes[grid.node(grid.columns - 1, row)].blocked = true;
    }
    for (const QRectF &obstacle : obstacles) {
        const QRectF grown = obstacle.adjusted(-Clearance, -Clearance, Clearance, Clearance);
        const QRectF near = obstacle.adjusted(-HalfWidth, -HalfWidth, HalfWidth, HalfWidth);
        // The nodes the rect may cover, one more on each side; strictlyInside decides.
        const int left
                = std::max(0, int(std::floor((near.left() - grid.x0) / Pitch)) - grid.firstColumn);
        const int right
                = std::min(grid.columns - 1,
                           int(std::ceil((near.right() - grid.x0) / Pitch)) - grid.firstColumn);
        const int top = std::max(0, int(std::floor(near.top() / Pitch)) - grid.firstRow);
        const int bottom
                = std::min(grid.rows - 1, int(std::ceil(near.bottom() / Pitch)) - grid.firstRow);
        for (int row = top; row <= bottom; ++row) {
            for (int column = left; column <= right; ++column) {
                const int node = grid.node(column, row);
                if (strictlyInside(grown, grid.point(node)))
                    grid.nodes[node].blocked = true;
                if (strictlyInside(near, grid.point(node)))
                    grid.nodes[node].nearBody = true;
            }
        }
    }
    return grid;
}

// On the grid line nearest to the terminal, the first free node from it in its exit direction.
std::optional<int> endNode(const Grid &grid, const RouteEnd &end)
{
    const int column = grid.nearestColumn(end.point.x());
    const double row = end.point.y() / Pitch - grid.firstRow;
    const bool up = end.exit == Exit::Up;
    for (int r = int(up ? std::floor(row) : std::ceil(row)); grid.contains(column, r);
         r += up ? -1 : 1) {
        if (!grid.nodes[grid.node(column, r)].blocked)
            return grid.node(column, r);
    }
    return std::nullopt;
}

// Where a wire starts and ends on the grid. Wires on one terminal share its stub until it is clear
// of the terminal's own body: the end node and, if that is near the body, the next one out. There a
// wire pays only for length and bends.
struct Ends
{
    int start;
    int goal;
    int pastStart;
    int pastGoal;

    [[nodiscard]] bool contain(int node) const
    {
        return node == start || node == goal || node == pastStart || node == pastGoal;
    }
};

std::optional<Ends> wireEnds(const Grid &grid, const RouteRequest &request)
{
    const std::optional<int> start = endNode(grid, request.from);
    const std::optional<int> goal = endNode(grid, request.to);
    if (!start || !goal)
        return std::nullopt;
    const auto past = [&](int node, Exit exit) {
        return grid.nodes[node].nearBody ? node + (exit == Exit::Up ? -1 : 1) * grid.columns : node;
    };
    return Ends{ *start, *goal, past(*start, request.from.exit), past(*goal, request.to.exit) };
}

// The buffers of a search, allocated once for all searches on a grid.
struct Search
{
    struct State
    {
        int cost;
        int parent;
        std::uint32_t stamp = 0; // cost and parent belong to the search with this stamp
        std::uint32_t done = 0;  // the last search that expanded the state
    };

    std::vector<State> states;
    // Reached states by cost plus the least that is left to pay. Costs are small whole numbers, so
    // a list for each is faster than a heap; equal ones are expanded in the order they were
    // reached.
    std::vector<std::vector<int>> open;
    std::uint32_t stamp = 0;
};

// A* over (node, axis of arrival) states, numbered node * 2 + axis. Returns the nodes from start
// to goal, or an empty list if the goal can't be reached. The grid's usage is the other wires';
// share is what running along or bending on one of their nodes costs on top of its history.
std::vector<int> findPath(const Grid &grid, Search &search, const Ends &ends, int share)
{
    struct Step
    {
        int dColumn;
        int dRow;
        Axis axis;
    };
    static constexpr std::array<Step, 4> Steps{
        { { 1, 0, Horizontal }, { -1, 0, Horizontal }, { 0, 1, Vertical }, { 0, -1, Vertical } }
    };
    const int goalColumn = ends.goal % grid.columns;
    const int goalRow = ends.goal / grid.columns;

    const std::uint32_t stamp = ++search.stamp;
    std::vector<Search::State> &states = search.states;
    for (std::vector<int> &reached : search.open)
        reached.clear();
    const auto reach = [&](int state, int column, int row, int from, int cost) {
        states[state].cost = cost;
        states[state].parent = from;
        states[state].stamp = stamp;
        // At least this much is left: the distance, and a bend unless the goal is straight ahead.
        const bool aligned = state % 2 == Vertical ? column == goalColumn : row == goalRow;
        const std::size_t least = cost + std::abs(column - goalColumn) + std::abs(row - goalRow)
                + (aligned ? 0 : BendCost);
        if (least >= search.open.size())
            search.open.resize(least + 1);
        search.open[least].push_back(state);
    };

    reach(ends.start * 2 + Vertical, ends.start % grid.columns, ends.start / grid.columns, -1, 0);
    std::size_t total = 0; // the list being expanded, and how far; both it and open still grow
    std::size_t expanded = 0;
    while (total < search.open.size()) {
        if (expanded == search.open[total].size()) {
            ++total;
            expanded = 0;
            continue;
        }
        const int state = search.open[total][expanded++];
        if (states[state].done == stamp)
            continue;
        states[state].done = stamp;
        const int node = state / 2;
        const auto axis = Axis(state % 2);
        if (node == ends.goal) {
            std::vector<int> path;
            for (int s = state; s != -1; s = states[s].parent)
                path.push_back(s / 2);
            std::ranges::reverse(path);
            return path;
        }
        const int column = node % grid.columns;
        const int row = node / grid.columns;
        const Node &here = grid.nodes[node];
        // What bending here costs; the wire's own ends are free to share.
        const int bend = BendCost + (here.used() && !ends.contain(node) ? share + here.history : 0);
        for (const Step &step : Steps) {
            const int next = node + step.dRow * grid.columns + step.dColumn;
            Search::State &reached = states[next * 2 + step.axis];
            int cost = states[state].cost + 1 + (step.axis == axis ? 0 : bend);
            // Most neighbours were reached cheaper already; the node can only add to the cost.
            if (reached.stamp == stamp && cost >= reached.cost)
                continue;
            const Node &there = grid.nodes[next];
            if (there.blocked)
                continue;
            if (!ends.contain(next)) {
                cost += there.toll + (there.nearBody ? NearBodyCost : 0);
                const bool sideways = step.axis == Horizontal;
                const int along = sideways ? there.horizontal : there.vertical;
                if (along > 0)
                    cost += share + there.history;
                else if (there.used())
                    cost += CrossingCost;
                // The blocked edge of the grid keeps both neighbours on it.
                const Node &before = grid.nodes[sideways ? next - grid.columns : next - 1];
                const Node &after = grid.nodes[sideways ? next + grid.columns : next + 1];
                if (sideways ? before.horizontal + after.horizontal > 0
                             : before.vertical + after.vertical > 0)
                    cost += AdjacentCost;
            }
            if (reached.stamp != stamp || cost < reached.cost)
                reach(next * 2 + step.axis, column + step.dColumn, row + step.dRow, state, cost);
        }
    }
    return {};
}

// Adds a wire's usage (delta 1) or takes it away (delta -1). The stubs to the terminals run
// vertically through both end nodes.
void addUsage(Grid &grid, const std::vector<int> &path, int delta)
{
    for (std::size_t i = 0; i < path.size(); ++i) {
        const Axis in = i == 0 ? Vertical : grid.axisBetween(path[i - 1], path[i]);
        const Axis out = i + 1 == path.size() ? Vertical : grid.axisBetween(path[i], path[i + 1]);
        Node &node = grid.nodes[path[i]];
        if (in == Horizontal || out == Horizontal)
            node.horizontal += delta;
        if (in == Vertical || out == Vertical)
            node.vertical += delta;
    }
}

bool collinear(QPointF a, QPointF b, QPointF c)
{
    return (a.x() == b.x() && b.x() == c.x()) || (a.y() == b.y() && b.y() == c.y());
}

// Drops repeated points and merges collinear runs into single segments. Exact comparisons keep
// every segment exactly horizontal or vertical.
QList<QPointF> simplified(const QList<QPointF> &points)
{
    QList<QPointF> result;
    for (const QPointF &p : points) {
        if (result.size() >= 2 && collinear(result[result.size() - 2], result.last(), p))
            result.removeLast();
        if (result.isEmpty() || result.last().x() != p.x() || result.last().y() != p.y())
            result << p;
    }
    return result;
}

// Where a terminal stands beside its grid column, the vertical run from it is drawn at the
// terminal's own x: a jog between the two would lie on another wire that leaves the terminal
// sideways. A run moved no further than Clearance still misses every obstacle.
// Column is the run's own one: where both ends move the same run, the first move doesn't count.
template<typename Iterator>
void alignRun(Iterator begin, Iterator end, double column, double x)
{
    if (std::abs(x - column) > Clearance)
        return;
    const double run = begin->x();
    for (Iterator p = begin; p != end && p->x() == run; ++p)
        p->setX(x);
}

QList<QPointF> polyline(const Grid &grid, const RouteRequest &request, const std::vector<int> &path)
{
    QList<QPointF> nodes;
    for (int node : path)
        nodes << grid.point(node);
    const double firstColumn = nodes.first().x();
    const double lastColumn = nodes.last().x();
    alignRun(nodes.begin(), nodes.end(), firstColumn, request.from.point.x());
    alignRun(nodes.rbegin(), nodes.rend(), lastColumn, request.to.point.x());
    QList<QPointF> points{ request.from.point, QPointF(request.from.point.x(), nodes.first().y()) };
    points << nodes << QPointF(request.to.point.x(), nodes.last().y()) << request.to.point;
    return points;
}

// The nodes of a finished route, from start to goal. Next to a terminal it may be drawn up to
// Clearance beside its column, so each corner is read as the nearest node. Empty for the boxed-in
// fallback, which doesn't run through free nodes.
std::vector<int> nodesAlong(const Grid &grid, const Ends &ends, const QList<QPointF> &route)
{
    std::vector<int> corners;
    for (qsizetype i = 1; i + 1 < route.size(); ++i)
        corners.push_back(
                grid.node(grid.nearestColumn(route[i].x()), grid.nearestRow(route[i].y())));
    corners.push_back(ends.goal);
    std::vector<int> path{ ends.start };
    for (int corner : corners) {
        const bool sideways = grid.axisBetween(path.back(), corner) == Horizontal;
        if (!sideways && path.back() % grid.columns != corner % grid.columns)
            return {};
        const int step = (corner < path.back() ? -1 : 1) * (sideways ? 1 : grid.columns);
        while (path.back() != corner) {
            path.push_back(path.back() + step);
            if (grid.nodes[path.back()].blocked)
                return {};
        }
    }
    return path;
}

// Adds the usage of a wire drawn by hand, on every lane so near that the painted wires would
// overlap. Its lines may lie between lanes and run far outside the grid. Each counts from the node
// nearest to its one end to the node nearest to the other: terminals stand half a unit beside some
// lanes, and that is not enough to run along the next step.
void addDrawnUsage(Grid &grid, const QList<QPointF> &route)
{
    for (qsizetype i = 1; i < route.size(); ++i) {
        const auto [left, right] = std::minmax({ route[i - 1].x(), route[i].x() });
        const auto [top, bottom] = std::minmax({ route[i - 1].y(), route[i].y() });
        const bool vertical = left == right;
        // One more lane on each side of the line; the distance decides.
        const int columnsBeside = vertical ? 1 : 0;
        const int rowsBeside = vertical ? 0 : 1;
        const int firstRow = std::max(0, grid.nearestRow(top) - rowsBeside);
        const int lastRow = std::min(grid.rows - 1, grid.nearestRow(bottom) + rowsBeside);
        const int firstColumn = std::max(0, grid.nearestColumn(left) - columnsBeside);
        const int lastColumn
                = std::min(grid.columns - 1, grid.nearestColumn(right) + columnsBeside);
        for (int row = firstRow; row <= lastRow; ++row) {
            for (int column = firstColumn; column <= lastColumn; ++column) {
                const int node = grid.node(column, row);
                const QPointF p = grid.point(node);
                const double distance = std::abs(vertical ? p.x() - left : p.y() - top);
                if (distance < 2 * HalfWidth)
                    ++(vertical ? grid.nodes[node].vertical : grid.nodes[node].horizontal);
            }
        }
    }
}

// Whether a path runs along a used lane, other than on the wire's stubs.
bool runsAlongUsage(const Grid &grid, const Ends &ends, const std::vector<int> &path)
{
    for (std::size_t i = 1; i < path.size(); ++i) {
        const Node &a = grid.nodes[path[i - 1]];
        const Node &b = grid.nodes[path[i]];
        const bool along = grid.axisBetween(path[i - 1], path[i]) == Horizontal
                ? a.horizontal > 0 && b.horizontal > 0
                : a.vertical > 0 && b.vertical > 0;
        if (along && !(ends.contain(path[i - 1]) && ends.contain(path[i])))
            return true;
    }
    return false;
}

} // namespace

QList<QList<QPointF>> routeWires(const QList<QRectF> &obstacles,
                                 const QList<RouteRequest> &requests)
{
    QList<QList<QPointF>> routes(requests.size());
    if (requests.isEmpty())
        return routes;

    const auto [order, ordered] = canonicalOrder(requests);
    Grid grid = makeGrid(obstacles, ordered);
    struct Wire
    {
        std::optional<Ends> ends;
        std::vector<int> path; // empty for the boxed-in fallback, which takes no usage
    };
    std::vector<Wire> wires; // in canonical order
    for (const RouteRequest &request : ordered)
        wires.push_back({ wireEnds(grid, request), {} });
    Search search;
    search.states.resize(std::size_t(grid.nodeCount()) * 2);
    const auto place = [&](Wire &wire, int share) {
        wire.path = wire.ends ? findPath(grid, search, *wire.ends, share) : std::vector<int>();
        addUsage(grid, wire.path, 1);
    };

    // Negotiated congestion: round 0 lets every wire take its own best path, sharing for free.
    // Each later round re-routes every wire with the others in place, sharing dearer each round
    // and dearer still where it was contested before, so the wire with the cheaper way out moves.
    for (Wire &wire : wires)
        place(wire, 0);
    bool changed = true;
    std::vector<int> tolled;
    for (int round = 1; round < MaxRounds; ++round) {
        std::set<int> contested; // each node once, however many wires meet there
        for (const Wire &wire : wires)
            std::ranges::copy_if(wire.path, std::inserter(contested, contested.end()),
                                 [&](int node) { return grid.nodes[node].contested(); });
        // Wires on one terminal meet at its ends for good; that costs them nothing.
        std::vector<Wire *> sharing;
        for (Wire &wire : wires) {
            if (std::ranges::any_of(wire.path, [&](int node) {
                    return !wire.ends->contain(node) && contested.contains(node);
                }))
                sharing.push_back(&wire);
        }
        if (!changed && sharing.empty())
            break;
        for (int node : contested)
            ++grid.nodes[node].history;
        const int share = std::min(SharedLaneCost, (1 << round) - 1);
        // The way out of a contested node may be held by a wire that shares with nobody, so that
        // nothing makes it move. So each contested wire looks for a way at no share, only history
        // and this round's tolls so far, and the nodes other wires hold on it cost every wire a
        // toll that grows with share. It lasts one round: kept for longer, it would drive wires
        // off lanes that are free again. The last round has none, as its routes are final.
        for (int node : std::exchange(tolled, {}))
            grid.nodes[node].toll = 0;
        if (round == MaxRounds - 1)
            sharing.clear();
        for (const Wire *wire : sharing) {
            addUsage(grid, wire->path, -1);
            for (int node : findPath(grid, search, *wire->ends, 0)) {
                if (grid.nodes[node].used()) {
                    grid.nodes[node].toll = 1 + share / 4;
                    tolled.push_back(node);
                }
            }
            addUsage(grid, wire->path, 1);
        }
        changed = false;
        for (Wire &wire : wires) {
            addUsage(grid, wire.path, -1);
            const std::vector<int> before = std::move(wire.path);
            place(wire, share);
            changed = changed || wire.path != before;
        }
    }

    for (qsizetype k = 0; k < ordered.size(); ++k) {
        const RouteRequest &request = ordered[k];
        const std::vector<int> &path = wires[k].path;
        QList<QPointF> route = path.empty()
                ? simplified({ request.from.point,
                               QPointF(request.from.point.x(), request.to.point.y()),
                               request.to.point })
                : simplified(polyline(grid, request, path));
        const int i = order[k];
        if (flipped(requests[i]))
            std::ranges::reverse(route);
        routes[i] = route;
    }
    return routes;
}

QList<QList<QPointF>> makeWay(const QList<QRectF> &obstacles, const QList<RouteRequest> &requests,
                              const QList<QList<QPointF>> &routes, const QList<FixedRoute> &fixed)
{
    if (requests.isEmpty() || fixed.isEmpty())
        return routes;

    const auto [order, ordered] = canonicalOrder(requests);
    Grid grid = makeGrid(obstacles, ordered);
    QList<QList<QPointF>> result = routes;
    std::vector<bool> drawn(requests.size());
    for (const FixedRoute &wire : fixed) {
        addDrawnUsage(grid, wire.route);
        if (wire.request >= 0) {
            result[wire.request] = wire.route;
            drawn[wire.request] = true;
        }
    }

    struct Wire
    {
        qsizetype k; // its place in the canonical order
        Ends ends;
        std::vector<int> path; // empty for the boxed-in fallback, which takes no usage
        bool inTheWay;
    };
    std::vector<Wire> wires; // the automatic ones
    for (qsizetype k = 0; k < ordered.size(); ++k) {
        const std::optional<Ends> ends = wireEnds(grid, ordered[k]);
        if (drawn[order[k]] || !ends)
            continue;
        QList<QPointF> route = routes[order[k]];
        if (flipped(requests[order[k]]))
            std::ranges::reverse(route);
        const std::vector<int> path = nodesAlong(grid, *ends, route);
        // Only the fixed routes are on the grid so far.
        wires.push_back({ k, *ends, path, runsAlongUsage(grid, *ends, path) });
    }
    for (const Wire &wire : wires)
        addUsage(grid, wire.path, 1);

    Search search;
    search.states.resize(std::size_t(grid.nodeCount()) * 2);
    for (const Wire &wire : wires) {
        if (!wire.inTheWay)
            continue;
        addUsage(grid, wire.path, -1);
        const std::vector<int> path = findPath(grid, search, wire.ends, SharedLaneCost);
        addUsage(grid, path, 1);
        QList<QPointF> route = simplified(polyline(grid, ordered[wire.k], path));
        const int i = order[wire.k];
        if (flipped(requests[i]))
            std::ranges::reverse(route);
        result[i] = route;
    }
    return result;
}
