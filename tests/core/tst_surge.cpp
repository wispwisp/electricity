// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/nodalsolver.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/voltagerelay.h"

#include <QSignalSpy>
#include <QtTest>

#include <cmath>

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

QString addLoad(Project &project, const char *type, QPointF position)
{
    const LoadType *t = embeddedCatalog().loadType(QString::fromLatin1(type));
    if (!t)
        qFatal("unknown load type %s", type);
    const QString id = project.addLoad(loadFromType(*t, position));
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

// d1, a 2P C40 at (0, 0), then with the relay d2 (63 A) at (0, 2), and d3, a 1P C32 at (0, 4).
// Feed wires 0.3 m, 10 mm² (6 mm² into d3). Lamp l1 at (0, 270) behind d3 and the relay; lamp l2
// at (45, 270) straight from d1, before the relay; socket l3 at (94.5, 270) behind d3, with the TV
// l4 in place 1 and the kettle l5 in place 2. Load wires 15 m: 1.5 mm² to the lamps, 2.5 mm² to
// the socket. Everything stays off.
void relayCircuit(Project &project, bool withRelay = true)
{
    addDevice(project, "breaker-2p-c40", 0, 0);
    if (withRelay)
        addDevice(project, "voltage-relay-63", 0, 2);
    const QString d3 = addDevice(project, "breaker-1p-c32", 0, 4);
    addWire(project, u"supply:L"_s, u"d1:1"_s, 0.3, 10);
    addWire(project, u"supply:N"_s, u"d1:3"_s, 0.3, 10);
    if (withRelay) {
        addWire(project, u"d1:2"_s, u"d2:1"_s, 0.3, 10);
        addWire(project, u"d1:4"_s, u"d2:N1"_s, 0.3, 10);
        addWire(project, u"d2:2"_s, d3 + u":1"_s, 0.3, 6);
        addWire(project, u"d2:N2"_s, u"nbar:1"_s, 0.3, 10);
    } else {
        addWire(project, u"d1:2"_s, d3 + u":1"_s, 0.3, 6);
        addWire(project, u"d1:4"_s, u"nbar:1"_s, 0.3, 10);
    }
    addLoad(project, "ceiling-lamp", QPointF(0, 270));
    addWire(project, d3 + u":2"_s, u"l1:L"_s, 15, 1.5);
    addWire(project, u"nbar:2"_s, u"l1:N"_s, 15, 1.5);
    addLoad(project, "ceiling-lamp", QPointF(45, 270));
    addWire(project, u"d1:2"_s, u"l2:L"_s, 15, 1.5);
    addWire(project, u"d1:4"_s, u"l2:N"_s, 15, 1.5);
    addLoad(project, "socket", QPointF(94.5, 270));
    addWire(project, d3 + u":2"_s, u"l3:L"_s, 15, 2.5);
    addWire(project, u"nbar:3"_s, u"l3:N"_s, 15, 2.5);
    plugIn(project, "tv", u"l3"_s, 1);
    plugIn(project, "kettle", u"l3"_s, 2);
}

QList<SimulationEvent> events(const QSignalSpy &spy, SimulationEvent::Kind kind)
{
    QList<SimulationEvent> list;
    for (const QList<QVariant> &arguments : spy) {
        const auto event = arguments.at(0).value<SimulationEvent>();
        if (event.kind == kind)
            list << event;
    }
    return list;
}

} // namespace

class TestSurge : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();
    void relayWaitsFiveSecondsAfterPower();
    void sameClosingAtAnyStep_data();
    void sameClosingAtAnyStep();
    void relayHasNoSwitch();
    void nPassesThroughWithoutPower();
    void strongShortTripsTheBreakerNotTheRelay();
    void weakShortCutsTheRelayOffFirst();
    void weakShortTimesLandInsideLongSteps();
    void cutOffEndsWhenPowerGoes();
    void relayOverloadHeatsWithoutTrip();
    void relayStateSurvivesRemoveAndUndo();
    void resetForgetsRelays();
    void relaysInSeriesWaitInTurn();
    void relayWiredUpsideDownNeverCloses();
    void relayWithoutNInStaysDark_bypass();
    void relayWithoutNInStaysDark_nOut();

