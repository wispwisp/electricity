// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/sceneitems.h"

#include "app/editorscene.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QApplication>
#include <QFontMetricsF>
#include <QGraphicsScene>
#include <QPainter>
#include <QPainterPathStroker>
#include <QStyleOptionGraphicsItem>
#include <QSvgRenderer>
#include <QVariantAnimation>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <tuple>
#include <utility>

namespace {
constexpr qreal kSelectionWidth = 2;
constexpr int kRatingPixelSize = 5;
constexpr int kRefusedAlpha = 150;
constexpr qreal kWireEdgeWidth = 0.8; // the dark edge, 0.4 on each side of the core
// A selected wire has, instead of the edge, a white line and then the selection colour on each side
// of its core, together at most kWireSelectionWidth wide, and stays within its 4.5-unit lane.
constexpr qreal kWireSelectionWidth = 0.8;
constexpr qreal kWireSelectionGap = 0.3; // the white line
constexpr qreal kWireLaneWidth = 4.5;
constexpr qreal kWireHitMargin = 2.4; // the hit shape reaches 1.2 beyond the edge
constexpr qreal kWireHitWidth = 6;
constexpr qreal kEarthStripeLength = 2.2; // as on the supply picture
constexpr qreal kButtonRadius = 4;
constexpr qreal kButtonInset = 6; // from the picture's bottom-right corner to the centre
constexpr qreal kButtonRingWidth = 0.6;
constexpr qreal kGlowMargin = 4.5;
constexpr int kGlowAlpha = 70; // per ring, so the innermost ones add up to nearly solid
constexpr qreal kPlaceOutlineWidth = 0.75;
constexpr qreal kCordWidth = 1.2;
const QColor kCordColor(0x1c, 0x1e, 0x21);
// A light edge, as the pictures' outlines, so that the dark cord shows on the dark canvas.
constexpr qreal kCordEdgeWidth = 0.8; // 0.4 on each side of the core
const QColor kCordEdgeColor(0xe6, 0xe8, 0xeb);
constexpr qreal kMinCaptionScale = 4.0 / DeviceItem::DesignationPixelSize; // as 4-pixel text
constexpr int kCurrentPixelSize = 5;
constexpr qreal kCurrentChipHeight = 7;
constexpr qreal kCurrentChipPadding = 1; // beside the text
constexpr qreal kCurrentChipRadius = 1;
constexpr qreal kPrintedChipEdgeWidth = 0.3; // the section chip on paper
constexpr qreal kCurrentLabelGap = 1;        // kept around a wire's label
// From a wire's centre line to a label beside it, clear of the widest wire with its edge.
constexpr qreal kCurrentLabelAside = 2;
constexpr qreal kWireCoreReach = 1;   // from a wire's centre line, about half its core
constexpr int kDisplayPixelSize = 10; // the relay's digits, in a window 13 units high
// Below the slot of an off handle (36–62) and above the bottom terminals (78.4 and lower).
constexpr qreal kDeviceCurrentTop = 65;
constexpr qreal kDeviceCurrentInset = 1; // keeps the body's outline beside the chip
constexpr qreal kDeviceCurrentEdgeWidth = 0.5;
const QColor kDeviceCurrentEdgeColor(0x8c, 0x91, 0x97); // as the picture's rating label
constexpr qreal kTripOutlineWidth = 1;
constexpr qreal kTripBadgeRadius = 4;
constexpr qreal kDeviceBadgeInset = 5; // from the body's right edge to the badge's centre
constexpr qreal kDeviceBadgeY = 17;
constexpr qreal kSupplyBadgeInset = 5; // from the picture's right edge to the badge's centre
constexpr qreal kSupplyBadgeY = 14;
constexpr int kTripBadgePixelSize = 6;
constexpr qreal kFaultMarkSize = 7;
constexpr qreal kFaultMarkInset = 1; // from the picture's left and bottom edges
constexpr qreal kBurnMarkSize = 14;  // centred in the picture, clear of the terminals and marks
constexpr qreal kBurnedOpacity = 0.3;
constexpr qreal kPointEdgeWidth = 0.8;
const QColor kPointColor(0xe6, 0xe8, 0xeb);
const QColor kPointEdgeColor(0x1c, 0x1e, 0x21);
constexpr int kDropDuration = 150;  // ms, a tripped handle dropping
constexpr qreal kHeatRimWidth = 2;  // a device body's dark outline, which the glow covers
constexpr qreal kHeatGlowReach = 3; // a device's glow above and below its body
const QColor kWireCurrentTextColor(0xe6, 0xe8, 0xeb);
const QColor kWireCurrentChipColor(0x1c, 0x1e, 0x21, 220);

// The tutorial's ring, in pixels: its look at the first fit of the panel.
constexpr qreal kRingGap = 2;       // between the marked rect and the ring
constexpr qreal kRingWidth = 3;     // the amber
constexpr qreal kRingEdgeWidth = 1; // the dark edge on each side of it
constexpr qreal kRingRadius = 6;
// The canvas's least zoom: down to it the ring keeps its size in pixels, below it shrinks with the
// scene, so that it never paints outside its bounding rect.
constexpr qreal kRingLeastZoom = 0.5;

// Grows with the section like a conductor's diameter, from 1.8 at 1.5 mm² to 3.2 at 16 mm², so
// that with its edge the thickest wire is 4 wide and wires on neighbouring 4.5-unit lanes keep
// apart.
qreal wireCoreWidth(double section)
{
    return 1.2 + 0.5 * std::sqrt(section);
}

void drawOutline(QPainter *painter, const QRectF &rect, const QColor &color)
{
    painter->setPen(QPen(color, kSelectionWidth));
    painter->setBrush(Qt::NoBrush);
    const qreal inset = kSelectionWidth / 2;
    painter->drawRect(rect.adjusted(inset, inset, -inset, -inset));
}

// A power symbol: an arc open at the top with a line through the gap. On, a disc of the text
// colour; off, a ring of it around the canvas colour, so that on reads as filled on both themes.
void drawButton(QPainter *painter, const QRectF &rect, bool on)
{
    const QColor ink = QApplication::palette().color(QPalette::Text);
    const QColor paper = QApplication::palette().color(QPalette::Base);
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(ink, kButtonRingWidth));
    painter->setBrush(on ? ink : paper);
    painter->drawEllipse(rect);
    painter->setPen(QPen(on ? paper : ink, kButtonRingWidth, Qt::SolidLine, Qt::RoundCap));
    painter->setBrush(Qt::NoBrush);
    const QRectF arc = QRectF(rect.center() - QPointF(2, 2), QSizeF(4, 4));
    painter->drawArc(arc, 120 * 16, 300 * 16);
    painter->drawLine(QPointF(rect.center().x(), rect.center().y() - 2.4),
                      QPointF(rect.center().x(), rect.center().y() - 0.2));
}

