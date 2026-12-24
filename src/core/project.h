// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>

#include <array>
#include <cstdint>
#include <optional>

struct PlacedDevice
{
    QString id;             // stable "d<n>"; empty until added
    QString type;           // catalog device type id
    QString poles;          // variant label: "1P", "2P", "1P+N"
    QJsonObject parameters; // full rating parameters, e.g. {"curve":"C","ratedCurrent":16}
    int row = 0;
    int module = 0;
    std::optional<double> timeConstant{};        // s; none: the type's protection τ
    std::optional<double> relayUpper{};          // V; none: the type's
    std::optional<double> relayLower{};          // V
    std::optional<double> relayReconnectDelay{}; // s
    friend bool operator==(const PlacedDevice &, const PlacedDevice &) = default;
};

inline constexpr double MinDeviceTimeConstant = 1, MaxDeviceTimeConstant = 1000; // s
inline constexpr double MinRelayUpper = 220, MaxRelayUpper = 280;                // V
inline constexpr double MinRelayLower = 120, MaxRelayLower = 210;                // V
inline constexpr double MinReconnectDelay = 3, MaxReconnectDelay = 600;          // s

enum class Placement : std::uint8_t {
    Fits,
    Overlaps,
    PastRailEnd,
    NoRail,
    UnderBusbar, // a top terminal that holds two wires would lie under a comb busbar
    Invalid // unknown type or variant, or parameters that aren't exactly the type's allowed keys
            // and values
};

inline constexpr int MinBusbarModules = 2;

struct Busbar
{
    QString id;   // stable "b<n>"; empty until added
    QString type; // catalog busbar type id
    int row = 0;
    int module = 0; // the first module it covers
    int modules = MinBusbarModules;
    friend bool operator==(const Busbar &, const Busbar &) = default;
};

enum class BusbarPlacement : std::uint8_t {
    Fits,
    NoRail,       // row outside the enclosure
    PastRailEnd,  // module < 0 or module + modules > modulesPerRow()
    Overlaps,     // another busbar on the row shares a module
    TerminalFull, // a top terminal under it already holds two wires
    Invalid       // unknown type, or modules < MinBusbarModules
};

[[nodiscard]] PlacedDevice deviceFromPreset(const Preset &preset, int row, int module);
[[nodiscard]] QString ratingText(const PlacedDevice &device);   // "C16", "40 A"
[[nodiscard]] QString residualText(const PlacedDevice &device); // "30 mA", or "" without one

inline constexpr std::array<double, 6> WireSections{ 1.5, 2.5, 4, 6, 10, 16 };

inline constexpr double LoadWireLength = 15; // m
inline constexpr double MaxWireLength = 500; // m
inline constexpr qsizetype MaxWirePoints = 500;
inline constexpr double MaxPointCoordinate = 10000;
inline constexpr double BarsHeight = 76; // from the N bar's top to the enclosure's bottom edge
inline constexpr double MinAmpacity = 1, MaxAmpacity = 200;                   // A
inline constexpr double MinWireTimeConstant = 10, MaxWireTimeConstant = 1000; // s

struct Wire
{
    QString id;   // stable "w<n>"; empty until added
    QString from; // terminal id, the end clicked first
    QString to;
    double section = 2.5; // mm², one of WireSections
    Conductor conductor = Conductor::L;
    double length = 0.3; // m
    Material material = Material::Copper;
    std::optional<double> ampacity{};       // A; none: the catalog's for section and material
    std::optional<double> timeConstant{};   // s, heating; none: the catalog's wire time constant
    std::optional<QList<QPointF>> points{}; // drawn by hand, from `from` to `to`; none: automatic
    bool startedAutomatic = false; // drawn by hand now, but keeps its place in the automatic layout
    bool back = false;             // on the back of the panel; only a hand-drawn wire can be
    friend bool operator==(const Wire &, const Wire &) = default;
};

enum class WireCheck : std::uint8_t {
    Ok,
    UnknownTerminal,
    SameTerminal,
    TerminalFull,
    Duplicate,
    InvalidSection,
    InvalidLength,     // not in (0, MaxWireLength]
    NoAluminiumRating, // aluminium on a section without an aluminium rating (1.5 mm²)
    InvalidOverride,   // ampacity or timeConstant outside its range, or NaN
    InvalidPoints      // over MaxWirePoints, outside ±MaxPointCoordinate, NaN, or startedAutomatic
                       // or back without points
};