private:
    // every device and load that can be switched; the relay and the socket refuse
    void switchEverythingOn();
    // relayCircuit with everything on, the relay closed and a short circuit on l1, whose wires
    // are this long
    void shortBehindClosedRelay(double length);
    // Gmin draws at most Gmin · 230 V from each terminal, besides rounding.
    [[nodiscard]] bool near(double actual, double expected) const;

    std::unique_ptr<Project> m_project;
    std::unique_ptr<Simulation> m_simulation;
};

void TestSurge::init()
{
    m_project = std::make_unique<Project>(embeddedCatalog());
    m_simulation = std::make_unique<Simulation>(*m_project);
}

void TestSurge::cleanup()
{
    m_simulation.reset();
    m_project.reset();
}

void TestSurge::switchEverythingOn()
{
    for (const PlacedDevice &d : m_project->devices())
        m_simulation->setOn(d.id, true);
    for (const PlacedLoad &l : m_project->loads())
        m_simulation->setOn(l.id, true);
}

void TestSurge::shortBehindClosedRelay(double length)
{
    relayCircuit(*m_project);
    switchEverythingOn();
    m_simulation->step(5);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    QVERIFY(m_project->setCableLength(m_project->cableWires(u"d3:2"_s, u"l1:L"_s).first(), length));
    QVERIFY(m_simulation->setFault(u"l1"_s, Fault::ShortCircuit));
}

bool TestSurge::near(double actual, double expected) const
{
    const double leakage = static_cast<double>(m_project->terminalIds().size()) * Gmin * 230;
    if (std::abs(actual - expected) <= 1e-9 * std::abs(expected) + leakage)
        return true;
    qWarning("%.12g, expected %.12g", actual, expected);
    return false;
}

void TestSurge::relayWaitsFiveSecondsAfterPower()
{
    relayCircuit(*m_project);
    switchEverythingOn();
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Waiting);
    QVERIFY(!m_simulation->isEnergized(u"l1"));

    m_simulation->step(4.999);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Waiting);
    QVERIFY(!m_simulation->isEnergized(u"l1"));

    m_simulation->step(0.001);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    QVERIFY(m_simulation->isEnergized(u"l1"));
    const double volts = m_simulation->relayVoltage(u"d2");
    QVERIFY2(volts > 220 && volts < 230, qPrintable(QString::number(volts)));
}

void TestSurge::sameClosingAtAnyStep_data()
{
    QTest::addColumn<int>("steps");
    QTest::addColumn<double>("seconds");
    QTest::newRow("one step of 5 s") << 1 << 5.0;
    QTest::newRow("500 steps of 0.01 s") << 500 << 0.01;
}

void TestSurge::sameClosingAtAnyStep()
{
    QFETCH(int, steps);
    QFETCH(double, seconds);
    relayCircuit(*m_project);
    switchEverythingOn();

    for (int i = 1; i < steps; ++i)
        m_simulation->step(seconds);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Waiting);
    m_simulation->step(seconds);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
}

void TestSurge::relayHasNoSwitch()
{
    relayCircuit(*m_project);
    QVERIFY(!m_simulation->setOn(u"d2"_s, true));
    QVERIFY(!m_simulation->isOn(u"d2"));

    switchEverythingOn();
    m_simulation->step(5);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    QVERIFY(!m_simulation->switchedOn().contains(u"d2"_s));
}