// Nested rings around the rect, each fainter and wider, so that the strongest colour is at the
// rect's edge and nothing tints the rect itself.
void drawGlow(QPainter *painter, const QRectF &rect, const QColor &base, qreal margin)
{
    painter->setPen(Qt::NoPen);
    constexpr int steps = 6;
    QPainterPath inside;
    inside.addRect(rect);
    for (int i = 0; i < steps; ++i) {
        const qreal grow = margin * (steps - i) / steps;
        QPainterPath ring;
        ring.addRoundedRect(rect.adjusted(-grow, -grow, grow, grow), grow, grow);
        QColor color = base;
        color.setAlpha(kGlowAlpha);
        painter->fillPath(ring.subtracted(inside), color);
    }
}

// At full strength even on the translucent drag preview, so a refusal reads as red.
void drawRefused(QPainter *painter, const QRectF &rect)
{
    painter->setOpacity(1);
    QColor tint = Theme::refusedColor();
    tint.setAlpha(kRefusedAlpha);
    painter->fillRect(rect, tint);
    drawOutline(painter, rect, Theme::refusedColor());
}

QFont pixelFont(int pixelSize)
{
    QFont font = QApplication::font();
    font.setPixelSize(pixelSize);
    return font;
}

// A mirrored painter shows the back of the panel; there the text is turned around its middle, so
// that it reads normally.
void drawUprightText(QPainter *painter, const QRectF &rect, int flags, const QString &text)
{
    painter->save();
    if (painter->worldTransform().m11() < 0) {
        painter->translate(2 * rect.center().x(), 0);
        painter->scale(-1, 1);
    }
    painter->drawText(rect, flags, text);
    painter->restore();
}

// A red outline around the rect.
void drawTripOutline(QPainter *painter, const QRectF &rect)
{
    painter->setPen(QPen(Theme::trippedColor(), kTripOutlineWidth));
    painter->setBrush(Qt::NoBrush);
    const qreal inset = kTripOutlineWidth / 2;
    painter->drawRect(rect.adjusted(inset, inset, -inset, -inset));
}

// A red disc with a white "!".
void drawTripBadge(QPainter *painter, QPointF centre)
{
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(Theme::trippedColor());
    painter->drawEllipse(centre, kTripBadgeRadius, kTripBadgeRadius);
    QFont font = pixelFont(kTripBadgePixelSize);
    font.setBold(true);
    painter->setFont(font);
    painter->setPen(Qt::white);
    drawUprightText(painter,
                    QRectF(centre.x() - kTripBadgeRadius, centre.y() - kTripBadgeRadius,
                           2 * kTripBadgeRadius, 2 * kTripBadgeRadius),
                    Qt::AlignCenter, QStringLiteral("!"));
}

// A lightning bolt on a square: dark on the fault colour, white on the danger colour.
void drawFaultMark(QPainter *painter, const QRectF &rect, bool dangerous)
{
    painter->setPen(Qt::NoPen);
    painter->setBrush(dangerous ? Theme::trippedColor() : Theme::faultMarkColor());
    painter->drawRect(rect);
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setBrush(dangerous ? Qt::white : QColor(0x1c, 0x1e, 0x21));
    const auto at = [&rect](qreal x, qreal y) {
        return QPointF(rect.left() + x * rect.width(), rect.top() + y * rect.height());
    };
    painter->drawPolygon(QPolygonF{ at(0.6, 0.1), at(0.25, 0.55), at(0.48, 0.55), at(0.38, 0.9),
                                    at(0.75, 0.42), at(0.52, 0.42), at(0.65, 0.1) });
}

// Centred in rect, and scaled down to its width if wider.
void drawFittedText(QPainter *painter, const QRectF &rect, const QFont &font, const QString &text)
{
    const qreal width = QFontMetricsF(font).horizontalAdvance(text);
    const qreal scale = std::min(1.0, rect.width() / width);
    painter->save();
    painter->translate(rect.center());
    painter->scale(scale, scale);
    painter->setFont(font);
    const QSizeF size = rect.size() / scale;
    drawUprightText(painter, QRectF(QPointF(-size.width() / 2, -size.height() / 2), size),
                    Qt::AlignCenter, text);
    painter->restore();
}
} // namespace

PictureItem::PictureItem(QString path, const QString &id, QGraphicsItem *parent)
    : QGraphicsItem(parent)
    , m_path(std::move(path))
    , m_size(svgRenderer(m_path).viewBoxF().size())
{
    setData(EditorScene::IdKey, id);
}

void PictureItem::setPath(const QString &path)
{
    prepareGeometryChange();
    m_path = path;
    m_size = svgRenderer(m_path).viewBoxF().size();
}

void PictureItem::setPrinted(bool printed)
{
    m_printed = printed;
    update();
}

QRectF PictureItem::boundingRect() const
{
    return { QPointF(0, 0), m_size };
}

void PictureItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    (m_printed ? printedRenderer(m_path) : svgRenderer(m_path)).render(painter, boundingRect());
    if (isSelected())
        drawOutline(painter, boundingRect(), Theme::selectionColor());
}

TextItem::TextItem(int pixelSize, QGraphicsItem *parent)
    : QGraphicsItem(parent)
    , m_font(pixelFont(pixelSize))
{
}

