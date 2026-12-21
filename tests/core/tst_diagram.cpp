// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/diagram.h"
#include "core/project.h"
#include "housepanel.h"

#include <QtTest>

#include <algorithm>
#include <cmath>
#include <complex>
#include <tuple>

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

using PhaseList = QList<Conductor>;
constexpr Conductor L1 = Conductor::L1, L2 = Conductor::L2, L3 = Conductor::L3;

// The warnings of three-phase panels name phases.
DiagramWarning P(DiagramWarning::Kind kind, const QStringList &objects, const PhaseList &phases,
                 int line = -1)
{
    DiagramWarning w = W(kind, objects, line);
    w.phases = phases;
    return w;
}

// 0.3 m of 6 mm² each
void addWires(Project &project, std::initializer_list<std::pair<const char *, const char *>> list)
{
    for (const auto &[from, to] : list)
        addWire(project, QString::fromLatin1(from), QString::fromLatin1(to), 0.3, 6);
}

// A three-phase project with QF1 3P C25, d1, at (0, 0), on the supply.
void threePhaseMain(Project &project)
{
    if (!project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId))
        || !project.setEnclosure(QString::fromLatin1(Project::ThreePhaseEnclosureId)))
        qFatal("three-phase project refused");
    addDevice(project, "breaker-3p-c25", 0, 0);
    addWires(project,
             { { "supply:L1", "d1:1" }, { "supply:L2", "d1:3" }, { "supply:L3", "d1:5" } });
}

// Relays d2, d3, d4 on QF1's L1, L2 and L3, at (0, 3), (0, 5) and (0, 7).
void threeRelays(Project &project)
{
    for (const int module : { 3, 5, 7 })
        addDevice(project, "voltage-relay-63", 0, module);
    addWires(project, { { "d1:2", "d2:1" }, { "d1:4", "d3:1" }, { "d1:6", "d4:1" } });
}

// Breakers 1P C32 d2, d3, d4 on L1, L2 and L3 from QF1, or from the supply without it, the relays
// d5, d6, d7 under them, then QD1 4P d8 and a 1P breaker on each phase, d9, d10, d11.
void breakersThenRelays(Project &project, bool withMain)
{
    threePhaseMain(project);
    for (const int module : { 3, 4, 5 })
        addDevice(project, "breaker-1p-c32", 0, module);
    for (const int module : { 6, 8, 10 })
        addDevice(project, "voltage-relay-63", 0, module);
    addDevice(project, "rcd-4p-40-30", 1, 0);
    for (const int module : { 4, 5, 6 })
        addDevice(project, "breaker-1p-c16", 1, module);
    if (withMain) {
        addWires(project, { { "d1:2", "d2:1" }, { "d1:4", "d3:1" }, { "d1:6", "d4:1" } });
    } else {
        if (!project.removeDevice(u"d1"_s))
            qFatal("no QF1");
        addWires(project,
                 { { "supply:L1", "d2:1" }, { "supply:L2", "d3:1" }, { "supply:L3", "d4:1" } });
    }
    addWires(project,
             { { "d2:2", "d5:1" },
               { "d3:2", "d6:1" },
               { "d4:2", "d7:1" },
               { "supply:N", "d5:N1" },
               { "d5:N1", "d6:N1" },
               { "d6:N1", "d7:N1" },
               { "d5:2", "d8:1" },
               { "d6:2", "d8:3" },
               { "d7:2", "d8:5" },
               { "d7:N2", "d8:N1" },
               { "d8:N2", "nbar:1" },
               { "d8:2", "d9:1" },
               { "d8:4", "d10:1" },
               { "d8:6", "d11:1" } });
}

// The devices of a node: its own and the symbol's others.
QStringList devicesOf(const DiagramNode &node)
{
    return QStringList{ node.device } + node.others;
}

// The node the device's node hangs under; aborts if it isn't in the tree.
DiagramNode parentOf(const Diagram &diagram, const QString &deviceId)
{
    const int node = nodeOf(diagram, deviceId);
    for (const DiagramNode &n : diagram.nodes) {
        if (n.children.contains(node))
            return n;
    }
    qFatal("no parent of %s", qPrintable(deviceId));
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
    void twoFeedsOnAThreePhaseLoad();
    void twoFeedsNamesTheLoadsOnItsNet();
    void phasesJoinedOnAThreePhaseLoad();
    void busbarGivesSameTreeAsJumpers();
    void housePanelTree();
    void housePanelSums();
    void relaysFeedTwoDevices();
    void relaysSharedByTwoDevices();
    void relaysWithDifferentRatings();
    void relaysWithOwnLines();
    void strangeMerge();
    void twoRelaysOnOnePhase();
    void bypassedRelayJoinsTheSymbol();
    void twoBypassedRelaysOnOnePhase();
    void phaseSkippingABreakerIsNoSymbol();
    void joinedPhases();
    void joinedAtSupply();
    void joinedAtDifferentDepths();
    void joinedWithOneFedFromBelow();
    void secondPoleJoinsPhases4P();
    void secondPoleJoinsPhases3P();
    void phaseOnNeutralPole();
    void joinedBehindUnusedPole();
    void shortToNeutralBehindUnusedPole();
    void safetyNetStaysQuiet();
    void symbolNeedsEqualPoles();
    void outputOnAnotherSupplyPhase();
    void feedFromBelowThreePhase();
    void phaseOnNBarGoesNoFurther();
    void contactsListTheTopTerminalFirst();
    void supplyPhaseOnNeutral();
    void bypassedOnEveryPhaseWarnsOnce();
    void spareThreePhaseLines();
    void pumpLine();
    void threePoleHasNoNeutralPole();
    void emptyThreePhaseProject();
    void imbalance();
    void mainRatingOfHousePanel();
    void relaySkippedAtDevice();
    void relaySkippedByLoadsOnly();
    void lineBeforeRelaysIsFine();
    void parallelWireIsOnlyBypassed();
    void missingPhaseWarnsOnce();
    void cooktopGetsL1Twice();
    void lampBetweenPhases();
    void neutralBypassesFourPoleRcd();
    void pumpHasNoNeutralWarning();
    void threePhaseWarningOrder();
    void pumpBehindRelaysMissingPhase();
    void pumpBehindBreakersMissingPhase();
    void relaySkippedAtLoad();
    void relaysOfEveryPlaceAreNamed();
    void bypassedRelayElsewhereIsNotPassed();
    void missingPhaseBehindFourPoleSymbol();
    void missingPhaseBehindThreePoleSymbol();
    void missingPhaseUnderOnePole();
    void relayOfASkippingPhaseIsNotNamed();
    void breakersAheadOfRelays();
    void breakerMissingAheadOfARelay();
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

// KV2 feeds the cooktop's L2 beside QF2, and has no line: the cooktop is in the line of its L1.
void TestDiagram::twoFeedsOnAThreePhaseLoad()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    addWire(project, u"l11:L2"_s, u"d5:3"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    const int line = d.nodes[nodeOf(d, u"d6"_s)].line;
    QVERIFY(line >= 0);
    QCOMPARE(d.lines[line].loads, QStringList({ u"l11"_s }));
    QCOMPARE(d.warnings,
             warningList({ W(Kind::TwoFeeds, { u"d3"_s, u"d6"_s }, line),
                           W(Kind::CannotMerge, { u"l11"_s }, line) }));
    QVERIFY(d.lines[line].marked);
    QCOMPARE(std::ranges::count(d.lines, true, &DiagramLine::marked), 1);
    QVERIFY(d.nodes[nodeOf(d, u"d3"_s)].marked);
    QVERIFY(d.nodes[nodeOf(d, u"d6"_s)].marked);
}

// The supply has a line, the lamps on its L1, but it is the cooktop's L2 that it feeds twice.
void TestDiagram::twoFeedsNamesTheLoadsOnItsNet()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"d7:2"_s, u"l1:L"_s)));
    addWire(project, u"supply:L1"_s, u"l1:L"_s, 15, 1.5);
    addWire(project, u"supply:L2"_s, u"l11:L2"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.lines[d.nodes[0].line].loads, QStringList({ u"l1"_s, u"l2"_s }));
    const int line = d.nodes[nodeOf(d, u"d6"_s)].line;
    QVERIFY(d.warnings.contains(W(Kind::TwoFeeds, { u""_s, u"d6"_s }, line)));
    QVERIFY(d.lines[line].marked);
}

