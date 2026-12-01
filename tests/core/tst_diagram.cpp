// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/diagram.h"
#include "core/project.h"

#include <QtTest>

#include <algorithm>
#include <cmath>
#include <complex>

using namespace Qt::StringLiterals;

namespace {

// ratedCurrent 0 keeps the preset's
QString addDevice(Project &project, const char *presetId, int row, int module, int ratedCurrent = 0)
{
    for (const Preset &p : embeddedCatalog().presets) {
        if (p.id == QLatin1StringView(presetId)) {
            PlacedDevice device = deviceFromPreset(p, row, module);
            if (ratedCurrent > 0)
                device.parameters[u"ratedCurrent"_s] = ratedCurrent;
            const QString id = project.addDevice(device);
            if (id.isEmpty())
                qFatal("device refused: %s at %d, %d", presetId, row, module);
            return id;
        }
    }
    qFatal("unknown preset %s", presetId);
}

// power 0 keeps the type's default
QString addLoad(Project &project, const char *type, QPointF position, int power = 0)
{
    const LoadType *t = embeddedCatalog().loadType(QString::fromLatin1(type));
    if (!t)
        qFatal("unknown load type %s", type);
    PlacedLoad load = loadFromType(*t, position);
    if (power > 0)
        load.power = power;
    const QString id = project.addLoad(load);
    if (id.isEmpty())
        qFatal("load refused: %s at %g, %g", type, position.x(), position.y());
    return id;
}

QString plugIn(Project &project, const char *type, const QString &socket, int place)
{
    PlacedLoad load = loadFromType(*embeddedCatalog().loadType(QString::fromLatin1(type)), {});
    load.socket = socket;
    load.place = place;
    const QString id = project.addLoad(load);
    if (id.isEmpty())
        qFatal("plug refused: %s into %s", type, qPrintable(socket));
    return id;
}

QString addWire(Project &project, const QString &from, const QString &to, double length,
                double section)
{
    const QString id = project.addWire(
            Wire{ {}, from, to, section, project.conductorFor(from, to), length });
    if (id.isEmpty())
        qFatal("wire refused: %s -> %s", qPrintable(from), qPrintable(to));
    return id;
}

// One cable of three wires from the L, N and PE terminals to the load's
void addCable(Project &project, const QString &l, const QString &n, const QString &pe,
              const QString &load, double length, double section)
{
    addWire(project, l, load + u":L"_s, length, section);
    addWire(project, n, load + u":N"_s, length, section);
    addWire(project, pe, load + u":PE"_s, length, section);
}

// The wire with these ends, in either direction
QString wireBetween(const Project &project, const QString &from, const QString &to)
{
    for (const Wire &w : project.wires()) {
        if ((w.from == from && w.to == to) || (w.from == to && w.to == from))
            return w.id;
    }
    qFatal("no wire %s -> %s", qPrintable(from), qPrintable(to));
}

// The relay tutorial panel of addRelayTutorialPanel and addTutorialLoads (tests/gui), with the same
// ids: d1 QF1 2P C40 (0, 0), d6 KV1 (0, 2), d2 QD1 (0, 4), d3 QF2 C10 (0, 6), d4 QF3 C16 (0, 7),
// d5 QF4 C16 (0, 8), panel wires 0.3 m. With loads: lamps l1 and l2 on QF2 (1.5 mm²), sockets l3
// and l4 on QF3 with l7 TV and l8 air conditioner, sockets l5 and l6 on QF4 with l9 kettle and l10
// microwave in l5 (2.5 mm²); every load wire 15 m.
void relayTutorialPanel(Project &project, bool withLoads = true)
{
    addDevice(project, "breaker-2p-c40", 0, 0);
    addDevice(project, "rcd-2p-40-30", 0, 4);
    addDevice(project, "breaker-1p-c10", 0, 6);
    addDevice(project, "breaker-1p-c16", 0, 7);
    addDevice(project, "breaker-1p-c16", 0, 8);
    addDevice(project, "voltage-relay-63", 0, 2);
    struct Ends
    {
        const char *from;
        const char *to;
        double section;
    };
    for (const Ends &ends :
         { Ends{ "supply:L", "d1:1", 10 }, Ends{ "supply:N", "d1:3", 10 },
           Ends{ "d1:2", "d6:1", 10 }, Ends{ "d1:4", "d6:N1", 10 }, Ends{ "d6:2", "d2:1", 10 },
           Ends{ "d6:N2", "d2:N1", 10 }, Ends{ "d2:2", "d3:1", 6 }, Ends{ "d3:1", "d4:1", 6 },
           Ends{ "d4:1", "d5:1", 6 }, Ends{ "d2:N2", "nbar:1", 10 },
           Ends{ "supply:PE", "pebar:1", 10 } })
        addWire(project, QString::fromLatin1(ends.from), QString::fromLatin1(ends.to), 0.3,
                ends.section);
    if (!withLoads)
        return;
    addLoad(project, "ceiling-lamp", QPointF(0, 270));
    addLoad(project, "ceiling-lamp", QPointF(45, 270));
    addLoad(project, "socket", QPointF(94.5, 270));
    addLoad(project, "socket", QPointF(175.5, 270));
    addLoad(project, "socket", QPointF(256.5, 270));
    addLoad(project, "socket", QPointF(337.5, 270));
    plugIn(project, "tv", u"l3"_s, 1);
    plugIn(project, "air-conditioner", u"l4"_s, 1);
    plugIn(project, "kettle", u"l5"_s, 1);
    plugIn(project, "microwave", u"l5"_s, 2);
    addCable(project, u"d3:2"_s, u"nbar:2"_s, u"pebar:2"_s, u"l1"_s, LoadWireLength, 1.5);
    addCable(project, u"l1:L"_s, u"l1:N"_s, u"l1:PE"_s, u"l2"_s, LoadWireLength, 1.5);
    addCable(project, u"d4:2"_s, u"nbar:3"_s, u"pebar:3"_s, u"l3"_s, LoadWireLength, 2.5);
    addCable(project, u"l3:L"_s, u"l3:N"_s, u"l3:PE"_s, u"l4"_s, LoadWireLength, 2.5);
    addCable(project, u"d5:2"_s, u"nbar:4"_s, u"pebar:4"_s, u"l5"_s, LoadWireLength, 2.5);
    addCable(project, u"l5:L"_s, u"l5:N"_s, u"l5:PE"_s, u"l6"_s, LoadWireLength, 2.5);
}

bool near(double actual, double expected)
{
    return std::abs(actual - expected) <= 1e-9;
}

// The line of the device's node; aborts if it has none.
DiagramLine lineOf(const Diagram &diagram, const QString &deviceId)
{
    const int node = nodeOf(diagram, deviceId);
    if (node < 0 || diagram.nodes[node].line < 0)
        qFatal("no line on %s", qPrintable(deviceId));
    return diagram.lines[diagram.nodes[node].line];
}

QStringList lineDevices(const Diagram &diagram)
{
    QStringList devices;
    for (const DiagramLine &l : diagram.lines)
        devices << l.device;
    return devices;
}

DiagramWarning W(DiagramWarning::Kind kind, const QStringList &objects, int line = -1)
{
    DiagramWarning w;
    w.kind = kind;
    w.objects = objects;
    w.line = line;
    return w;
}

DiagramWarning N(int line, const QStringList &bypassed, const QStringList &through)
{
    DiagramWarning w;
    w.kind = DiagramWarning::Kind::NeutralMismatch;
    w.line = line;
    w.bypassed = bypassed;
    w.through = through;
    return w;
}

QList<DiagramWarning> warningList(std::initializer_list<DiagramWarning> list)
{
    return list;
}

} // namespace