void TextItem::setText(const QString &text)
{
    prepareGeometryChange();
    m_text = text;
}

QString TextItem::text() const
{
    return m_text;
}

void TextItem::setColor(const QColor &color)
{
    m_color = color;
    update();
}

QRectF TextItem::boundingRect() const
{
    const QFontMetricsF metrics(m_font);
    return { 0, 0, metrics.horizontalAdvance(m_text), metrics.height() };
}

void TextItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->setFont(m_font);
    painter->setPen(m_color.value_or(QApplication::palette().color(QPalette::Text)));
    drawUprightText(painter, boundingRect(), Qt::AlignLeft | Qt::AlignVCenter, m_text);
}

DeviceItem::DeviceItem(const Catalog &catalog, const QString &id)
    : m_catalog(catalog)
    , m_designationItem(new TextItem(DesignationPixelSize))
    , m_drop(new QVariantAnimation)
{
    m_drop->setDuration(kDropDuration);
    m_drop->setStartValue(0.0);
    m_drop->setEndValue(1.0);
    QObject::connect(m_drop, &QVariantAnimation::valueChanged, [this](const QVariant &value) {
        m_travel = value.toReal();
        update();
    });
    setData(EditorScene::IdKey, id);
    setFlags(ItemIsSelectable | ItemSendsGeometryChanges);
    setZValue(PlacedZ);
    m_designationItem->setData(EditorScene::IdKey, QStringLiteral("designation"));
    m_designationItem->setColor(Theme::enclosureTextColor());
    m_designationItem->setZValue(LabelZ);
}

DeviceItem::~DeviceItem()
{
    delete m_drop;
    delete m_designationItem;
}

void DeviceItem::setDevice(const PlacedDevice &device, const QString &designation)
{
    const DeviceType *type = m_catalog.deviceType(device.type);
    const DeviceVariant *variant = type ? type->variant(device.poles) : nullptr;
    Q_ASSERT(variant); // the project only holds valid devices
    const QString path = picturePath(variant->picture);
    if (path != m_path) {
        prepareGeometryChange();
        m_path = path;
        QSvgRenderer &renderer = svgRenderer(m_path);
        m_size = renderer.viewBoxF().size();
        // boundsOnElement gives the whole picture for a missing element
        const auto bounds = [&renderer](const QString &id) {
            return renderer.elementExists(id)
                    ? renderer.transformForElement(id).mapRect(renderer.boundsOnElement(id))
                    : QRectF();
        };
        m_label = bounds(QStringLiteral("label"));
        m_residualLabel = bounds(QStringLiteral("residual-label"));
        m_handle = bounds(QStringLiteral("handle"));
        m_testButton = bounds(QStringLiteral("test-button"));
        m_display = bounds(QStringLiteral("display"));
    }
    m_designationItem->setText(designation);
    placeDesignation();
    m_rating = ratingText(device);
    m_residual = residualText(device);
    update();
}

void DeviceItem::setPrinted(bool printed)
{
    m_designationItem->setColor(printed ? QColor(Qt::black) : Theme::enclosureTextColor());
}

QString DeviceItem::designation() const
{
    return m_designationItem->text();
}

QString DeviceItem::rating() const
{
    return m_rating;
}

void DeviceItem::setRefused(bool refused)
{
    m_refused = refused;
    update();
}

bool DeviceItem::isRefused() const
{
    return m_refused;
}

QGraphicsItem *DeviceItem::designationItem() const
{
    return m_designationItem;
}

void DeviceItem::setOn(bool on)
{
    if (std::exchange(m_on, on) == on)
        return;
    m_drop->stop();
    m_travel = on ? 0 : 1;
    if (!on && m_tripped)
        m_drop->start();
    update();
}

void DeviceItem::setTripped(bool tripped)
{
    if (std::exchange(m_tripped, tripped) != tripped)
        update();
}

bool DeviceItem::isTripped() const
{
    return m_tripped;
}

QRectF DeviceItem::tripMarkRect() const
{
    if (!m_tripped)
        return {};
    return { m_size.width() - kDeviceBadgeInset - kTripBadgeRadius,
             kDeviceBadgeY - kTripBadgeRadius, 2 * kTripBadgeRadius, 2 * kTripBadgeRadius };
}

QRectF DeviceItem::testButtonRect() const
{
    return m_testButton;
}

bool DeviceItem::isOn() const
{
    return m_on;
}

QRectF DeviceItem::handleRect() const
{
    return m_handle.translated(0, HandleTravel * m_travel);
}

QRectF DeviceItem::switchRect() const
{
    if (m_handle.isEmpty())
        return {};
    return m_handle.united(m_handle.translated(0, HandleTravel));
}

void DeviceItem::setDisplay(const QString &text, DisplayLook look)
{
    if (m_displayText != text || m_displayLook != look) {
        m_displayText = text;
        m_displayLook = look;
        update();
    }
}

QString DeviceItem::displayText() const
{
    return m_displayText;
}

DeviceItem::DisplayLook DeviceItem::displayLook() const
{
    return m_displayLook;
}

QRectF DeviceItem::displayRect() const
{
    return m_display;
}

void DeviceItem::setCurrentText(const QString &text)
{
    if (std::exchange(m_current, text) != text)
        update();
}

QString DeviceItem::currentText() const
{
    return m_current;
}

// As wide as the text, but no wider than the body, so that neighbours' chips keep apart.
QRectF DeviceItem::currentRect() const
{
    if (m_current.isEmpty())
        return {};
    const qreal text = QFontMetricsF(pixelFont(kCurrentPixelSize)).horizontalAdvance(m_current);
    const qreal width
            = std::min(text + 2 * kCurrentChipPadding, m_size.width() - 2 * kDeviceCurrentInset);
    return { (m_size.width() - width) / 2, kDeviceCurrentTop, width, kCurrentChipHeight };
}

void DeviceItem::setHeatLevel(double level)
{
    if (std::exchange(m_heatLevel, level) != level)
        update();
}

double DeviceItem::heatLevel() const
{
    return m_heatLevel;
}