// QD1's L3 input is joined to the cooktop's L2; KV3, which feeds it, has no line.
void TestDiagram::phasesJoinedOnAThreePhaseLoad()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    addWire(project, u"l11:L2"_s, u"d5:5"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    const int line = d.nodes[nodeOf(d, u"d6"_s)].line;
    QVERIFY(d.warnings.contains(P(Kind::PhasesJoined, { u"d4"_s, u"d6"_s }, { L2, L3 }, line)));
    QVERIFY(d.lines[line].marked);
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

void TestDiagram::housePanelTree()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    const Diagram d = traceDiagram(project);
    QVERIFY(d.threePhase);
    QCOMPARE(d.warnings, QList<DiagramWarning>());
    const PhaseList all{ L1, L2, L3 };
    QCOMPARE(d.nodes.size(), 10); // the supply, QF1, the symbol, QD1, QF2-QF7

    const int qf1 = nodeOf(d, u"d1"_s);
    QCOMPARE(d.nodes[0].children, QList<int>({ qf1 }));
    QCOMPARE(d.nodes[qf1].phases, all);
    const int symbol = nodeOf(d, u"d2"_s);
    QCOMPARE(d.nodes[qf1].children, QList<int>({ symbol }));
    QCOMPARE(d.nodes[symbol].device, u"d2"_s);
    QCOMPARE(d.nodes[symbol].others, QStringList({ u"d3"_s, u"d4"_s }));
    QCOMPARE(d.nodes[symbol].phases, all);
    QCOMPARE(nodeOf(d, u"d3"_s), symbol);
    QCOMPARE(nodeOf(d, u"d4"_s), symbol);
    const int qd1 = nodeOf(d, u"d5"_s);
    QCOMPARE(d.nodes[symbol].children, QList<int>({ qd1 }));
    QCOMPARE(d.nodes[qd1].phases, all);
    QList<int> breakers;
    for (const QString &id : { u"d6"_s, u"d7"_s, u"d8"_s, u"d9"_s, u"d10"_s, u"d11"_s })
        breakers << nodeOf(d, id);
    QVERIFY(!breakers.contains(-1));
    QCOMPARE(d.nodes[qd1].children, breakers);
    for (const DiagramNode &node : d.nodes)
        QVERIFY(!node.marked);

    QCOMPARE(lineDevices(d),
             QStringList({ u"d6"_s, u"d7"_s, u"d8"_s, u"d9"_s, u"d10"_s, u"d11"_s }));
    const QList<std::pair<PhaseList, QStringList>> lines{
        { all, { u"l11"_s } },   { { L1 }, { u"l1"_s, u"l2"_s } }, { { L1 }, { u"l3"_s } },
        { { L2 }, { u"l5"_s } }, { { L3 }, { u"l7"_s } },          { { L2 }, { u"l10"_s } }
    };
    for (qsizetype i = 0; i < d.lines.size(); ++i) {
        QCOMPARE(d.lines[i].phases, lines[i].first);
        QCOMPARE(d.lines[i].loads, lines[i].second);
        QVERIFY(d.lines[i].ownBreaker);
        QVERIFY(!d.lines[i].marked);
    }
}

void TestDiagram::housePanelSums()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.phaseCurrent.size(), 3);
    QCOMPARE(d.phasePower.size(), 3);
    const QList<double> currents{ 18.9, 10.7, 27.5 };
    const QList<double> powers{ 4353, 2453, 6333 };
    for (int i = 0; i < 3; ++i) {
        QVERIFY(std::abs(d.phaseCurrent[i] - currents[i]) < 0.1);
        QVERIFY(std::abs(d.phasePower[i] - powers[i]) < 1);
    }
    QVERIFY(near(d.power, 13140));
    QCOMPARE(d.current, 0.0);
    QCOMPARE(d.feed, DiagramCable({ { 6, 6, 6, 6, 6 }, Material::Copper }));

    const DiagramLine cooktop = lineOf(d, u"d6"_s);
    QVERIFY(near(cooktop.power, 7000));
    QVERIFY(near(cooktop.current, 7000 / 3.0 / 230));
    QCOMPARE(
            cooktop.cables,
            QList<DiagramCable>({ DiagramCable{ { 2.5, 2.5, 2.5, 2.5, 2.5 }, Material::Copper } }));
    const DiagramLine kitchen = lineOf(d, u"d10"_s);
    QVERIFY(near(kitchen.power, 4000));
    QVERIFY(near(kitchen.current, 4000 / 230.0));
}

void TestDiagram::relaysFeedTwoDevices()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    const QString second = addDevice(project, "breaker-3p-c16", 0, 9);
    for (const auto &[from, to] : { std::pair{ "d2:2", "1" }, { "d3:2", "3" }, { "d4:2", "5" } })
        addWire(project, QString::fromLatin1(from), second + u':' + QString::fromLatin1(to), 0.3,
                6);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, QList<DiagramWarning>());
    const int symbol = nodeOf(d, u"d2"_s);
    QVERIFY(symbol > 0);
    QCOMPARE(devicesOf(d.nodes[symbol]), QStringList({ u"d2"_s, u"d3"_s, u"d4"_s }));
    QCOMPARE(d.nodes[symbol].children, QList<int>({ nodeOf(d, second), nodeOf(d, u"d5"_s) }));
}

// Two 3P breakers, one on KV1 and KV2, the other on KV2 and KV3: one symbol, in any order.
void TestDiagram::relaysSharedByTwoDevices()
{
    for (const bool swapped : { false, true }) {
        Project project(embeddedCatalog());
        threePhaseMain(project);
        threeRelays(project);
        const QString a = addDevice(project, "breaker-3p-c16", 1, swapped ? 3 : 0);
        const QString b = addDevice(project, "breaker-3p-c16", 1, swapped ? 0 : 3);
        addWires(
                project,
                { { "d2:2", "d5:1" }, { "d3:2", "d5:3" }, { "d3:2", "d6:1" }, { "d4:2", "d6:3" } });
        const Diagram d = traceDiagram(project);
        const int symbol = nodeOf(d, u"d2"_s);
        QVERIFY(symbol > 0);
        QCOMPARE(devicesOf(d.nodes[symbol]), QStringList({ u"d2"_s, u"d3"_s, u"d4"_s }));
        QCOMPARE(d.nodes[symbol].phases, PhaseList({ L1, L2, L3 }));
        QCOMPARE(d.nodes[symbol].children,
                 swapped ? QList<int>({ nodeOf(d, b), nodeOf(d, a) })
                         : QList<int>({ nodeOf(d, a), nodeOf(d, b) }));
        QVERIFY(std::ranges::none_of(
                d.warnings, [](const DiagramWarning &w) { return w.kind == Kind::CannotMerge; }));
    }
}

void TestDiagram::relaysWithDifferentRatings()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    PlacedDevice relay = *project.device(u"d3");
    relay.parameters[u"ratedCurrent"_s] = 40;
    QVERIFY(project.updateDevice(relay));
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, QList<DiagramWarning>());
    QVERIFY(nodeOf(d, u"d2"_s) > 0);
    QCOMPARE(devicesOf(d.nodes[nodeOf(d, u"d2"_s)]), QStringList({ u"d2"_s, u"d3"_s, u"d4"_s }));
}

