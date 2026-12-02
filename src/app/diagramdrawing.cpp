// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/diagramdrawing.h"

#include "app/diagramtext.h"
#include "core/project.h"

#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>

#include <functional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
// Global Constraints, Drawing: all in mm.
constexpr qreal kDesignationMm = 3.5;
constexpr qreal kTextMm = 2.5;
constexpr qreal kLineMm = 0.35;
constexpr qreal kGridMm = 0.25;
constexpr qreal kColumnMm = 32;
constexpr qreal kHeaderColumnMm = 24;
constexpr qreal kSymbolWidthMm = 8;
constexpr qreal kSymbolHeightMm = 14;
constexpr qreal kLevelGapMm = 6; // under a device, to the next level or to the table
constexpr qreal kGapMm = 1;      // between a mark, a symbol and a label
constexpr qreal kMarkMm = 3;
constexpr qreal kTerminalMm = 1.5; // the supply's terminal circle
constexpr qreal kCellPaddingMm = 1;
constexpr qreal kMinRowMm = 6;
constexpr qreal kUnlimited = 1e6;

// Texts are measured on a fixed device, so the layout doesn't depend on the screen. A label's rect
// is a little larger than its text, which can come out slightly wider on another device.
constexpr int kReferenceDpi = 300;
constexpr qreal kSlackFactor = 1.03;
constexpr qreal kSlackMm = 0.3;

// The symbol's blade, in mm from the middle of its top edge.
constexpr QPointF kContact(0, 4);
constexpr QPointF kPivot(0, 10);
constexpr QPointF kTip(-3.1, 4.6);

// heightMm high on a device with pixelsPerMm device units per mm and dpi dots per inch
QFont diagramFont(qreal heightMm, bool bold, qreal pixelsPerMm, int dpi)
{
    QFont font = QGuiApplication::font();
    font.setBold(bold);
    // Unhinted advances scale with the size, so text laid out at one size fits at another.
    font.setHintingPreference(QFont::PreferNoHinting);
    font.setPointSizeF(heightMm * pixelsPerMm * 72 / dpi);
    return font;
}

// The width in mm a label's text is wrapped to, so that its rect, with the slack, fits maxWidth.
qreal wrapWidth(qreal maxWidth)
{
    return qMax(0.0, (maxWidth - kSlackMm) / kSlackFactor);
}

// The rect a label needs, in mm: its text wrapped on words to wrapWidth(maxWidth), plus the slack.
QSizeF labelSize(const QString &text, qreal heightMm, bool bold, qreal maxWidth = kUnlimited)
{
    static QImage reference = [] {
        QImage image(1, 1, QImage::Format_RGB32);
        const int dotsPerMeter = qRound(kReferenceDpi / 0.0254);
        image.setDotsPerMeterX(dotsPerMeter);
        image.setDotsPerMeterY(dotsPerMeter);
        return image;
    }();
    const qreal unit = kReferenceDpi / 25.4;
    const QFontMetricsF metrics(diagramFont(heightMm, bold, unit, kReferenceDpi), &reference);
    const qreal width = wrapWidth(maxWidth) * unit;
    const QSizeF size
            = metrics.boundingRect(QRectF(0, 0, width, kUnlimited), Qt::TextWordWrap, text).size()
            / unit;
    return { size.width() * kSlackFactor + kSlackMm, size.height() * kSlackFactor };
}

qreal bladeY(qreal x)
{
    return kPivot.y() + (kTip.y() - kPivot.y()) * x / kTip.x();
}

// A dashed mechanical link, flat-capped so that the gaps stay open.
void drawLink(QPainter &painter, const QLineF &line)
{
    painter.save();
    QPen pen = painter.pen();
    pen.setCapStyle(Qt::FlatCap);
    pen.setDashPattern({ 2.5, 2 });
    painter.setPen(pen);
    painter.drawLine(line);
    painter.restore();
}

// A 3 mm triangle with a "!", drawn as shapes. The "!" is black, which reads on the warning colour
// in both themes.
void paintMark(QPainter &painter, const QRectF &mark, const QColor &colour)
{
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(colour);
    painter.drawPolygon(QPolygonF{ QPointF(mark.center().x(), mark.top()), mark.bottomRight(),
                                   mark.bottomLeft() });
    painter.setBrush(Qt::black);
    const qreal x = mark.center().x();
    const qreal stroke = mark.width() * 0.12;
    painter.drawRect(QRectF(x - stroke / 2, mark.top() + mark.height() * 0.36, stroke,
                            mark.height() * 0.32));
    painter.drawEllipse(QPointF(x, mark.top() + mark.height() * 0.83), stroke * 0.6, stroke * 0.6);
    painter.restore();
}
} // namespace

