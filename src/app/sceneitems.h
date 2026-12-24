// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QFont>
#include <QGraphicsItem>
#include <QLineF>
#include <QList>
#include <QPainterPath>
#include <QPolygonF>
#include <QString>

#include <cstdint>
#include <optional>

enum class Conductor : std::uint8_t;
enum class WireHeat : std::uint8_t;
struct Busbar;
struct Catalog;
struct PlacedDevice;
struct PlacedLoad;
class QVariantAnimation;
class WireEndsItem;

// An SVG picture at its view-box size, with its scene id in data(0).
class PictureItem : public QGraphicsItem
{
public:
    PictureItem(QString path, const QString &id, QGraphicsItem *parent = nullptr);
    void setPath(const QString &path);
    void setPrinted(bool printed); // paints with printedRenderer()

    [[nodiscard]] QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    QString m_path;
    QSizeF m_size;
    bool m_printed = false;
};

// Text in the current palette's Text colour, read at paint time so it follows a theme switch, or
// in a fixed colour.
class TextItem : public QGraphicsItem
{
public:
    explicit TextItem(int pixelSize, QGraphicsItem *parent = nullptr);
    void setText(const QString &text);
    [[nodiscard]] QString text() const;
    void setColor(const QColor &color);

    [[nodiscard]] QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    QString m_text;
    QFont m_font;
    std::optional<QColor> m_color;
};

// A placed device: its variant picture and the rating on its label. The origin is the device's
// top-left corner. Its designation is a separate top-level item over the band above the device, so
// that it draws over the wires running up through it.
class DeviceItem : public QGraphicsItem
{
public:
    static constexpr qreal PlacedZ = 1;
    static constexpr qreal LabelZ = 1.75; // designations
    static constexpr qreal LiftedZ = 2;   // the drag preview and a device being moved
    // Room above a device for its designation; "QF10" fits over one 18-unit module.
    static constexpr qreal DesignationHeight = 9;
    static constexpr int DesignationPixelSize = 6;
    enum class DisplayLook : std::uint8_t { Dark, Passing, Waiting, CutOff };

    DeviceItem(const Catalog &catalog, const QString &id);
    ~DeviceItem() override;
    void setDevice(const PlacedDevice &device, const QString &designation);
    void setPrinted(bool printed); // designation in Qt::black
    [[nodiscard]] QString designation() const;
    [[nodiscard]] QString rating() const;
    void setRefused(bool refused);
    [[nodiscard]] bool isRefused() const;
    [[nodiscard]] QGraphicsItem *designationItem() const;
    void setOn(bool on); // repaints; a new item is off
    [[nodiscard]] bool isOn() const;
    // A red outline and "!" badge; going off while tripped drops the handle over 150 ms.
    void setTripped(bool tripped);
    [[nodiscard]] bool isTripped() const;
    [[nodiscard]] QRectF tripMarkRect() const;   // item coordinates; empty when not tripped
    [[nodiscard]] QRectF testButtonRect() const; // the picture's "test-button"; empty without one
    [[nodiscard]] QRectF handleRect() const;     // item coordinates, where the handle is drawn now
    // Item coordinates: where a press switches the device, the handle's on and off positions
    // together, so that the second click of a double click still finds the handle it moved.
    [[nodiscard]] QRectF switchRect() const;
    // The digits in the picture's "display" window of a voltage relay, green, amber or red by the
    // look; a device without a display ignores it.
    void setDisplay(const QString &text, DisplayLook look); // repaints
    [[nodiscard]] QString displayText() const;
    [[nodiscard]] DisplayLook displayLook() const;
    [[nodiscard]] QRectF displayRect() const; // item coordinates; empty without a display
    // A chip on the body below the handle slot; "" hides it.
    void setCurrentText(const QString &text);
    [[nodiscard]] QString currentText() const;
    [[nodiscard]] QRectF currentRect() const; // item coordinates; empty when hidden
    // An orange glow around the body, opacity ∝ level (0..1); 0 hides it.
    void setHeatLevel(double level);
    [[nodiscard]] double heatLevel() const;
    // Seen from behind: a plain housing instead of the face and everything on it.
    void setBack(bool back);

    // what it paints: the designation band, the body and the glow below it
    [[nodiscard]] QRectF boundingRect() const override;
    // the designation band and the body
    [[nodiscard]] QPainterPath shape() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

private:
    void placeDesignation();

    const Catalog &m_catalog;
    QString m_path;
    QSizeF m_size;
    QRectF m_label;         // the picture's "label" element
    QRectF m_residualLabel; // the picture's "residual-label" element
    QRectF m_handle;        // the picture's "handle" element, drawn on (up)
    QRectF m_testButton;
    QRectF m_display; // the picture's "display" element
    TextItem *m_designationItem;
    QVariantAnimation *m_drop;
    qreal m_travel = 1; // how far down the handle is, 0 on to 1 off
    QString m_rating;
    QString m_residual;
    QString m_current;
    QString m_displayText;
    DisplayLook m_displayLook = DisplayLook::Dark;
    double m_heatLevel = 0;
    bool m_back = false;
    bool m_refused = false;
    bool m_on = false;
    bool m_tripped = false;
};