QRectF DeviceItem::boundingRect() const
{
    return { 0, -DesignationHeight, m_size.width(),
             m_size.height() + DesignationHeight + kHeatGlowReach };
}

QPainterPath DeviceItem::shape() const
{
    QPainterPath path;
    path.addRect(0, -DesignationHeight, m_size.width(), m_size.height() + DesignationHeight);
    return path;
}

void DeviceItem::setBack(bool back)
{
    m_back = back;
    update();
}

void DeviceItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    if (m_back) {
        QSvgRenderer &renderer = svgRenderer(picturePath(QStringLiteral("device-back.svg")));
        const QSizeF module = renderer.viewBoxF().size();
        for (qreal x = 0; x < m_size.width(); x += module.width())
            renderer.render(painter, QRectF(QPointF(x, 0), module));
        return;
    }
    const QRectF body(QPointF(0, 0), m_size);
    const bool dropping = !m_on && m_travel < 1;
    (m_on || dropping ? svgRenderer(m_path) : switchedOffRenderer(m_path)).render(painter, body);
    if (dropping) {
        // The off picture's slot where the handle was, then the on picture's handle moved down.
        painter->save();
        painter->setClipRect(QRectF(m_handle.left(), m_handle.top(), m_handle.width(), HandleTravel)
                                     .adjusted(-0.5, -0.5, 0.5, 0));
        switchedOffRenderer(m_path).render(painter, body);
        painter->restore();
        const qreal offset = HandleTravel * m_travel;
        painter->save();
        painter->setClipRect(m_handle.translated(0, offset).adjusted(-0.5, -0.5, 0.5, 0.5));
        painter->translate(0, offset);
        svgRenderer(m_path).render(painter, body);
        painter->restore();
    }
    if (m_heatLevel > 0) {
        // From the body's dark outline outwards, kept to the body's width so that it doesn't tint
        // the neighbours on the rail.
        painter->save();
        painter->setOpacity(m_heatLevel);
        painter->setClipRect(body.adjusted(0, -kHeatGlowReach, 0, kHeatGlowReach));
        drawGlow(painter,
                 body.adjusted(kHeatRimWidth, kHeatRimWidth, -kHeatRimWidth, -kHeatRimWidth),
                 Theme::overloadedColor(), kHeatRimWidth + kHeatGlowReach);
        painter->restore();
    }

    painter->setFont(pixelFont(kRatingPixelSize));
    painter->setPen(Qt::black); // printed on the white label
    drawUprightText(painter, m_label, Qt::AlignCenter, m_rating);
    if (!m_residualLabel.isEmpty())
        drawUprightText(painter, m_residualLabel, Qt::AlignCenter, m_residual);

    if (!m_displayText.isEmpty() && !m_display.isEmpty()) {
        static const std::array<QColor, 4> colors
                = { Qt::black, QColor(0x4c, 0xd9, 0x64), QColor(0xff, 0xb3, 0x00),
                    QColor(0xff, 0x45, 0x3a) };
        painter->setPen(colors.at(static_cast<std::size_t>(m_displayLook)));
        drawFittedText(painter, m_display.adjusted(1, 0, -1, 0), pixelFont(kDisplayPixelSize),
                       m_displayText);
    }

    if (!m_current.isEmpty()) {
        const QRectF chip = currentRect();
        painter->setPen(QPen(kDeviceCurrentEdgeColor, kDeviceCurrentEdgeWidth));
        painter->setBrush(Qt::white);
        painter->drawRoundedRect(chip, kCurrentChipRadius, kCurrentChipRadius);
        painter->setPen(Qt::black);
        drawFittedText(painter, chip.adjusted(kCurrentChipPadding, 0, -kCurrentChipPadding, 0),
                       pixelFont(kCurrentPixelSize), m_current);
    }

    if (m_tripped) {
        drawTripOutline(painter, body);
        drawTripBadge(painter, tripMarkRect().center());
    }
    if (isSelected())
        drawOutline(painter, body, Theme::selectionColor());
    if (m_refused)
        drawRefused(painter, body);
}

BusbarItem::BusbarItem(const Catalog &catalog, const QString &id)
    : m_catalog(catalog)
{
    setData(EditorScene::IdKey, id);
    setFlag(ItemIsSelectable);
    setZValue(PlacedZ);
}

void BusbarItem::setBusbar(const Busbar &busbar)
{
    const BusbarType *type = m_catalog.busbar(busbar.type);
    Q_ASSERT(type); // the project only holds valid busbars
    prepareGeometryChange();
    m_modules = busbar.modules;
    const QString path = picturePath(type->picture);
    if (path == m_path)
        return;
    m_path = path;
    m_cell = svgRenderer(m_path).viewBoxF().size();
    m_band = busbarBand(m_path);
}

void BusbarItem::setRefused(bool refused)
{
    m_refused = refused;
    update();
}

bool BusbarItem::isRefused() const
{
    return m_refused;
}

QRectF BusbarItem::endRect(bool right) const
{
    constexpr qreal width = 4;
    const QRectF bounds = boundingRect();
    return { right ? bounds.right() - width : bounds.left(), bounds.top(), width, bounds.height() };
}

QRectF BusbarItem::boundingRect() const
{
    return { 0, m_band.top(), m_cell.width() * m_modules, m_band.height() };
}

void BusbarItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    QSvgRenderer &renderer = svgRenderer(m_path);
    for (int i = 0; i < m_modules; ++i)
        renderer.render(painter, QRectF(QPointF(m_cell.width() * i, 0), m_cell));
    if (isSelected())
        drawOutline(painter, boundingRect(), Theme::selectionColor());
    if (m_refused)
        drawRefused(painter, boundingRect());
}

TripMarkItem::TripMarkItem(QGraphicsItem *supply)
    : QGraphicsItem(supply)
{
    setData(EditorScene::IdKey, QStringLiteral("supplyTripMark"));
    setAcceptedMouseButtons(Qt::NoButton);
}

QRectF TripMarkItem::boundingRect() const
{
    return parentItem()->boundingRect();
}

void TripMarkItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    drawTripOutline(painter, boundingRect());
    drawTripBadge(painter, QPointF(boundingRect().right() - kSupplyBadgeInset, kSupplyBadgeY));
}

QVariant DeviceItem::itemChange(GraphicsItemChange change, const QVariant &value)
{
    if (change == ItemPositionHasChanged) {
        placeDesignation();
    } else if (change == ItemSceneHasChanged) {
        if (auto *newScene = value.value<QGraphicsScene *>())
            newScene->addItem(m_designationItem);
    }
    return QGraphicsItem::itemChange(change, value);
}

void DeviceItem::placeDesignation()
{
    const QRectF text = m_designationItem->boundingRect();
    m_designationItem->setPos(pos()
                              + QPointF((m_size.width() - text.width()) / 2,
                                        -(DesignationHeight + text.height()) / 2));
}

LoadItem::LoadItem(const Catalog &catalog, const QString &id)
    : m_catalog(catalog)
    , m_font(pixelFont(DeviceItem::DesignationPixelSize))
{
    setData(EditorScene::IdKey, id);
    setFlag(ItemIsSelectable);
    setZValue(PlacedZ);
}

void LoadItem::setLoad(const PlacedLoad &load, const QString &caption,
                       const QList<QRectF> &emptyPlaces, const QList<QLineF> &cords)
{
    const LoadType *type = m_catalog.loadType(load.type);
    Q_ASSERT(type); // the project only holds valid loads
    prepareGeometryChange();
    m_path = loadPicturePath(type->picture);
    m_size = type->size;
    m_switchable = type->places.isEmpty();
    m_light = type->light;
    m_band = type->caption.isEmpty()
            ? QRectF()
            : QRectF(0, m_size.height(), m_size.width(), LoadCaptionHeight);
    m_caption = caption;
    fitCaption();
    m_emptyPlaces = emptyPlaces;
    m_cords = cords;
}

void LoadItem::setPrinted(bool printed)
{
    m_printed = printed;
    update();
}

QString LoadItem::caption() const
{
    return m_caption;
}

QList<QRectF> LoadItem::emptyPlaces() const
{
    return m_emptyPlaces;
}

QList<QLineF> LoadItem::cords() const
{
    return m_cords;
}

void LoadItem::setRefused(bool refused)
{
    m_refused = refused;
    update();
}

bool LoadItem::isRefused() const
{
    return m_refused;
}

void LoadItem::setOn(bool on)
{
    if (std::exchange(m_on, on) != on)
        update();
}

bool LoadItem::isOn() const
{
    return m_on;
}

QRectF LoadItem::buttonRect() const
{
    if (!m_switchable || m_back)
        return {};
    const QPointF centre(m_size.width() - kButtonInset, m_size.height() - kButtonInset);
    return { centre - QPointF(kButtonRadius, kButtonRadius),
             QSizeF(2 * kButtonRadius, 2 * kButtonRadius) };
}

void LoadItem::setRunning(bool running)
{
    if (std::exchange(m_running, running) != running)
        update();
}

bool LoadItem::isRunning() const
{
    return m_running;
}

void LoadItem::setFault(bool faulted, bool dangerous)
{
    const bool changed = m_faulted != faulted || m_dangerous != dangerous;
    m_faulted = faulted;
    m_dangerous = dangerous;
    if (changed)
        update();
}

QRectF LoadItem::faultMarkRect() const
{
    if (!m_faulted)
        return {};
    return { kFaultMarkInset, m_size.height() - kFaultMarkInset - kFaultMarkSize, kFaultMarkSize,
             kFaultMarkSize };
}

bool LoadItem::isDangerous() const
{
    return m_dangerous;
}

void LoadItem::setBurned(bool burned)
{
    if (std::exchange(m_burned, burned) != burned)
        update();
}

bool LoadItem::isBurned() const
{
    return m_burned;
}

QRectF LoadItem::burnMarkRect() const
{
    if (!m_burned)
        return {};
    return { (m_size.width() - kBurnMarkSize) / 2, (m_size.height() - kBurnMarkSize) / 2,
             kBurnMarkSize, kBurnMarkSize };
}

QRectF LoadItem::boundingRect() const
{
    QRectF rect = QRectF(QPointF(0, 0), m_size) | m_band;
    if (m_switchable)
        rect |= QRectF(QPointF(0, 0), m_size)
                        .adjusted(-kGlowMargin, -kGlowMargin, kGlowMargin, kGlowMargin);
    for (const QRectF &place : m_emptyPlaces)
        rect |= place;
    const qreal margin = (kCordWidth + kCordEdgeWidth) / 2;
    for (const QLineF &cord : m_cords) {
        const QRectF line = QRectF(cord.p1(), cord.p2()).normalized();
        rect |= line.adjusted(-margin, -margin, margin, margin);
    }
    return rect;
}

QPainterPath LoadItem::shape() const
{
    QPainterPath path;
    path.addRect(QRectF(QPointF(0, 0), m_size) | m_band);
    return path;
}

void LoadItem::setBack(bool back)
{
    m_back = back;
    update();
}

void LoadItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    const QRectF picture(QPointF(0, 0), m_size);
    if (m_running)
        drawGlow(painter, picture, m_light ? Theme::lampGlowColor() : Theme::liveColor(),
                 kGlowMargin);
    painter->save();
    if (m_burned)
        painter->setOpacity(painter->opacity() * kBurnedOpacity);
    svgRenderer(m_path).render(painter, picture);
    painter->restore();
    if (m_burned)
        svgRenderer(QStringLiteral(":/svg/ui/burned.svg")).render(painter, burnMarkRect());

    if (!m_shownCaption.isEmpty()) {
        painter->save();
        painter->translate(m_band.center());
        painter->scale(m_captionScale, m_captionScale);
        painter->setFont(m_font);
        painter->setPen(m_printed ? QColor(Qt::black)
                                  : QApplication::palette().color(QPalette::Text));
        const QSizeF band = m_band.size() / m_captionScale;
        drawUprightText(painter, QRectF(QPointF(-band.width() / 2, -band.height() / 2), band),
                        Qt::AlignCenter, m_shownCaption);
        painter->restore();
    }
    painter->setBrush(Qt::NoBrush);
    painter->setPen(
            QPen(QApplication::palette().color(QPalette::Mid), kPlaceOutlineWidth, Qt::DashLine));
    const qreal inset = kPlaceOutlineWidth / 2;
    if (!m_printed) {
        for (const QRectF &place : m_emptyPlaces)
            painter->drawRect(place.adjusted(inset, inset, -inset, -inset));
    }
    painter->setPen(QPen(kCordEdgeColor, kCordWidth + kCordEdgeWidth, Qt::SolidLine, Qt::FlatCap));
    painter->drawLines(m_cords);
    painter->setPen(QPen(kCordColor, kCordWidth, Qt::SolidLine, Qt::FlatCap));
    painter->drawLines(m_cords);

    if (m_switchable && !m_printed && !m_back)
        drawButton(painter, buttonRect(), m_on);
    if (m_faulted)
        drawFaultMark(painter, faultMarkRect(), m_dangerous);
    if (isSelected())
        drawOutline(painter, picture, Theme::selectionColor());
    if (m_refused)
        drawRefused(painter, picture);
}

QRectF LoadItem::captionRect() const
{
    if (m_shownCaption.isEmpty())
        return {};
    const qreal width = QFontMetricsF(m_font).horizontalAdvance(m_shownCaption) * m_captionScale;
    return { m_band.center().x() - width / 2, m_band.top(), width, m_band.height() };
}

// Wires keep clear of the load's outline only, so a caption wider than the band shrinks to fit it,
// down to kMinCaptionScale, and beyond that is elided.
void LoadItem::fitCaption()
{
    m_shownCaption.clear();
    m_captionScale = 1;
    if (m_caption.isEmpty() || m_band.isEmpty())
        return;
    const QFontMetricsF metrics(m_font);
    const qreal room = m_band.width();
    m_shownCaption = metrics.elidedText(m_caption, Qt::ElideRight, room / kMinCaptionScale);
    const qreal width = metrics.horizontalAdvance(m_shownCaption);
    if (width > room)
        m_captionScale = room / width;
}

RingItem::RingItem(const QRectF &rect)
    : m_rect(rect)
{
    setData(EditorScene::IdKey, QStringLiteral("tutorialRing"));
    setZValue(RingZ);
    setAcceptedMouseButtons(Qt::NoButton);
}

QRectF RingItem::boundingRect() const
{
    const qreal reach = (kRingGap + kRingWidth + 2 * kRingEdgeWidth) / kRingLeastZoom;
    return m_rect.adjusted(-reach, -reach, reach, reach);
}

QPainterPath RingItem::shape() const
{
    return {};
}

// Cosmetic: the same size in pixels at any zoom the canvas allows, so that a view zoomed out to
// show the whole panel doesn't thin the ring to a hairline.
void RingItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    const qreal zoom
            = QStyleOptionGraphicsItem::levelOfDetailFromTransform(painter->worldTransform());
    const qreal pixel = 1 / std::max(zoom, kRingLeastZoom); // in scene units
    const qreal middle = (kRingGap + kRingEdgeWidth + kRingWidth / 2) * pixel;
    const QRectF ring = m_rect.adjusted(-middle, -middle, middle, middle);
    const qreal radius = kRingRadius * pixel;
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(Theme::ringEdgeColor(), (kRingWidth + 2 * kRingEdgeWidth) * pixel));
    painter->drawRoundedRect(ring, radius, radius);
    painter->setPen(QPen(Theme::ringColor(), kRingWidth * pixel));
    painter->drawRoundedRect(ring, radius, radius);
}

CurrentLabelItem::CurrentLabelItem()
    : m_font(pixelFont(kCurrentPixelSize))
{
    setData(EditorScene::IdKey, QStringLiteral("currentLabel"));
    setZValue(LabelZ);
    setAcceptedMouseButtons(Qt::NoButton);
    hide();
}

void CurrentLabelItem::setText(const QString &text)
{
    if (text == m_text)
        return;
    prepareGeometryChange();
    m_text = text;
    setVisible(!m_text.isEmpty());
}

void CurrentLabelItem::setPrinted(bool printed)
{
    m_printed = printed;
    update();
}

QString CurrentLabelItem::text() const
{
    return m_text;
}

QRectF CurrentLabelItem::boundingRect() const
{
    const qreal width = QFontMetricsF(m_font).horizontalAdvance(m_text) + 2 * kCurrentChipPadding;
    return { -width / 2, -kCurrentChipHeight / 2, width, kCurrentChipHeight };
}

void CurrentLabelItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    const QRectF chip = boundingRect();
    if (m_printed) {
        painter->setPen(QPen(Qt::black, kPrintedChipEdgeWidth));
        painter->setBrush(Qt::white);
    } else {
        painter->setPen(Qt::NoPen);
        painter->setBrush(kWireCurrentChipColor);
    }
    painter->drawRoundedRect(chip, kCurrentChipRadius, kCurrentChipRadius);
    painter->setFont(m_font);
    painter->setPen(m_printed ? QColor(Qt::black) : kWireCurrentTextColor);
    drawUprightText(painter, chip, Qt::AlignCenter, m_text);
}

WireItem::WireItem(const QString &id)
    : m_currentLabel(new CurrentLabelItem)
    , m_ends(new WireEndsItem(*this))
{
    setData(EditorScene::IdKey, id);
    setFlag(ItemIsSelectable);
    setZValue(WireZ);
}

WireItem::~WireItem()
{
    delete m_currentLabel;
    delete m_ends;
}

void WireItem::setWire(const QPolygonF &route, Conductor conductor, double section)
{
    prepareGeometryChange();
    m_route = route;
    m_conductor = conductor;
    m_section = section;
    QPainterPath path;
    path.addPolygon(m_route);
    QPainterPathStroker stroker;
    stroker.setWidth(
            std::max(kWireHitWidth, wireCoreWidth(m_section) + kWireEdgeWidth + kWireHitMargin));
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    m_shape = stroker.createStroke(path);
    placeCurrentLabel({}, {}, {});
}