DiagramDrawing::DiagramDrawing(const Project &project, Diagram diagram)
    : m_diagram(std::move(diagram))
{
    const QList<DiagramNode> &nodes = m_diagram.nodes;
    const QList<DiagramLine> &lines = m_diagram.lines;
    const auto addLabel
            = [this](const QString &text, QPointF topLeft, QSizeF size, bool bold, bool warning,
                     Qt::Alignment alignment = Qt::AlignLeft, qreal maxWidth = kUnlimited) {
                  m_labels << DiagramLabel{ text, QRectF(topLeft, size), bold, warning };
                  m_alignments << alignment;
                  m_wrapWidths << wrapWidth(maxWidth);
              };

    // Columns: a node's own line first, then its children's, as in Diagram::lines. A node with
    // children is as wide as their columns, so it sits above their middle.
    QList<int> first(nodes.size());
    QList<int> span(nodes.size());
    QList<int> depth(nodes.size());
    QList<int> lineColumn(lines.size());
    int columns = 0;
    const std::function<void(int, int)> place = [&](int node, int level) {
        depth[node] = level;
        first[node] = columns;
        if (nodes[node].line >= 0)
            lineColumn[nodes[node].line] = columns++;
        for (const int child : nodes[node].children)
            place(child, level + 1);
        if (columns == first[node]) // a device with no line and no children still takes a column
            ++columns;
        span[node] = columns - first[node];
    };
    place(0, 0);
    // A three-phase diagram's columns widen so that a label ends before the mark of the next
    // column's device, which is half a column or more past the end of the label's own columns.
    qreal columnWidth = kColumnMm;
    for (int node = 1; m_diagram.threePhase && node < nodes.size(); ++node) {
        const QStringList texts = deviceLabel(project, nodes[node].device, nodes[node].others);
        for (qsizetype i = 0; i < texts.size(); ++i) {
            const qreal width
                    = labelSize(texts[i], i == 0 ? kDesignationMm : kTextMm, i == 0).width();
            const qreal needed = kSymbolWidthMm + 2 * kGapMm + width + kMarkMm;
            columnWidth = qMax(columnWidth, 2 * needed / (span[node] + 1));
        }
    }
    const auto columnX
            = [columnWidth](qreal column) { return kHeaderColumnMm + column * columnWidth; };
    const auto nodeX = [&](int node) { return columnX(first[node] + span[node] / 2.0); };

    // The warning lines, each after its mark.
    qreal y = 0;
    for (const DiagramWarning &warning : m_diagram.warnings) {
        const QString text = warningText(project, m_diagram, warning);
        const QSizeF size = labelSize(text, kTextMm, false);
        const qreal height = qMax(kMarkMm, size.height());
        m_marks << QRectF(0, y + (height - kMarkMm) / 2, kMarkMm, kMarkMm);
        addLabel(text, QPointF(kMarkMm + kGapMm, y + (height - size.height()) / 2), size, false,
                 true);
        y += height + kGapMm;
    }
    if (!m_diagram.warnings.isEmpty())
        y += kLevelGapMm / 2;

    // The supply: its terminal on top of the trunk, its lines beside it.
    const qreal rootX = nodeX(0);
    m_terminal = QPointF(rootX, y + kTerminalMm / 2);
    qreal textY = y;
    for (const QString &text : supplyLines(project, m_diagram)) {
        const QSizeF size = labelSize(text, kTextMm, false);
        addLabel(text, QPointF(rootX + kTerminalMm / 2 + kGapMm, textY), size, false, false);
        textY += size.height();
    }
    const qreal supplyBottom = textY + kGapMm;
    m_wires << QLineF(rootX, y + kTerminalMm, rootX, supplyBottom);

    const auto top = [&](int node) {
        return supplyBottom + kLevelGapMm + (depth[node] - 1) * (kSymbolHeightMm + kLevelGapMm);
    };
    const auto bottom
            = [&](int node) { return node == 0 ? supplyBottom : top(node) + kSymbolHeightMm; };
    qreal tableTop = supplyBottom + kLevelGapMm;
    for (int node = 1; node < nodes.size(); ++node)
        tableTop = qMax(tableTop, bottom(node) + kLevelGapMm);

    // The devices, each with its label on the right and its mark on the left.
    for (int node = 1; node < nodes.size(); ++node) {
        const PlacedDevice &device = *project.device(nodes[node].device);
        const QPointF symbolTop(nodeX(node), top(node));
        const DeviceType *type = project.catalog().deviceType(device.type);
        m_symbols << Symbol{ symbolTop, device.parameters.contains(u"curve"_s),
                             device.parameters.contains(u"residualCurrent"_s),
                             project.relaySpec(device).has_value(),
                             type && !type->protection && !type->voltageRelay };
        const QStringList texts = deviceLabel(project, device.id, nodes[node].others);
        QList<QSizeF> sizes;
        qreal height = 0;
        for (qsizetype i = 0; i < texts.size(); ++i) {
            sizes << labelSize(texts[i], i == 0 ? kDesignationMm : kTextMm, i == 0);
            height += sizes.last().height();
        }
        QPointF at(symbolTop.x() + kSymbolWidthMm / 2 + kGapMm,
                   symbolTop.y() + (kSymbolHeightMm - height) / 2);
        if (nodes[node].marked)
            m_marks << QRectF(symbolTop.x() - kSymbolWidthMm / 2 - kGapMm - kMarkMm,
                              at.y() + (sizes[0].height() - kMarkMm) / 2, kMarkMm, kMarkMm);
        for (qsizetype i = 0; i < texts.size(); ++i) {
            addLabel(texts[i], at, sizes[i], i == 0, false);
            at.ry() += sizes[i].height();
        }
    }

    // Under each node: one wire down, or a bus with a drop to each child and to its own line.
    for (int node = 0; node < nodes.size(); ++node) {
        QList<QLineF> drops; // from the bus's height down
        if (nodes[node].line >= 0) {
            const qreal x = columnX(lineColumn[nodes[node].line] + 0.5);
            drops << QLineF(x, 0, x, tableTop);
        }
        for (const int child : nodes[node].children)
            drops << QLineF(nodeX(child), 0, nodeX(child), top(child));
        if (drops.size() == 1) {
            m_wires << QLineF(nodeX(node), bottom(node), drops[0].x2(), drops[0].y2());
        } else if (drops.size() > 1) {
            // The bus and its two end drops in one run, so that its corners are joined.
            const qreal bus = bottom(node) + kLevelGapMm / 2;
            const QLineF &left = drops.first();
            const QLineF &right = drops.last();
            m_wires << QLineF(left.x2(), left.y2(), left.x1(), bus)
                    << QLineF(left.x1(), bus, right.x1(), bus)
                    << QLineF(right.x1(), bus, right.x2(), right.y2());
            for (qsizetype i = 1; i + 1 < drops.size(); ++i)
                m_wires << QLineF(drops[i].x1(), bus, drops[i].x2(), drops[i].y2());
            m_wires << QLineF(nodeX(node), bottom(node), nodeX(node), bus);
        }
    }

    // The line table: the row headers on the left, then a column per line.
    if (!lines.isEmpty()) {
        const QStringList headers = rowHeaders(m_diagram.threePhase);
        QList<QStringList> cells;
        for (const DiagramLine &line : lines)
            cells << lineCells(project, line);
        const qreal right = columnX(columns);
        qreal rowTop = tableTop;
        m_grid << QLineF(0, rowTop, right, rowTop);
        for (qsizetype row = 0; row < headers.size(); ++row) {
            const QSizeF headerSize
                    = labelSize(headers[row], kTextMm, false, kHeaderColumnMm - 2 * kCellPaddingMm);
            QList<QSizeF> sizes;
            qreal height = headerSize.height();
            for (const QStringList &line : cells) {
                sizes << (line[row].isEmpty() ? QSizeF()
                                              : labelSize(line[row], kTextMm, false,
                                                          columnWidth - 2 * kCellPaddingMm));
                height = qMax(height, sizes.last().height());
            }
            const qreal rowHeight = qMax(kMinRowMm, height + 2 * kCellPaddingMm);
            addLabel(headers[row],
                     QPointF(kCellPaddingMm, rowTop + (rowHeight - headerSize.height()) / 2),
                     headerSize, false, false, Qt::AlignLeft, kHeaderColumnMm - 2 * kCellPaddingMm);
            for (qsizetype i = 0; i < cells.size(); ++i) {
                if (cells[i][row].isEmpty())
                    continue;
                const qreal middle = columnX(lineColumn[i] + 0.5);
                addLabel(cells[i][row],
                         QPointF(middle - sizes[i].width() / 2,
                                 rowTop + (rowHeight - sizes[i].height()) / 2),
                         sizes[i], false, false, Qt::AlignHCenter,
                         columnWidth - 2 * kCellPaddingMm);
            }
            rowTop += rowHeight;
            m_grid << QLineF(0, rowTop, right, rowTop);
        }
        m_grid << QLineF(0, tableTop, 0, rowTop);
        for (int column = 0; column <= columns; ++column)
            m_grid << QLineF(columnX(column), tableTop, columnX(column), rowTop);
        // A marked line's mark sits on its drop, just above the table.
        for (qsizetype i = 0; i < lines.size(); ++i) {
            if (lines[i].marked)
                m_marks << QRectF(columnX(lineColumn[i] + 0.5) - kGapMm - kMarkMm,
                                  tableTop - kGapMm - kMarkMm, kMarkMm, kMarkMm);
        }
    }

    // Move everything so that the drawing's bounds start at (0, 0).
    const auto lineBounds = [](const QLineF &line, qreal width) {
        return QRectF(line.p1(), line.p2())
                .normalized()
                .adjusted(-width / 2, -width / 2, width / 2, width / 2);
    };
    const auto symbolBounds = [](QPointF symbolTop) {
        return QRectF(symbolTop.x() - kSymbolWidthMm / 2, symbolTop.y(), kSymbolWidthMm,
                      kSymbolHeightMm)
                .adjusted(-kLineMm / 2, -kLineMm / 2, kLineMm / 2, kLineMm / 2);
    };
    const auto terminalBounds = [this] {
        const qreal radius = (kTerminalMm + kLineMm) / 2;
        return QRectF(m_terminal - QPointF(radius, radius), QSizeF(2 * radius, 2 * radius));
    };
    const auto allBounds = [&] {
        QList<QRectF> rects{ terminalBounds() };
        for (const DiagramLabel &label : std::as_const(m_labels))
            rects << label.rect;
        rects << m_marks;
        for (const Symbol &symbol : std::as_const(m_symbols))
            rects << symbolBounds(symbol.top);
        for (const QLineF &line : std::as_const(m_wires))
            rects << lineBounds(line, kLineMm);
        for (const QLineF &line : std::as_const(m_grid))
            rects << lineBounds(line, kGridMm);
        return rects;
    };
    QPointF topLeft = m_terminal;
    for (const QRectF &rect : allBounds()) {
        topLeft.rx() = qMin(topLeft.x(), rect.left());
        topLeft.ry() = qMin(topLeft.y(), rect.top());
    }
    const QPointF shift = -topLeft;
    for (DiagramLabel &label : m_labels)
        label.rect.translate(shift);
    for (QRectF &mark : m_marks)
        mark.translate(shift);
    for (Symbol &symbol : m_symbols)
        symbol.top += shift;
    for (QLineF &line : m_wires)
        line.translate(shift);
    for (QLineF &line : m_grid)
        line.translate(shift);
    m_terminal += shift;
    // The size after the move, so that every rect lies exactly inside it.
    m_size = QSizeF(0, 0);
    for (const QRectF &rect : allBounds())
        m_size = m_size.expandedTo(QSizeF(rect.right(), rect.bottom()));
}