class TestDiagram : public QObject
{
    Q_OBJECT
private slots:
    void tutorialTree();
    void tutorialLines();
    void feedIntoBottomTerminals();
    void spareBreakers();
    void emptySocketLine();
    void loadOnRcdOutput();
    void powerFactorSetsCurrent();
    void missingPeIsTwoCores();
    void mixedSectionCable();
    void aluminiumCable();
    void supplyVoltageSetsCurrent();
    void emptyProject();
    void bypassedRelay();
    void loopBackUpstream();
    void twoBreakersFeedOneLine();
    void loadBetweenTwoLines();
    void lineToNeutral();
    void shortAtSocketIsLineToNeutral();
    void supplyJoinedToNeutral();
    void swappedLoad();
    void noFeedDevice();
    void noFeedLoads();
    void neutralBypassesRcd();
    void neutralBypassesRcdForOneLoad();
    void neutralBypassesTwoPoleBreaker();
    void neutralBypassesRcbo();
    void lightingOutsideRcd();
    void twoRcdsShareNBar();
    void relayNeutralNotChecked();
    void lineWithoutNeutral();
    void lineToEarth();
    void spareLineToEarth();
    void loadEarthOnLine();
    void supplyJoinedToEarth();
    void swappedMainIsPhaseOnNeutral();
    void swappedAtRcdInput();
    void supplyOnDeviceNeutral();
    void loadOnSupplyAndLineWarnsOnce();
    void busbarGivesSameTreeAsJumpers();
};

