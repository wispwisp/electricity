// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QDate>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include <array>
#include <cstdint>
#include <optional>

enum class Conductor : std::uint8_t { L, N, PE, L1, L2, L3 };
inline constexpr std::array<Conductor, 3> Phases{ Conductor::L1, Conductor::L2, Conductor::L3 };

[[nodiscard]] bool isPhase(Conductor conductor);  // L, L1, L2 or L3
[[nodiscard]] QString phaseName(Conductor phase); // "L1"; "L" for L

struct TerminalSpec
{
    QString name;
    QPointF position;              // picture units
    std::optional<Conductor> role; // none for poles that real devices don't mark
    friend bool operator==(const TerminalSpec &, const TerminalSpec &) = default;
};

struct ContactSpec
{
    QString top, bottom; // terminal names a closed contact joins
    friend bool operator==(const ContactSpec &, const ContactSpec &) = default;
};

struct DeviceVariant
{
    QString poles;
    int modules = 0;
    QString picture;
    QList<TerminalSpec> terminals;
    QList<ContactSpec> contacts; // in catalog order
    QList<ContactSpec> links;    // always joined, whatever the switch (a relay's N)
};

struct InstantTripBand
{
    double lower = 0; // × In: from here a trip is reported as a short circuit
    double upper = 0; // × In: an instant (magnetic) trip (ADR 0008)
    friend bool operator==(const InstantTripBand &, const InstantTripBand &) = default;
};

struct ProtectionSpec
{
    double timeConstant = 0;               // s, of the heat state
    std::optional<double> tripFactor;      // thermal trip at (factor·In)²; none: never on heat
    QMap<QString, InstantTripBand> curves; // by curve letter; empty: no instant trip on current
    friend bool operator==(const ProtectionSpec &, const ProtectionSpec &) = default;
};

struct VoltageRelaySpec
{
    double upper = 0;          // V: opens at once above
    double lower = 0;          // V: opens below, after lowDelay
    double upperRecover = 0;   // V: normal again at or below
    double lowerRecover = 0;   // V: normal again at or above
    double lowDelay = 0;       // s
    double powerUpDelay = 0;   // s, from power arriving to closing
    double reconnectDelay = 0; // s, from the voltage being normal again to closing
    double noPower = 0;        // V: below it the relay has no power
    friend bool operator==(const VoltageRelaySpec &, const VoltageRelaySpec &) = default;
};

struct DeviceType
{
    QString id, name, description;
    QString designation;       // reference designation prefix, e.g. "QF"
    QJsonObject allowedValues; // parameter name -> array of allowed values
    QList<DeviceVariant> variants;
    std::optional<ProtectionSpec> protection;     // none: never trips, never heats
    std::optional<VoltageRelaySpec> voltageRelay; // none: not a voltage relay
    [[nodiscard]] const DeviceVariant *variant(QStringView poles) const; // nullptr if absent
};

struct BarType
{
    QString id;
    QString picture;
    double pitch = 0;
    QPointF terminal;
    Conductor role = Conductor::N;
};

struct SupplyType
{
    QString id;
    QString picture;
    QList<TerminalSpec> terminals;
    QString upstreamCurve;                 // the stairwell breaker on its L (ADR 0008); empty: none
    double upstreamRating = 0;             // A
    [[nodiscard]] bool threePhase() const; // has an L1 terminal
};

struct EnclosureType
{
    QString id;
    int modules = 0;
    int rows = 0;
    int nBarTerminals = 0;
    int peBarTerminals = 0;
    QString picture;
    QSizeF size; // the picture's view box
};

inline constexpr int MaxLoadPower = 15000; // W

// The terminals of a wired load: L N PE | L1 L2 L3 N PE | L1 L2 L3 PE
enum class LoadConnection : std::uint8_t { Single, Star, Delta };

struct LoadType
{
    QString id, name, description;
    QString caption; // wired loads: the caption word, e.g. "Lamp"; "" for plug-in
    QString picture;
    QSizeF size;               // the picture's view box
    int power = 0;             // default W; 0 for the socket
    double powerFactor = 1;    // default cos φ of a new load
    bool plugsIn = false;      // a plug-in appliance: no terminals, goes into a socket
    bool light = false;        // glows warm when it runs (the ceiling lamp)
    bool burnsOnSurge = false; // burns when on and above BurnVoltage
    bool inPartsList = false;  // bought with the installation (a lamp, a socket): a parts-list row
    QList<TerminalSpec> terminals; // wired loads: by connection(), with matching roles
    QList<QPointF> places;         // the socket's one or two plug places; empty for other loads
    [[nodiscard]] LoadConnection connection() const; // by the terminals
    [[nodiscard]] bool threePhase() const { return connection() != LoadConnection::Single; }
};

struct BusbarType
{
    QString id, name, description;
    QString picture; // one module's cell, tiled along the busbar
};

struct Preset
{
    QString id, group, name, purpose, type, poles;
    QJsonObject parameters;
    std::optional<double> wireSection;
    QString busbar;           // a busbar type id; empty for a device preset
    bool engineering = false; // shown only with engineering details on
    bool threePhase = false;  // shown only for a three-phase project
};

struct Product
{
    QString brand, series, model, article, type, poles;
    QJsonObject parameters;
    QString sourceUrl;
    QDate accessed;
};

enum class Material : std::uint8_t { Copper, Aluminium };

struct WireRating
{
    double section = 0;  // mm²
    double ampacity = 0; // A, Iz (ADR 0016)
};

struct Catalog
{
    QList<DeviceType> deviceTypes;
    QList<BarType> bars;
    QList<SupplyType> supplies;
    QList<EnclosureType> enclosures;
    QList<Preset> presets;
    QList<Product> products;
    QList<LoadType> loads;
    QList<BusbarType> busbars;
    double wireTimeConstant = 0; // s
    QList<WireRating> wireRatings;
    QList<WireRating> aluminiumRatings;
    [[nodiscard]] const DeviceType *deviceType(QStringView id) const; // nullptr if absent
    [[nodiscard]] const SupplyType *supply(QStringView id) const;     // nullptr if absent
    [[nodiscard]] const LoadType *loadType(QStringView id) const;     // nullptr if absent
    [[nodiscard]] const BusbarType *busbar(QStringView id) const;     // nullptr if absent
    [[nodiscard]] double ampacity(double section,
                                  Material material
                                  = Material::Copper) const; // A; 0 if the section has none
};

struct CatalogSources
{
    QByteArray devices, enclosures, presets, products, loads;
};

struct CatalogLoad
{
    Catalog catalog;
    QStringList errors;
};

CatalogLoad loadCatalog(const CatalogSources &sources);

// The catalog shipped inside the executable (resources/catalog/*.json).
CatalogSources embeddedCatalogSources();
// Loaded on first use; a broken embedded catalog is a build defect and aborts with every error.
const Catalog &embeddedCatalog();
