// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QSignalSpy>
#include <QtTest>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {

QString addDevice(Project &project, const char *presetId, int row, int module)
{
    for (const Preset &p : embeddedCatalog().presets) {
        if (p.id == QLatin1StringView(presetId)) {
            const QString id = project.addDevice(deviceFromPreset(p, row, module));
            if (id.isEmpty())
                qFatal("device refused: %s at %d, %d", presetId, row, module);
            return id;
        }
    }
    qFatal("unknown preset %s", presetId);
}

QString addWire(Project &project, const QString &from, const QString &to, double section)
{
    const QString id
            = project.addWire(Wire{ {}, from, to, section, project.conductorFor(from, to) });
    if (id.isEmpty())
        qFatal("wire refused: %s -> %s", qPrintable(from), qPrintable(to));
    return id;
}

QString addLoad(Project &project, const char *type, QPointF position)
{
    return project.addLoad(
            loadFromType(*embeddedCatalog().loadType(QString::fromLatin1(type)), position));
}

QString plugIn(Project &project, const char *type, const QString &socket, int place)
{
    PlacedLoad load = loadFromType(*embeddedCatalog().loadType(QString::fromLatin1(type)), {});
    load.socket = socket;
    load.place = place;
    return project.addLoad(load);
}

// The tutorial devices (tests/gui/editorhelpers.h): d1 QF1 2P C40 (0,0), d2 QD1 (0,2), d3 QF2 C10
// (0,4), d4 QF3 C16 (0,5), d5 QF4 C16 (0,6).
void tutorialDevices(Project &project)
{
    addDevice(project, "breaker-2p-c40", 0, 0);
    addDevice(project, "rcd-2p-40-30", 0, 2);
    addDevice(project, "breaker-1p-c10", 0, 4);
    addDevice(project, "breaker-1p-c16", 0, 5);
    addDevice(project, "breaker-1p-c16", 0, 6);
}

// Its wires; the jumpers d3:1 -> d4:1 -> d5:1 only with withJumpers.
void tutorialWires(Project &project, bool withJumpers)
{
    addWire(project, u"supply:L"_s, u"d1:1"_s, 10);
    addWire(project, u"supply:N"_s, u"d1:3"_s, 10);
    addWire(project, u"d1:2"_s, u"d2:1"_s, 10);
    addWire(project, u"d1:4"_s, u"d2:N1"_s, 10);
    addWire(project, u"d2:2"_s, u"d3:1"_s, 6);
    if (withJumpers) {
        addWire(project, u"d3:1"_s, u"d4:1"_s, 6);
        addWire(project, u"d4:1"_s, u"d5:1"_s, 6);
    }
    addWire(project, u"d2:N2"_s, u"nbar:1"_s, 10);
    addWire(project, u"supply:PE"_s, u"pebar:1"_s, 10);
}

// The tutorial loads and their cables; the load wires are 15 m.
void tutorialLoads(Project &project)
{
    const auto cable = [&](const QString &l, const QString &n, const QString &pe,
                           const QString &load, double section) {
        for (const auto &ends :
             { std::pair(l, u"L"_s), std::pair(n, u"N"_s), std::pair(pe, u"PE"_s) }) {
            const QString to = load + u':' + ends.second;
            project.addWire(Wire{ {},
                                  ends.first,
                                  to,
                                  section,
                                  project.conductorFor(ends.first, to),
                                  LoadWireLength });
        }
    };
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
    cable(u"d3:2"_s, u"nbar:2"_s, u"pebar:2"_s, u"l1"_s, 1.5);
    cable(u"l1:L"_s, u"l1:N"_s, u"l1:PE"_s, u"l2"_s, 1.5);
    cable(u"d4:2"_s, u"nbar:3"_s, u"pebar:3"_s, u"l3"_s, 2.5);
    cable(u"l3:L"_s, u"l3:N"_s, u"l3:PE"_s, u"l4"_s, 2.5);
    cable(u"d5:2"_s, u"nbar:4"_s, u"pebar:4"_s, u"l5"_s, 2.5);
    cable(u"l5:L"_s, u"l5:N"_s, u"l5:PE"_s, u"l6"_s, 2.5);
}

Busbar comb(int module, int modules, int row = 0)
{
    return Busbar{ {}, u"comb-1p"_s, row, module, modules };
}

} // namespace

Q_DECLARE_METATYPE(BusbarPlacement)

class TestBusbars : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void joinsTopTerminalsUnderIt();
    void joinsLAndNOverAnRcd();
    void takesOnePlace();
    void placementRules_data();
    void placementRules();
    void deviceUnderBusbarRules();
    void busbarSurvivesDeviceRemovalAndUndo();
    void enclosureShrinkKeepsBusbars();
    void replaceCopiesBusbars();
    void linesFedThroughBusbar();

private:
    std::unique_ptr<Project> m_project;
};

void TestBusbars::init()
{
    m_project = std::make_unique<Project>(embeddedCatalog());
}

