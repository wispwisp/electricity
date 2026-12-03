// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/partslist.h"

#include "core/project.h"

#include <QSet>

#include <algorithm>
#include <climits>
#include <map>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

bool sameValue(const QJsonValue &a, const QJsonValue &b)
{
    return a.isDouble() && b.isDouble() ? a.toDouble() == b.toDouble() : a == b;
}

bool matches(const Product &product, const QString &brand, const PartsRow &row)
{
    if (product.brand != brand || product.type != row.type || product.poles != row.poles)
        return false;
    for (auto it = product.parameters.begin(); it != product.parameters.end(); ++it) {
        if (!sameValue(it.value(), row.parameters.value(it.key())))
            return false;
    }
    return true;
}

void addDeviceRows(const Project &project, const QString &brand, QList<PartsRow> &rows)
{
    QList<PlacedDevice> devices = project.devices();
    std::ranges::sort(devices, [](const PlacedDevice &a, const PlacedDevice &b) {
        return std::tie(a.row, a.module) < std::tie(b.row, b.module);
    });
    const qsizetype first = rows.size();
    for (const PlacedDevice &d : devices) {
        const auto group = std::find_if(rows.begin() + first, rows.end(), [&d](const PartsRow &r) {
            return r.type == d.type && r.poles == d.poles && r.parameters == d.parameters;
        });
        if (group != rows.end()) {
            group->designations << project.designation(d.id);
            ++group->quantity;
            continue;
        }
        PartsRow row;
        row.kind = PartsRow::Kind::Device;
        row.type = d.type;
        row.poles = d.poles;
        row.parameters = d.parameters;
        row.designations = { project.designation(d.id) };
        row.modules = project.moduleWidth(d);
        row.quantity = 1;
        rows.append(row);
    }
    if (brand.isEmpty())
        return;
    for (auto it = rows.begin() + first; it != rows.end(); ++it) {
        const auto product
                = std::ranges::find_if(project.catalog().products,
                                       [&](const Product &p) { return matches(p, brand, *it); });
        if (product != project.catalog().products.end())
            it->product = *product;
    }
}

void addBusbarRows(const Project &project, const QString &brand, QList<PartsRow> &rows)
{
    for (const BusbarType &type : project.catalog().busbars) {
        std::map<int, int> quantityByModules;
        for (const Busbar &b : project.busbars()) {
            if (b.type == type.id)
                ++quantityByModules[b.modules];
        }
        for (const auto &[modules, quantity] : quantityByModules) {
            PartsRow row;
            row.kind = PartsRow::Kind::Busbar;
            row.type = type.id;
            row.modules = modules;
            row.quantity = quantity;
            // the shortest product that is long enough; the first in catalog order on a tie
            int best = INT_MAX;
            for (const Product &p : project.catalog().products) {
                const int length = p.parameters.value(u"modules"_s).toInt();
                if (!brand.isEmpty() && p.brand == brand && p.type == type.id && length >= modules
                    && length < best) {
                    best = length;
                    row.product = p;
                }
            }
            rows.append(row);
        }
    }
}

void addLoadRows(const Project &project, const QString &brand, QList<PartsRow> &rows)
{
    for (const LoadType &type : project.catalog().loads) {
        if (!type.inPartsList)
            continue;
        std::map<int, int> quantityByPower;
        for (const PlacedLoad &l : project.loads()) {
            if (l.type == type.id)
                ++quantityByPower[l.power];
        }
        for (const auto &[power, quantity] : quantityByPower) {
            PartsRow row;
            row.kind = PartsRow::Kind::Load;
            row.type = type.id;
            row.power = power;
            row.quantity = quantity;
            // the power, if the product has one, must be the row's
            const auto product
                    = std::ranges::find_if(project.catalog().products, [&](const Product &p) {
                          return p.brand == brand && p.type == type.id
                                  && (!p.parameters.contains(u"power"_s)
                                      || p.parameters.value(u"power"_s).toInt() == power);
                      });
            if (!brand.isEmpty() && product != project.catalog().products.end())
                row.product = *product;
            rows.append(row);
        }
    }
}