[[nodiscard]] QString terminalId(const QString &objectId, const QString &terminal); // "d1:N1"
[[nodiscard]] QString terminalObject(const QString &terminalId);                    // "d1"
[[nodiscard]] QString terminalName(const QString &terminalId);                      // "N1"

inline constexpr double LoadCaptionHeight = 9; // the band under a wired load's picture
inline constexpr double MinPowerFactor = 0.5;  // up to 1

// The band above a wired load's picture that its wires come in by, kept free of other loads.
inline constexpr double LoadEntryLaneHeight = 9;

struct PlacedLoad
{
    QString id;             // stable "l<n>"; empty until added
    QString type;           // catalog load type id
    QPointF position;       // top-left of the picture, scene units; unused while plugged in
    int power = 0;          // W; 0 for a socket
    QString socket;         // the socket a plug-in appliance is plugged into, "" if none
    int place = 0;          // 1 or 2 while plugged in, else 0
    double powerFactor = 1; // cos φ, inductive below 1
    friend bool operator==(const PlacedLoad &, const PlacedLoad &) = default;
};

enum class LoadPlacement : std::uint8_t {
    Fits,
    OnEnclosure, // the outline overlaps the enclosure
    Overlaps,    // the outline overlaps another load's outline, or one is in the other's entry lane
    PlaceTaken,  // the plug place already holds an appliance
    Invalid      // unknown type, type changed, power out of range, a plug into something that
                 // isn't a socket or by a load that doesn't plug in, place not 1 or 2
};

[[nodiscard]] PlacedLoad loadFromType(const LoadType &type, QPointF position); // default power

inline constexpr double DefaultSupplyVoltage = 230, MinSupplyVoltage = 100,
                        MaxSupplyVoltage = 300; // V
inline constexpr double DefaultLoopImpedance = 0.4, MinLoopImpedance = 0.01,
                        MaxLoopImpedance = 10; // Ω

struct SupplySettings
{
    double voltage = DefaultSupplyVoltage;   // V, the source's steady voltage
    double impedance = DefaultLoopImpedance; // Ω, loop impedance, on supply L (ADR 0007)
    QString upstreamCurve;                   // the stairwell breaker (ADR 0008)
    double upstreamRating = 0;               // A
    friend bool operator==(const SupplySettings &, const SupplySettings &) = default;
};

class Project : public QObject
{
    Q_OBJECT
public:
    static constexpr char DefaultEnclosureId[] = "enclosure-12"; // NOLINT(modernize-avoid-c-arrays)
    static constexpr char DefaultSupplyId[] = "supply-1p";       // NOLINT(modernize-avoid-c-arrays)
    static constexpr char ThreePhaseSupplyId[] = "supply-3p";    // NOLINT(modernize-avoid-c-arrays)
    // NOLINTNEXTLINE(modernize-avoid-c-arrays)
    static constexpr char ThreePhaseEnclosureId[] = "enclosure-24";

    explicit Project(const Catalog &catalog, QObject *parent = nullptr);

    [[nodiscard]] const Catalog &catalog() const;
    [[nodiscard]] const EnclosureType &enclosure() const;
    // enclosure modules / rows
    [[nodiscard]] int modulesPerRow() const;
    // insertion order
    [[nodiscard]] const QList<PlacedDevice> &devices() const;
    // nullptr if absent
    [[nodiscard]] const PlacedDevice *device(QStringView id) const;
    // variant modules, 0 if unknown
    [[nodiscard]] int moduleWidth(const PlacedDevice &device) const;
    // own, else the type's; 0 without protection
    [[nodiscard]] double timeConstant(const PlacedDevice &device) const;
    // the type's spec with the device's three values over it, recovery thresholds keeping the
    // type's gaps; none unless a voltage relay
    [[nodiscard]] std::optional<VoltageRelaySpec> relaySpec(const PlacedDevice &device) const;
    // s: the largest timeConstant() among devices whose type trips on heat (protection with a
    // tripFactor); 0 if none
    [[nodiscard]] double largestBreakerTimeConstant() const;
    // a device with the same id is ignored
    [[nodiscard]] Placement placement(const PlacedDevice &device) const;
    // insertion order
    [[nodiscard]] const QList<Busbar> &busbars() const;
    // nullptr if absent
    [[nodiscard]] const Busbar *busbar(QStringView id) const;
    // a busbar with the same id is ignored
    [[nodiscard]] BusbarPlacement busbarPlacement(const Busbar &busbar) const;
    // the device top terminals under it, in devices() order; a top terminal is one with y < 45 in
    // its 90-unit picture, under the busbar when its module (device.module + int(x / 18)) is
    // covered
    [[nodiscard]] QStringList busbarTerminals(const Busbar &busbar) const;
    // the busbar covering the terminal, or nullptr
    [[nodiscard]] const Busbar *busbarAt(const QString &terminalId) const;
    // wireCount, plus one under a busbar
    [[nodiscard]] int placesUsed(const QString &terminalId) const;
    // "" if absent
    [[nodiscard]] QString designation(QStringView id) const;
    // false if unknown, a device or a comb busbar would fall off or a bar hole with a wire would
    // not exist
    [[nodiscard]] bool fitsEnclosure(QStringView enclosureId) const;

