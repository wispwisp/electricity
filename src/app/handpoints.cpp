// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/handpoints.h"

#include "app/editcommands.h"
#include "app/editorscene.h"
#include "app/sceneitems.h"
#include "core/project.h"
#include "core/useraction.h"

#include <QAction>
#include <QGraphicsSceneMouseEvent>
#include <QLineF>
#include <QMenu>
#include <QUndoStack>

#include <cmath>
#include <tuple>

namespace {

// How far a press on a point may shake, in pixels, before it is a drag. Less than
// QApplication::startDragDistance(), as a lane can be 5 pixels wide.
constexpr int kShakeDistance = 3;

} // namespace

HandPoints::HandPoints(EditorScene &scene, Project &project, QUndoStack &undoStack)
    : QObject(&scene)
    , m_scene(scene)
    , m_project(project)
    , m_undoStack(undoStack)
    , m_removeAction(new QAction(this))
    , m_addAction(new QAction(this))
{
    m_removeAction->setObjectName(QStringLiteral("removePointAction"));
    m_addAction->setObjectName(QStringLiteral("addPointAction"));
    for (const QAction *action : { m_removeAction, m_addAction })
        connect(action, &QAction::triggered, this, [this] { edit(m_menuWire, m_menuPoints); });
    // Before the scene's own syncs, which then put the wires where the project has them.
    connect(&m_project, &Project::changed, this, [this] { m_drag.reset(); });
    connect(&m_scene, &QGraphicsScene::selectionChanged, this, &HandPoints::sync);
}

void HandPoints::setShown(bool shown)
{
    cancelDrag();
    m_shown = shown;
    sync();
}

void HandPoints::sync()
{
    if (m_drag && m_drag->moving)
        return; // its end syncs
    qDeleteAll(m_dots);
    m_dots.clear();
    if (m_shown) {
        for (const Wire &wire : m_project.wires()) {
            // Deleting a selected item gets here too, in the middle of a change, when a new wire
            // may have no item yet; syncWires() syncs again.
            if (wire.back == m_scene.isBack() && m_scene.m_wires.contains(wire.id))
                addDots(wire.id, m_scene.wirePoints(wire.id));
        }
    }
    light();
}

void HandPoints::addDots(const QString &wireId, const QList<QPointF> &points)
{
    const bool selected = m_scene.selectedWireId() == wireId;
    for (qsizetype i = 0; i < points.size(); ++i) {
        auto *dot = new PointItem(wireId, i);
        dot->setPos(points[i]);
        dot->setZValue(selected ? PointItem::SelectedZ : PointItem::PointZ);
        m_scene.addItem(dot);
        m_dots << dot;
    }
}

bool HandPoints::light()
{
    QString lit;
    if (m_drag) {
        lit = m_drag->wireId;
    } else if (m_scene.m_wireCursorOnCanvas && m_scene.m_wireStart.isEmpty()) {
        if (const PointItem *dot = dotAt(m_scene.m_wireCursor))
            lit = dot->wireId();
    }
    for (auto it = m_scene.m_wires.cbegin(); it != m_scene.m_wires.cend(); ++it)
        it.value()->setLit(it.key() == lit);
    return !lit.isEmpty();
}

const PointItem *HandPoints::dotAt(QPointF scenePos) const
{
    const QString selected = m_scene.selectedWireId();
    const PointItem *nearest = nullptr;
    // A dot of the selected wire under the cursor comes first. Then the distance, in hundredths, so
    // that dots on one spot are equally far, and of those the selected wire's.
    std::tuple<bool, long, bool> best;
    for (const PointItem *dot : m_dots) {
        const double distance = QLineF(dot->pos(), scenePos).length();
        const bool other = dot->wireId() != selected;
        const std::tuple rank(other || distance > PointItem::Radius, std::lround(distance * 100),
                              other);
        if (distance > EditorScene::PressReach || (nearest && rank > best))
            continue;
        nearest = dot;
        best = rank;
    }
    if (!nearest)
        return nullptr;
    const QString terminal = m_scene.terminalAt(scenePos);
    const bool terminalNearer = !terminal.isEmpty()
            && QLineF(m_scene.terminalPos(terminal), scenePos).length()
                    < QLineF(nearest->pos(), scenePos).length();
    return terminalNearer ? nullptr : nearest;
}

bool HandPoints::press(QGraphicsSceneMouseEvent *event)
{
    const bool left = event->button() == Qt::LeftButton;
    if (m_drag && !left)
        return true; // other buttons leave a drag running
    // A drag still there lost its release.
    cancelDrag();
    if (!left && event->button() != Qt::RightButton)
        return false;
    QString wireId;
    std::optional<qsizetype> index;
    if (const PointItem *dot = dotAt(event->scenePos())) {
        wireId = dot->wireId();
        index = dot->index();
    } else if (!left || m_scene.terminalAt(event->scenePos()).isEmpty()) {
        wireId = m_scene.wireAt(event->scenePos());
    }
    if (wireId.isEmpty())
        return false;
    if (m_scene.selectedWireId() != wireId)
        m_scene.select(wireId);
    if (m_project.wire(wireId)->back != m_scene.isBack()) {
        if (!left) {
            m_scene.openWireMenu(event);
            emit m_scene.hint(tr("This wire is on the other side. Tab turns the panel."));
        }
        return true;
    }
    if (!left)
        openMenu(wireId, index, event);
    else if (index)
        startDrag(wireId, *index, event);
    return true;
}