void TestDiagram::relaysWithOwnLines()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    threeRelays(project);
    for (const int module : { 0, 1, 2 })
        addDevice(project, "breaker-1p-c16", 1, module);
    addWires(project, { { "d2:2", "d5:1" }, { "d3:2", "d6:1" }, { "d4:2", "d7:1" } });
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, QList<DiagramWarning>());
    const QList<int> relays{ nodeOf(d, u"d2"_s), nodeOf(d, u"d3"_s), nodeOf(d, u"d4"_s) };
    QVERIFY(nodeOf(d, u"d1"_s) > 0);
    QCOMPARE(d.nodes[nodeOf(d, u"d1"_s)].children, relays);
    const QStringList breakers{ u"d5"_s, u"d6"_s, u"d7"_s };
    for (int i = 0; i < 3; ++i) {
        QVERIFY(d.nodes[relays[i]].others.isEmpty());
        QCOMPARE(d.nodes[relays[i]].phases, PhaseList({ Phases[i] }));
        QCOMPARE(d.nodes[relays[i]].children, QList<int>({ nodeOf(d, breakers[i]) }));
    }
}

void TestDiagram::strangeMerge()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    const QString breaker = addDevice(project, "breaker-1p-c16", 0, 9);
    QVERIFY(project.removeWire(wireBetween(project, u"d3:2"_s, u"d5:3"_s)));
    addWire(project, u"d1:4"_s, breaker + u":1"_s, 0.3, 6);
    addWire(project, breaker + u":2"_s, u"d5:3"_s, 0.3, 6);
    const Diagram d = traceDiagram(project);
    QVERIFY(d.warnings.contains(W(Kind::CannotMerge, { u"d5"_s })));
    QCOMPARE(std::ranges::count(d.nodes, u"d5"_s, &DiagramNode::device), 1);
    QCOMPARE(parentOf(d, u"d5"_s).device, u"d2"_s); // its L1's feeder
    QVERIFY(d.nodes[nodeOf(d, u"d5"_s)].marked);
    // KV3 and the breaker feed QD1, though it isn't drawn under them.
    QCOMPARE(d.nodes[nodeOf(d, u"d4"_s)].line, -1);
    QCOMPARE(d.nodes[nodeOf(d, breaker)].line, -1);
}

// KV1 and KV3 are both on L1: one 3P breaker on KV1 and KV2, the other on KV3 and KV2.
void TestDiagram::twoRelaysOnOnePhase()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    for (const int module : { 3, 5, 7 })
        addDevice(project, "voltage-relay-63", 0, module);
    addDevice(project, "breaker-3p-c16", 1, 0);
    addDevice(project, "breaker-3p-c16", 1, 3);
    addWires(project,
             { { "d1:2", "d2:1" },
               { "d1:4", "d3:1" },
               { "d1:2", "d4:1" },
               { "d2:2", "d5:1" },
               { "d3:2", "d5:3" },
               { "d4:2", "d6:1" },
               { "d3:2", "d6:3" } });
    const Diagram d = traceDiagram(project);
    QVERIFY(d.warnings.contains(W(Kind::CannotMerge, { u"d6"_s })));
    QVERIFY(!d.warnings.contains(W(Kind::CannotMerge, { u"d5"_s })));
    QVERIFY(nodeOf(d, u"d2"_s) > 0);
    QCOMPARE(devicesOf(d.nodes[nodeOf(d, u"d2"_s)]), QStringList({ u"d2"_s, u"d3"_s }));
    QCOMPARE(parentOf(d, u"d5"_s).device, u"d2"_s);
    QCOMPARE(parentOf(d, u"d6"_s).device, u"d4"_s);
}

void TestDiagram::bypassedRelayJoinsTheSymbol()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    addWire(project, u"d1:6"_s, u"d5:5"_s, 0.3, 6);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::Bypassed, { u"d4"_s }) }));
    const int symbol = nodeOf(d, u"d2"_s);
    QVERIFY(symbol > 0);
    QCOMPARE(devicesOf(d.nodes[symbol]), QStringList({ u"d2"_s, u"d3"_s, u"d4"_s }));
    QVERIFY(d.nodes[symbol].marked);
    QCOMPARE(d.nodes[symbol].phases, PhaseList({ L1, L2, L3 }));
    QCOMPARE(d.nodes[symbol].children, QList<int>({ nodeOf(d, u"d5"_s) }));
}

// A wire in parallel with KV3 and another relay beside it on L3: one symbol can't hold both.
void TestDiagram::twoBypassedRelaysOnOnePhase()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    const QString second = addDevice(project, "voltage-relay-63", 0, 9);
    addWire(project, u"d1:6"_s, u"d5:5"_s, 0.3, 6);
    addWire(project, u"d4:1"_s, second + u":1"_s, 0.3, 6);
    addWire(project, u"d4:2"_s, second + u":2"_s, 0.3, 6);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings,
             warningList({ W(Kind::Bypassed, { u"d4"_s }), W(Kind::Bypassed, { second }),
                           W(Kind::CannotMerge, { u"d5"_s }) }));
    QVERIFY(nodeOf(d, u"d5"_s) > 0);
    QVERIFY(d.nodes[nodeOf(d, u"d5"_s)].marked);
    QVERIFY(d.nodes[nodeOf(d, u"d2"_s)].others.isEmpty());
}

// The cooktop's L1 and L2 come through 1P breakers and its L3 straight from QD1.
void TestDiagram::phaseSkippingABreakerIsNoSymbol()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    for (const auto &[from, to] :
         { std::pair{ "d6:2", "l11:L1" }, { "d6:4", "l11:L2" }, { "d6:6", "l11:L3" } })
        QVERIFY(project.removeWire(
                wireBetween(project, QString::fromLatin1(from), QString::fromLatin1(to))));
    const QString a = addDevice(project, "breaker-1p-c16", 0, 9);
    const QString b = addDevice(project, "breaker-1p-c16", 0, 10);
    addWire(project, u"d8:1"_s, a + u":1"_s, 0.3, 6);
    addWire(project, u"d11:1"_s, b + u":1"_s, 0.3, 6);
    addWire(project, a + u":2"_s, u"l11:L1"_s, 15, 2.5);
    addWire(project, b + u":2"_s, u"l11:L2"_s, 15, 2.5);
    addWire(project, u"d10:1"_s, u"l11:L3"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QVERIFY(nodeOf(d, a) > 0);
    const int line = d.nodes[nodeOf(d, a)].line;
    QCOMPARE(d.warnings, warningList({ W(Kind::CannotMerge, { u"l11"_s }, line) }));
    QCOMPARE(d.lines[line].loads, QStringList({ u"l11"_s }));
    QCOMPARE(d.lines[line].phases, PhaseList({ L1, L2, L3 }));
    QVERIFY(d.lines[line].marked);
    QVERIFY(d.nodes[nodeOf(d, a)].others.isEmpty());
    QCOMPARE(d.nodes[nodeOf(d, b)].line, -1); // feeds the cooktop, so not a spare line
}

void TestDiagram::joinedPhases()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    addWire(project, u"d8:2"_s, u"d9:2"_s, 0.3, 2.5);
    const Diagram d = traceDiagram(project);
    QVERIFY(nodeOf(d, u"d8"_s) > 0);
    const int line = d.nodes[nodeOf(d, u"d8"_s)].line;
    QCOMPARE(d.warnings,
             warningList({ P(Kind::PhasesJoined, { u"d8"_s, u"d9"_s }, { L1, L2 }, line) }));
    QCOMPARE(parentOf(d, u"d8"_s).device, u"d5"_s);
    QCOMPARE(parentOf(d, u"d9"_s).device, u"d5"_s);
    QVERIFY(d.nodes[nodeOf(d, u"d8"_s)].marked);
    QVERIFY(d.nodes[nodeOf(d, u"d9"_s)].marked);
    QVERIFY(d.lines[line].marked);
    QCOMPARE(d.lines[line].loads, QStringList({ u"l3"_s, u"l5"_s }));
}