void TestSurge::nPassesThroughWithoutPower()
{
    addDevice(*m_project, "breaker-2p-c40", 0, 0);
    addDevice(*m_project, "voltage-relay-63", 0, 2);
    const QString lamp = addLoad(*m_project, "ceiling-lamp", QPointF(0, 270));
    addWire(*m_project, u"supply:L"_s, u"d1:1"_s, 0.3, 10);
    addWire(*m_project, u"supply:N"_s, u"d1:3"_s, 0.3, 10);
    addWire(*m_project, u"d1:2"_s, lamp + u":L"_s, 15, 1.5);
    addWire(*m_project, u"d1:4"_s, u"d2:N1"_s, 0.3, 10);
    addWire(*m_project, u"d2:N2"_s, lamp + u":N"_s, 15, 1.5);
    switchEverythingOn();

    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::NoPower);
    QVERIFY(m_simulation->isEnergized(lamp));
    QVERIFY(m_simulation->loadCurrent(lamp) > 0.04);
    QVERIFY(near(m_simulation->deviceCurrent(u"d2"), m_simulation->loadCurrent(lamp)));
}

void TestSurge::strongShortTripsTheBreakerNotTheRelay()
{
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);
    shortBehindClosedRelay(1);

    QCOMPARE(m_simulation->tripCause(u"d3"), TripCause::ShortCircuit);
    const QList<SimulationEvent> trips = events(occurred, SimulationEvent::Kind::Tripped);
    QCOMPARE(trips.size(), 1);
    QCOMPARE(trips[0].id, u"d3"_s);
    QVERIFY2(trips[0].current >= 320, qPrintable(QString::number(trips[0].current)));
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);

    m_simulation->step(2);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    QVERIFY(events(occurred, SimulationEvent::Kind::CutOff).isEmpty());
}

void TestSurge::weakShortCutsTheRelayOffFirst()
{
    shortBehindClosedRelay(15);
    QCOMPARE(m_simulation->tripCause(u"d3"), TripCause::None);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    const double volts = m_simulation->relayVoltage(u"d2");
    QVERIFY2(volts > 100 && volts < 115, qPrintable(QString::number(volts)));
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);
    const double start = m_simulation->elapsed();

    m_simulation->step(0.5);
    const QList<SimulationEvent> cutOffs = events(occurred, SimulationEvent::Kind::CutOff);
    QCOMPARE(cutOffs.size(), 1);
    QCOMPARE(cutOffs[0].id, u"d2"_s);
    QCOMPARE(cutOffs[0].limit, 170.0);
    QCOMPARE(cutOffs[0].voltage, volts);
    QCOMPARE(cutOffs[0].time, start + 0.5);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::CutOff);
    QCOMPARE(m_simulation->tripCause(u"d3"), TripCause::None);
    QVERIFY(m_simulation->deviceCurrent(u"d3") < 1e-6);
    QVERIFY(m_simulation->isEnergized(u"l2"));
    QVERIFY(events(occurred, SimulationEvent::Kind::Cleared).isEmpty());

    m_simulation->step(15);
    QList<SimulationEvent> cleared = events(occurred, SimulationEvent::Kind::Cleared);
    cleared.removeIf(
            [](const SimulationEvent &e) { return e.ends != SimulationEvent::Kind::CutOff; });
    QCOMPARE(cleared.size(), 1);
    QCOMPARE(cleared[0].id, u"d2"_s);
    QVERIFY(cleared[0].voltage > 0);
    QCOMPARE(cleared[0].time, start + 15.5);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
}

// A step longer than a delay still switches the relay at the delay's exact moment.
void TestSurge::weakShortTimesLandInsideLongSteps()
{
    shortBehindClosedRelay(15);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);
    const double start = m_simulation->elapsed();
    const auto at = [start](const SimulationEvent &event, double seconds) {
        if (std::abs(event.time - (start + seconds)) < 1e-9)
            return true;
        qWarning("%.12g s, expected %.12g s", event.time - start, seconds);
        return false;
    };

    m_simulation->step(1);
    const QList<SimulationEvent> cutOffs = events(occurred, SimulationEvent::Kind::CutOff);
    QCOMPARE(cutOffs.size(), 1);
    QVERIFY(at(cutOffs[0], 0.5));
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::CutOff);

    occurred.clear();
    m_simulation->step(20);
    QList<SimulationEvent> cleared = events(occurred, SimulationEvent::Kind::Cleared);
    cleared.removeIf(
            [](const SimulationEvent &e) { return e.ends != SimulationEvent::Kind::CutOff; });
    QCOMPARE(cleared.size(), 1);
    QVERIFY(at(cleared[0], 15.5));
    // the short is still there, so the relay cuts off again 0.5 s after closing
    const QList<SimulationEvent> again = events(occurred, SimulationEvent::Kind::CutOff);
    QCOMPARE(again.size(), 1);
    QVERIFY(at(again[0], 16));
    QCOMPARE(m_simulation->tripCause(u"d3"), TripCause::None);
}