// A placed comb busbar: its type's one-module cell picture once per module it covers, over the top
// terminals. The origin is the top-left of the slot of its first module.
class BusbarItem : public QGraphicsItem
{
public:
    // Over devices and wires, so that a wire running past doesn't take its presses; under
    // designations. WireZ would leave the two stacked by the order the items were made in.
    static constexpr qreal PlacedZ = 1.6;
    static constexpr qreal LiftedZ = 2; // the drag preview and a busbar being moved or stretched

    BusbarItem(const Catalog &catalog, const QString &id);
    void setBusbar(const Busbar &busbar); // its type and length
    void setRefused(bool refused);
    [[nodiscard]] bool isRefused() const;
    // item coordinates: the 4-unit-wide grab zone at the left or right end, as tall as the busbar
    [[nodiscard]] QRectF endRect(bool right) const;

    // the rail and the teeth, so that the rest of the device under it keeps its clicks
    [[nodiscard]] QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    const Catalog &m_catalog;
    QString m_path;
    QSizeF m_cell;
    QRectF m_band; // in a cell, from the top of the rail to the tips of the teeth
    int m_modules = 0;
    bool m_refused = false;
};

// A red outline and "!" badge over the supply picture while the stairwell breaker is tripped, as a
// child of the picture. Clicks go through to the picture.
class TripMarkItem : public QGraphicsItem
{
public:
    explicit TripMarkItem(QGraphicsItem *supply);

    [[nodiscard]] QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
};

// A placed load: its picture, the caption under a wired load, and for a socket faint outlines of
// its empty plug places and a cord to each plugged appliance. The origin is the picture's top-left.
class LoadItem : public QGraphicsItem
{
public:
    static constexpr qreal PlacedZ = 1;
    static constexpr qreal LiftedZ = 2;

    LoadItem(const Catalog &catalog, const QString &id);
    // places and cords in item coordinates
    void setLoad(const PlacedLoad &load, const QString &caption, const QList<QRectF> &emptyPlaces,
                 const QList<QLineF> &cords);
    // for paper: caption in Qt::black, no on/off button, no empty plug-place outlines
    void setPrinted(bool printed);
    [[nodiscard]] QString caption() const;
    [[nodiscard]] QList<QRectF> emptyPlaces() const;
    [[nodiscard]] QList<QLineF> cords() const;
    void setRefused(bool refused);
    [[nodiscard]] bool isRefused() const;
    // the caption as painted, centred in the caption band and never wider than it
    [[nodiscard]] QRectF captionRect() const;
    void setOn(bool on);
    [[nodiscard]] bool isOn() const;
    // Seen from behind: without its on/off button.
    void setBack(bool back);
    // item coordinates: the on/off button near the picture's bottom-right corner; empty for a
    // socket and from behind
    [[nodiscard]] QRectF buttonRect() const;
    // a warm glow for a light, a green halo otherwise
    void setRunning(bool running);
    [[nodiscard]] bool isRunning() const;
    // a lightning mark bottom-left in the picture, red when the fault is dangerous
    void setFault(bool faulted, bool dangerous);
    // item coordinates; empty without a fault
    [[nodiscard]] QRectF faultMarkRect() const;
    [[nodiscard]] bool isDangerous() const;
    // dims the picture and shows the burn mark; repaints
    void setBurned(bool burned);
    [[nodiscard]] bool isBurned() const;
    // item coordinates: centred in the picture, clear of the terminals, the button and the fault
    // mark; empty unless burned
    [[nodiscard]] QRectF burnMarkRect() const;

    // what it paints: the picture, the caption band, the empty places, the cords and, for a
    // switchable load, the glow
    [[nodiscard]] QRectF boundingRect() const override;
    // the picture and the caption band, so that an empty plug place doesn't take clicks
    [[nodiscard]] QPainterPath shape() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    void fitCaption();

    const Catalog &m_catalog;
    QString m_path;
    QSizeF m_size;
    QRectF m_band; // under the picture of a wired load, else empty
    QFont m_font;
    QString m_caption;
    QString m_shownCaption; // m_caption, elided if it can't fit even at the smallest scale
    qreal m_captionScale = 1;
    QList<QRectF> m_emptyPlaces;
    QList<QLineF> m_cords;
    bool m_back = false;
    bool m_refused = false;
    bool m_switchable = false;
    bool m_light = false;
    bool m_on = false;
    bool m_running = false;
    bool m_faulted = false;
    bool m_dangerous = false;
    bool m_burned = false;
    bool m_printed = false;
};

// The tutorial's ring: an amber outline just outside a scene rect, so that it hides nothing of what
// it marks, over everything but the wire tool's overlays. It is never under the mouse.
class RingItem : public QGraphicsItem
{
public:
    static constexpr qreal RingZ = 2.5; // above a device lifted for a move

    explicit RingItem(const QRectF &rect);

    [[nodiscard]] QRectF boundingRect() const override;
    [[nodiscard]] QPainterPath shape() const override; // empty
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    QRectF m_rect;
};