const Diagram &DiagramDrawing::diagram() const
{
    return m_diagram;
}

QSizeF DiagramDrawing::size() const
{
    return m_size;
}

const QList<DiagramLabel> &DiagramDrawing::labels() const
{
    return m_labels;
}

const QList<QRectF> &DiagramDrawing::marks() const
{
    return m_marks;
}

const QList<DiagramDrawing::Symbol> &DiagramDrawing::symbols() const
{
    return m_symbols;
}

void DiagramDrawing::paint(QPainter &painter, const QRectF &target,
                           const DiagramColors &colors) const
{
    const qreal scale = qMin(target.width() / m_size.width(), target.height() / m_size.height());
    if (!(scale > 0))
        return;
    painter.save();
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    painter.translate(target.left() + (target.width() - m_size.width() * scale) / 2, target.top());

    // The shapes in mm. The solid lines are one flat-capped path, and a line that starts where the
    // last one ended continues its run: antialiased line ends drawn over each other show as dots.
    painter.save();
    painter.scale(scale, scale);
    const QPen pen(colors.ink, kLineMm, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    QPainterPath solid;
    const auto addLine = [&solid](QPointF from, QPointF to) {
        if (solid.elementCount() == 0 || solid.currentPosition() != from)
            solid.moveTo(from);
        solid.lineTo(to);
    };
    for (const QLineF &line : m_wires)
        addLine(line.p1(), line.p2());
    solid.addEllipse(m_terminal, kTerminalMm / 2, kTerminalMm / 2);
    constexpr qreal ovalRx = 2.2;
    constexpr qreal ovalMiddle = 12;
    const QRectF relayBox(-4, 10.5, 3, 3);
    for (const Symbol &symbol : m_symbols) {
        const QPointF at = symbol.top;
        addLine(at, at + kContact);
        addLine(at + kTip, at + kPivot);
        addLine(at + kPivot, at + QPointF(0, kSymbolHeightMm));
        if (symbol.trips) {
            addLine(at + kContact + QPointF(-1, -1), at + kContact + QPointF(1, 1));
            addLine(at + kContact + QPointF(-1, 1), at + kContact + QPointF(1, -1));
        }
        if (symbol.disconnector) {
            // a bar across the contact with a circle hanging from it
            const QPointF bar = at + kContact + QPointF(0, -0.8);
            addLine(bar + QPointF(-1.3, 0), bar + QPointF(1.3, 0));
            solid.addEllipse(at + kContact, 0.8, 0.8);
        }
        if (symbol.residual) {
            solid.addEllipse(at + QPointF(0, ovalMiddle), ovalRx, 1.1);
            drawLink(painter,
                     QLineF(at + QPointF(-ovalRx, ovalMiddle),
                            at + QPointF(-ovalRx, bladeY(-ovalRx))));
        }
        if (symbol.relay) {
            solid.addRect(relayBox.translated(at));
            const qreal x = relayBox.center().x();
            drawLink(painter, QLineF(at + QPointF(x, relayBox.top()), at + QPointF(x, bladeY(x))));
            QPainterPath u;
            u.moveTo(at + QPointF(-3.2, 11.2));
            u.lineTo(at + QPointF(-3.2, 12.3));
            u.arcTo(QRectF(at + QPointF(-3.2, 11.6), QSizeF(1.4, 1.4)), 180, 180);
            u.lineTo(at + QPointF(-1.8, 11.2));
            painter.setPen(QPen(colors.ink, kGridMm, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
            painter.drawPath(u);
            painter.setPen(pen);
        }
    }
    painter.drawPath(solid);
    painter.setPen(QPen(colors.ink, kGridMm, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter.drawLines(m_grid);
    for (const QRectF &mark : m_marks)
        paintMark(painter, mark, colors.warning);

    // The texts in the reference device's units, in the font and at the width they were measured
    // with: under the scaling, glyphs are drawn linearly scaled, so each label keeps its lines. A
    // font at the device's own size would round to whole pixels and could wrap differently.
    const qreal unit = kReferenceDpi / 25.4;
    painter.scale(1 / unit, 1 / unit);
    for (qsizetype i = 0; i < m_labels.size(); ++i) {
        const DiagramLabel &label = m_labels[i];
        painter.setFont(diagramFont(label.bold ? kDesignationMm : kTextMm, label.bold, unit,
                                    painter.device()->logicalDpiY()));
        painter.setPen(label.warning ? colors.warning : colors.ink);
        const qreal width = m_wrapWidths[i];
        const qreal left = m_alignments[i].testFlag(Qt::AlignHCenter)
                ? label.rect.center().x() - width / 2
                : label.rect.left();
        painter.drawText(QRectF(left * unit, label.rect.top() * unit, width * unit,
                                label.rect.height() * unit),
                         static_cast<int>((m_alignments[i] | Qt::AlignTop).toInt())
                                 | Qt::TextWordWrap,
                         label.text);
    }
    painter.restore();
    painter.restore();
}