void TestSurge::cutOffEndsWhenPowerGoes()
{
    shortBehindClosedRelay(15);
    m_simulation->step(0.5);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::CutOff);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    QVERIFY(m_simulation->setOn(u"d1"_s, false));
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::NoPower);
    const QList<SimulationEvent> cleared = events(occurred, SimulationEvent::Kind::Cleared);
    QCOMPARE(cleared.size(), 1);
    QCOMPARE(cleared[0].ends, SimulationEvent::Kind::CutOff);
    QCOMPARE(cleared[0].id, u"d2"_s);
    QCOMPARE(cleared[0].voltage, 0.0);
}

void TestSurge::relayOverloadHeatsWithoutTrip()
{
    addDevice(*m_project, "voltage-relay-63", 0, 0, 25);
    const QString cooktop = addLoad(*m_project, "cooktop", QPointF(0, 270));
    addWire(*m_project, u"supply:L"_s, u"d1:1"_s, 0.3, 10);
    addWire(*m_project, u"supply:N"_s, u"d1:N1"_s, 0.3, 10);
    addWire(*m_project, u"d1:2"_s, cooktop + u":L"_s, 15, 6);
    addWire(*m_project, u"d1:N2"_s, cooktop + u":N"_s, 15, 6);
    switchEverythingOn();

    m_simulation->step(5);
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::Closed);
    const double current = m_simulation->deviceCurrent(u"d1");
    QVERIFY2(current > 28 && current < 31, qPrintable(QString::number(current)));

    m_simulation->step(600);
    QVERIFY(m_simulation->isOverloaded(u"d1"));
    QCOMPARE(m_simulation->tripCause(u"d1"), TripCause::None);
    QCOMPARE(m_simulation->tripCause(SupplyBreakerId), TripCause::None);
    QCOMPARE(m_simulation->heatLevel(u"d1"), 1.0);
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::Closed);
}

void TestSurge::relayStateSurvivesRemoveAndUndo()
{
    relayCircuit(*m_project);
    switchEverythingOn();
    m_simulation->step(5);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    Project before(embeddedCatalog());
    before.replace(*m_project);

    QVERIFY(m_project->removeDevice(u"d2"));
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::NoPower); // not a device of the project
    QVERIFY(!m_simulation->isEnergized(u"l1"));

    // The device and its wires come back in one change. Added one by one, the relay would see no
    // voltage in between and wait its 5 s again, as a real one would.
    m_project->replace(before);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    QVERIFY(m_simulation->isEnergized(u"l1"));
}

void TestSurge::resetForgetsRelays()
{
    relayCircuit(*m_project);
    switchEverythingOn();
    m_simulation->step(5);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    Project copy(embeddedCatalog());
    copy.replace(*m_project);

    m_simulation->reset({});
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::NoPower);
    m_project->replace(copy);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::NoPower);
}

