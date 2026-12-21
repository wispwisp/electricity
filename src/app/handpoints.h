// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/handroute.h"

#include <QList>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QPolygonF>
#include <QString>

#include <optional>

class EditorScene;
class PointItem;
class Project;
class QAction;
class QGraphicsSceneMouseEvent;
class QUndoStack;

// The points of the wires, shown while drawing by hand is on, and what the mouse does to them. The
// first change of an automatic wire makes it hand-drawn. A friend of EditorScene, which owns it and
// passes it the mouse events the drawing doesn't take.
class HandPoints : public QObject
{
    Q_OBJECT
public:
    HandPoints(EditorScene &scene, Project &project, QUndoStack &undoStack);
    void setShown(bool shown); // ends a drag
    // Puts a dot at every point of every wire; for after a layout and a selection change.
    void sync();
    // Lights up the wire whose point has the cursor; false if none has it. For after a move of the
    // cursor and a change of the wire in progress.
    bool light();
    // A left press takes a point, which a drag then moves, and selects the wire; a right press
    // selects it and opens the menu. false: not on a point or a wire.
    bool press(QGraphicsSceneMouseEvent *event);
    void move(QGraphicsSceneMouseEvent *event);
    void release(QGraphicsSceneMouseEvent *event);
    bool cancelDrag(); // false if there was none
    // Gives the wire the points, as one undo step if they are new; false if it can't have them or
    // the gate refuses.
    bool edit(const QString &wireId, const QList<QPointF> &points);
    void retranslate();

private:
    // A left press on a point, until the release.
    struct Drag
    {
        QString wireId;
        qsizetype index;
        HandEnd from;
        HandEnd to;
        QList<QPointF> points; // the wire's at the press
        QPolygonF route;       // the wire's route at the press
        QPointF grabOffset;    // press point minus the dragged point
        QPoint pressScreenPos;
        bool moving = false; // moved further than a shaky click
    };

    void addDots(const QString &wireId, const QList<QPointF> &points);
    // The dot that gets a press here: one of the selected wire's if the cursor is on it, as it lies
    // on top, else the nearest in reach; nullptr if none, or if a terminal is nearer.
    [[nodiscard]] const PointItem *dotAt(QPointF scenePos) const;
    // The wire under the cursor, "" if none or if a busbar is on top of it.
    [[nodiscard]] QString wireAt(QPointF scenePos) const;
    void startDrag(const QString &wireId, qsizetype index, QGraphicsSceneMouseEvent *event);
    // The dragged wire's points with the cursor at scenePos.
    [[nodiscard]] QList<QPointF> draggedTo(const Drag &drag, QPointF scenePos) const;
    // The menu of the point at index, or with none of the wire at the press.
    void openMenu(const QString &wireId, std::optional<qsizetype> index,
                  QGraphicsSceneMouseEvent *event);

    EditorScene &m_scene;
    Project &m_project;
    QUndoStack &m_undoStack;
    bool m_shown = false;
    QList<PointItem *> m_dots; // in wire order, as they are stacked
    std::optional<Drag> m_drag;
    QAction *m_removeAction;
    QAction *m_addAction;
    // What the open menu's action does to which wire.
    QString m_menuWire;
    QList<QPointF> m_menuPoints;
};