void TestDiagram::tutorialTree()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.nodes.size(), 7);
    for (const QString &id : { u"d1"_s, u"d2"_s, u"d3"_s, u"d4"_s, u"d5"_s, u"d6"_s })
        QVERIFY(nodeOf(d, id) != -1);
    QCOMPARE(d.nodes[0].device, QString());
    QCOMPARE(d.nodes[0].children, QList<int>({ nodeOf(d, u"d1"_s) }));
    QCOMPARE(d.nodes[nodeOf(d, u"d1"_s)].children, QList<int>({ nodeOf(d, u"d6"_s) }));
    QCOMPARE(d.nodes[nodeOf(d, u"d6"_s)].children, QList<int>({ nodeOf(d, u"d2"_s) }));
    QCOMPARE(d.nodes[nodeOf(d, u"d2"_s)].children,
             QList<int>({ nodeOf(d, u"d3"_s), nodeOf(d, u"d4"_s), nodeOf(d, u"d5"_s) }));
    for (const QString &id : { u"d3"_s, u"d4"_s, u"d5"_s }) {
        QVERIFY(nodeOf(d, id) > 0);
        QVERIFY(d.nodes[nodeOf(d, id)].children.isEmpty());
    }
}

void TestDiagram::tutorialLines()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    const Diagram d = traceDiagram(project);
    QCOMPARE(lineDevices(d), QStringList({ u"d3"_s, u"d4"_s, u"d5"_s }));
    for (const DiagramLine &l : d.lines)
        QVERIFY(l.ownBreaker);
    for (const QString &id : { u"d1"_s, u"d2"_s, u"d3"_s, u"d4"_s, u"d5"_s, u"d6"_s })
        QVERIFY(nodeOf(d, id) != -1);
    QCOMPARE(d.nodes[nodeOf(d, u"d3"_s)].line, 0);
    QCOMPARE(d.nodes[nodeOf(d, u"d4"_s)].line, 1);
    QCOMPARE(d.nodes[nodeOf(d, u"d5"_s)].line, 2);
    QCOMPARE(d.nodes[0].line, -1);
    for (const QString &id : { u"d1"_s, u"d2"_s, u"d6"_s })
        QCOMPARE(d.nodes[nodeOf(d, id)].line, -1);

    const DiagramLine &lamps = d.lines[0];
    QCOMPARE(lamps.loads, QStringList({ u"l1"_s, u"l2"_s }));
    QCOMPARE(lamps.appliances, QStringList());
    QCOMPARE(lamps.cables,
             QList<DiagramCable>({ DiagramCable{ { 1.5, 1.5, 1.5 }, Material::Copper } }));
    QVERIFY(near(lamps.length, 30));
    QVERIFY(near(lamps.power, 20));
    QVERIFY(near(lamps.current, 20 / 230.0));

    const DiagramLine &sockets = d.lines[1];
    QCOMPARE(sockets.loads, QStringList({ u"l3"_s, u"l4"_s }));
    QCOMPARE(sockets.appliances, QStringList({ u"l7"_s, u"l8"_s }));
    QCOMPARE(sockets.cables,
             QList<DiagramCable>({ DiagramCable{ { 2.5, 2.5, 2.5 }, Material::Copper } }));
    QVERIFY(near(sockets.length, 30));
    QVERIFY(near(sockets.power, 1120));
    QVERIFY(near(sockets.current, 1120 / 230.0));

    const DiagramLine &kitchen = d.lines[2];
    QCOMPARE(kitchen.loads, QStringList({ u"l5"_s, u"l6"_s }));
    QCOMPARE(kitchen.appliances, QStringList({ u"l9"_s, u"l10"_s }));
    QVERIFY(near(kitchen.length, 30));
    QVERIFY(near(kitchen.power, 3200));
    QVERIFY(near(kitchen.current, 3200 / 230.0));

    QVERIFY(near(d.feedSection, 10));
    QCOMPARE(d.feedMaterial, Material::Copper);
    QVERIFY(near(d.power, 4340));
    QVERIFY(near(d.current, 4340 / 230.0));
    QVERIFY(d.warnings.isEmpty());
}

void TestDiagram::feedIntoBottomTerminals()
{
    Project project(embeddedCatalog());
    addDevice(project, "breaker-1p-c16", 0, 0);
    addWire(project, u"supply:L"_s, u"d1:2"_s, 0.3, 10);
    addWire(project, u"supply:N"_s, u"nbar:1"_s, 0.3, 10);
    addWire(project, u"supply:PE"_s, u"pebar:1"_s, 0.3, 10);
    addLoad(project, "socket", QPointF(94.5, 270));
    addCable(project, u"d1:1"_s, u"nbar:2"_s, u"pebar:2"_s, u"l1"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QVERIFY(nodeOf(d, u"d1"_s) != -1);
    QCOMPARE(d.nodes[0].children, QList<int>({ nodeOf(d, u"d1"_s) }));
    QCOMPARE(lineDevices(d), QStringList({ u"d1"_s }));
    QCOMPARE(d.lines[0].loads, QStringList({ u"l1"_s }));
    QVERIFY(d.warnings.isEmpty());
}

void TestDiagram::spareBreakers()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project, false);
    const Diagram d = traceDiagram(project);
    QCOMPARE(lineDevices(d), QStringList({ u"d3"_s, u"d4"_s, u"d5"_s }));
    for (const DiagramLine &l : d.lines) {
        QVERIFY(l.loads.isEmpty());
        QVERIFY(l.ownBreaker);
        QCOMPARE(l.power, 0.0);
    }
}