bool hasLoadEnd(const Project &project, const Wire &w)
{
    return project.load(terminalObject(w.from)) || project.load(terminalObject(w.to));
}

// The cables and the wires, summed by their keys; the maps give the row order.
void addCableAndWireRows(const Project &project, QList<PartsRow> &rows)
{
    std::map<std::tuple<double, int, Material>, double> cables; // section, cores, material
    std::map<std::tuple<double, Conductor, Material>, double> wires;
    const auto addWire = [&wires](const Wire &w) {
        // L1 is brown like L, so one row holds both.
        const Conductor colour = w.conductor == Conductor::L1 ? Conductor::L : w.conductor;
        wires[{ w.section, colour, w.material }] += w.length;
    };
    QSet<QString> counted;
    for (const Wire &w : project.wires()) {
        if (counted.contains(w.id))
            continue;
        if (!hasLoadEnd(project, w)) {
            addWire(w);
            continue;
        }
        QList<const Wire *> cable;
        for (const QString &id : project.cableWires(w.from, w.to)) {
            cable.append(project.wire(id));
            counted.insert(id);
        }
        const bool uniform = std::ranges::all_of(cable, [&cable](const Wire *c) {
            return c->section == cable.first()->section && c->material == cable.first()->material;
        });
        if (uniform) {
            const Wire &first = *cable.first();
            cables[{ first.section, static_cast<int>(cable.size()), first.material }]
                    += first.length;
        } else {
            for (const Wire *c : cable)
                addWire(*c);
        }
    }
    for (const auto &[key, length] : cables) {
        PartsRow row;
        row.kind = PartsRow::Kind::Cable;
        std::tie(row.section, row.cores, row.material) = key;
        row.length = length;
        rows.append(row);
    }
    for (const auto &[key, length] : wires) {
        PartsRow row;
        row.kind = PartsRow::Kind::Wire;
        std::tie(row.section, row.conductor, row.material) = key;
        row.length = length;
        rows.append(row);
    }
}

QString csvField(const QString &field)
{
    if (!field.contains(u';') && !field.contains(u'"') && !field.contains(u'\r')
        && !field.contains(u'\n'))
        return field;
    QString quoted = field;
    quoted.replace(u'"', QStringLiteral("\"\""));
    return u'"' + quoted + u'"';
}

} // namespace

QList<PartsRow> partsList(const Project &project, const QString &brand)
{
    QList<PartsRow> rows;
    PartsRow enclosure;
    enclosure.kind = PartsRow::Kind::Enclosure;
    enclosure.type = project.enclosure().id;
    enclosure.modules = project.enclosure().modules;
    enclosure.quantity = 1;
    const auto product = std::ranges::find_if(project.catalog().products, [&](const Product &p) {
        return p.brand == brand && p.type == enclosure.type;
    });
    if (!brand.isEmpty() && product != project.catalog().products.end())
        enclosure.product = *product;
    rows.append(enclosure);
    addDeviceRows(project, brand, rows);
    addBusbarRows(project, brand, rows);
    addLoadRows(project, brand, rows);
    addCableAndWireRows(project, rows);
    return rows;
}

QStringList productBrands(const Catalog &catalog)
{
    QStringList brands;
    for (const Product &p : catalog.products) {
        if (!brands.contains(p.brand))
            brands << p.brand;
    }
    std::ranges::sort(brands, [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    return brands;
}

QByteArray csvText(const QList<QStringList> &rows)
{
    QString text;
    for (const QStringList &row : rows) {
        QStringList fields;
        for (const QString &field : row)
            fields << csvField(field);
        text += fields.join(u';') + QStringLiteral("\r\n");
    }
    return QByteArray("\xEF\xBB\xBF") + text.toUtf8();
}