void TestSurge::relaysInSeriesWaitInTurn()
{
    addDevice(*m_project, "voltage-relay-63", 0, 0);
    addDevice(*m_project, "voltage-relay-63", 0, 2);
    const QString lamp = addLoad(*m_project, "ceiling-lamp", QPointF(0, 270));
    addWire(*m_project, u"supply:L"_s, u"d1:1"_s, 0.3, 10);
    addWire(*m_project, u"supply:N"_s, u"d1:N1"_s, 0.3, 10);
    addWire(*m_project, u"d1:2"_s, u"d2:1"_s, 0.3, 10);
    addWire(*m_project, u"d1:N2"_s, u"d2:N1"_s, 0.3, 10);
    addWire(*m_project, u"d2:2"_s, lamp + u":L"_s, 15, 1.5);
    addWire(*m_project, u"d2:N2"_s, lamp + u":N"_s, 15, 1.5);
    switchEverythingOn();
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::Waiting);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::NoPower);

    m_simulation->step(4.999);
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::Waiting);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::NoPower);
    m_simulation->step(5); // d1 closes 0.001 s into it
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::Closed);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Waiting);
    QVERIFY(!m_simulation->isEnergized(lamp));
    m_simulation->step(0.001);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    QVERIFY(m_simulation->isEnergized(lamp));
}

void TestSurge::relayWiredUpsideDownNeverCloses()
{
    addDevice(*m_project, "voltage-relay-63", 0, 0);
    const QString lamp = addLoad(*m_project, "ceiling-lamp", QPointF(0, 270));
    addWire(*m_project, u"supply:L"_s, u"d1:2"_s, 0.3, 10);
    addWire(*m_project, u"supply:N"_s, u"d1:N2"_s, 0.3, 10);
    addWire(*m_project, u"d1:1"_s, lamp + u":L"_s, 15, 1.5);
    addWire(*m_project, u"d1:N1"_s, lamp + u":N"_s, 15, 1.5);
    switchEverythingOn();

    m_simulation->step(60);
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::NoPower);
    QVERIFY(!m_simulation->isEnergized(lamp));
}

// N goes from d1 straight to the lamp, past the relay, whose N terminals stay unwired.
void TestSurge::relayWithoutNInStaysDark_bypass()
{
    addDevice(*m_project, "breaker-2p-c40", 0, 0);
    addDevice(*m_project, "voltage-relay-63", 0, 2);
    const QString lamp = addLoad(*m_project, "ceiling-lamp", QPointF(0, 270));
    addWire(*m_project, u"supply:L"_s, u"d1:1"_s, 0.3, 10);
    addWire(*m_project, u"supply:N"_s, u"d1:3"_s, 0.3, 10);
    addWire(*m_project, u"d1:2"_s, u"d2:1"_s, 0.3, 10);
    addWire(*m_project, u"d2:2"_s, lamp + u":L"_s, 15, 1.5);
    addWire(*m_project, u"d1:4"_s, lamp + u":N"_s, 15, 1.5);
    switchEverythingOn();

    m_simulation->step(60);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::NoPower);
    QVERIFY(!m_simulation->isEnergized(lamp));
}

// The lamp's N comes from the relay's N out, while its N in stays unwired.
void TestSurge::relayWithoutNInStaysDark_nOut()
{
    addDevice(*m_project, "breaker-2p-c40", 0, 0);
    addDevice(*m_project, "voltage-relay-63", 0, 2);
    const QString lamp = addLoad(*m_project, "ceiling-lamp", QPointF(0, 270));
    addWire(*m_project, u"supply:L"_s, u"d1:1"_s, 0.3, 10);
    addWire(*m_project, u"supply:N"_s, u"d1:3"_s, 0.3, 10);
    addWire(*m_project, u"d1:2"_s, u"d2:1"_s, 0.3, 10);
    addWire(*m_project, u"d2:2"_s, lamp + u":L"_s, 15, 1.5);
    addWire(*m_project, u"d2:N2"_s, lamp + u":N"_s, 15, 1.5);
    switchEverythingOn();
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    m_simulation->step(60);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::NoPower);
    QVERIFY(!m_simulation->isEnergized(lamp));
    QCOMPARE(occurred.count(), 0);
}

QTEST_GUILESS_MAIN(TestSurge)
#include "tst_surge.moc"