void TestDiagram::emptySocketLine()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeLoad(u"l7"));
    QVERIFY(project.removeLoad(u"l8"));
    const Diagram d = traceDiagram(project);
    QCOMPARE(lineDevices(d), QStringList({ u"d3"_s, u"d4"_s, u"d5"_s }));
    const DiagramLine sockets = lineOf(d, u"d4"_s);
    QCOMPARE(sockets.loads, QStringList({ u"l3"_s, u"l4"_s }));
    QCOMPARE(sockets.appliances, QStringList());
    QCOMPARE(sockets.power, 0.0);
    QCOMPARE(sockets.current, 0.0);
}

void TestDiagram::loadOnRcdOutput()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    addLoad(project, "socket", QPointF(418.5, 270));
    addCable(project, u"d2:2"_s, u"nbar:5"_s, u"pebar:5"_s, u"l11"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QVERIFY(nodeOf(d, u"d2"_s) != -1);
    QCOMPARE(d.nodes[nodeOf(d, u"d2"_s)].line, 0);
    QCOMPARE(lineDevices(d), QStringList({ u"d2"_s, u"d3"_s, u"d4"_s, u"d5"_s }));
    QVERIFY(!d.lines[0].ownBreaker);
    QCOMPARE(d.lines[0].loads, QStringList({ u"l11"_s }));
    QVERIFY(near(d.power, 4340));
    QVERIFY(near(d.current, 4340 / 230.0));
}

void TestDiagram::powerFactorSetsCurrent()
{
    Project project(embeddedCatalog());
    addDevice(project, "breaker-2p-c40", 0, 0);
    addDevice(project, "breaker-1p-c32", 0, 2);
    addWire(project, u"supply:L"_s, u"d1:1"_s, 0.3, 10);
    addWire(project, u"supply:N"_s, u"d1:3"_s, 0.3, 10);
    addWire(project, u"supply:PE"_s, u"pebar:1"_s, 0.3, 10);
    addWire(project, u"d1:2"_s, u"d2:1"_s, 0.3, 10);
    addWire(project, u"d1:4"_s, u"nbar:1"_s, 0.3, 10);
    const QString cooktop = addLoad(project, "cooktop", QPointF(94.5, 270), 7000);
    PlacedLoad load = *project.load(cooktop);
    load.powerFactor = 0.8;
    QVERIFY(project.updateLoad(load));
    addLoad(project, "ceiling-lamp", QPointF(0, 270));
    addCable(project, u"d2:2"_s, u"nbar:2"_s, u"pebar:2"_s, u"l1"_s, 20, 6);
    addCable(project, u"l1:L"_s, u"l1:N"_s, u"l1:PE"_s, u"l2"_s, 5, 1.5);
    const Diagram d = traceDiagram(project);
    const DiagramLine line = lineOf(d, u"d2"_s);
    QVERIFY(near(line.power, 7010));
    QVERIFY(near(line.current, std::abs(std::complex<double>(7010, 5250)) / 230));
    QCOMPARE(line.cables,
             QList<DiagramCable>({ DiagramCable{ { 6, 6, 6 }, Material::Copper },
                                   DiagramCable{ { 1.5, 1.5, 1.5 }, Material::Copper } }));
    QVERIFY(near(line.length, 25));
}

void TestDiagram::missingPeIsTwoCores()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"pebar:2"_s, u"l1:PE"_s)));
    const DiagramLine lamps = lineOf(traceDiagram(project), u"d3"_s);
    QCOMPARE(lamps.cables,
             QList<DiagramCable>({ DiagramCable{ { 1.5, 1.5 }, Material::Copper },
                                   DiagramCable{ { 1.5, 1.5, 1.5 }, Material::Copper } }));
    QVERIFY(near(lamps.length, 30));
}

void TestDiagram::mixedSectionCable()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    Wire wire = *project.wire(wireBetween(project, u"nbar:3"_s, u"l3:N"_s));
    wire.section = 1.5;
    QVERIFY(project.updateWire(wire));
    QCOMPARE(lineOf(traceDiagram(project), u"d4"_s).cables,
             QList<DiagramCable>({ DiagramCable{ { 2.5, 2.5, 1.5 }, Material::Copper },
                                   DiagramCable{ { 2.5, 2.5, 2.5 }, Material::Copper } }));
}

