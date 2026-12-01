// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/diagram.h"

#include <QColor>
#include <QLineF>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

class Project;
class QPainter;

struct DiagramColors
{
    QColor ink;
    QColor warning; // Theme::overloadedColor()
};

struct DiagramLabel
{
    QString text;
    QRectF rect; // mm
    bool bold = false;
    bool warning = false;
};

// The diagram laid out in mm (ADR 0038), top to bottom: the warning lines, the supply lines, the
// devices in series, the branches, the line table with its row headers on the left.
class DiagramDrawing
{
public:
    // texts made now, in the current language
    DiagramDrawing(const Project &project, Diagram diagram);
    [[nodiscard]] const Diagram &diagram() const;
    [[nodiscard]] QSizeF size() const; // mm, the bounds of everything drawn
    [[nodiscard]] const QList<DiagramLabel> &labels() const;
    // mm: one per warning line, marked node and marked line column
    [[nodiscard]] const QList<QRectF> &marks() const;
    // Paints at scale = min(target.width() / size().width(), target.height() / size().height()),
    // top-centred in target, in device coordinates.
    void paint(QPainter &painter, const QRectF &target, const DiagramColors &colors) const;

    struct Symbol
    {
        QPointF top;           // mm, the middle of its top edge
        bool trips = false;    // a cross at the fixed contact: a breaker or an RCBO
        bool residual = false; // the oval of an RCD or an RCBO
        bool relay = false;    // the box marked "U" of a voltage relay
        // the switch-disconnector function mark at the fixed contact (ГОСТ 2.755-87, table 1)
        bool disconnector = false;
    };
    [[nodiscard]] const QList<Symbol> &symbols() const;

private:
    Diagram m_diagram;
    QSizeF m_size;
    QList<DiagramLabel> m_labels;
    QList<Qt::Alignment> m_alignments; // of each label's text in its rect
    QList<qreal> m_wrapWidths;         // mm, the width each label's text was wrapped to
    QList<QRectF> m_marks;
    QList<Symbol> m_symbols;
    QList<QLineF> m_wires; // mm
    QList<QLineF> m_grid;  // mm, the table
    QPointF m_terminal;    // mm, the centre of the supply's terminal
};
