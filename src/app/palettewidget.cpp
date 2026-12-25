// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/palettewidget.h"

#include "app/language.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "core/catalog.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDrag>
#include <QEvent>
#include <QHash>
#include <QLocale>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QSvgRenderer>
#include <QTreeWidgetItemIterator>

#include <utility>

namespace {
QString catalogText(const QString &source)
{
    return QCoreApplication::translate("Catalog", source.toUtf8().constData());
}

// Every picture sits centred in the same cell, so the text of all rows starts at the same x. A
// picture wider than the cell, as the loads are, shrinks to its width.
QPixmap iconCell(const QString &path, qreal ratio, const QSize &cell)
{
    const QSizeF box = svgRenderer(path).viewBoxF().size();
    const int height = box.isEmpty()
            ? cell.height()
            : qMin(cell.height(), qFloor(cell.width() * box.height() / box.width()));
    const QPixmap picture = svgPixmap(path, height, ratio);
    QPixmap result(cell * ratio);
    result.setDevicePixelRatio(ratio);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.drawPixmap(QPointF((cell.width() - picture.width() / ratio) / 2,
                               (cell.height() - picture.height() / ratio) / 2),
                       picture);
    return result;
}

// A short busbar, cut from its tiled cell pictures to the band that has the rail and the teeth,
// as wide as the cell and centred in it.
QPixmap busbarCell(const QString &path, qreal ratio, const QSize &cell)
{
    constexpr int cells = 2;
    QSvgRenderer &renderer = svgRenderer(path);
    const QSizeF box = renderer.viewBoxF().size();
    const QRectF band = busbarBand(path);
    const qreal scale = cell.width() / (cells * box.width());
    QPixmap result(cell * ratio);
    result.setDevicePixelRatio(ratio);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.translate(0, cell.height() / 2.0 - band.center().y() * scale);
    painter.scale(scale, scale);
    for (int i = 0; i < cells; ++i)
        renderer.render(&painter, QRectF(QPointF(box.width() * i, 0), box));
    return result;
}

QString loadToolTip(const LoadType &type)
{
    return QStringLiteral("<b>") + catalogText(type.name).toHtmlEscaped()
            + QStringLiteral("</b><br>") + catalogText(type.description).toHtmlEscaped();
}

// Opens a newly added group, unless the user left it folded.
void expandUnlessFolded(QTreeWidgetItem *group)
{
    if (!Settings::savedFoldedGroups().contains(group->data(0, Qt::UserRole + 1).toString()))
        group->setExpanded(true);
}

// Names of other groups stay, those of hidden ones too.
void saveFolding(const QTreeWidgetItem *group, bool folded)
{
    const QString name = group->data(0, Qt::UserRole + 1).toString();
    QStringList groups = Settings::savedFoldedGroups();
    groups.removeAll(name);
    if (folded)
        groups.append(name);
    Settings::saveFoldedGroups(groups);
}

// Draws the arrow inside a group heading; the tree's own would move every row to the right.
class HeadingDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        if (index.parent().isValid()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        constexpr int arrowWidth = 14;
        QStyleOption arrow = option;
        arrow.rect.setWidth(arrowWidth);
        option.widget->style()->drawPrimitive(option.state.testFlag(QStyle::State_Open)
                                                      ? QStyle::PE_IndicatorArrowDown
                                                      : QStyle::PE_IndicatorArrowRight,
                                              &arrow, painter, option.widget);
        QStyleOptionViewItem rest = option;
        rest.rect.setLeft(option.rect.left() + arrowWidth);
        QStyledItemDelegate::paint(painter, rest, index);
    }
};
} // namespace

PaletteWidget::PaletteWidget(const Catalog &catalog, QWidget *parent)
    : QTreeWidget(parent)
    , m_catalog(catalog)
{
    setObjectName(QStringLiteral("paletteTree"));
    setHeaderHidden(true);
    setRootIsDecorated(false);
    setExpandsOnDoubleClick(false);
    setItemDelegate(new HeadingDelegate(this));
    // itemClicked: a left press and release on one item, once for a double click
    connect(this, &QTreeWidget::itemClicked, this, [](QTreeWidgetItem *item) {
        if (!item->parent())
            item->setExpanded(!item->isExpanded());
    });
    connect(this, &QTreeWidget::itemExpanded, this,
            [](const QTreeWidgetItem *item) { saveFolding(item, false); });
    connect(this, &QTreeWidget::itemCollapsed, this,
            [](const QTreeWidgetItem *item) { saveFolding(item, true); });
    setIconSize(QSize(24, 48));
    setIndentation(8);

    QHash<QString, QTreeWidgetItem *> groups;
    for (const Preset &preset : m_catalog.presets) {
        if (preset.engineering || preset.threePhase)
            continue;
        QTreeWidgetItem *&group = groups[preset.group];
        if (!group) {
            group = newGroup(preset.group);
            addTopLevelItem(group);
            expandUnlessFolded(group);
        }
        addPresetItem(group, preset);
    }
    if (!m_catalog.loads.isEmpty()) {
        QTreeWidgetItem *group = newGroup(QStringLiteral("Loads"));
        addTopLevelItem(group);
        expandUnlessFolded(group);
        for (const LoadType &type : m_catalog.loads) {
            if (!type.threePhase())
                addLoadItem(group, type);
        }
    }
    retranslate();
}