QPolygonF WireItem::route() const
{
    return m_route;
}

Conductor WireItem::conductor() const
{
    return m_conductor;
}

void WireItem::setCurrentText(const QString &text)
{
    m_currentLabel->setText(text);
}

QString WireItem::currentText() const
{
    return m_currentLabel->text();
}

CurrentLabelItem *WireItem::currentLabel() const
{
    return m_currentLabel;
}

void WireItem::setBehind(bool behind, const QList<QLineF> &ends)
{
    m_behind = behind;
    setZValue(behind ? BehindZ : WireZ);
    m_ends->setEnds(behind ? ends : QList<QLineF>());
}

bool WireItem::isBehind() const
{
    return m_behind;
}

void WireItem::setHeat(WireHeat heat)
{
    if (std::exchange(m_heat, heat) == heat)
        return;
    update();
    m_ends->update();
}

WireHeat WireItem::heat() const
{
    return m_heat;
}

void WireItem::setLit(bool lit)
{
    if (std::exchange(m_lit, lit) == lit)
        return;
    update();
    m_ends->update();
}

bool WireItem::isLit() const
{
    return m_lit;
}

// The shape is at least as wide as anything painted.
QRectF WireItem::boundingRect() const
{
    return m_shape.boundingRect();
}

QPainterPath WireItem::shape() const
{
    return m_shape;
}

void WireItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    paintAlong(painter, m_route);
}

void WireItem::paintAlong(QPainter *painter, const QPolygonF &line) const
{
    const qreal core = wireCoreWidth(m_section);
    const bool dot = line.size() == 2 && line.first() == line.last();
    const auto stroke = [&](const QColor &color, qreal width) {
        painter->setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (dot)
            painter->drawPoint(line.first());
        else
            painter->drawPolyline(line);
    };
    painter->setBrush(Qt::NoBrush);
    // As wide as the lane, so that it never reaches a neighbour's edge.
    if (m_heat == WireHeat::Overloaded)
        stroke(Theme::overloadedColor(), kWireLaneWidth);
    else if (m_heat == WireHeat::Overheating)
        stroke(Theme::trippedColor(), kWireLaneWidth);
    if (isSelected() || m_lit) {
        // The white keeps the selection colour apart from an N wire's similar blue.
        const qreal outer = std::min(kWireLaneWidth, core + 2 * kWireSelectionWidth);
        stroke(Theme::selectionColor(), outer);
        stroke(Qt::white, core + 2 * kWireSelectionGap);
    } else {
        stroke(Theme::wireEdgeColor(m_conductor), core + kWireEdgeWidth);
    }
    stroke(Theme::conductorColor(m_conductor), core);
    if (m_conductor == Conductor::PE && !dot) {
        QPen stripes(Theme::earthStripeColor(), core, Qt::CustomDashLine, Qt::FlatCap,
                     Qt::RoundJoin);
        // Dash lengths are in pen widths.
        stripes.setDashPattern({ kEarthStripeLength / core, kEarthStripeLength / core });
        painter->setPen(stripes);
        painter->drawPolyline(line);
    }
}

QVariant WireItem::itemChange(GraphicsItemChange change, const QVariant &value)
{
    if (change == ItemSceneHasChanged) {
        if (auto *newScene = value.value<QGraphicsScene *>()) {
            newScene->addItem(m_currentLabel);
            newScene->addItem(m_ends);
        }
    } else if (change == ItemSelectedHasChanged) {
        m_ends->update();
    }
    return QGraphicsItem::itemChange(change, value);
}

QList<QRectF> WireItem::cores() const
{
    QList<QRectF> cores;
    for (qsizetype i = 1; i < m_route.size(); ++i) {
        cores << QRectF(m_route[i - 1], m_route[i])
                         .normalized()
                         .adjusted(-kWireCoreReach, -kWireCoreReach, kWireCoreReach,
                                   kWireCoreReach);
    }
    return cores;
}