void TestDiagram::aluminiumCable()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    const QStringList cable = project.cableWires(u"d4:2"_s, u"l3:L"_s);
    QCOMPARE(cable.size(), 3);
    for (const QString &id : cable) {
        Wire wire = *project.wire(id);
        wire.material = Material::Aluminium;
        QVERIFY(project.updateWire(wire));
    }
    QCOMPARE(lineOf(traceDiagram(project), u"d4"_s).cables,
             QList<DiagramCable>({ DiagramCable{ { 2.5, 2.5, 2.5 }, Material::Aluminium },
                                   DiagramCable{ { 2.5, 2.5, 2.5 }, Material::Copper } }));
}

void TestDiagram::supplyVoltageSetsCurrent()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    SupplySettings settings = project.supplySettings();
    settings.voltage = 220;
    QVERIFY(project.setSupplySettings(settings));
    QVERIFY(near(traceDiagram(project).current, 4340 / 220.0));
}

void TestDiagram::emptyProject()
{
    Project project(embeddedCatalog());
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.nodes.size(), 1);
    QVERIFY(d.lines.isEmpty());
    QVERIFY(d.warnings.isEmpty());
    QCOMPARE(d.feedSection, 0.0);
}

using Kind = DiagramWarning::Kind;

void TestDiagram::bypassedRelay()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    addWire(project, u"d1:2"_s, u"d2:1"_s, 10, 10);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::Bypassed, { u"d6"_s }) }));
    for (const QString &id : { u"d1"_s, u"d2"_s, u"d6"_s })
        QVERIFY(nodeOf(d, id) != -1);
    const DiagramNode &relay = d.nodes[nodeOf(d, u"d6"_s)];
    QVERIFY(relay.marked);
    QCOMPARE(relay.line, -1);
    QVERIFY(relay.children.isEmpty());
    QCOMPARE(d.nodes[nodeOf(d, u"d1"_s)].children,
             QList<int>({ nodeOf(d, u"d6"_s), nodeOf(d, u"d2"_s) }));
    QCOMPARE(lineDevices(d), QStringList({ u"d3"_s, u"d4"_s, u"d5"_s }));
}

void TestDiagram::loopBackUpstream()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project, false);
    addWire(project, u"d5:2"_s, u"d6:1"_s, 0.3, 10);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::Loop, { u"d2"_s }) }));
    for (const QString &id : { u"d1"_s, u"d2"_s, u"d3"_s, u"d4"_s, u"d5"_s, u"d6"_s })
        QVERIFY(nodeOf(d, id) != -1);
    const DiagramNode &loop = d.nodes[nodeOf(d, u"d2"_s)];
    QVERIFY(loop.marked);
    QCOMPARE(loop.line, -1);
    QVERIFY(loop.children.isEmpty());
    QCOMPARE(d.nodes[nodeOf(d, u"d1"_s)].children,
             QList<int>({ nodeOf(d, u"d6"_s), nodeOf(d, u"d5"_s) }));
    QCOMPARE(d.nodes[nodeOf(d, u"d5"_s)].children,
             QList<int>({ nodeOf(d, u"d3"_s), nodeOf(d, u"d4"_s) }));
    QCOMPARE(lineDevices(d), QStringList({ u"d3"_s, u"d4"_s }));
    for (const DiagramLine &l : d.lines)
        QVERIFY(l.loads.isEmpty());
}

void TestDiagram::twoBreakersFeedOneLine()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    addWire(project, u"d5:2"_s, u"l4:L"_s, 2.5, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::TwoFeeds, { u"d4"_s, u"d5"_s }, 1) }));
    QCOMPARE(lineDevices(d), QStringList({ u"d3"_s, u"d4"_s }));
    QCOMPARE(d.lines.size(), 2);
    QCOMPARE(d.lines[1].loads, QStringList({ u"l3"_s, u"l4"_s, u"l5"_s, u"l6"_s }));
    QVERIFY(d.lines[1].marked);
    QVERIFY(nodeOf(d, u"d4"_s) != -1);
    QVERIFY(nodeOf(d, u"d5"_s) != -1);
    QVERIFY(d.nodes[nodeOf(d, u"d4"_s)].marked);
    QVERIFY(d.nodes[nodeOf(d, u"d5"_s)].marked);
}