    [[nodiscard]] const SupplyType &supply() const;
    [[nodiscard]] bool threePhase() const;
    // Takes the supply type and its default settings; false, nothing changed, if the id is unknown
    // or the project has devices, loads or wires. One changed() if the type differs.
    // No enclosureChanged(), which the scene redraws the supply on: for a project not yet shown.
    bool setSupply(const QString &supplyId);
    [[nodiscard]] const SupplySettings &supplySettings() const;
    // 230 V, 0.4 Ω, the catalog supply's breaker
    [[nodiscard]] SupplySettings defaultSupplySettings() const;
    // supply, N bar holes, PE bar holes, then each device's variant terminals in devices() order
    [[nodiscard]] QStringList terminalIds() const;
    [[nodiscard]] bool hasTerminal(const QString &terminalId) const;
    [[nodiscard]] std::optional<Conductor> terminalRole(const QString &terminalId) const;
    // 1 for a bar hole, 2 for other terminals, 0 if absent
    [[nodiscard]] int wireCapacity(const QString &terminalId) const;
    [[nodiscard]] int wireCount(const QString &terminalId) const;
    // The colour of a wire between these ends: in a three-phase project a single-phase load's L
    // is brown L, else the first end that tells (endConductor) decides, else the roles
    [[nodiscard]] Conductor conductorFor(const QString &from, const QString &to) const;
    // What a wire end tells about its conductor: its own L1, L2, L3, N or PE role, else the phase
    // or N of a wire on it, else of a wire on the other end of the same pole; none otherwise.
    [[nodiscard]] std::optional<Conductor> endConductor(const QString &terminalId) const;
    // insertion order
    [[nodiscard]] const QList<Wire> &wires() const;
    // nullptr if absent
    [[nodiscard]] const Wire *wire(QStringView id) const;
    // a wire with the same id is ignored, so an update can be checked
    [[nodiscard]] WireCheck wireCheck(const Wire &wire) const;
    [[nodiscard]] double ampacity(const Wire &wire) const;     // own, else catalog (0 if none)
    [[nodiscard]] double timeConstant(const Wire &wire) const; // own, else catalog's
    // terminal names of the stored device with this id that carry wires and that this
    // version of it lacks; in variant order
    [[nodiscard]] QStringList orphanedTerminals(const PlacedDevice &device) const;
    // false if a bar hole with a wire would not exist in that enclosure (or it is unknown)
    [[nodiscard]] bool keepsBarWires(QStringView enclosureId) const;

    // keeps a non-empty id; returns the id, "" if refused. index is the position in devices()
    // to insert at, -1 appends; any other index outside [0, devices().size()] is refused.
    QString addDevice(PlacedDevice device, qsizetype index = -1);
    bool removeDevice(QStringView id);
    // replaces the device with the same id
    bool updateDevice(const PlacedDevice &device);
    bool setEnclosure(const QString &enclosureId);
    // the same, moving exactly these loads with the bottom edge; an undo passes the loads its
    // change moved, as after a shrink a load beside the enclosure can be below the new bottom edge
    bool setEnclosure(const QString &enclosureId, const QStringList &movedLoadIds);
    // as setEnclosure(id, movedLoadIds), but puts these points back instead of moving them: an undo
    bool setEnclosure(const QString &enclosureId, const QStringList &movedLoadIds,
                      const QHash<QString, QList<QPointF>> &handPoints);
    // the points of the hand-drawn wires, by wire id
    [[nodiscard]] QHash<QString, QList<QPointF>> handPoints() const;

    // same id and index rules as addDevice, ids "b<n>"; returns the id, "" if refused
    QString addBusbar(Busbar busbar, qsizetype index = -1);
    bool removeBusbar(QStringView id);
    // replaces the busbar with the same id
    bool updateBusbar(const Busbar &busbar);

