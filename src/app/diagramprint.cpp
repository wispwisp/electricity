// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/diagramprint.h"

#include "app/panelprint.h"
#include "app/theme.h"
#include "core/project.h"

#include <QPainter>

namespace {
constexpr qreal kGapMm = 5;
} // namespace

DiagramPrint::DiagramPrint(const Project &project, const QString &projectName, QDate date)
    : m_drawing(project, traceDiagram(project))
    , m_lines(titleBlockLines(project, projectName, date))
{
}

const DiagramDrawing &DiagramPrint::drawing() const
{
    return m_drawing;
}

QSizeF DiagramPrint::titleBlockSize() const
{
    return ::titleBlockSize(m_lines);
}

QPageLayout::Orientation DiagramPrint::orientation() const
{
    return bestOrientation(m_drawing.size(), titleBlockSize());
}

void DiagramPrint::paint(QPainter &painter, const QRectF &printable)
{
    const qreal unit = painter.device()->logicalDpiX() / 25.4; // device units per mm
    const PageLayout layout = layoutPage(printable.size(), m_drawing.size() * unit,
                                         titleBlockSize() * unit, kGapMm * unit);
    // A small diagram keeps its true size: shrink the target, keeping its top and centre.
    QRectF target = layout.picture.translated(printable.topLeft());
    const QSizeF trueSize = m_drawing.size() * unit;
    if (target.width() > trueSize.width()) {
        const QPointF centre(target.center().x(), target.top());
        target = QRectF(QPointF(centre.x() - trueSize.width() / 2, centre.y()), trueSize);
    }
    painter.save();
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    m_drawing.paint(painter, target, { Qt::black, Theme::overloadedColor() });
    paintTitleBlock(painter, layout.titleBlock.translated(printable.topLeft()), m_lines, unit);
    painter.restore();
}

QString DiagramPrint::writePdf(const QString &path)
{
    return writeA4Pdf(path, orientation(), [this](QPainter &painter, const QRectF &printable) {
        paint(painter, printable);
    });
}

QString DiagramPrint::writePng(const QString &path)
{
    return writeA4Png(path, orientation(), [this](QPainter &painter, const QRectF &printable) {
        paint(painter, printable);
    });
}
