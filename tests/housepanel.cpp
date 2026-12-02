// SPDX-License-Identifier: GPL-3.0-or-later
#include "housepanel.h"

#include "core/catalog.h"
#include "core/project.h"

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

// A wrong fixture must fail loudly, whatever the build type.
void must(bool ok, const QString &what)
{
    if (!ok)
        qFatal("house panel: %s", qPrintable(what));
}

void addDevice(Project &project, const char *id, const char *preset, int row, int module)
{
    for (const Preset &p : embeddedCatalog().presets) {
        if (p.id != QLatin1StringView(preset))
            continue;
        PlacedDevice device = deviceFromPreset(p, row, module);
        device.id = QString::fromLatin1(id);
        must(project.addDevice(device) == device.id, QString::fromLatin1(id));
        return;
    }
    must(false, u"unknown preset %1"_s.arg(QLatin1StringView(preset)));
}

void addWire(Project &project, const QString &from, const QString &to, double section = 6)
{
    Wire wire{ {}, from, to, section, project.conductorFor(from, to) };
    wire.length = project.newWireLength(from, to);
    must(!project.addWire(wire).isEmpty(), from + u" -> "_s + to);
}

void addLoad(Project &project, const char *id, const char *type, double x,
             const QString &socket = {}, int place = 0)
{
    const LoadType *loadType = embeddedCatalog().loadType(QString::fromLatin1(type));
    must(loadType != nullptr, QLatin1StringView(type));
    PlacedLoad load = loadFromType(*loadType, { x, 394 });
    load.id = QString::fromLatin1(id);
    load.socket = socket;
    load.place = place;
    must(project.addLoad(load) == load.id, load.id);
}

} // namespace

void addHousePanel(Project &project, bool relays)
{
    must(project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)), u"supply"_s);
    must(project.setEnclosure(QString::fromLatin1(Project::ThreePhaseEnclosureId)), u"enclosure"_s);

    addDevice(project, "d1", "breaker-3p-c25", 0, 0);
    if (relays) {
        addDevice(project, "d2", "voltage-relay-63", 0, 3);
        addDevice(project, "d3", "voltage-relay-63", 0, 5);
        addDevice(project, "d4", "voltage-relay-63", 0, 7);
    }
    addDevice(project, "d5", "rcd-4p-40-30", 1, 0);
    addDevice(project, "d6", "breaker-3p-c16", 1, 4);
    addDevice(project, "d7", "breaker-1p-c10", 1, 7);
    addDevice(project, "d8", "breaker-1p-c16", 1, 8);
    addDevice(project, "d9", "breaker-1p-c16", 1, 9);
    addDevice(project, "d10", "breaker-1p-c16", 1, 10);
    addDevice(project, "d11", "breaker-1p-c16", 1, 11);

    const auto wires = [&](std::initializer_list<std::pair<const char *, const char *>> list,
                           double section = 6) {
        for (const auto &[from, to] : list)
            addWire(project, QLatin1StringView(from), QLatin1StringView(to), section);
    };
    wires({ { "supply:L1", "d1:1" }, { "supply:L2", "d1:3" }, { "supply:L3", "d1:5" } });
    if (relays) {
        wires({ { "supply:N", "d2:N1" },
                { "d2:N1", "d3:N1" },
                { "d3:N1", "d4:N1" },
                { "d1:2", "d2:1" },
                { "d1:4", "d3:1" },
                { "d1:6", "d4:1" },
                { "d2:2", "d5:1" },
                { "d3:2", "d5:3" },
                { "d4:2", "d5:5" },
                { "d4:N2", "d5:N1" } });
    } else {
        wires({ { "supply:N", "d5:N1" },
                { "d1:2", "d5:1" },
                { "d1:4", "d5:3" },
                { "d1:6", "d5:5" } });
    }
    wires({ { "d5:2", "d6:1" },
            { "d6:1", "d7:1" },
            { "d7:1", "d8:1" },
            { "d5:4", "d6:3" },
            { "d6:3", "d9:1" },
            { "d9:1", "d11:1" },
            { "d5:6", "d6:5" },
            { "d6:5", "d10:1" },
            { "d5:N2", "nbar:1" },
            { "supply:PE", "pebar:1" } });

    addLoad(project, "l1", "ceiling-lamp", 0);
    addLoad(project, "l2", "ceiling-lamp", 45);
    addLoad(project, "l3", "socket", 94.5);
    addLoad(project, "l4", "kettle", 0, u"l3"_s, 1);
    addLoad(project, "l5", "socket", 175.5);
    addLoad(project, "l6", "tv", 0, u"l5"_s, 1);
    addLoad(project, "l7", "socket", 256.5);
    addLoad(project, "l8", "kettle", 0, u"l7"_s, 1);
    addLoad(project, "l9", "heater", 0, u"l7"_s, 2);
    addLoad(project, "l10", "socket", 337.5);
    addLoad(project, "l11", "cooktop-3p", 418.5);

    // N and PE of each line from the bar holes 2-7; the lamps share one line
    const auto line = [&](int hole, const char *breaker, const char *first, const char *second,
                          double section) {
        const QString n = u"nbar:%1"_s.arg(hole), pe = u"pebar:%1"_s.arg(hole);
        const QString a = QLatin1StringView(first);
        addWire(project, QLatin1StringView(breaker), a + u":L"_s, section);
        addWire(project, n, a + u":N"_s, section);
        addWire(project, pe, a + u":PE"_s, section);
        if (second) {
            const QString b = QLatin1StringView(second);
            addWire(project, a + u":L"_s, b + u":L"_s, section);
            addWire(project, a + u":N"_s, b + u":N"_s, section);
            addWire(project, a + u":PE"_s, b + u":PE"_s, section);
        }
    };
    line(2, "d7:2", "l1", "l2", 1.5);
    line(3, "d8:2", "l3", nullptr, 2.5);
    line(4, "d9:2", "l5", nullptr, 2.5);
    line(5, "d10:2", "l7", nullptr, 2.5);
    line(6, "d11:2", "l10", nullptr, 2.5);
    wires({ { "d6:2", "l11:L1" },
            { "d6:4", "l11:L2" },
            { "d6:6", "l11:L3" },
            { "nbar:7", "l11:N" },
            { "pebar:7", "l11:PE" } },
          2.5);
}

QStringList housePanelOn()
{
    return { u"d1"_s,  u"d5"_s,  u"d6"_s, u"d7"_s, u"d8"_s, u"d9"_s,
             u"d10"_s, u"d11"_s, u"l4"_s, u"l6"_s, u"l8"_s, u"l9"_s };
}

bool within(double actual, double expected)
{
    if (std::abs(actual - expected) <= std::max(0.01 * expected, 0.001))
        return true;
    qWarning("%.12g, expected %.12g", actual, expected);
    return false;
}

void shortenWires(Project &project)
{
    SupplySettings supply = project.supplySettings();
    supply.impedance = MinLoopImpedance;
    if (!project.setSupplySettings(supply))
        qFatal("supply settings refused");
    const QList<Wire> wires = project.wires();
    for (Wire wire : wires) {
        wire.length = 0.3;
        if (!project.updateWire(wire))
            qFatal("length of %s refused", qPrintable(wire.id));
    }
}