void TestBusbars::joinsTopTerminalsUnderIt()
{
    tutorialDevices(*m_project);
    tutorialWires(*m_project, false);
    QSignalSpy changed(m_project.get(), &Project::changed);
    QCOMPARE(m_project->addBusbar(comb(4, 3)), u"b1"_s);
    QCOMPARE(changed.size(), 1);
    const Busbar *stored = m_project->busbar(u"b1");
    QVERIFY(stored);
    QCOMPARE(m_project->busbars().size(), 1);
    QCOMPARE(m_project->busbarTerminals(*stored), (QStringList{ u"d3:1"_s, u"d4:1"_s, u"d5:1"_s }));
    QCOMPARE(m_project->busbarAt(u"d4:1"_s), stored);
    QVERIFY(!m_project->busbarAt(u"d4:2"_s));
    QVERIFY(!m_project->busbarAt(u"d2:1"_s));
}

void TestBusbars::joinsLAndNOverAnRcd()
{
    tutorialDevices(*m_project);
    tutorialWires(*m_project, true);
    QCOMPARE(m_project->addBusbar(comb(2, 2)), u"b1"_s);
    QCOMPARE(m_project->busbarTerminals(*m_project->busbar(u"b1")),
             (QStringList{ u"d2:1"_s, u"d2:N1"_s }));
    Simulation simulation(*m_project);
    QVERIFY(simulation.setOn(u"d1"_s, true));
    QCOMPARE(simulation.tripCause(u"d1"), TripCause::ShortCircuit);
}

void TestBusbars::takesOnePlace()
{
    tutorialDevices(*m_project);
    tutorialWires(*m_project, false);
    QVERIFY(!m_project->addBusbar(comb(5, 2)).isEmpty());
    QCOMPARE(m_project->placesUsed(u"d4:1"_s), 1);
    QCOMPARE(m_project->placesUsed(u"d3:1"_s), 1); // its wire from d2:2
    QCOMPARE(m_project->placesUsed(u"d4:2"_s), 0);

    Wire first{ {}, u"supply:L"_s, u"d4:1"_s, 6, Conductor::L };
    QCOMPARE(m_project->wireCheck(first), WireCheck::Ok);
    QVERIFY(!m_project->addWire(first).isEmpty());
    QCOMPARE(m_project->placesUsed(u"d4:1"_s), 2);
    Wire second{ {}, u"d2:2"_s, u"d4:1"_s, 6, Conductor::L };
    QCOMPARE(m_project->wireCheck(second), WireCheck::TerminalFull);
    QCOMPARE(m_project->wireCapacity(u"d4:1"_s), 2);

    // an uncovered terminal still takes two
    QCOMPARE(m_project->wireCheck(Wire{ {}, u"d1:1"_s, u"d3:1"_s, 6, Conductor::L }),
             WireCheck::Ok);
    QVERIFY(!m_project->addWire(Wire{ {}, u"d1:1"_s, u"d3:1"_s, 6, Conductor::L }).isEmpty());
    QCOMPARE(m_project->placesUsed(u"d3:1"_s), 2); // two wires, not under it
}

void TestBusbars::placementRules_data()
{
    QTest::addColumn<Busbar>("busbar");
    QTest::addColumn<BusbarPlacement>("expected");
    // the fixture has the jumpers and a busbar on modules 7 and 8
    QTest::newRow("fits") << comb(9, 3) << BusbarPlacement::Fits;
    QTest::newRow("no rail") << comb(9, 3, 3) << BusbarPlacement::NoRail;
    QTest::newRow("negative row") << comb(9, 3, -1) << BusbarPlacement::NoRail;
    QTest::newRow("before the rail") << comb(-1, 3) << BusbarPlacement::PastRailEnd;
    QTest::newRow("past the rail end") << comb(11, 2) << BusbarPlacement::PastRailEnd;
    QTest::newRow("overlaps") << comb(8, 2) << BusbarPlacement::Overlaps;
    QTest::newRow("terminal full") << comb(4, 2) << BusbarPlacement::TerminalFull;
    QTest::newRow("one module") << comb(9, 1) << BusbarPlacement::Invalid;
    QTest::newRow("unknown type") << Busbar{ {}, u"comb-9p"_s, 0, 9, 2 }
                                  << BusbarPlacement::Invalid;
}

void TestBusbars::placementRules()
{
    QFETCH(Busbar, busbar);
    QFETCH(BusbarPlacement, expected);
    tutorialDevices(*m_project);
    tutorialWires(*m_project, true);
    QVERIFY(!m_project->addBusbar(comb(7, 2)).isEmpty());
    QCOMPARE(m_project->busbarPlacement(busbar), expected);
    // the same id is ignored
    Busbar same = *m_project->busbar(u"b1");
    same.modules = 4;
    QCOMPARE(m_project->busbarPlacement(same), BusbarPlacement::Fits);
    QCOMPARE(m_project->addBusbar(busbar).isEmpty(), expected != BusbarPlacement::Fits);
}