void TestDiagram::joinedAtSupply()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    addWire(project, u"supply:L1"_s, u"supply:L2"_s, 0.3, 6);
    const Diagram d = traceDiagram(project);
    QVERIFY(!d.warnings.isEmpty());
    QCOMPARE(d.warnings.first(), P(Kind::PhasesJoined, {}, { L1, L2 }));
    QCOMPARE(std::ranges::count(d.warnings, Kind::PhasesJoined, &DiagramWarning::kind), 1);
    QVERIFY(d.nodes[0].marked);
}

// L1 reaches the joint through a breaker ahead of the relays, two levels before L2.
void TestDiagram::joinedAtDifferentDepths()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    const QString early = addDevice(project, "breaker-1p-c16", 0, 9);
    addWire(project, u"d1:2"_s, early + u":1"_s, 0.3, 6);
    addWire(project, early + u":2"_s, u"d9:2"_s, 0.3, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(std::ranges::count(d.warnings, Kind::PhasesJoined, &DiagramWarning::kind), 1);
    const auto joined = std::ranges::find(d.warnings, Kind::PhasesJoined, &DiagramWarning::kind);
    QCOMPARE(joined->phases, PhaseList({ L1, L2 }));
    QCOMPARE(joined->objects, QStringList({ early, u"d9"_s }));
    for (const QString &id : { u"d9"_s, u"d11"_s }) {
        QCOMPARE(parentOf(d, id).device, u"d5"_s);
        QCOMPARE(d.nodes[nodeOf(d, id)].phases, PhaseList({ L2 }));
    }
    QCOMPARE(lineOf(d, u"d11"_s).phases, PhaseList({ L2 }));
    // L1 reached the joint first, so the socket is in the new breaker's line.
    QCOMPARE(d.nodes[nodeOf(d, u"d9"_s)].line, -1);
    QVERIFY(d.nodes[nodeOf(d, u"d9"_s)].marked);
    QCOMPARE(lineOf(d, early).loads, QStringList({ u"l5"_s }));
    QCOMPARE(lineOf(d, early).phases, PhaseList({ L1 }));
    QVERIFY(lineOf(d, early).marked);
}

// QF5 is fed from below, so the joint is at its top end, which QF4's phase must not go into.
void TestDiagram::joinedWithOneFedFromBelow()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    for (const auto &[from, to] :
         { std::pair{ "d6:3", "d9:1" }, { "d9:1", "d11:1" }, { "d9:2", "l5:L" } })
        QVERIFY(project.removeWire(
                wireBetween(project, QString::fromLatin1(from), QString::fromLatin1(to))));
    addWires(project, { { "d6:3", "d9:2" }, { "d9:2", "d11:1" }, { "d8:2", "d9:1" } });
    addWire(project, u"d9:1"_s, u"l5:L"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QVERIFY(nodeOf(d, u"d8"_s) > 0);
    const int line = d.nodes[nodeOf(d, u"d8"_s)].line;
    QCOMPARE(d.warnings,
             warningList({ P(Kind::PhasesJoined, { u"d8"_s, u"d9"_s }, { L1, L2 }, line) }));
    QCOMPARE(parentOf(d, u"d9"_s).device, u"d5"_s);
    QCOMPARE(lineOf(d, u"d11"_s).phases, PhaseList({ L2 }));
}

// L1 is on two poles of a 4P breaker, the second one's output on L2's.
void TestDiagram::secondPoleJoinsPhases4P()
{
    Project project(embeddedCatalog());
    QVERIFY(project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    addDevice(project, "breaker-4p-c25", 0, 0);
    addWires(project,
             { { "supply:L1", "d1:1" },
               { "supply:L1", "d1:7" },
               { "supply:L2", "d1:3" },
               { "supply:L3", "d1:5" },
               { "d1:8", "d1:4" } });
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ P(Kind::PhasesJoined, { u"d1"_s }, { L1, L2 }) }));
    QVERIFY(nodeOf(d, u"d1"_s) > 0);
    QVERIFY(d.nodes[nodeOf(d, u"d1"_s)].marked);
}

