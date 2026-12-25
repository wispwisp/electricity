// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ringoverlay.h"

#include "app/palettewidget.h"
#include "app/theme.h"

#include <QChildEvent>
#include <QPainter>
#include <QRegion>
#include <QScrollBar>

namespace {
// Pixels, as the scene's rings at the default zoom.
constexpr qreal kRingGap = 1;
constexpr qreal kRingWidth = 3;
constexpr qreal kRingEdgeWidth = 1;
constexpr qreal kRingRadius = 4;
// From the middle of the stroke to its outer edge, and from a marked rect to that middle.
constexpr qreal kRingHalf = kRingEdgeWidth + kRingWidth / 2;
constexpr qreal kRingGrow = kRingGap + kRingHalf;
} // namespace

RingOverlay::RingOverlay(QWidget *window)
    : QWidget(window)
{
    setObjectName(QStringLiteral("tutorialRingOverlay"));
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    setGeometry(window->rect());
    window->installEventFilter(this);
    show();
}

void RingOverlay::setRings(const QList<QWidget *> &widgets, PaletteWidget *palette,
                           const QString &paletteId)
{
    for (const QPointer<QWidget> &watched : std::as_const(m_watched)) {
        if (watched)
            watched->removeEventFilter(this);
    }
    m_watched.clear();
    m_widgets.clear();
    for (QWidget *widget : widgets) {
        m_widgets << widget;
        watch(widget);
    }
    m_palette = palette;
    // A group folded during a step stays folded when the step's rings are laid again.
    const bool keepFolded = palette && paletteId == m_paletteId && m_entry.isValid()
            && !palette->isExpanded(m_entry.parent());
    m_paletteId = paletteId;
    if (!keepFolded)
        m_entry = QPersistentModelIndex();
    if (palette && !paletteId.isEmpty()) {
        if (!keepFolded) {
            const QRect entry = palette->entryRect(paletteId);
            if (!entry.isEmpty())
                m_entry = palette->indexAt(entry.center());
        }
        watch(palette->viewport());
        for (const QScrollBar *bar :
             { palette->verticalScrollBar(), palette->horizontalScrollBar() })
            connect(bar, &QScrollBar::valueChanged, this, &RingOverlay::relayout,
                    Qt::UniqueConnection);
        connect(palette, &QTreeWidget::itemExpanded, this, &RingOverlay::groupOpened,
                Qt::UniqueConnection);
        connect(palette, &QTreeWidget::itemCollapsed, this, &RingOverlay::relayout,
                Qt::UniqueConnection);
        // Queued: a new group gets its texts and folding only after its insertion.
        const auto queued
                = static_cast<Qt::ConnectionType>(Qt::QueuedConnection | Qt::UniqueConnection);
        for (const auto change :
             { &QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved })
            connect(palette->model(), change, this, &RingOverlay::relayout, queued);
    }
    relayout();
}

bool RingOverlay::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Resize:
        if (watched == parentWidget())
            setGeometry(parentWidget()->rect());
        relayout();
        break;
    case QEvent::Move:
    case QEvent::Show:
    case QEvent::Hide:
        relayout();
        break;
    case QEvent::ChildAdded: {
        // A widget added to the window later would cover the rings. A dialog is a window of its
        // own, and moving the overlay past an open one took the activation from it.
        const QObject *child = static_cast<QChildEvent *>(event)->child();
        if (watched == parentWidget() && child->isWidgetType()
            && !static_cast<const QWidget *>(child)->isWindow())
            raise();
        break;
    }
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void RingOverlay::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    for (const QRectF &ring : std::as_const(m_rings)) {
        painter.setPen(QPen(Theme::ringEdgeColor(), kRingWidth + 2 * kRingEdgeWidth));
        painter.drawRoundedRect(ring, kRingRadius, kRingRadius);
        painter.setPen(QPen(Theme::ringColor(), kRingWidth));
        painter.drawRoundedRect(ring, kRingRadius, kRingRadius);
    }
}

// A palette entry spans the viewport's width, so its ring keeps inside the viewport, clear of the
// scroll bar; above and below, it lies on the neighbouring entries.
void RingOverlay::relayout()
{
    QWidget *window = parentWidget();
    const auto shown = [window](const QWidget *widget) {
        return widget && widget->isVisible() && widget->window() == window;
    };
    const auto grown = [](const QRectF &rect) {
        return rect.adjusted(-kRingGrow, -kRingGrow, kRingGrow, kRingGrow);
    };
    QList<QRectF> rings;
    for (const QPointer<QWidget> &widget : std::as_const(m_widgets)) {
        if (shown(widget))
            rings << grown(QRectF(widget->mapTo(window, QPoint()), widget->size()));
    }
    if (shown(m_palette) && m_entry.isValid()) {
        const QWidget *viewport = m_palette->viewport();
        const QRect room(viewport->mapTo(window, QPoint()), viewport->size());
        const QModelIndex row
                = m_palette->isExpanded(m_entry.parent()) ? QModelIndex(m_entry) : m_entry.parent();
        QRect entry = m_palette->visualRect(row).translated(room.topLeft());
        // Rows reach the viewport's right edge; the tree widens them only after its resize, as
        // when folding takes the scroll bar away.
        entry.setRight(room.right());
        if (entry.intersects(room)) {
            rings << grown(entry).intersected(
                    QRectF(room).adjusted(kRingHalf, kRingHalf, -kRingHalf, -kRingHalf));
        }
    }
    if (rings == m_rings)
        return;
    QRegion dirty;
    for (const QRectF &ring : m_rings + rings)
        dirty += grown(ring).toAlignedRect();
    m_rings = rings;
    update(dirty);
}

void RingOverlay::groupOpened(QTreeWidgetItem *group)
{
    if (m_entry.isValid() && m_palette->indexFromItem(group) == m_entry.parent())
        m_palette->scrollTo(m_entry);
    relayout();
}

void RingOverlay::watch(QWidget *widget)
{
    for (QWidget *w = widget; w && w != parentWidget(); w = w->parentWidget()) {
        w->installEventFilter(this);
        m_watched << w;
    }
}