void TestDiagram::loadBetweenTwoLines()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    addLoad(project, "socket", QPointF(418.5, 270));
    addWire(project, u"d3:2"_s, u"l11:L"_s, 15, 1.5);
    addWire(project, u"d4:2"_s, u"l11:N"_s, 15, 1.5);
    addWire(project, u"pebar:5"_s, u"l11:PE"_s, 15, 1.5);
    const Diagram d = traceDiagram(project);
    QVERIFY(!d.warnings.isEmpty());
    QCOMPARE(d.warnings.first(), W(Kind::TwoFeeds, { u"d3"_s, u"d4"_s }, 0));
    QVERIFY(lineOf(d, u"d3"_s).loads.contains(u"l11"_s));
    QVERIFY(d.lines[0].marked);
}

void TestDiagram::lineToNeutral()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"d3:2"_s, u"l1:L"_s)));
    addWire(project, u"d3:2"_s, u"nbar:5"_s, 1.5, 1.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings,
             warningList({ W(Kind::LineToNeutral, { u"d3"_s }),
                           W(Kind::NoFeed, { u"l1"_s, u"l2"_s }) }));
    QVERIFY(nodeOf(d, u"d3"_s) != -1);
    QVERIFY(d.nodes[nodeOf(d, u"d3"_s)].marked);
    QCOMPARE(d.nodes[nodeOf(d, u"d3"_s)].line, -1);
    QCOMPARE(lineDevices(d), QStringList({ u"d4"_s, u"d5"_s }));
}

void TestDiagram::shortAtSocketIsLineToNeutral()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    addWire(project, u"l4:L"_s, u"l4:N"_s, 2.5, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::LineToNeutral, { u"d4"_s }) }));
    QCOMPARE(lineOf(d, u"d4"_s).loads, QStringList({ u"l3"_s, u"l4"_s }));
}

void TestDiagram::supplyJoinedToNeutral()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project, false);
    addWire(project, u"supply:L"_s, u"nbar:5"_s, 0.3, 10);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::LineToNeutral, {}) }));
    QCOMPARE(d.nodes.size(), 1);
    QVERIFY(d.lines.isEmpty());
}

void TestDiagram::swappedLoad()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"d3:2"_s, u"l1:L"_s)));
    QVERIFY(project.removeWire(wireBetween(project, u"nbar:2"_s, u"l1:N"_s)));
    addWire(project, u"d3:2"_s, u"l1:N"_s, 15, 1.5);
    addWire(project, u"nbar:2"_s, u"l1:L"_s, 15, 1.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings,
             warningList({ W(Kind::Swapped, { u"l1"_s }, 0), W(Kind::Swapped, { u"l2"_s }, 0) }));
    QCOMPARE(lineOf(d, u"d3"_s).loads, QStringList({ u"l1"_s, u"l2"_s }));
    QVERIFY(d.lines[0].marked);
}

void TestDiagram::noFeedDevice()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    addDevice(project, "breaker-1p-c16", 0, 9);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::NoFeed, { u"d7"_s }) }));
    QCOMPARE(nodeOf(d, u"d7"_s), -1);
}

void TestDiagram::noFeedLoads()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"d5:2"_s, u"l5:L"_s)));
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::NoFeed, { u"l5"_s, u"l6"_s }) }));
    QVERIFY(lineOf(d, u"d5"_s).loads.isEmpty());
}

void TestDiagram::neutralBypassesRcd()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"nbar:3"_s, u"l3:N"_s)));
    addWire(project, u"d2:N1"_s, u"l3:N"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ N(1, { u"d2"_s }, {}) }));
    QVERIFY(d.lines[1].marked);
}

void TestDiagram::neutralBypassesRcdForOneLoad()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"l3:N"_s, u"l4:N"_s)));
    addWire(project, u"d2:N1"_s, u"l4:N"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ N(1, { u"d2"_s }, {}) }));
    QVERIFY(d.lines[1].marked);
}

void TestDiagram::neutralBypassesTwoPoleBreaker()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"nbar:3"_s, u"l3:N"_s)));
    addWire(project, u"supply:N"_s, u"l3:N"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ N(1, { u"d1"_s, u"d2"_s }, {}) }));
}

void TestDiagram::neutralBypassesRcbo()
{
    Project project(embeddedCatalog());
    addDevice(project, "breaker-2p-c40", 0, 0);
    addDevice(project, "rcbo-c16-30", 0, 2);
    for (const auto &ends : { std::pair{ "supply:L", "d1:1" }, std::pair{ "supply:N", "d1:3" },
                              std::pair{ "supply:PE", "pebar:1" }, std::pair{ "d1:2", "d2:1" },
                              std::pair{ "d1:4", "d2:N1" }, std::pair{ "d2:N2", "nbar:1" } })
        addWire(project, QString::fromLatin1(ends.first), QString::fromLatin1(ends.second), 0.3,
                10);
    addLoad(project, "socket", QPointF(0, 270));
    addCable(project, u"d2:2"_s, u"d1:4"_s, u"pebar:2"_s, u"l1"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ N(0, { u"d2"_s }, {}) }));
}

