// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/diagram.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/results.h"
#include "core/simulation.h"
#include "housepanel.h"

#include <QSignalSpy>
#include <QtTest>

#include <limits>

using namespace Qt::StringLiterals;

namespace {

PlacedDevice preset(const char *id, int row, int module)
{
    for (const Preset &p : embeddedCatalog().presets) {
        if (p.id == QLatin1StringView(id))
            return deviceFromPreset(p, row, module);
    }
    qFatal("unknown preset %s", id);
}

} // namespace

Q_DECLARE_METATYPE(Conductor)
Q_DECLARE_METATYPE(WireCheck)

class TestWires : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void terminalIdsListEveryTerminal();
    void rolesAndCapacity();
    void conductorRule_data();
    void conductorRule();
    void phaseColoursFollowThePanel();
    void singlePhaseColoursUnchanged();
    void housePanelIsValid_data();
    void housePanelIsValid();
    void threePhaseLoadsDoNotBreakTheSimulation();
    void addsWireWithStableIdAndSignal();
    void restoresGivenIdAtIndex();
    void refusedWires_data();
    void refusedWires();
    void wireLengthRange_data();
    void wireLengthRange();
    void updateWireChangesSection();
    void removingDeviceRemovesItsWires();
    void poleChangeRefusedWhenItOrphansWires();
    void enclosureShrinkRefusedWithWiredBarHole();
    void checksHandDrawnPoints_data();
    void checksHandDrawnPoints();
    void checksTheSide();
    void enclosureCarriesPointsOfBarAndLoadWires_data();
    void enclosureCarriesPointsOfBarAndLoadWires();
    void enclosureKeepsPointsInRange();

private:
    [[nodiscard]] Wire wire(const QString &from, const QString &to, double section = 2.5) const
    {
        return Wire{ {}, from, to, section, m_project->conductorFor(from, to) };
    }

    std::unique_ptr<Project> m_project;
};

void TestWires::init()
{
    m_project = std::make_unique<Project>(embeddedCatalog());
    QCOMPARE(m_project->addDevice(preset("breaker-2p-c40", 0, 0)), u"d1"_s);
    QCOMPARE(m_project->addDevice(preset("rcd-2p-40-30", 0, 2)), u"d2"_s);
    QCOMPARE(m_project->addDevice(preset("breaker-1p-c10", 0, 4)), u"d3"_s);
}

void TestWires::terminalIdsListEveryTerminal()
{
    const QStringList ids = m_project->terminalIds();
    QCOMPARE(ids.mid(0, 4),
             (QStringList{ u"supply:L"_s, u"supply:N"_s, u"supply:PE"_s, u"nbar:1"_s }));
    for (const QString &id : { u"nbar:8"_s, u"pebar:8"_s, u"d1:4"_s, u"d2:N2"_s, u"d3:2"_s })
        QVERIFY2(ids.contains(id), qPrintable(id));
    QVERIFY(!ids.contains(u"nbar:9"_s));
    QVERIFY(!ids.contains(u"d3:3"_s));
    QCOMPARE(terminalObject(u"d2:N1"_s), u"d2"_s);
    QCOMPARE(terminalName(u"d2:N1"_s), u"N1"_s);
    QCOMPARE(terminalId(u"nbar"_s, u"3"_s), u"nbar:3"_s);
}

void TestWires::rolesAndCapacity()
{
    QCOMPARE(m_project->terminalRole(u"supply:PE"_s), std::optional(Conductor::PE));
    QCOMPARE(m_project->terminalRole(u"nbar:2"_s), std::optional(Conductor::N));
    QVERIFY(!m_project->terminalRole(u"d1:3"_s));
    QCOMPARE(m_project->terminalRole(u"d2:N1"_s), std::optional(Conductor::N));
    QCOMPARE(m_project->terminalRole(u"d3:1"_s), std::optional(Conductor::L));

    QCOMPARE(m_project->wireCapacity(u"pebar:1"_s), 1);
    QCOMPARE(m_project->wireCapacity(u"d1:1"_s), 2);
    QCOMPARE(m_project->wireCapacity(u"supply:L"_s), 2);
    QCOMPARE(m_project->wireCapacity(u"d9:1"_s), 0);
}