void TestDiagram::secondPoleJoinsPhases3P()
{
    Project project(embeddedCatalog());
    QVERIFY(project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    addDevice(project, "breaker-3p-c25", 0, 0);
    addWires(project,
             { { "supply:L1", "d1:1" },
               { "supply:L1", "d1:5" },
               { "supply:L2", "d1:3" },
               { "d1:6", "d1:4" } });
    const Diagram d = traceDiagram(project);
    QVERIFY(d.warnings.contains(P(Kind::PhasesJoined, { u"d1"_s }, { L1, L2 })));
    QCOMPARE(std::ranges::count(d.warnings, Kind::PhasesJoined, &DiagramWarning::kind), 1);
    QVERIFY(d.nodes[nodeOf(d, u"d1"_s)].marked);
}

// L1 is also on the pole of a 4P breaker that feeds the N bar, without and with the supply's N
// there.
void TestDiagram::phaseOnNeutralPole()
{
    Project project(embeddedCatalog());
    QVERIFY(project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    addDevice(project, "breaker-4p-c25", 0, 0);
    addWires(project,
             { { "supply:L1", "d1:1" },
               { "supply:L1", "d1:7" },
               { "supply:L2", "d1:3" },
               { "supply:L3", "d1:5" },
               { "d1:8", "nbar:1" },
               { "supply:PE", "pebar:1" } });
    const QString lamp = addLoad(project, "ceiling-lamp", QPointF(0, 500));
    addCable(project, u"d1:2"_s, u"nbar:2"_s, u"pebar:2"_s, lamp, 15, 1.5);
    for (const bool supplyN : { false, true }) {
        if (supplyN)
            addWire(project, u"supply:N"_s, u"nbar:3"_s, 0.3, 6);
        const Diagram d = traceDiagram(project);
        QVERIFY(d.warnings.contains(W(Kind::LineToNeutral, { u"d1"_s })));
        QCOMPARE(std::ranges::count(d.warnings, Kind::LineToNeutral, &DiagramWarning::kind), 1);
        QVERIFY(d.nodes[nodeOf(d, u"d1"_s)].marked);
    }
}

// L1 goes through the fourth pole of QF1 and the fourth pole of QF2 to QF2's output on L2. No walk
// takes the two poles, and the net between them is no phase's. Both get all three phases, so
// MissingPhase marks nothing here.
void TestDiagram::joinedBehindUnusedPole()
{
    Project project(embeddedCatalog());
    QVERIFY(project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    addDevice(project, "breaker-4p-c25", 0, 0);
    addDevice(project, "breaker-4p-c25", 0, 4);
    addWires(project,
             { { "supply:L1", "d1:1" },
               { "supply:L1", "d1:7" },
               { "supply:L2", "d1:3" },
               { "supply:L3", "d1:5" },
               { "d1:2", "d2:1" },
               { "d1:4", "d2:3" },
               { "d1:6", "d2:5" },
               { "d1:8", "d2:7" },
               { "d2:8", "d2:4" } });
    const Diagram d = traceDiagram(project);
    QVERIFY(d.warnings.contains(P(Kind::PhasesJoined, {}, { L1, L2 })));
    QCOMPARE(std::ranges::count(d.warnings, Kind::PhasesJoined, &DiagramWarning::kind), 1);
    QCOMPARE(std::ranges::count(d.warnings, Kind::LineToNeutral, &DiagramWarning::kind), 0);
    QCOMPARE(d.nodes.size(), 3);
    for (const DiagramNode &node : d.nodes)
        QVERIFY(!node.marked);
}

// L1 goes through its second pole of QF1 and through QF2, which it doesn't feed, to the supply's N.
void TestDiagram::shortToNeutralBehindUnusedPole()
{
    Project project(embeddedCatalog());
    QVERIFY(project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    addDevice(project, "breaker-3p-c25", 0, 0);
    addDevice(project, "breaker-1p-c16", 0, 3);
    addWires(project,
             { { "supply:L1", "d1:1" },
               { "supply:L1", "d1:3" },
               { "d1:4", "d2:1" },
               { "d2:2", "supply:N" } });
    const Diagram d = traceDiagram(project);
    QVERIFY(d.warnings.contains(W(Kind::LineToNeutral, {})));
    QCOMPARE(std::ranges::count(d.warnings, Kind::LineToNeutral, &DiagramWarning::kind), 1);
    QCOMPARE(std::ranges::count(d.warnings, Kind::PhasesJoined, &DiagramWarning::kind), 0);
    QCOMPARE(nodeOf(d, u"d1"_s), 1); // the rest is still traced
}

void TestDiagram::safetyNetStaysQuiet()
{
    const auto quiet = [](const Project &project) {
        const Diagram d = traceDiagram(project);
        return std::ranges::none_of(d.warnings, [](const DiagramWarning &w) {
            return w.kind == Kind::PhasesJoined || w.kind == Kind::LineToNeutral
                    || w.kind == Kind::PhaseOnNeutral;
        });
    };
    Project house(embeddedCatalog());
    addHousePanel(house);
    QVERIFY(quiet(house));

    Project withoutRelays(embeddedCatalog());
    addHousePanel(withoutRelays, false);
    QVERIFY(quiet(withoutRelays));

    // relaysWithOwnLines' panel
    Project ownLines(embeddedCatalog());
    threePhaseMain(ownLines);
    threeRelays(ownLines);
    for (const int module : { 0, 1, 2 })
        addDevice(ownLines, "breaker-1p-c16", 1, module);
    addWires(ownLines, { { "d2:2", "d5:1" }, { "d3:2", "d6:1" }, { "d4:2", "d7:1" } });
    QVERIFY(quiet(ownLines));

    // half-wired: no L2 from the supply, KV3's output and the N bar not yet wired
    for (const auto &[from, to] :
         { std::pair{ "supply:L2", "d1:3" }, { "d4:2", "d5:5" }, { "d5:N2", "nbar:1" } })
        QVERIFY(house.removeWire(
                wireBetween(house, QString::fromLatin1(from), QString::fromLatin1(to))));
    QVERIFY(quiet(house));
}

// A pump on a 1P, a 2P and a 1P breaker.
void TestDiagram::symbolNeedsEqualPoles()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    addDevice(project, "breaker-1p-c16", 1, 0);
    addDevice(project, "breaker-2p-c40", 1, 1);
    addDevice(project, "breaker-1p-c16", 1, 3);
    const QString pump = addLoad(project, "pump", QPointF(0, 500));
    addWires(project, { { "d1:2", "d2:1" }, { "d1:4", "d3:1" }, { "d1:6", "d4:1" } });
    addWire(project, u"d2:2"_s, pump + u":L1"_s, 15, 2.5);
    addWire(project, u"d3:2"_s, pump + u":L2"_s, 15, 2.5);
    addWire(project, u"d4:2"_s, pump + u":L3"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QVERIFY(nodeOf(d, u"d2"_s) > 0);
    QCOMPARE(d.warnings,
             warningList({ W(Kind::CannotMerge, { pump }, d.nodes[nodeOf(d, u"d2"_s)].line) }));
    QVERIFY(d.nodes[nodeOf(d, u"d2"_s)].others.isEmpty());
}

void TestDiagram::outputOnAnotherSupplyPhase()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    addWire(project, u"d7:2"_s, u"supply:L2"_s, 0.3, 6);
    const Diagram d = traceDiagram(project);
    QVERIFY(!d.warnings.isEmpty());
    QCOMPARE(d.nodes[0].line, 0);
    QCOMPARE(d.warnings.first(), P(Kind::PhasesJoined, { u""_s, u"d7"_s }, { L1, L2 }, 0));
    QCOMPARE(d.lines[0].loads, QStringList({ u"l1"_s, u"l2"_s }));
    QCOMPARE(d.lines[0].phases, PhaseList({ L2 }));
    QVERIFY(d.lines[0].marked);
    QVERIFY(d.nodes[0].marked);
}

void TestDiagram::feedFromBelowThreePhase()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    const QString breaker = addDevice(project, "breaker-1p-c16", 0, 9);
    addWire(project, u"d11:1"_s, breaker + u":2"_s, 0.3, 6);
    const QString socket = addLoad(project, "socket", QPointF(0, 500));
    addCable(project, breaker + u":1"_s, u"nbar:8"_s, u"pebar:8"_s, socket, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, QList<DiagramWarning>());
    QCOMPARE(parentOf(d, breaker).device, u"d5"_s);
    QCOMPARE(lineOf(d, breaker).loads, QStringList({ socket }));
    QCOMPARE(lineOf(d, breaker).phases, PhaseList({ L2 }));
}

// QF3's output is on the N bar, where an RCBO on L2 has the bottom end of its N pole.
void TestDiagram::phaseOnNBarGoesNoFurther()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    const QString rcbo = addDevice(project, "rcbo-c16-30", 0, 9);
    addWire(project, u"d11:1"_s, rcbo + u":1"_s, 0.3, 6);
    addWire(project, rcbo + u":N2"_s, u"nbar:8"_s, 0.3, 6);
    addWire(project, u"d7:2"_s, u"nbar:9"_s, 0.3, 6);
    const Diagram d = traceDiagram(project);
    QVERIFY(!d.warnings.isEmpty());
    QCOMPARE(d.warnings.first(), W(Kind::LineToNeutral, { u"d7"_s }));
    // QD1's and the RCBO's N poles, with an end on the bar, aren't named too.
    QCOMPARE(std::ranges::count(d.warnings, Kind::LineToNeutral, &DiagramWarning::kind), 1);
    QCOMPARE(std::ranges::count(d.warnings, Kind::PhaseOnNeutral, &DiagramWarning::kind), 0);
    QCOMPARE(parentOf(d, rcbo).device, u"d5"_s);
    QCOMPARE(d.nodes[nodeOf(d, rcbo)].phases, PhaseList({ L2 }));
}

// The walks of a three-phase project tell a contact's top end by its place in the pair.
void TestDiagram::contactsListTheTopTerminalFirst()
{
    for (const DeviceType &type : embeddedCatalog().deviceTypes) {
        for (const DeviceVariant &variant : type.variants) {
            for (const ContactSpec &c : variant.contacts) {
                const auto y = [&](const QString &name) {
                    return std::ranges::find(variant.terminals, name, &TerminalSpec::name)
                            ->position.y();
                };
                QVERIFY2(y(c.top) < 45 && y(c.bottom) >= 45, qPrintable(type.id));
            }
        }
    }
}

void TestDiagram::supplyPhaseOnNeutral()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    addWire(project, u"supply:L2"_s, u"nbar:8"_s, 0.3, 6);
    const Diagram one = traceDiagram(project);
    QCOMPARE(one.warnings, warningList({ W(Kind::LineToNeutral, {}) }));
    QCOMPARE(one.nodes.size(), 1);
    QVERIFY(one.lines.isEmpty());

    addWire(project, u"supply:L3"_s, u"nbar:9"_s, 0.3, 6);
    const Diagram two = traceDiagram(project);
    QCOMPARE(two.warnings,
             warningList({ W(Kind::LineToNeutral, {}), P(Kind::PhasesJoined, {}, { L2, L3 }) }));
    QCOMPARE(two.nodes.size(), 1);
    QCOMPARE(two.phaseCurrent, QList<double>({ 0, 0, 0 }));
}

void TestDiagram::bypassedOnEveryPhaseWarnsOnce()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    addWires(project,
             { { "supply:L1", "d1:2" }, { "supply:L2", "d1:4" }, { "supply:L3", "d1:6" } });
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::Bypassed, { u"d1"_s }) }));
}