void TestDiagram::lightingOutsideRcd()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"d2:2"_s, u"d3:1"_s)));
    QVERIFY(project.removeWire(wireBetween(project, u"d3:1"_s, u"d4:1"_s)));
    addWire(project, u"d6:2"_s, u"d3:1"_s, 0.3, 6);
    addWire(project, u"d2:2"_s, u"d4:1"_s, 0.3, 6);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.nodes[nodeOf(d, u"d6"_s)].children,
             QList<int>({ nodeOf(d, u"d2"_s), nodeOf(d, u"d3"_s) }));
    const int i = d.nodes[nodeOf(d, u"d3"_s)].line;
    QCOMPARE(d.warnings, warningList({ N(i, {}, { u"d2"_s }) }));
}

void TestDiagram::twoRcdsShareNBar()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    addDevice(project, "rcd-2p-40-30", 0, 9);
    addWire(project, u"d6:2"_s, u"d7:1"_s, 0.3, 10);
    addWire(project, u"d6:N2"_s, u"d7:N1"_s, 0.3, 10);
    addWire(project, u"d7:N2"_s, u"nbar:5"_s, 0.3, 10);
    QVERIFY(project.removeWire(wireBetween(project, u"d4:1"_s, u"d5:1"_s)));
    addWire(project, u"d7:2"_s, u"d5:1"_s, 0.3, 6);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings.size(), 3);
    QCOMPARE(d.warnings,
             warningList({ N(d.nodes[nodeOf(d, u"d3"_s)].line, { u"d2"_s }, { u"d7"_s }),
                           N(d.nodes[nodeOf(d, u"d4"_s)].line, { u"d2"_s }, { u"d7"_s }),
                           N(d.nodes[nodeOf(d, u"d5"_s)].line, { u"d7"_s }, { u"d2"_s }) }));
}

void TestDiagram::relayNeutralNotChecked()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"d6:N2"_s, u"d2:N1"_s)));
    addWire(project, u"d1:4"_s, u"d2:N1"_s, 0.3, 10);
    QVERIFY(traceDiagram(project).warnings.isEmpty());
    QVERIFY(project.removeWire(wireBetween(project, u"d1:4"_s, u"d6:N1"_s)));
    QVERIFY(traceDiagram(project).warnings.isEmpty());
}

void TestDiagram::lineWithoutNeutral()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"nbar:2"_s, u"l1:N"_s)));
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::NoNeutral, { u"l1"_s, u"l2"_s }, 0) }));
    QVERIFY(d.lines[0].marked);
}

void TestDiagram::lineToEarth()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    addWire(project, u"d3:2"_s, u"pebar:5"_s, 1.5, 1.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::LineToEarth, { u"d3"_s }) }));
    QVERIFY(nodeOf(d, u"d3"_s) != -1);
    QVERIFY(d.nodes[nodeOf(d, u"d3"_s)].marked);
    QCOMPARE(lineDevices(d), QStringList({ u"d3"_s, u"d4"_s, u"d5"_s }));
    QCOMPARE(lineOf(d, u"d3"_s).loads, QStringList({ u"l1"_s, u"l2"_s }));
}

void TestDiagram::spareLineToEarth()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    addDevice(project, "breaker-1p-c16", 0, 9);
    addWire(project, u"d5:1"_s, u"d7:1"_s, 0.3, 6);
    addWire(project, u"d7:2"_s, u"pebar:5"_s, 1.5, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::LineToEarth, { u"d7"_s }) }));
    QVERIFY(nodeOf(d, u"d7"_s) != -1);
    QVERIFY(d.nodes[nodeOf(d, u"d7"_s)].marked);
    QVERIFY(lineOf(d, u"d7"_s).loads.isEmpty());
}

void TestDiagram::loadEarthOnLine()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"pebar:3"_s, u"l3:PE"_s)));
    addWire(project, u"d4:2"_s, u"l3:PE"_s, LoadWireLength, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::LineToEarth, { u"d4"_s }) }));
    QVERIFY(nodeOf(d, u"d4"_s) != -1);
    QVERIFY(d.nodes[nodeOf(d, u"d4"_s)].marked);
    QCOMPARE(lineOf(d, u"d4"_s).loads, QStringList({ u"l3"_s, u"l4"_s }));
}

void TestDiagram::supplyJoinedToEarth()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    addWire(project, u"supply:L"_s, u"pebar:5"_s, 0.3, 10);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::LineToEarth, {}) }));
    QVERIFY(d.nodes[0].marked);
    QCOMPARE(d.nodes.size(), 7);
    QCOMPARE(lineDevices(d), QStringList({ u"d3"_s, u"d4"_s, u"d5"_s }));
}