    // same id and index rules as addDevice; returns the id, "" if refused
    QString addWire(Wire wire, qsizetype index = -1);
    bool removeWire(QStringView id);
    // replaces the wire with the same id
    bool updateWire(const Wire &wire);

    // false (nothing changed) unless every number is in range and the curve and rating are allowed
    // values of the breaker type; one changed() if anything differs
    bool setSupplySettings(const SupplySettings &settings);

    // takes the source's enclosure, supply and its settings, devices, busbars, wires, loads and id
    // counters; the source uses the same catalog. One changed(), then enclosureChanged(), always.
    void replace(const Project &source);

    // ids of the stored wires in the cable of a wire between these ends, in wires() order; empty if
    // neither end is on a load
    [[nodiscard]] QStringList cableWires(const QString &from, const QString &to) const;
    // the cable's length (its first wire's), else LoadWireLength with a load end, else 0.3
    [[nodiscard]] double newWireLength(const QString &from, const QString &to) const;
    // sets every wire of that wire's cable; one changed(); false if the wire is unknown, has no
    // load end, or length is not in (0, MaxWireLength]
    bool setCableLength(QStringView wireId, double length);

    [[nodiscard]] const QList<PlacedLoad> &loads() const;       // insertion order
    [[nodiscard]] const PlacedLoad *load(QStringView id) const; // nullptr if absent
    // 1-based among the loads of its type in loads() order; 0 if absent
    [[nodiscard]] int loadNumber(QStringView id) const;
    // the picture's top-left: its position, or hanging from its socket's place
    [[nodiscard]] QPointF loadPosition(const PlacedLoad &load) const;
    [[nodiscard]] QRectF loadOutline(const PlacedLoad &load) const;
    // scene rect of a socket's plug place (1 or 2)
    [[nodiscard]] QRectF plugPlaceRect(const PlacedLoad &socket, int place) const;
    // ids of the appliances plugged into the socket, by place
    [[nodiscard]] QStringList pluggedInto(QStringView socketId) const;
    // a load with the same id is ignored, so a move can be checked
    [[nodiscard]] LoadPlacement loadPlacement(const PlacedLoad &load) const;
    // same id and index rules as addDevice; returns the id, "" if refused
    QString addLoad(PlacedLoad load, qsizetype index = -1);
    // removes its wires; a socket's appliances stay where they hung, unplugged
    bool removeLoad(QStringView id);
    bool updateLoad(const PlacedLoad &load);
    // ids of the unplugged loads whose outline top is at or below the enclosure's bottom edge, in
    // loads() order: the loads that follow the edge when the enclosure changes size
    [[nodiscard]] QStringList loadsBelowEnclosure() const;
    // false if moving the loads below the enclosure with its bottom edge would put one onto a load
    // that stays (or the two into each other's entry lane), or the enclosure is unknown
    [[nodiscard]] bool keepsLoadsClear(QStringView enclosureId) const;
    // the same, moving exactly these loads
    [[nodiscard]] bool keepsLoadsClear(QStringView enclosureId,
                                       const QStringList &movedLoadIds) const;

signals:
    void changed();          // after every successful mutation
    void enclosureChanged(); // after changed(), when the enclosure changed

private:
    bool changeEnclosure(const QString &enclosureId, const QStringList &movedLoadIds,
                         const QHash<QString, QList<QPointF>> *restored);
    [[nodiscard]] const EnclosureType *findEnclosure(QAnyStringView id) const;
    // the band above a wired load's picture, kept free of other loads; empty for a plug-in
    [[nodiscard]] QRectF entryLane(const PlacedLoad &load) const;
    // whether the load, moved down by dy, and the other overlap or one is in the other's entry lane
    [[nodiscard]] bool collides(const PlacedLoad &load, qreal dy, const PlacedLoad &other) const;
    // fitsEnclosure(), moving exactly these loads with the bottom edge
    [[nodiscard]] bool fitsEnclosure(QStringView enclosureId,
                                     const QStringList &movedLoadIds) const;

    const Catalog &m_catalog;
    const EnclosureType *m_enclosure;
    QString m_supplyId = QString::fromLatin1(DefaultSupplyId);
    SupplySettings m_supplySettings;
    QList<PlacedDevice> m_devices;
    QList<Busbar> m_busbars;
    QList<Wire> m_wires;
    QList<PlacedLoad> m_loads;
    int m_nextId = 1;
    int m_nextBusbarId = 1;
    int m_nextWireId = 1;
    int m_nextLoadId = 1;
};