QTreeWidgetItem *PaletteWidget::newGroup(const QString &name)
{
    QFont bold = font();
    bold.setBold(true);
    auto *group = new QTreeWidgetItem;
    group->setFlags(Qt::ItemIsEnabled);
    group->setFont(0, bold);
    group->setData(0, Qt::UserRole + 1, name);
    return group;
}

void PaletteWidget::addLoadItem(QTreeWidgetItem *group, const LoadType &type)
{
    auto *item = new QTreeWidgetItem(group);
    item->setFlags(Qt::ItemIsEnabled);
    item->setData(0, LoadTypeRole, type.id);
    item->setIcon(0,
                  QIcon(iconCell(loadPicturePath(type.picture), devicePixelRatioF(), iconSize())));
}

void PaletteWidget::addPresetItem(QTreeWidgetItem *group, const Preset &preset)
{
    auto *item = new QTreeWidgetItem(group);
    item->setFlags(Qt::ItemIsEnabled);
    item->setData(0, PresetIdRole, preset.id);
    const DeviceType *type = m_catalog.deviceType(preset.type);
    const DeviceVariant *variant = type ? type->variant(preset.poles) : nullptr;
    if (variant)
        item->setIcon(
                0, QIcon(iconCell(picturePath(variant->picture), devicePixelRatioF(), iconSize())));
    else if (const BusbarType *busbar = m_catalog.busbar(preset.busbar))
        item->setIcon(
                0,
                QIcon(busbarCell(picturePath(busbar->picture), devicePixelRatioF(), iconSize())));
}

// The engineering presets form one group right after Protection, or after Three-phase if shown.
void PaletteWidget::setEngineeringDetails(bool shown)
{
    if (shown == (m_engineeringGroup != nullptr))
        return;
    if (!shown) {
        delete m_engineeringGroup;
        m_engineeringGroup = nullptr;
        return;
    }
    for (const Preset &preset : m_catalog.presets) {
        if (!preset.engineering)
            continue;
        if (!m_engineeringGroup)
            m_engineeringGroup = newGroup(preset.group);
        addPresetItem(m_engineeringGroup, preset);
    }
    if (!m_engineeringGroup)
        return;
    insertTopLevelItem(m_threePhaseGroup ? indexOfTopLevelItem(m_threePhaseGroup) + 1 : 1,
                       m_engineeringGroup);
    expandUnlessFolded(m_engineeringGroup);
    retranslate();
}

// The three-phase presets and loads form one group right after Protection, before More.
void PaletteWidget::setThreePhase(bool shown)
{
    if (shown == (m_threePhaseGroup != nullptr))
        return;
    if (!shown) {
        delete m_threePhaseGroup;
        m_threePhaseGroup = nullptr;
        return;
    }
    for (const Preset &preset : m_catalog.presets) {
        if (!preset.threePhase)
            continue;
        if (!m_threePhaseGroup)
            m_threePhaseGroup = newGroup(preset.group);
        addPresetItem(m_threePhaseGroup, preset);
    }
    if (!m_threePhaseGroup)
        return;
    for (const LoadType &type : m_catalog.loads) {
        if (type.threePhase())
            addLoadItem(m_threePhaseGroup, type);
    }
    insertTopLevelItem(1, m_threePhaseGroup);
    expandUnlessFolded(m_threePhaseGroup);
    retranslate();
}

QRect PaletteWidget::entryRect(const QString &id)
{
    if (id.isEmpty())
        return {};
    for (QTreeWidgetItemIterator it(this); *it; ++it) {
        if ((*it)->data(0, PresetIdRole).toString() == id
            || (*it)->data(0, LoadTypeRole).toString() == id) {
            (*it)->parent()->setExpanded(true);
            scrollToItem(*it);
            return visualItemRect(*it);
        }
    }
    return {};
}