// A wire's current: light text on a dark chip, the same in both themes, centred on its position.
// Clicks go through to the wire under it.
class CurrentLabelItem : public QGraphicsItem
{
public:
    static constexpr qreal LabelZ = 1.8; // above wires and designations

    CurrentLabelItem();
    void setText(const QString &text); // "" hides it
    [[nodiscard]] QString text() const;
    // for paper: black text, a white chip with a thin black edge
    void setPrinted(bool printed);

    [[nodiscard]] QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    QString m_text;
    QFont m_font;
    bool m_printed = false;
};

// A wire along its route, which is in scene coordinates: a dark edge, the conductor colour and, on
// PE, yellow stripes; under them a halo while it is overloaded or overheating. Its current label is
// a separate top-level item, so that it draws over the other wires, and so are the ends it has on
// the elements while it runs behind them.
class WireItem : public QGraphicsItem
{
public:
    static constexpr qreal WireZ = 1.5;
    static constexpr qreal BehindZ = 0.2; // under everything but the enclosure

    explicit WireItem(const QString &id);
    ~WireItem() override;
    void setWire(const QPolygonF &route, Conductor conductor, double section);
    [[nodiscard]] QPolygonF route() const;
    [[nodiscard]] Conductor conductor() const;
    void setCurrentText(const QString &text); // "" hides the label
    [[nodiscard]] QString currentText() const;
    [[nodiscard]] CurrentLabelItem *currentLabel() const;
    // Whether the wire is on the side that isn't shown: then it runs behind the elements, and only
    // its ends, on the elements it joins, are drawn over them.
    void setBehind(bool behind, const QList<QLineF> &ends);
    [[nodiscard]] bool isBehind() const;
    // An orange (Overloaded) or red (Overheating) halo under the wire, conductor colour kept.
    void setHeat(WireHeat heat);
    [[nodiscard]] WireHeat heat() const;
    void setLit(bool lit); // drawn as when selected
    [[nodiscard]] bool isLit() const;
    // The route's segments, each with the width of a wire's core around it.
    [[nodiscard]] QList<QRectF> cores() const;
    // Puts the label on its route or beside it. Spots rank by how much of labels they cover, then
    // by whether the label would read as another wire's (centred on one of otherWires' cores, or
    // beside the route over one), then by how much of obstacles they cover; of equal spots, on the
    // route before beside it, on the longest segment first and nearest its middle, so after
    // setWire() on the middle of the longest segment. After all of those come spots sliding along
    // each segment from its middle, half a unit at a time to its end, which win only by ranking
    // better. When every spot covers a label, it steps out from beside the longest segment's middle
    // until it covers none. Returns the label's scene rect.
    QRectF placeCurrentLabel(const QList<QRectF> &labels, const QList<QRectF> &obstacles,
                             const QList<QRectF> &otherWires);

    [[nodiscard]] QRectF boundingRect() const override;
    // the route stroked at least 6 wide, for clicking
    [[nodiscard]] QPainterPath shape() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

private:
    friend class WireEndsItem;
    // As the wire looks now; a line without length is a round dot.
    void paintAlong(QPainter *painter, const QPolygonF &line) const;

    QPolygonF m_route;
    QPainterPath m_shape;
    Conductor m_conductor{};
    double m_section = 0;
    WireHeat m_heat{};
    bool m_lit = false;
    bool m_behind = false;
    CurrentLabelItem *m_currentLabel;
    WireEndsItem *m_ends;
};

// The ends of a wire that runs behind the elements, on the elements it joins. Clicks go through to
// the element; EditorScene::wireAt() finds the wire.
class WireEndsItem : public QGraphicsItem
{
public:
    explicit WireEndsItem(const WireItem &wire);
    void setEnds(const QList<QLineF> &ends); // none hides it
    [[nodiscard]] QString wireId() const;

    [[nodiscard]] QRectF boundingRect() const override;
    [[nodiscard]] QPainterPath shape() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    const WireItem &m_wire;
    QList<QLineF> m_ends;
};

// A DIN rail once more, over the wires that pass behind it: the enclosure's picture where the rail
// is, in scene coordinates.
class RailItem : public QGraphicsItem
{
public:
    static constexpr qreal FrontZ = 0.3; // over the wires behind, under the devices
    static constexpr qreal BackZ = 1.2;  // seen from the back, over the devices

    RailItem(QString enclosurePath, const QRectF &rail);
    void setPrinted(bool printed);

    [[nodiscard]] QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    QString m_path;
    QRectF m_rail;
    bool m_printed = false;
};

// A point of a wire while wires are drawn by hand: a dot centred on its position, light with a dark
// edge in both themes. HandPoints finds the one under the mouse, so it takes no presses itself.
class PointItem : public QGraphicsItem
{
public:
    static constexpr qreal Radius = 3;
    static constexpr qreal PointZ = 1.9;     // above wires and their labels
    static constexpr qreal SelectedZ = 1.95; // a selected wire's

    PointItem(QString wireId, qsizetype index);
    [[nodiscard]] QString wireId() const;
    [[nodiscard]] qsizetype index() const; // in EditorScene::wirePoints()

    [[nodiscard]] QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    QString m_wireId;
    qsizetype m_index;
};