void TestDiagram::spareThreePhaseLines()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    addDevice(project, "breaker-3p-c16", 1, 0);
    addDevice(project, "breaker-1p-c16", 1, 3);
    addWires(project,
             { { "d1:2", "d2:1" }, { "d1:4", "d2:3" }, { "d1:6", "d2:5" }, { "d1:6", "d3:1" } });
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, QList<DiagramWarning>());
    QCOMPARE(lineDevices(d), QStringList({ u"d2"_s, u"d3"_s }));
    QCOMPARE(d.lines[0].phases, PhaseList({ L1, L2, L3 }));
    QCOMPARE(d.lines[1].phases, PhaseList({ L3 }));
    QVERIFY(d.lines[0].loads.isEmpty());
    QCOMPARE(d.phaseCurrent, QList<double>({ 0, 0, 0 }));
}

void TestDiagram::pumpLine()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    const QString pump = addLoad(project, "pump", QPointF(0, 500));
    addWire(project, u"d1:2"_s, pump + u":L1"_s, 15, 2.5);
    addWire(project, u"d1:4"_s, pump + u":L2"_s, 15, 2.5);
    addWire(project, u"d1:6"_s, pump + u":L3"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, QList<DiagramWarning>());
    const DiagramLine line = lineOf(d, u"d1"_s);
    QCOMPARE(line.loads, QStringList({ pump }));
    QVERIFY(near(line.power, 3000));
    QVERIFY(near(line.current, 1000 / 0.8 / 230));
}

void TestDiagram::threePoleHasNoNeutralPole()
{
    Project project(embeddedCatalog());
    addHousePanel(project, false);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, QList<DiagramWarning>());
    QCOMPARE(d.nodes.size(), 9);

    // Nor when one of its poles has no phase.
    QVERIFY(project.removeWire(wireBetween(project, u"supply:L3"_s, u"d1:5"_s)));
    for (const DiagramWarning &w : traceDiagram(project).warnings)
        QVERIFY(w.kind != Kind::NeutralMismatch);
}

void TestDiagram::emptyThreePhaseProject()
{
    Project project(embeddedCatalog());
    QVERIFY(project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    const Diagram d = traceDiagram(project);
    QVERIFY(d.threePhase);
    QCOMPARE(d.nodes.size(), 1);
    QVERIFY(d.lines.isEmpty());
    QVERIFY(d.warnings.isEmpty());
    QVERIFY(d.feed.sections.isEmpty());
    QCOMPARE(d.power, 0.0);
    QCOMPARE(d.phasePower, QList<double>({ 0, 0, 0 }));
    QCOMPARE(d.phaseCurrent, QList<double>({ 0, 0, 0 }));
    QVERIFY(!phaseImbalance(d));
}

void TestDiagram::imbalance()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    QCOMPARE(phaseImbalance(traceDiagram(project)), std::optional(std::pair(L3, L2)));
    const auto imbalanceOf = [](const QList<double> &currents) {
        Diagram d;
        d.threePhase = true;
        d.phaseCurrent = currents;
        return phaseImbalance(d);
    };
    QVERIFY(!imbalanceOf({ 10.0, 7.1, 8 })); // 29 %
    QVERIFY(!imbalanceOf({ 9.9, 1, 1 }));
    QCOMPARE(imbalanceOf({ 10.0, 6.9, 8 }), std::optional(std::pair(L1, L2))); // 31 %
    Project single(embeddedCatalog());
    relayTutorialPanel(single);
    QVERIFY(!phaseImbalance(traceDiagram(single)));
}

void TestDiagram::mainRatingOfHousePanel()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    QCOMPARE(mainRating(project, traceDiagram(project)), 25.0);

    QVERIFY(project.removeDevice(u"d1"));
    QCOMPARE(mainRating(project, traceDiagram(project)), 32.0);

    // QF2 is 3P too, but nothing except the cooktop goes through it.
    addWires(project,
             { { "supply:L1", "d2:1" }, { "supply:L2", "d3:1" }, { "supply:L3", "d4:1" } });
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, QList<DiagramWarning>());
    QCOMPARE(mainRating(project, d), 32.0);

    Project single(embeddedCatalog());
    relayTutorialPanel(single);
    QCOMPARE(mainRating(single, traceDiagram(single)), single.supplySettings().upstreamRating);
}

// KV3's phase wires deleted and L3 wired from QF1 straight to QD1.
void TestDiagram::relaySkippedAtDevice()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"d1:6"_s, u"d4:1"_s)));
    QVERIFY(project.removeWire(wireBetween(project, u"d4:2"_s, u"d5:5"_s)));
    addWire(project, u"d1:6"_s, u"d5:5"_s, 0.3, 6);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings,
             warningList({ P(Kind::RelaySkipped, { u"d2"_s, u"d3"_s }, { L3 }),
                           W(Kind::NoFeed, { u"d4"_s }) }));
    // Marked where the phases come together, not at QF2 and the cooktop after it.
    for (const DiagramNode &node : d.nodes)
        QCOMPARE(node.marked, node.device == u"d5"_s);
    QVERIFY(std::ranges::none_of(d.lines, &DiagramLine::marked));
}

// Each phase feeds its own breaker and lamp, L3 without a relay (call 14 b).
void TestDiagram::relaySkippedByLoadsOnly()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    addDevice(project, "voltage-relay-63", 0, 3);
    addDevice(project, "voltage-relay-63", 0, 5);
    for (const int module : { 0, 1, 2 })
        addDevice(project, "breaker-1p-c16", 1, module);
    addWires(project,
             { { "supply:N", "nbar:1" },
               { "supply:PE", "pebar:1" },
               { "d1:2", "d2:1" },
               { "d1:4", "d3:1" },
               { "d2:2", "d4:1" },
               { "d3:2", "d5:1" },
               { "d1:6", "d6:1" } });
    for (int i = 0; i < 3; ++i) {
        const QString lamp = addLoad(project, "ceiling-lamp", QPointF(45 * i, 500));
        addCable(project, u"d%1:2"_s.arg(4 + i), u"nbar:%1"_s.arg(2 + i), u"pebar:%1"_s.arg(2 + i),
                 lamp, 15, 1.5);
    }
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ P(Kind::RelaySkipped, { u"d2"_s, u"d3"_s }, { L3 }) }));
    QVERIFY(std::ranges::none_of(d.nodes, &DiagramNode::marked));
    QVERIFY(std::ranges::none_of(d.lines, &DiagramLine::marked));
}

// A 1P line off QF1, before relays on all three phases.
void TestDiagram::lineBeforeRelaysIsFine()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    const QString breaker = addDevice(project, "breaker-1p-c16", 0, 9);
    addWire(project, u"d1:6"_s, breaker + u":1"_s, 0.3, 6);
    const QString socket = addLoad(project, "socket", QPointF(0, 500));
    addCable(project, breaker + u":2"_s, u"nbar:8"_s, u"pebar:8"_s, socket, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(std::ranges::count(d.warnings, Kind::RelaySkipped, &DiagramWarning::kind), 0);
    QCOMPARE(parentOf(d, breaker).device, u"d1"_s);
    QCOMPARE(lineOf(d, breaker).phases, PhaseList({ L3 }));
}

// Call 15.
void TestDiagram::parallelWireIsOnlyBypassed()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    addWire(project, u"d4:1"_s, u"d4:2"_s, 0.3, 6);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ W(Kind::Bypassed, { u"d4"_s }) }));
    const int symbol = nodeOf(d, u"d4"_s);
    QCOMPARE(symbol, nodeOf(d, u"d2"_s));
    QVERIFY(d.nodes[symbol].marked);
}

void TestDiagram::missingPhaseWarnsOnce()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"supply:L2"_s, u"d1:3"_s)));
    const Diagram d = traceDiagram(project);
    QVERIFY(d.warnings.contains(P(Kind::MissingPhase, { u"d1"_s }, { L1, L3 })));
    QCOMPARE(std::ranges::count(d.warnings, Kind::MissingPhase, &DiagramWarning::kind), 1);
    QVERIFY(d.nodes[nodeOf(d, u"d1"_s)].marked);
}