void TestBusbars::deviceUnderBusbarRules()
{
    tutorialDevices(*m_project);
    tutorialWires(*m_project, true);
    // QF2's top holds the feed and a jumper
    QCOMPARE(m_project->busbarPlacement(comb(4, 2)), BusbarPlacement::TerminalFull);
    // over free modules past the devices: fine
    QVERIFY(!m_project->addBusbar(comb(8, 3)).isEmpty());

    // a new device dropped under it fits and is joined
    const QString id = addDevice(*m_project, "breaker-1p-c16", 0, 9);
    QVERIFY(m_project->busbarTerminals(*m_project->busbar(u"b1")).contains(id + u":1"));

    // moving a device whose top holds two wires under it
    PlacedDevice moved = *m_project->device(u"d4");
    moved.module = 10;
    QCOMPARE(m_project->placement(moved), Placement::UnderBusbar);
    QVERIFY(!m_project->updateDevice(moved));
    QCOMPARE(m_project->device(u"d4")->module, 5);
    // with one wire it may go
    moved = *m_project->device(u"d5");
    moved.module = 10;
    QCOMPARE(m_project->placement(moved), Placement::Fits);
}

void TestBusbars::busbarSurvivesDeviceRemovalAndUndo()
{
    tutorialDevices(*m_project);
    tutorialWires(*m_project, false);
    QVERIFY(!m_project->addBusbar(comb(4, 3)).isEmpty());
    const PlacedDevice d4 = *m_project->device(u"d4");
    QVERIFY(m_project->removeDevice(u"d4"));
    QCOMPARE(m_project->busbars().size(), 1);
    QCOMPARE(m_project->busbar(u"b1")->module, 4);
    QVERIFY(!m_project->busbarTerminals(*m_project->busbar(u"b1")).contains(u"d4:1"_s));
    QCOMPARE(m_project->addDevice(d4), u"d4"_s);
    QVERIFY(m_project->busbarTerminals(*m_project->busbar(u"b1")).contains(u"d4:1"_s));
}

void TestBusbars::enclosureShrinkKeepsBusbars()
{
    QVERIFY(m_project->setEnclosure(u"enclosure-24"_s));
    QVERIFY(m_project->fitsEnclosure(u"enclosure-12"));
    QVERIFY(!m_project->addBusbar(comb(0, 4, 1)).isEmpty());
    QVERIFY(!m_project->fitsEnclosure(u"enclosure-12"));
    QVERIFY(m_project->fitsEnclosure(u"enclosure-36"));
    QVERIFY(!m_project->setEnclosure(u"enclosure-12"_s));
    QVERIFY(m_project->removeBusbar(u"b1"));
    QVERIFY(m_project->fitsEnclosure(u"enclosure-12"));
}

void TestBusbars::replaceCopiesBusbars()
{
    QCOMPARE(m_project->addBusbar(comb(0, 2)), u"b1"_s);
    QCOMPARE(m_project->addBusbar(comb(4, 2)), u"b2"_s);
    QVERIFY(m_project->removeBusbar(u"b2"));
    Project other(embeddedCatalog());
    other.replace(*m_project);
    QCOMPARE(other.busbars(), m_project->busbars());
    QCOMPARE(other.addBusbar(comb(4, 2)), u"b3"_s);

    Project fresh(embeddedCatalog());
    QVERIFY(!fresh.addBusbar(comb(0, 2)).isEmpty());
    other.replace(fresh);
    QCOMPARE(other.addBusbar(comb(4, 2)), u"b2"_s);
}

void TestBusbars::linesFedThroughBusbar()
{
    Project jumpers(embeddedCatalog());
    tutorialDevices(jumpers);
    tutorialWires(jumpers, true);
    tutorialLoads(jumpers);
    tutorialDevices(*m_project);
    tutorialWires(*m_project, false);
    tutorialLoads(*m_project);
    QVERIFY(!m_project->addBusbar(comb(4, 3)).isEmpty());

    Simulation expected(jumpers);
    Simulation actual(*m_project);
    for (Simulation *simulation : { &expected, &actual }) {
        for (const QString &id : { u"d1"_s, u"d2"_s, u"d3"_s, u"d4"_s, u"d5"_s })
            QVERIFY(simulation->setOn(id, true));
        for (const QString &id : { u"l1"_s, u"l2"_s, u"l7"_s, u"l8"_s, u"l9"_s, u"l10"_s })
            QVERIFY(simulation->setOn(id, true));
    }
    for (const QString &id : { u"l1"_s, u"l2"_s, u"l7"_s, u"l8"_s, u"l9"_s, u"l10"_s }) {
        QVERIFY2(expected.loadCurrent(id) > 0, qPrintable(id));
        QVERIFY2(std::abs(actual.loadCurrent(id) - expected.loadCurrent(id))
                         <= 0.01 * expected.loadCurrent(id),
                 qPrintable(id));
    }
    QCOMPARE(actual.tripCause(u"d1"), TripCause::None);
}

QTEST_APPLESS_MAIN(TestBusbars)
#include "tst_busbars.moc"
