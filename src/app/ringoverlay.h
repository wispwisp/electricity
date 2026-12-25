// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QRectF>
#include <QString>
#include <QWidget>

class PaletteWidget;
class QTreeWidgetItem;

// The tutorial's rings around widgets and a palette entry, drawn over the whole window. Clicks go
// through to the widgets under it. It stays on top of the window's other children and follows its
// widgets' geometry and the palette's scrolling.
class RingOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit RingOverlay(QWidget *window); // objectName tutorialRingOverlay
    // paletteId "" for none. The entry's group is opened and the entry scrolled into view, unless
    // the same entry is asked for again and its group is folded: then its heading is ringed.
    void setRings(const QList<QWidget *> &widgets, PaletteWidget *palette,
                  const QString &paletteId);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    // Where the rings are now; repaints what changed.
    void relayout();
    // Scrolls the palette to the ringed entry when its group opens.
    void groupOpened(QTreeWidgetItem *group);
    // Watches the widget and its ancestors below the window for moves, resizes and visibility.
    void watch(QWidget *widget);

    QList<QPointer<QWidget>> m_widgets;
    QPointer<PaletteWidget> m_palette;
    QString m_paletteId; // the entry last asked for
    QPersistentModelIndex m_entry;
    QList<QPointer<QWidget>> m_watched;
    QList<QRectF> m_rings; // the middle of each ring's stroke
};