void TestDiagram::cooktopGetsL1Twice()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"d6:4"_s, u"l11:L2"_s)));
    addWire(project, u"d6:2"_s, u"l11:L2"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    const int line = d.nodes[nodeOf(d, u"d6"_s)].line;
    QCOMPARE(d.warnings, warningList({ P(Kind::MissingPhase, { u"l11"_s }, { L1, L3 }, line) }));
    QVERIFY(d.lines[line].marked);
}

// Lamp 2's N is on QF5's output, which is on L2.
void TestDiagram::lampBetweenPhases()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"l1:N"_s, u"l2:N"_s)));
    addWire(project, u"d9:2"_s, u"l2:N"_s, 15, 1.5);
    const Diagram d = traceDiagram(project);
    const int line = d.nodes[nodeOf(d, u"d7"_s)].line;
    QCOMPARE(d.warnings,
             warningList({ P(Kind::BetweenPhases, { u"l2"_s }, { L1, L2 }, line),
                           W(Kind::NoNeutral, { u"l2"_s }, line) }));
    QCOMPARE(d.lines[line].loads, QStringList({ u"l1"_s, u"l2"_s }));
    QVERIFY(d.lines[line].marked);
}

void TestDiagram::neutralBypassesFourPoleRcd()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"nbar:2"_s, u"l1:N"_s)));
    addWire(project, u"supply:N"_s, u"l1:N"_s, 15, 1.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ N(d.nodes[nodeOf(d, u"d7"_s)].line, { u"d5"_s }, {}) }));
}

// A pump behind QD1 has no N to check.
void TestDiagram::pumpHasNoNeutralWarning()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    const QString breaker = addDevice(project, "breaker-3p-c16", 0, 9);
    const QString pump = addLoad(project, "pump", QPointF(0, 500));
    for (const auto &[from, pole, output, phase] :
         { std::tuple{ u"d8:1"_s, u":1"_s, u":2"_s, u":L1"_s },
           { u"d11:1"_s, u":3"_s, u":4"_s, u":L2"_s },
           { u"d10:1"_s, u":5"_s, u":6"_s, u":L3"_s } }) {
        addWire(project, from, breaker + pole, 0.3, 6);
        addWire(project, breaker + output, pump + phase, 15, 2.5);
    }
    addWire(project, u"pebar:8"_s, pump + u":PE"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, QList<DiagramWarning>());
    QCOMPARE(lineOf(d, breaker).loads, QStringList({ pump }));
}

// Merge rule 12: no L2 from the supply, L3 past KV3, and lamp 2's N on QF6's output.
void TestDiagram::threePhaseWarningOrder()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    for (const auto &[from, to] : { std::pair{ "supply:L2", "d1:3" },
                                    { "d1:6", "d4:1" },
                                    { "d4:2", "d5:5" },
                                    { "l1:N", "l2:N" } })
        QVERIFY(project.removeWire(
                wireBetween(project, QString::fromLatin1(from), QString::fromLatin1(to))));
    addWire(project, u"d1:6"_s, u"d5:5"_s, 0.3, 6);
    addWire(project, u"d10:2"_s, u"l2:N"_s, 15, 1.5);
    QList<Kind> kinds;
    for (const DiagramWarning &w : traceDiagram(project).warnings) {
        if (kinds.isEmpty() || kinds.last() != w.kind)
            kinds << w.kind;
    }
    QCOMPARE(kinds,
             QList<Kind>({ Kind::RelaySkipped, Kind::MissingPhase, Kind::BetweenPhases,
                           Kind::NoFeed, Kind::NoNeutral }));
}

// QF1, KV1-KV3, QF2 and a pump, with a wire from a relay to QF2 removed.
void TestDiagram::pumpBehindRelaysMissingPhase()
{
    for (int missing = 0; missing < 3; ++missing) {
        Project project(embeddedCatalog());
        threePhaseMain(project);
        threeRelays(project);
        const QString breaker = addDevice(project, "breaker-3p-c16", 1, 0);
        const QString pump = addLoad(project, "pump", QPointF(0, 500));
        PhaseList gets;
        for (int i = 0; i < 3; ++i) {
            const QString phase = QString::number(i + 1);
            addWire(project, breaker + u':' + QString::number(2 * i + 2), pump + u":L"_s + phase,
                    15, 2.5);
            if (i == missing)
                continue;
            gets << Phases[i];
            addWire(project, u"d%1:2"_s.arg(i + 2), breaker + u':' + QString::number(2 * i + 1),
                    0.3, 6);
        }
        const Diagram d = traceDiagram(project);
        QCOMPARE(d.warnings, warningList({ P(Kind::MissingPhase, { breaker }, gets) }));
        QVERIFY(d.nodes[nodeOf(d, breaker)].marked);
    }
}

// QF1, three 1P breakers and a pump, with a wire from a 1P breaker to the pump removed.
void TestDiagram::pumpBehindBreakersMissingPhase()
{
    for (int missing = 0; missing < 3; ++missing) {
        Project project(embeddedCatalog());
        threePhaseMain(project);
        const QString pump = addLoad(project, "pump", QPointF(0, 500));
        PhaseList gets;
        for (int i = 0; i < 3; ++i) {
            const QString breaker = addDevice(project, "breaker-1p-c16", 0, 3 + i);
            addWire(project, u"d1:%1"_s.arg(2 * i + 2), breaker + u":1"_s, 0.3, 6);
            if (i == missing)
                continue;
            gets << Phases[i];
            addWire(project, breaker + u":2"_s, pump + u":L%1"_s.arg(i + 1), 15, 2.5);
        }
        const Diagram d = traceDiagram(project);
        QCOMPARE(d.warnings.size(), 1);
        const int line = d.warnings[0].line;
        QCOMPARE(d.warnings[0], P(Kind::MissingPhase, { pump }, gets, line));
        QCOMPARE(d.lines[line].loads, QStringList({ pump }));
        QVERIFY(d.lines[line].marked);
    }
}

// A pump's L1 and L2 come through relays, its L3 straight from QF1.
void TestDiagram::relaySkippedAtLoad()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    threeRelays(project);
    QVERIFY(project.removeDevice(u"d4"_s));
    const QString pump = addLoad(project, "pump", QPointF(0, 500));
    addWire(project, u"d2:2"_s, pump + u":L1"_s, 15, 2.5);
    addWire(project, u"d3:2"_s, pump + u":L2"_s, 15, 2.5);
    addWire(project, u"d1:6"_s, pump + u":L3"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.lines.size(), 1);
    QCOMPARE(d.lines[0].loads, QStringList({ pump }));
    QCOMPARE(d.warnings, warningList({ P(Kind::RelaySkipped, { u"d2"_s, u"d3"_s }, { L3 }, 0) }));
    QVERIFY(d.lines[0].marked);
    QVERIFY(std::ranges::none_of(d.nodes, &DiagramNode::marked));
}

// Two 3P breakers, each with its own relays on L1 and L2 and its L3 straight from QF1.
void TestDiagram::relaysOfEveryPlaceAreNamed()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    for (const int module : { 3, 5, 7, 9 })
        addDevice(project, "voltage-relay-63", 0, module);
    addDevice(project, "breaker-3p-c16", 1, 0);
    addDevice(project, "breaker-3p-c16", 1, 3);
    addWires(project,
             { { "d1:2", "d2:1" },
               { "d1:4", "d3:1" },
               { "d1:2", "d4:1" },
               { "d1:4", "d5:1" },
               { "d2:2", "d6:1" },
               { "d3:2", "d6:3" },
               { "d1:6", "d6:5" },
               { "d4:2", "d7:1" },
               { "d5:2", "d7:3" },
               { "d1:6", "d7:5" } });
    const Diagram d = traceDiagram(project);
    QCOMPARE(
            d.warnings,
            warningList({ P(Kind::RelaySkipped, { u"d2"_s, u"d3"_s, u"d4"_s, u"d5"_s }, { L3 }) }));
    for (const DiagramNode &node : d.nodes)
        QCOMPARE(node.marked, node.device == u"d6"_s || node.device == u"d7"_s);
}