void HandPoints::startDrag(const QString &wireId, qsizetype index, QGraphicsSceneMouseEvent *event)
{
    const Wire &wire = *m_project.wire(wireId);
    const auto [from, to] = m_scene.handEnds(wire.from, wire.to);
    const QList<QPointF> points = m_scene.wirePoints(wireId);
    m_drag = Drag{ .wireId = wireId,
                   .index = index,
                   .from = from,
                   .to = to,
                   .points = points,
                   .route = m_scene.m_wires.value(wireId)->route(),
                   .grabOffset = event->scenePos() - points.at(index),
                   .pressScreenPos = event->screenPos() };
}

QList<QPointF> HandPoints::draggedTo(const Drag &drag, QPointF scenePos) const
{
    const QList<bool> straight = straightPoints(drag.points);
    QList<QPointF> level{ drag.from.point, drag.to.point };
    for (qsizetype i = 0; i < drag.points.size(); ++i) {
        if (i != drag.index && !straight[i])
            level << drag.points[i];
    }
    return movedPoint(drag.from, drag.points, drag.to, drag.index,
                      snappedPoint(scenePos - drag.grabOffset, level, m_scene.laneX()));
}

void HandPoints::move(QGraphicsSceneMouseEvent *event)
{
    if (!m_drag)
        return;
    if (!(event->buttons() & Qt::LeftButton)) {
        cancelDrag(); // the release never arrived
        return;
    }
    Drag &drag = *m_drag;
    if (!drag.moving
        && (event->screenPos() - drag.pressScreenPos).manhattanLength() <= kShakeDistance)
        return;
    drag.moving = true;
    const Wire &wire = *m_project.wire(drag.wireId);
    const QList<QPointF> points = draggedTo(drag, event->scenePos());
    m_scene.m_wires.value(wire.id)->setWire(QPolygonF(handRoute(drag.from, points, drag.to)),
                                            wire.conductor, wire.section);
    m_dots.removeIf([&wire](PointItem *dot) {
        if (dot->wireId() != wire.id)
            return false;
        delete dot;
        return true;
    });
    addDots(wire.id, points);
}

void HandPoints::release(QGraphicsSceneMouseEvent *event)
{
    if (!m_drag || event->button() != Qt::LeftButton)
        return;
    const Drag drag = *m_drag;
    // Back where the project has it; an edit then syncs it to the new place.
    cancelDrag();
    if (drag.moving)
        edit(drag.wireId, draggedTo(drag, event->scenePos()));
}

bool HandPoints::cancelDrag()
{
    if (!m_drag)
        return false;
    const Drag drag = *m_drag;
    m_drag.reset();
    if (drag.moving) {
        const Wire &wire = *m_project.wire(drag.wireId);
        m_scene.m_wires.value(drag.wireId)->setWire(drag.route, wire.conductor, wire.section);
        m_scene.placeCurrentLabels();
        sync();
    }
    return true;
}

void HandPoints::openMenu(const QString &wireId, std::optional<qsizetype> index,
                          QGraphicsSceneMouseEvent *event)
{
    const Wire &wire = *m_project.wire(wireId);
    const auto [from, to] = m_scene.handEnds(wire.from, wire.to);
    const QList<QPointF> points = m_scene.wirePoints(wireId);
    const std::optional<QList<QPointF>> changed = index
            ? withoutPoint(from, points, to, *index)
            : withPoint(from, points, to, event->scenePos(), m_scene.laneX());
    m_menuWire = wireId;
    m_menuPoints = changed.value_or(points);
    QAction *action = index ? m_removeAction : m_addAction;
    action->setEnabled(changed.has_value());
    QMenu *menu = m_scene.emptyContextMenu(event->widget());
    menu->addAction(action);
    menu->addActions(m_scene.m_contextActions);
    menu->popup(event->screenPos());
}

bool HandPoints::edit(const QString &wireId, const QList<QPointF> &points)
{
    const Wire *current = m_project.wire(wireId);
    if (!current)
        return false;
    if (points == m_scene.wirePoints(wireId) && current->back == m_scene.isBack())
        return true;
    Wire wire = *current;
    wire.startedAutomatic = wire.startedAutomatic || !wire.points;
    wire.points = points;
    wire.back = m_scene.isBack();
    if (m_project.wireCheck(wire) != WireCheck::Ok
        || !m_scene.allows({ .kind = UserAction::Kind::EditWire, .id = wireId }))
        return false;
    m_undoStack.push(new UpdateWireCommand(m_project, wire));
    return true;
}

void HandPoints::retranslate()
{
    m_removeAction->setText(tr("Remove point"));
    m_addAction->setText(tr("Add point"));
}