QRectF WireItem::placeCurrentLabel(const QList<QRectF> &labels, const QList<QRectF> &obstacles,
                                   const QList<QRectF> &otherWires)
{
    QList<QLineF> segments;
    for (qsizetype i = 1; i < m_route.size(); ++i)
        segments << QLineF(m_route.at(i - 1), m_route.at(i));
    std::ranges::stable_sort(segments, std::ranges::greater(), &QLineF::length);
    const QRectF label = m_currentLabel->boundingRect();
    // Routes are orthogonal. From a segment's centre line to a label beside it.
    const auto aside = [&label](const QLineF &segment) {
        return segment.dy() == 0 ? QPointF(0, label.height() / 2 + kCurrentLabelAside)
                                 : QPointF(label.width() / 2 + kCurrentLabelAside, 0);
    };
    struct Spot
    {
        QPointF centre;
        bool beside; // moved off the wire to one side
    };
    QList<Spot> spots;
    QList<Spot> beside;
    for (const QLineF &segment : std::as_const(segments)) {
        const auto add = [&](QPointF spot) {
            spots << Spot{ spot, false };
            beside << Spot{ spot - aside(segment), true } << Spot{ spot + aside(segment), true };
        };
        // From the middle outwards while the label stays within the segment; on a segment shorter
        // than the label, only its middle.
        const bool horizontal = segment.dy() == 0;
        const qreal step = (horizontal ? label.width() : label.height()) + kCurrentLabelGap;
        const QPointF along = horizontal ? QPointF(step, 0) : QPointF(0, step);
        const int steps = std::max(0, int((segment.length() - step) / 2 / step));
        add(segment.center());
        for (int i = 1; i <= steps; ++i) {
            add(segment.center() + along * i);
            add(segment.center() - along * i);
        }
    }
    spots << beside;
    // Last, a label sliding along its segment's centre line, by half units up to the segment's end.
    for (const QLineF &segment : std::as_const(segments)) {
        const QPointF half = segment.dy() == 0 ? QPointF(0.5, 0) : QPointF(0, 0.5);
        for (int i = 1; i <= int(segment.length()); ++i)
            spots << Spot{ segment.center() + half * i, false }
                  << Spot{ segment.center() - half * i, false };
    }
    const auto covered = [&label](QPointF centre, const QList<QRectF> &rects) {
        const QRectF rect = label.translated(centre).adjusted(-kCurrentLabelGap, -kCurrentLabelGap,
                                                              kCurrentLabelGap, kCurrentLabelGap);
        qreal area = 0;
        for (const QRectF &r : rects) {
            const QRectF common = r & rect;
            area += common.width() * common.height();
        }
        return area;
    };
    // The label would read as another wire's: on the route, centred within half a lane of one;
    // beside it, over one.
    const auto onOtherWire = [&](const Spot &spot) {
        constexpr qreal reach = kWireLaneWidth / 2 - kWireCoreReach; // with the core, half a lane
        const QRectF area = spot.beside
                ? label.translated(spot.centre)
                : QRectF(spot.centre, QSizeF()).adjusted(-reach, -reach, reach, reach);
        return std::ranges::any_of(otherWires,
                                   [&area](const QRectF &wire) { return wire.intersects(area); });
    };
    // Covering a label is worst, then reading as another wire's; of equal spots the first. A spot
    // with none of these is the best there can be, so the first such spot wins.
    using Rank = std::tuple<qreal, bool, qreal>;
    Rank best(std::numeric_limits<qreal>::infinity(), true, 0);
    QPointF centre;
    for (const Spot &spot : std::as_const(spots)) {
        const Rank rank(covered(spot.centre, labels), onOtherWire(spot),
                        covered(spot.centre, obstacles));
        if (rank < best) {
            best = rank;
            centre = spot.centre;
        }
        if (best == Rank())
            break;
    }
    // Last resort, when every spot covers a label: out from beside the longest segment's middle, a
    // unit at a time, so that the label ends as near its wire as the labels allow.
    if (!segments.isEmpty() && covered(centre, labels) > 0) {
        const QLineF &longest = segments.first();
        const QPointF out = longest.dy() == 0 ? QPointF(0, -1) : QPointF(-1, 0);
        centre = longest.center() - aside(longest);
        while (covered(centre, labels) > 0)
            centre += out;
    }
    m_currentLabel->setPos(centre);
    return label.translated(centre);
}

WireEndsItem::WireEndsItem(const WireItem &wire)
    : m_wire(wire)
{
    setData(EditorScene::IdKey, QStringLiteral("wireEnds"));
    setZValue(WireItem::WireZ);
    setAcceptedMouseButtons(Qt::NoButton);
    hide();
}

void WireEndsItem::setEnds(const QList<QLineF> &ends)
{
    prepareGeometryChange();
    m_ends = ends;
    setVisible(!ends.isEmpty());
}

QString WireEndsItem::wireId() const
{
    return m_wire.data(EditorScene::IdKey).toString();
}

QRectF WireEndsItem::boundingRect() const
{
    return shape().boundingRect();
}

QPainterPath WireEndsItem::shape() const
{
    constexpr qreal reach = kWireHitWidth / 2;
    QPainterPath path;
    for (const QLineF &end : m_ends)
        path.addRect(
                QRectF(end.p1(), end.p2()).normalized().adjusted(-reach, -reach, reach, reach));
    return path;
}

// The line goes on past the body's edge, where the clip cuts it off straight: a round end there
// would show on the rest of the wire.
void WireEndsItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    for (const QLineF &end : m_ends) {
        if (end.isNull()) {
            m_wire.paintAlong(painter, { end.p1(), end.p2() });
            continue;
        }
        const qreal beyond = end.dy() > 0 ? kWireLaneWidth : -kWireLaneWidth;
        QRectF clip = QRectF(end.p1(), end.p2()).normalized();
        clip.adjust(-kWireLaneWidth, 0, kWireLaneWidth, 0);
        if (end.dy() > 0)
            clip.setTop(clip.top() - kWireLaneWidth);
        else
            clip.setBottom(clip.bottom() + kWireLaneWidth);
        painter->save();
        painter->setClipRect(clip, Qt::IntersectClip);
        m_wire.paintAlong(painter, { end.p1(), end.p2() + QPointF(0, beyond) });
        painter->restore();
    }
}

RailItem::RailItem(QString enclosurePath, const QRectF &rail)
    : m_path(std::move(enclosurePath))
    , m_rail(rail)
{
    setData(EditorScene::IdKey, QStringLiteral("rail"));
    setZValue(FrontZ);
    setAcceptedMouseButtons(Qt::NoButton);
}

void RailItem::setPrinted(bool printed)
{
    m_printed = printed;
    update();
}

QRectF RailItem::boundingRect() const
{
    return m_rail;
}

void RailItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    QSvgRenderer &renderer = m_printed ? printedRenderer(m_path) : svgRenderer(m_path);
    painter->save();
    painter->setClipRect(m_rail, Qt::IntersectClip);
    renderer.render(painter, QRectF(QPointF(0, 0), renderer.viewBoxF().size()));
    painter->restore();
}

PointItem::PointItem(QString wireId, qsizetype index)
    : m_wireId(std::move(wireId))
    , m_index(index)
{
    setData(EditorScene::IdKey, QStringLiteral("point"));
    setAcceptedMouseButtons(Qt::NoButton);
    setZValue(PointZ);
}

QString PointItem::wireId() const
{
    return m_wireId;
}

qsizetype PointItem::index() const
{
    return m_index;
}

QRectF PointItem::boundingRect() const
{
    return { -Radius, -Radius, 2 * Radius, 2 * Radius };
}

void PointItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    constexpr qreal radius = Radius - kPointEdgeWidth / 2;
    painter->setPen(QPen(kPointEdgeColor, kPointEdgeWidth));
    painter->setBrush(kPointColor);
    painter->drawEllipse(QPointF(), radius, radius);
}