// L3 is wired past KV3, and a bypassed relay is on another branch of L3.
void TestDiagram::bypassedRelayElsewhereIsNotPassed()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"d1:6"_s, u"d4:1"_s)));
    QVERIFY(project.removeWire(wireBetween(project, u"d4:2"_s, u"d5:5"_s)));
    const QString breaker = addDevice(project, "breaker-1p-c16", 0, 9);
    const QString relay = addDevice(project, "voltage-relay-63", 0, 10);
    addWire(project, u"d1:6"_s, u"d5:5"_s, 0.3, 6);
    addWire(project, u"d1:6"_s, breaker + u":1"_s, 0.3, 6);
    addWire(project, breaker + u":2"_s, relay + u":1"_s, 0.3, 6);
    addWire(project, relay + u":1"_s, relay + u":2"_s, 0.3, 6);
    QCOMPARE(traceDiagram(project).warnings,
             warningList({ W(Kind::Bypassed, { relay }),
                           P(Kind::RelaySkipped, { u"d2"_s, u"d3"_s }, { L3 }),
                           W(Kind::NoFeed, { u"d4"_s }) }));
}

// Three 4P breakers on one phase each are a symbol; its third wire to a 3P breaker is missing.
void TestDiagram::missingPhaseBehindFourPoleSymbol()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    for (const int module : { 0, 4, 8 })
        addDevice(project, "breaker-4p-c25", 1, module);
    const QString breaker = addDevice(project, "breaker-3p-c16", 0, 3);
    addWires(project,
             { { "d1:2", "d2:1" },
               { "d1:4", "d3:1" },
               { "d1:6", "d4:1" },
               { "d2:2", "d5:1" },
               { "d3:2", "d5:3" } });
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings,
             warningList({ P(Kind::MissingPhase, { breaker }, { L1, L2 }),
                           P(Kind::MissingPhase, { u"d2"_s }, { L1 }),
                           P(Kind::MissingPhase, { u"d3"_s }, { L2 }),
                           P(Kind::MissingPhase, { u"d4"_s }, { L3 }) }));
    QCOMPARE(parentOf(d, breaker).others, QStringList({ u"d3"_s }));
    QVERIFY(d.nodes[nodeOf(d, breaker)].marked);
}

// The same with three 3P breakers and a pump.
void TestDiagram::missingPhaseBehindThreePoleSymbol()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    for (const int module : { 0, 3, 6 })
        addDevice(project, "breaker-3p-c16", 1, module);
    const QString pump = addLoad(project, "pump", QPointF(0, 500));
    addWires(project, { { "d1:2", "d2:1" }, { "d1:4", "d3:1" }, { "d1:6", "d4:1" } });
    addWire(project, u"d2:2"_s, pump + u":L1"_s, 15, 2.5);
    addWire(project, u"d3:2"_s, pump + u":L2"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    const int line = d.nodes[nodeOf(d, u"d2"_s)].line;
    QVERIFY(line >= 0);
    QCOMPARE(d.warnings,
             warningList({ P(Kind::MissingPhase, { u"d2"_s }, { L1 }),
                           P(Kind::MissingPhase, { u"d3"_s }, { L2 }),
                           P(Kind::MissingPhase, { u"d4"_s }, { L3 }),
                           P(Kind::MissingPhase, { pump }, { L1, L2 }, line) }));
    QCOMPARE(d.lines[line].loads, QStringList({ pump }));
    QVERIFY(d.lines[line].marked);
}

// A 3P breaker fed by a 1P one.
void TestDiagram::missingPhaseUnderOnePole()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    addDevice(project, "breaker-1p-c16", 0, 3);
    const QString breaker = addDevice(project, "breaker-3p-c16", 1, 0);
    addWires(project, { { "d1:2", "d2:1" }, { "d2:2", "d3:1" } });
    const Diagram d = traceDiagram(project);
    QCOMPARE(d.warnings, warningList({ P(Kind::MissingPhase, { breaker }, { L1 }) }));
    QVERIFY(d.nodes[nodeOf(d, breaker)].marked);
}

// A pump gets L1 through KV1 and also from before it, and L3 through KV3.
void TestDiagram::relayOfASkippingPhaseIsNotNamed()
{
    Project project(embeddedCatalog());
    threePhaseMain(project);
    threeRelays(project);
    const QString pump = addLoad(project, "pump", QPointF(0, 500));
    addWire(project, u"d2:2"_s, pump + u":L1"_s, 15, 2.5);
    addWire(project, u"d1:2"_s, pump + u":L2"_s, 15, 2.5);
    addWire(project, u"d4:2"_s, pump + u":L3"_s, 15, 2.5);
    const Diagram d = traceDiagram(project);
    const int line = d.nodes[nodeOf(d, u"d2"_s)].line;
    QCOMPARE(d.warnings,
             warningList({ P(Kind::RelaySkipped, { u"d4"_s }, { L1 }, line),
                           P(Kind::MissingPhase, { pump }, { L1, L3 }, line) }));
}

void TestDiagram::breakersAheadOfRelays()
{
    for (const bool withMain : { true, false }) {
        Project project(embeddedCatalog());
        breakersThenRelays(project, withMain);
        const Diagram d = traceDiagram(project);
        QCOMPARE(d.warnings, QList<DiagramWarning>());
        QVERIFY(std::ranges::none_of(d.nodes, &DiagramNode::marked));
        const int breakers = nodeOf(d, u"d2"_s);
        const int relays = nodeOf(d, u"d5"_s);
        const int rcd = nodeOf(d, u"d8"_s);
        QVERIFY(breakers > 0 && relays > 0 && rcd > 0);
        QCOMPARE(parentOf(d, u"d2"_s).device, withMain ? u"d1"_s : QString());
        QCOMPARE(parentOf(d, u"d2"_s).children, QList<int>({ breakers }));
        QCOMPARE(devicesOf(d.nodes[breakers]), QStringList({ u"d2"_s, u"d3"_s, u"d4"_s }));
        QCOMPARE(d.nodes[breakers].phases, PhaseList({ L1, L2, L3 }));
        QCOMPARE(d.nodes[breakers].children, QList<int>({ relays }));
        QCOMPARE(devicesOf(d.nodes[relays]), QStringList({ u"d5"_s, u"d6"_s, u"d7"_s }));
        QCOMPARE(d.nodes[relays].phases, PhaseList({ L1, L2, L3 }));
        QCOMPARE(d.nodes[relays].children, QList<int>({ rcd }));
        QCOMPARE(d.nodes[rcd].children,
                 QList<int>({ nodeOf(d, u"d9"_s), nodeOf(d, u"d10"_s), nodeOf(d, u"d11"_s) }));
    }
}

// L3 goes to KV3 without its 1P breaker.
void TestDiagram::breakerMissingAheadOfARelay()
{
    for (const bool withMain : { true, false }) {
        Project project(embeddedCatalog());
        breakersThenRelays(project, withMain);
        QVERIFY(project.removeDevice(u"d4"_s));
        addWire(project, withMain ? u"d1:6"_s : u"supply:L3"_s, u"d7:1"_s, 0.3, 6);
        const Diagram d = traceDiagram(project);
        QCOMPARE(d.warnings, warningList({ W(Kind::CannotMerge, { u"d8"_s }) }));
        QVERIFY(d.nodes[nodeOf(d, u"d8"_s)].marked);
        for (const DiagramNode &node : d.nodes)
            QVERIFY(node.others.isEmpty());
    }
}

QTEST_APPLESS_MAIN(TestDiagram)
#include "tst_diagram.moc"
