// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <optional>

class Project;

// A row of the parts list (ADR 0036), as data; the app makes its text.
struct PartsRow
{
    enum class Kind : std::uint8_t { Enclosure, Device, Load, Cable, Wire };
    Kind kind = Kind::Device;
    QString type{};           // Enclosure: enclosure id; Device: device type id; Load: load type id
    QString poles{};          // Device
    QJsonObject parameters{}; // Device: full rating parameters
    QStringList designations{};           // Device: by (row, module)
    int modules = 0;                      // Enclosure: its modules; Device: one device's width
    int quantity = 0;                     // Enclosure, Device, Load: pieces
    int power = 0;                        // Load: W; 0 for a socket
    int cores = 0;                        // Cable: its wires
    double section = 0;                   // Cable, Wire: mm²
    Material material = Material::Copper; // Cable, Wire
    Conductor conductor = Conductor::L;   // Wire: its colour
    double length = 0;                    // Cable, Wire: m, the exact sum
    std::optional<Product> product{};     // Device: the brand's first matching product
};

// brand "" is any brand: no products
[[nodiscard]] QList<PartsRow> partsList(const Project &project, const QString &brand);
// every brand with products, sorted case-insensitively
[[nodiscard]] QStringList productBrands(const Catalog &catalog);
// UTF-8 with BOM, ';' between fields, "\r\n" after each row; a field with ';', '"', CR or LF
// quoted, its '"' doubled
[[nodiscard]] QByteArray csvText(const QList<QStringList> &rows);