void TestDiagram::swappedMainIsPhaseOnNeutral()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"supply:L"_s, u"d1:1"_s)));
    QVERIFY(project.removeWire(wireBetween(project, u"supply:N"_s, u"d1:3"_s)));
    addWire(project, u"supply:L"_s, u"d1:3"_s, 0.3, 10);
    addWire(project, u"supply:N"_s, u"d1:1"_s, 0.3, 10);
    const Diagram d = traceDiagram(project);
    QVERIFY(!d.warnings.isEmpty());
    QCOMPARE(d.warnings.first(), W(Kind::PhaseOnNeutral, { u"d1"_s, u"d6"_s }));
    QVERIFY(std::ranges::none_of(
            d.warnings, [](const DiagramWarning &w) { return w.kind == Kind::LineToNeutral; }));
    QVERIFY(nodeOf(d, u"d1"_s) != -1);
    QVERIFY(d.nodes[nodeOf(d, u"d1"_s)].marked);
    QCOMPARE(d.nodes[nodeOf(d, u"d1"_s)].line, -1);
}

void TestDiagram::swappedAtRcdInput()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"d6:2"_s, u"d2:1"_s)));
    QVERIFY(project.removeWire(wireBetween(project, u"d6:N2"_s, u"d2:N1"_s)));
    addWire(project, u"d6:2"_s, u"d2:N1"_s, 0.3, 10);
    addWire(project, u"d6:N2"_s, u"d2:1"_s, 0.3, 10);
    const Diagram d = traceDiagram(project);
    QVERIFY(!d.warnings.isEmpty());
    QCOMPARE(d.warnings.first(), W(Kind::PhaseOnNeutral, { u"d6"_s, u"d2"_s }));
    QVERIFY(nodeOf(d, u"d6"_s) != -1);
    QVERIFY(d.nodes[nodeOf(d, u"d6"_s)].marked);
    QCOMPARE(d.nodes[nodeOf(d, u"d6"_s)].line, -1);
}

void TestDiagram::supplyOnDeviceNeutral()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    addWire(project, u"supply:L"_s, u"d6:N1"_s, 0.3, 10);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::PhaseOnNeutral, { u""_s, u"d6"_s }) }));
    QCOMPARE(d.nodes.size(), 1);
    QVERIFY(d.lines.isEmpty());
}

void TestDiagram::loadOnSupplyAndLineWarnsOnce()
{
    Project project(embeddedCatalog());
    relayTutorialPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"nbar:3"_s, u"l3:N"_s)));
    addWire(project, u"supply:L"_s, u"l3:N"_s, LoadWireLength, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(std::ranges::count(d.warnings, Kind::TwoFeeds, &DiagramWarning::kind), 1);
    QCOMPARE(d.warnings.first(), W(Kind::TwoFeeds, { u"d4"_s, u""_s }, 1));
}

void TestDiagram::busbarGivesSameTreeAsJumpers()
{
    Project jumpers(embeddedCatalog());
    relayTutorialPanel(jumpers);
    Project busbar(embeddedCatalog());
    relayTutorialPanel(busbar);
    for (const char *jumper : { "d3:1 d4:1", "d4:1 d5:1" }) {
        const QStringList ends = QString::fromLatin1(jumper).split(u' ');
        QVERIFY(busbar.removeWire(wireBetween(busbar, ends[0], ends[1])));
    }
    QVERIFY(!busbar.addBusbar(Busbar{ {}, u"comb-1p"_s, 0, 6, 3 }).isEmpty());

    const Diagram expected = traceDiagram(jumpers);
    const Diagram actual = traceDiagram(busbar);
    QVERIFY(actual.warnings.isEmpty());
    QCOMPARE(actual.warnings, expected.warnings);
    QCOMPARE(actual.nodes.size(), expected.nodes.size());
    for (qsizetype i = 0; i < expected.nodes.size(); ++i) {
        QCOMPARE(actual.nodes[i].device, expected.nodes[i].device);
        QCOMPARE(actual.nodes[i].children, expected.nodes[i].children);
        QCOMPARE(actual.nodes[i].line, expected.nodes[i].line);
    }
    QCOMPARE(actual.lines.size(), expected.lines.size());
    for (qsizetype i = 0; i < expected.lines.size(); ++i) {
        QCOMPARE(actual.lines[i].device, expected.lines[i].device);
        QCOMPARE(actual.lines[i].loads, expected.lines[i].loads);
        QCOMPARE(actual.lines[i].cables, expected.lines[i].cables);
    }
}

QTEST_APPLESS_MAIN(TestDiagram)
#include "tst_diagram.moc"