QString PaletteWidget::toolTipFor(const Preset &preset) const
{
    QString name;
    QString description;
    if (const DeviceType *type = m_catalog.deviceType(preset.type)) {
        name = type->name;
        description = type->description;
    } else if (const BusbarType *busbar = m_catalog.busbar(preset.busbar)) {
        name = busbar->name;
        description = busbar->description;
    }
    QString tip;
    if (!name.isEmpty()) {
        tip = QStringLiteral("<b>") + catalogText(name).toHtmlEscaped() + QStringLiteral("</b><br>")
                + catalogText(description).toHtmlEscaped();
    }
    if (preset.wireSection) {
        const QString wire = QLocale(languageCode(currentLanguage())).toString(*preset.wireSection);
        tip += QStringLiteral("<br>") + tr("Usual wire: %1 mm²").arg(wire);
    }
    return tip;
}

void PaletteWidget::retranslate()
{
    QLocale locale(languageCode(currentLanguage()));
    locale.setNumberOptions(QLocale::OmitGroupSeparator); // "2000 W", as on appliance labels
    for (int g = 0; g < topLevelItemCount(); ++g) {
        QTreeWidgetItem *group = topLevelItem(g);
        group->setText(0, catalogText(group->data(0, Qt::UserRole + 1).toString()));
        for (int i = 0; i < group->childCount(); ++i) {
            QTreeWidgetItem *item = group->child(i);
            if (const LoadType *type = m_catalog.loadType(item->data(0, LoadTypeRole).toString())) {
                QString text = catalogText(type->name);
                if (type->power > 0) // a socket has no power of its own
                    text += QLatin1Char('\n') + tr("%1 W").arg(locale.toString(type->power));
                item->setText(0, text);
                item->setToolTip(0, loadToolTip(*type));
                continue;
            }
            const QString id = item->data(0, PresetIdRole).toString();
            for (const Preset &preset : m_catalog.presets) {
                if (preset.id != id)
                    continue;
                item->setText(0,
                              catalogText(preset.name) + QLatin1Char('\n')
                                      + catalogText(preset.purpose));
                item->setToolTip(0, toolTipFor(preset));
            }
        }
    }
}

void PaletteWidget::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QTreeWidget::changeEvent(event);
}

QStringList PaletteWidget::mimeTypes() const
{
    return { QString::fromLatin1(PresetMimeType), QString::fromLatin1(LoadMimeType) };
}

QMimeData *PaletteWidget::mimeData(const QList<QTreeWidgetItem *> &items) const
{
    for (const QTreeWidgetItem *item : items) {
        QString format = QString::fromLatin1(PresetMimeType);
        QString id = item->data(0, PresetIdRole).toString();
        if (id.isEmpty()) {
            format = QString::fromLatin1(LoadMimeType);
            id = item->data(0, LoadTypeRole).toString();
        }
        if (id.isEmpty())
            continue;
        auto *mime = new QMimeData;
        mime->setData(format, id.toUtf8());
        return mime;
    }
    return nullptr;
}

// Presets and loads aren't selectable and QAbstractItemView only drags selected items, so the
// palette starts the drag itself (ADR 0025).
void PaletteWidget::mousePressEvent(QMouseEvent *event)
{
    m_pressedItem = nullptr;
    if (event->button() == Qt::LeftButton) {
        m_pressPos = event->position().toPoint();
        QTreeWidgetItem *item = itemAt(m_pressPos);
        if (item
            && (!item->data(0, PresetIdRole).toString().isEmpty()
                || !item->data(0, LoadTypeRole).toString().isEmpty()))
            m_pressedItem = item;
    }
    QTreeWidget::mousePressEvent(event);
}

void PaletteWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_pressedItem && (event->buttons() & Qt::LeftButton)
        && (event->position().toPoint() - m_pressPos).manhattanLength()
                >= QApplication::startDragDistance()) {
        dragItem(std::exchange(m_pressedItem, nullptr));
        event->accept();
        return;
    }
    QTreeWidget::mouseMoveEvent(event);
}

void PaletteWidget::dragItem(QTreeWidgetItem *item)
{
    auto *drag = new QDrag(this);
    drag->setMimeData(mimeData({ item }));
    drag->setPixmap(item->icon(0).pixmap(iconSize(), devicePixelRatioF()));
    drag->setHotSpot(QPoint(iconSize().width(), iconSize().height()) / 2);
    drag->exec(Qt::CopyAction);
}
