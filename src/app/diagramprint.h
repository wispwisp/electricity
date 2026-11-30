// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/diagramdrawing.h"

#include <QDate>
#include <QPageLayout>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>

class Project;
class QPainter;

// The diagram on one A4 page (ADR 0038): the drawing, black on white at scale min(1, fit), in the
// picture area of layoutPage(), and F14's title block.
class DiagramPrint
{
public:
    DiagramPrint(const Project &project, const QString &projectName, QDate date);
    [[nodiscard]] const DiagramDrawing &drawing() const;
    [[nodiscard]] QSizeF titleBlockSize() const; // mm
    [[nodiscard]] QPageLayout::Orientation
    orientation() const; // bestOrientation(drawing size, block)
    void paint(QPainter &painter, const QRectF &printable);
    [[nodiscard]] QString writePdf(const QString &path);
    [[nodiscard]] QString writePng(const QString &path);

private:
    DiagramDrawing m_drawing;
    QStringList m_lines; // the title block's
};