void TestWires::conductorRule_data()
{
    QTest::addColumn<QString>("from");
    QTest::addColumn<QString>("to");
    QTest::addColumn<Conductor>("expected");
    QTest::newRow("supply N first") << u"supply:N"_s << u"d1:3"_s << Conductor::N;
    QTest::newRow("second end has role") << u"d1:4"_s << u"d2:N1"_s << Conductor::N;
    QTest::newRow("first end wins") << u"d1:2"_s << u"d2:1"_s << Conductor::L;
    QTest::newRow("no roles") << u"d1:1"_s << u"d1:3"_s << Conductor::L;
    QTest::newRow("N then L") << u"supply:N"_s << u"d3:1"_s << Conductor::N;
    QTest::newRow("L then N") << u"d3:1"_s << u"supply:N"_s << Conductor::L;
}

void TestWires::conductorRule()
{
    QFETCH(QString, from);
    QFETCH(QString, to);
    QFETCH(Conductor, expected);
    QCOMPARE(m_project->conductorFor(from, to), expected);
}

void TestWires::phaseColoursFollowThePanel()
{
    Project project(embeddedCatalog());
    QVERIFY(project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    QVERIFY(project.setEnclosure(QString::fromLatin1(Project::ThreePhaseEnclosureId)));
    QCOMPARE(project.addDevice(preset("breaker-3p-c25", 0, 0)), u"d1"_s);
    QCOMPARE(project.addDevice(preset("voltage-relay-63", 0, 5)), u"d2"_s);
    QCOMPARE(project.addDevice(preset("rcd-4p-40-30", 1, 0)), u"d3"_s);
    QCOMPARE(project.addDevice(preset("breaker-1p-c10", 1, 7)), u"d4"_s);
    QCOMPARE(project.addDevice(preset("breaker-1p-c16", 1, 8)), u"d5"_s);
    const LoadType *lamp = embeddedCatalog().loadType(u"ceiling-lamp");
    QVERIFY(lamp);
    PlacedLoad placed = loadFromType(*lamp, { 0, 394 });
    placed.id = u"l1"_s;
    QCOMPARE(project.addLoad(placed), u"l1"_s);

    const auto draw = [&](const QString &from, const QString &to, Conductor expected) {
        QCOMPARE(project.conductorFor(from, to), expected);
        QVERIFY(!project.addWire(Wire{ {}, from, to, 6, expected }).isEmpty());
    };
    draw(u"supply:L2"_s, u"d1:3"_s, Conductor::L2);
    draw(u"d1:4"_s, u"d2:1"_s, Conductor::L2); // the other end of the pole
    draw(u"d2:2"_s, u"d3:3"_s, Conductor::L2);
    draw(u"d3:N2"_s, u"nbar:1"_s, Conductor::N);
    QCOMPARE(project.conductorFor(u"d1:5"_s, u"d3:5"_s), Conductor::L); // nothing on either
    // drawn the other way round: the second end knows its phase, the first has none
    QCOMPARE(project.conductorFor(u"d1:5"_s, u"d1:3"_s), Conductor::L2);
    // a generic L wire first, an L1 wire second: only the phase tells
    QVERIFY(!project.addWire(Wire{ {}, u"d1:6"_s, u"d3:6"_s, 6, Conductor::L }).isEmpty());
    QVERIFY(!project.addWire(Wire{ {}, u"d1:6"_s, u"d3:5"_s, 6, Conductor::L1 }).isEmpty());
    QCOMPARE(project.conductorFor(u"d1:6"_s, u"d1:5"_s), Conductor::L1);
    QVERIFY(!project.addWire(Wire{ {}, u"d3:2"_s, u"d4:1"_s, 6, Conductor::L1 }).isEmpty());
    draw(u"d4:1"_s, u"d5:1"_s, Conductor::L1); // a jumper takes the phase wire on it
    QCOMPARE(project.conductorFor(u"d4:2"_s, u"l1:L"_s), Conductor::L);
    QCOMPARE(project.conductorFor(u"l1:L"_s, u"d4:2"_s), Conductor::L);
}

void TestWires::singlePhaseColoursUnchanged()
{
    QCOMPARE(m_project->addDevice(preset("breaker-1p-c10", 0, 6)), u"d4"_s);
    QVERIFY(!m_project->addWire(Wire{ {}, u"d1:3"_s, u"d2:1"_s, 6, Conductor::N }).isEmpty());
    QCOMPARE(m_project->conductorFor(u"d3:1"_s, u"d4:1"_s), Conductor::L);
    // three-phase would take the N wire on d1:3; here only the roles count
    QCOMPARE(m_project->conductorFor(u"d1:3"_s, u"d1:1"_s), Conductor::L);
    QCOMPARE(m_project->conductorFor(u"d1:4"_s, u"d2:N1"_s), Conductor::N);
    QCOMPARE(m_project->conductorFor(u"supply:N"_s, u"d3:1"_s), Conductor::N);
}

void TestWires::housePanelIsValid_data()
{
    QTest::addColumn<bool>("relays");
    QTest::addColumn<int>("devices");
    QTest::addColumn<int>("wires");
    QTest::newRow("with relays") << true << 11 << 46;
    QTest::newRow("without relays") << false << 8 << 40;
}

void TestWires::housePanelIsValid()
{
    QFETCH(bool, relays);
    QFETCH(int, devices);
    QFETCH(int, wires);
    Project project(embeddedCatalog());
    addHousePanel(project, relays);
    QCOMPARE(project.devices().size(), devices);
    QCOMPARE(project.loads().size(), 11);
    QCOMPARE(project.wires().size(), wires);
    for (const PlacedDevice &d : project.devices())
        QCOMPARE(project.placement(d), Placement::Fits);
    for (const PlacedLoad &l : project.loads())
        QCOMPARE(project.loadPlacement(l), LoadPlacement::Fits);
    for (const Wire &w : project.wires())
        QCOMPARE(project.wireCheck(w), WireCheck::Ok);

    const QStringList designations = { u"QF1"_s, u"KV1"_s, u"KV2"_s, u"KV3"_s, u"QD1"_s, u"QF2"_s,
                                       u"QF3"_s, u"QF4"_s, u"QF5"_s, u"QF6"_s, u"QF7"_s };
    for (int i = 0; i < 11; ++i) {
        const QString id = u"d%1"_s.arg(i + 1);
        QCOMPARE(project.designation(id), project.device(id) ? designations[i] : QString());
    }
    QCOMPARE(project.cableWires(u"d6:2"_s, u"l11:L1"_s).size(), 5);

    const auto conductor = [&](const QString &from, const QString &to) {
        for (const Wire &w : project.wires()) {
            if (w.from == from && w.to == to)
                return w.conductor;
        }
        qFatal("no wire %s -> %s", qPrintable(from), qPrintable(to));
    };
    QCOMPARE(conductor(u"d5:2"_s, u"d6:1"_s), Conductor::L1);
    QCOMPARE(conductor(u"d7:1"_s, u"d8:1"_s), Conductor::L1);
    QCOMPARE(conductor(u"d6:3"_s, u"d9:1"_s), Conductor::L2);
    QCOMPARE(conductor(u"d6:5"_s, u"d10:1"_s), Conductor::L3);
    QCOMPARE(conductor(u"d7:2"_s, u"l1:L"_s), Conductor::L);
    QCOMPARE(conductor(u"d6:2"_s, u"l11:L1"_s), Conductor::L1);
    QCOMPARE(conductor(u"d6:4"_s, u"l11:L2"_s), Conductor::L2);
    QCOMPARE(conductor(u"d6:6"_s, u"l11:L3"_s), Conductor::L3);
    QCOMPARE(housePanelOn().size(), 12);
    for (const QString &id : housePanelOn())
        QVERIFY2(project.device(id) || project.load(id), qPrintable(id));
}

// The simulation still knows only L; a three-phase load must not crash it or its readers.
void TestWires::threePhaseLoadsDoNotBreakTheSimulation()
{
    Project project(embeddedCatalog());
    addHousePanel(project);
    const LoadType *pump = embeddedCatalog().loadType(u"pump");
    QVERIFY(pump);
    PlacedLoad placed = loadFromType(*pump, { 0, 450 });
    placed.id = u"l12"_s;
    QCOMPARE(project.addLoad(placed), u"l12"_s);
    QCOMPARE(placed.powerFactor, 0.8);

    Simulation simulation(project);
    simulation.reset(housePanelOn());
    QVERIFY(simulation.setOn(u"l11"_s, true));
    QVERIFY(simulation.setOn(u"l12"_s, true));
    simulation.step(1);
    QVERIFY(std::isfinite(simulation.loadCurrent(u"l11"_s)));
    QVERIFY(std::isfinite(simulation.loadCurrent(u"l12"_s)));
    QVERIFY(!resultRows(project, simulation).isEmpty());
    QVERIFY(!traceDiagram(project).nodes.isEmpty());
}

void TestWires::addsWireWithStableIdAndSignal()
{
    QSignalSpy changed(m_project.get(), &Project::changed);
    QCOMPARE(m_project->addWire(wire(u"supply:L"_s, u"d1:1"_s, 10)), u"w1"_s);
    QCOMPARE(changed.size(), 1);
    const Wire *stored = m_project->wire(u"w1");
    QVERIFY(stored);
    QCOMPARE(stored->section, 10.0);
    QCOMPARE(stored->conductor, Conductor::L);
    QCOMPARE(stored->length, 0.3);
    QCOMPARE(m_project->wireCount(u"d1:1"_s), 1);

    QVERIFY(m_project->removeWire(u"w1"));
    QCOMPARE(m_project->addWire(wire(u"supply:L"_s, u"d1:1"_s)), u"w2"_s);
}

void TestWires::restoresGivenIdAtIndex()
{
    QCOMPARE(m_project->addWire(wire(u"supply:L"_s, u"d1:1"_s)), u"w1"_s);
    QCOMPARE(m_project->addWire(wire(u"supply:N"_s, u"d1:2"_s)), u"w2"_s);
    QCOMPARE(m_project->addWire(wire(u"supply:PE"_s, u"pebar:1"_s)), u"w3"_s);
    const Wire old = *m_project->wire(u"w2");
    QVERIFY(m_project->removeWire(u"w2"));
    QCOMPARE(m_project->addWire(old, 1), u"w2"_s);
    QStringList ids;
    for (const Wire &w : m_project->wires())
        ids << w.id;
    QCOMPARE(ids, (QStringList{ u"w1"_s, u"w2"_s, u"w3"_s }));

    Wire seven = wire(u"nbar:1"_s, u"d3:1"_s);
    seven.id = u"w7"_s;
    QCOMPARE(m_project->addWire(seven), u"w7"_s);
    QCOMPARE(m_project->addWire(wire(u"nbar:2"_s, u"d3:2"_s)), u"w8"_s);
    // an id already in use is refused
    QVERIFY(m_project->addWire(seven).isEmpty());
}

void TestWires::refusedWires_data()
{
    QTest::addColumn<QString>("from");
    QTest::addColumn<QString>("to");
    QTest::addColumn<double>("section");
    QTest::addColumn<WireCheck>("expected");
    QTest::newRow("unknown device") << u"d9:1"_s << u"d1:1"_s << 2.5 << WireCheck::UnknownTerminal;
    QTest::newRow("unknown bar hole")
            << u"nbar:9"_s << u"d1:1"_s << 2.5 << WireCheck::UnknownTerminal;
    QTest::newRow("same terminal") << u"d1:1"_s << u"d1:1"_s << 2.5 << WireCheck::SameTerminal;
    QTest::newRow("section") << u"d1:1"_s << u"d1:2"_s << 3.0 << WireCheck::InvalidSection;
    QTest::newRow("third wire") << u"d1:1"_s << u"d3:1"_s << 2.5 << WireCheck::TerminalFull;
    QTest::newRow("second on bar hole")
            << u"supply:PE"_s << u"pebar:1"_s << 2.5 << WireCheck::TerminalFull;
    QTest::newRow("duplicate") << u"d1:2"_s << u"d2:1"_s << 2.5 << WireCheck::Duplicate;
}

void TestWires::refusedWires()
{
    QFETCH(QString, from);
    QFETCH(QString, to);
    QFETCH(double, section);
    QFETCH(WireCheck, expected);

    // d1:1 holds two wires, pebar:1 one, d2:1 -> d1:2 is the duplicate's twin
    QVERIFY(!m_project->addWire(wire(u"supply:L"_s, u"d1:1"_s)).isEmpty());
    QVERIFY(!m_project->addWire(wire(u"d2:2"_s, u"d1:1"_s)).isEmpty());
    QVERIFY(!m_project->addWire(wire(u"supply:PE"_s, u"pebar:1"_s)).isEmpty());
    QVERIFY(!m_project->addWire(wire(u"d2:1"_s, u"d1:2"_s)).isEmpty());
    const QList<Wire> before = m_project->wires();

    QSignalSpy changed(m_project.get(), &Project::changed);
    const Wire candidate = wire(from, to, section);
    QCOMPARE(m_project->wireCheck(candidate), expected);
    QVERIFY(m_project->addWire(candidate).isEmpty());
    QCOMPARE(m_project->wires(), before);
    QCOMPARE(changed.size(), 0);
}

void TestWires::wireLengthRange_data()
{
    QTest::addColumn<double>("length");
    QTest::addColumn<WireCheck>("expected");
    QTest::newRow("zero") << 0.0 << WireCheck::InvalidLength;
    QTest::newRow("negative") << -1.0 << WireCheck::InvalidLength;
    QTest::newRow("past the maximum") << 500.5 << WireCheck::InvalidLength;
    QTest::newRow("not a number") << std::numeric_limits<double>::quiet_NaN()
                                  << WireCheck::InvalidLength;
    QTest::newRow("maximum") << 500.0 << WireCheck::Ok;
    QTest::newRow("short") << 0.3 << WireCheck::Ok;
}

void TestWires::wireLengthRange()
{
    QFETCH(double, length);
    QFETCH(WireCheck, expected);

    Wire candidate = wire(u"supply:L"_s, u"d1:1"_s);
    candidate.length = length;
    QCOMPARE(m_project->wireCheck(candidate), expected);
    const QString id = m_project->addWire(candidate);
    QCOMPARE(id.isEmpty(), expected != WireCheck::Ok);

    // an update to the same length is refused the same way
    const QString existing = m_project->addWire(wire(u"d1:2"_s, u"d2:1"_s));
    QVERIFY(!existing.isEmpty());
    Wire updated = *m_project->wire(existing);
    updated.length = length;
    QCOMPARE(m_project->updateWire(updated), expected == WireCheck::Ok);
}

void TestWires::updateWireChangesSection()
{
    QVERIFY(!m_project->addWire(wire(u"supply:L"_s, u"d1:1"_s)).isEmpty());
    QVERIFY(!m_project->addWire(wire(u"d2:2"_s, u"d1:1"_s)).isEmpty());
    Wire w = *m_project->wire(u"w1");
    QCOMPARE(m_project->wireCheck(w), WireCheck::Ok);

    QSignalSpy changed(m_project.get(), &Project::changed);
    w.section = 6;
    QVERIFY(m_project->updateWire(w));
    QCOMPARE(m_project->wire(u"w1")->section, 6.0);
    QCOMPARE(changed.size(), 1);

    w.section = 3;
    QVERIFY(!m_project->updateWire(w));
    QCOMPARE(m_project->wire(u"w1")->section, 6.0);
    QCOMPARE(changed.size(), 1);
}

void TestWires::removingDeviceRemovesItsWires()
{
    QVERIFY(!m_project->addWire(wire(u"supply:L"_s, u"d1:1"_s)).isEmpty());
    QVERIFY(!m_project->addWire(wire(u"d1:2"_s, u"d2:1"_s)).isEmpty());
    QVERIFY(!m_project->addWire(wire(u"supply:PE"_s, u"pebar:1"_s)).isEmpty());
    QSignalSpy changed(m_project.get(), &Project::changed);
    QVERIFY(m_project->removeDevice(u"d1"));
    QCOMPARE(m_project->wires().size(), 1);
    QCOMPARE(m_project->wires().first().id, u"w3"_s);
    QCOMPARE(changed.size(), 1);
}

void TestWires::poleChangeRefusedWhenItOrphansWires()
{
    QCOMPARE(m_project->addDevice(preset("breaker-2p-c40", 0, 6)), u"d4"_s);
    PlacedDevice oneP = *m_project->device(u"d4");
    oneP.poles = u"1P"_s;

    QVERIFY(m_project->orphanedTerminals(oneP).isEmpty());
    QVERIFY(!m_project->addWire(wire(u"supply:L"_s, u"d4:3"_s)).isEmpty());
    QCOMPARE(m_project->orphanedTerminals(oneP), (QStringList{ u"3"_s }));
    const PlacedDevice before = *m_project->device(u"d4");
    QSignalSpy changed(m_project.get(), &Project::changed);
    QVERIFY(!m_project->updateDevice(oneP));
    QCOMPARE(*m_project->device(u"d4"), before);
    QCOMPARE(changed.size(), 0);

    QVERIFY(m_project->removeWire(u"w1"));
    QVERIFY(m_project->updateDevice(oneP));
    QCOMPARE(m_project->device(u"d4")->poles, u"1P"_s);
}

void TestWires::enclosureShrinkRefusedWithWiredBarHole()
{
    QVERIFY(m_project->setEnclosure(u"enclosure-24"_s));
    QVERIFY(!m_project->addWire(wire(u"supply:N"_s, u"nbar:12"_s)).isEmpty());
    QVERIFY(!m_project->keepsBarWires(u"enclosure-12"));
    QVERIFY(!m_project->fitsEnclosure(u"enclosure-12"));
    QVERIFY(!m_project->setEnclosure(u"enclosure-12"_s));
    QVERIFY(!m_project->keepsBarWires(u"no-such-enclosure"));

    QVERIFY(m_project->removeWire(u"w1"));
    QVERIFY(!m_project->addWire(wire(u"supply:N"_s, u"nbar:8"_s)).isEmpty());
    QVERIFY(m_project->keepsBarWires(u"enclosure-12"));
    QVERIFY(m_project->setEnclosure(u"enclosure-12"_s));
    QCOMPARE(m_project->wires().size(), 1);
}

void TestWires::checksHandDrawnPoints_data()
{
    using Points = std::optional<QList<QPointF>>;
    QTest::addColumn<Points>("points");
    QTest::addColumn<bool>("startedAutomatic");
    QTest::addColumn<WireCheck>("expected");
    QTest::newRow("none") << Points() << false << WireCheck::Ok;
    QTest::newRow("empty") << Points(QList<QPointF>()) << false << WireCheck::Ok;
    QTest::newRow("500 points") << Points(QList<QPointF>(MaxWirePoints, QPointF(1, 2))) << false
                                << WireCheck::Ok;
    QTest::newRow("far corners") << Points(QList<QPointF>{ { 10000, 10000 }, { -10000, -10000 } })
                                 << false << WireCheck::Ok;
    QTest::newRow("started automatic") << Points(QList<QPointF>()) << true << WireCheck::Ok;
    QTest::newRow("501 points") << Points(QList<QPointF>(MaxWirePoints + 1, QPointF(1, 2))) << false
                                << WireCheck::InvalidPoints;
    QTest::newRow("too far") << Points(QList<QPointF>{ { 0, 10000.5 } }) << false
                             << WireCheck::InvalidPoints;
    QTest::newRow("NaN") << Points(QList<QPointF>{ { qQNaN(), 0 } }) << false
                         << WireCheck::InvalidPoints;
    QTest::newRow("infinity") << Points(QList<QPointF>{ { 0, qInf() } }) << false
                              << WireCheck::InvalidPoints;
    QTest::newRow("started automatic without points")
            << Points() << true << WireCheck::InvalidPoints;
}

void TestWires::checksHandDrawnPoints()
{
    using Points = std::optional<QList<QPointF>>;
    QFETCH(Points, points);
    QFETCH(bool, startedAutomatic);
    QFETCH(WireCheck, expected);
    Wire w = wire(u"d1:1"_s, u"d2:1"_s);
    w.points = points;
    w.startedAutomatic = startedAutomatic;
    QCOMPARE(m_project->wireCheck(w), expected);
}

// Automatic wires are always on the front.
void TestWires::checksTheSide()
{
    Wire w = wire(u"d1:1"_s, u"d2:1"_s);
    w.back = true;
    QCOMPARE(m_project->wireCheck(w), WireCheck::InvalidPoints);
    w.points = QList<QPointF>();
    QCOMPARE(m_project->wireCheck(w), WireCheck::Ok);
}

void TestWires::enclosureCarriesPointsOfBarAndLoadWires_data()
{
    QTest::addColumn<QString>("from");
    QTest::addColumn<QString>("to");
    QTest::addColumn<QString>("before");
    QTest::addColumn<QString>("after");
    QTest::addColumn<double>("yBefore");
    QTest::addColumn<double>("yAfter");
    // 12 to 24 modules: one step of 124 is 126 in whole lanes; the bars' top is at 168
    QTest::newRow("grow bar wire below bars") << u"pebar:1"_s << u"l1:PE"_s << u"enclosure-12"_s
                                              << u"enclosure-24"_s << 216.0 << 342.0;
    QTest::newRow("grow load wire above bars")
            << u"d1:2"_s << u"l1:L"_s << u"enclosure-12"_s << u"enclosure-24"_s << 144.0 << 144.0;
    QTest::newRow("grow load wire below bars")
            << u"d1:2"_s << u"l1:L"_s << u"enclosure-12"_s << u"enclosure-24"_s << 216.0 << 342.0;
    QTest::newRow("grow jumper above bars")
            << u"d1:2"_s << u"d2:2"_s << u"enclosure-12"_s << u"enclosure-24"_s << 144.0 << 144.0;
    QTest::newRow("grow jumper below bars")
            << u"d1:2"_s << u"d2:2"_s << u"enclosure-12"_s << u"enclosure-24"_s << 216.0 << 216.0;
    QTest::newRow("shrink bar wire moves a lane multiple")
            << u"pebar:1"_s << u"l1:PE"_s << u"enclosure-24"_s << u"enclosure-12"_s << 342.0
            << 216.0;
    QTest::newRow("shrink load wire moves a lane multiple")
            << u"d1:2"_s << u"l1:L"_s << u"enclosure-24"_s << u"enclosure-12"_s << 342.0 << 216.0;
    QTest::newRow("shrink load wire goes above the new bars")
            << u"d1:2"_s << u"l1:L"_s << u"enclosure-24"_s << u"enclosure-12"_s << 270.0 << 162.0;
    QTest::newRow("shrink bar wire goes above the new bars")
            << u"pebar:1"_s << u"l1:PE"_s << u"enclosure-24"_s << u"enclosure-12"_s << 270.0
            << 162.0;
    QTest::newRow("shrink jumper stays")
            << u"d1:2"_s << u"d2:2"_s << u"enclosure-24"_s << u"enclosure-12"_s << 270.0 << 270.0;
}

void TestWires::enclosureCarriesPointsOfBarAndLoadWires()
{
    QFETCH(QString, from);
    QFETCH(QString, to);
    QFETCH(QString, before);
    QFETCH(QString, after);
    QFETCH(double, yBefore);
    QFETCH(double, yAfter);

    Project project(embeddedCatalog());
    QVERIFY(project.setEnclosure(before));
    QCOMPARE(project.addDevice(preset("breaker-1p-c10", 0, 0)), u"d1"_s);
    QCOMPARE(project.addDevice(preset("breaker-1p-c10", 0, 1)), u"d2"_s);
    const LoadType *lamp = embeddedCatalog().loadType(u"ceiling-lamp");
    QVERIFY(lamp);
    // below the enclosure of 12 modules, and 126 lower below the one of 24
    PlacedLoad placed = loadFromType(*lamp, { 0, before == u"enclosure-12" ? 270.0 : 396.0 });
    placed.id = u"l1"_s;
    QCOMPARE(project.addLoad(placed), u"l1"_s);
    Wire w{ {}, from, to, 2.5, project.conductorFor(from, to) };
    w.points = QList<QPointF>{ { 40, yBefore }, { 80, yBefore } };
    const QString id = project.addWire(w);
    QVERIFY(!id.isEmpty());

    QVERIFY(project.setEnclosure(after));
    const QList<QPointF> expected{ { 40, yAfter }, { 80, yAfter } };
    QCOMPARE(project.wire(id)->points.value_or(QList<QPointF>()), expected);
    QCOMPARE(project.handPoints().value(id), expected);
}

// The furthest points a wire may have stay allowed when the bars move down.
void TestWires::enclosureKeepsPointsInRange()
{
    Project project(embeddedCatalog());
    QVERIFY(project.setEnclosure(u"enclosure-12"_s));
    QCOMPARE(project.addDevice(preset("breaker-1p-c10", 0, 0)), u"d1"_s);
    Wire w{ {}, u"d1:2"_s, u"nbar:1"_s, 2.5, project.conductorFor(u"d1:2"_s, u"nbar:1"_s) };
    w.points = QList<QPointF>{ { 40, 9900 }, { 80, 9900 } };
    const QString id = project.addWire(w);
    QVERIFY(!id.isEmpty());

    QVERIFY(project.setEnclosure(u"enclosure-24"_s));
    QCOMPARE(project.wireCheck(*project.wire(id)), WireCheck::Ok);
    const QList<QPointF> expected{ { 40, MaxPointCoordinate }, { 80, MaxPointCoordinate } };
    QCOMPARE(project.wire(id)->points.value_or(QList<QPointF>()), expected);
    Project reopened(embeddedCatalog());
    QCOMPARE(readProject(writeProject(project, {}), reopened).status, OpenResult::Status::Opened);
}

QTEST_APPLESS_MAIN(TestWires)
#include "tst_wires.moc"
