// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/nodalsolver.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/voltagerelay.h"
#include "housepanel.h"

#include <QElapsedTimer>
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

QList<SimulationEvent::Kind> kinds(const QSignalSpy &spy)
{
    QList<SimulationEvent::Kind> list;
    for (const QList<QVariant> &arguments : spy)
        list << arguments.at(0).value<SimulationEvent>().kind;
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
    void surgeLastsTenSeconds();
    void relayCutsOffAndSavesWhatIsBehindIt();
    void oneLongStepRunsSurgeAndReconnect();
    void relayWaitsThroughItsDelays();
    void withoutRelayElectronicsBurn();
    void faultOnBurnedLoadStillActs();
    void switchedOffAppliancesDontBurn();
    void unpluggedAppliancesDontBurnAndMovingDoesntRepair();
    void switchingOnDuringASurge();
    void replaceRepairs();
    void burnSurvivesRemoveAndUndo();
    void pauseHoldsTheSurge();
    void resetEndsSurgeAndBurns();
    void penBreakShiftsTheNeutral();
    void relaysSaveFromPenBreak();
    void relaysCycleForAnHour();
    void liveCasesFollowTheVoltage();
    void restorePenClearsLiveCases();
    void casesWithoutPeAreNotLive();
    void resetRestoresPen();
    void penBreakIsThreePhaseOnly();
    void balancedLoadsKeepCasesSafe();
    void leakageDuringPenBreakTripsTheRcd();

private:
    // every device and load that can be switched; the relay and the socket refuse
    void switchEverythingOn();
    // relayCircuit with everything on and the relay, if there is one, closed
    void poweredRelayCircuit(bool withRelay = true);
    // relayCircuit with everything on, the relay closed and a short circuit on l1, whose wires
    // are this long
    void shortBehindClosedRelay(double length);
    // the house panel with short wires and housePanelOn(), its relays, if any, closed
    void liveHousePanel(bool relays);
    // V from the supply's PE to earth, the reference: an unknown terminal reads 0 V
    [[nodiscard]] double casesVoltage() const;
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

void TestSurge::poweredRelayCircuit(bool withRelay)
{
    relayCircuit(*m_project, withRelay);
    switchEverythingOn();
    if (!withRelay)
        return;
    m_simulation->step(5);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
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

void TestSurge::liveHousePanel(bool relays)
{
    addHousePanel(*m_project, relays);
    shortenWires(*m_project);
    for (const QString &id : housePanelOn())
        QVERIFY2(m_simulation->setOn(id, true), qPrintable(id));
    if (!relays)
        return;
    m_simulation->step(5);
    for (const char16_t *relay : { u"d2", u"d3", u"d4" })
        QCOMPARE(m_simulation->relayState(relay), RelayState::Closed);
}

double TestSurge::casesVoltage() const
{
    return m_simulation->voltageBetween(u"supply:PE"_s, u"earth"_s);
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

void TestSurge::surgeLastsTenSeconds()
{
    poweredRelayCircuit();
    QVERIFY(!m_simulation->isSurging());
    QCOMPARE(m_simulation->supplyVoltage(), 230.0);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);
    const double start = m_simulation->elapsed();

    QVERIFY(m_simulation->startSurge());
    QVERIFY(m_simulation->isSurging());
    QCOMPARE(m_simulation->supplyVoltage(), 350.0);
    QVERIFY(!occurred.isEmpty());
    const auto surge = occurred.first().at(0).value<SimulationEvent>();
    QCOMPARE(surge.kind, SimulationEvent::Kind::Surge);
    QCOMPARE(surge.id, u"supply"_s);
    QCOMPARE(surge.voltage, 350.0);
    QCOMPARE(surge.time, start);
    QCOMPARE(events(occurred, SimulationEvent::Kind::Surge).size(), 1);

    occurred.clear();
    QSignalSpy solved(m_simulation.get(), &Simulation::solved);
    QVERIFY(!m_simulation->startSurge());
    QCOMPARE(occurred.count(), 0);
    QCOMPARE(solved.count(), 0);
    QVERIFY(m_simulation->isSurging());

    m_simulation->step(9.999);
    QVERIFY(m_simulation->isSurging());
    QCOMPARE(m_simulation->supplyVoltage(), 350.0);
    m_simulation->step(0.001);
    QVERIFY(!m_simulation->isSurging());
    QCOMPARE(m_simulation->supplyVoltage(), 230.0);
    const QList<SimulationEvent> cleared = events(occurred, SimulationEvent::Kind::Cleared);
    QCOMPARE(cleared.size(), 1);
    QCOMPARE(cleared[0].ends, SimulationEvent::Kind::Surge);
    QCOMPARE(cleared[0].id, u"supply"_s);
    QCOMPARE(cleared[0].voltage, 230.0);
    QVERIFY(std::abs(cleared[0].time - (start + 10)) < 1e-9);
}

void TestSurge::relayCutsOffAndSavesWhatIsBehindIt()
{
    poweredRelayCircuit();
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    QVERIFY(m_simulation->startSurge());
    const QList<SimulationEvent> cutOffs = events(occurred, SimulationEvent::Kind::CutOff);
    QCOMPARE(cutOffs.size(), 1);
    QCOMPARE(cutOffs[0].id, u"d2"_s);
    QCOMPARE(cutOffs[0].limit, 250.0);
    QVERIFY2(cutOffs[0].voltage > 330, qPrintable(QString::number(cutOffs[0].voltage)));
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::CutOff);
    QVERIFY(!m_simulation->isBurned(u"l1"));
    QVERIFY(!m_simulation->isBurned(u"l4"));
    QVERIFY(!m_simulation->isBurned(u"l5"));

    QVERIFY(m_simulation->isBurned(u"l2"));
    const QList<SimulationEvent> burns = events(occurred, SimulationEvent::Kind::BurnedOut);
    QCOMPARE(burns.size(), 1);
    QCOMPARE(burns[0].id, u"l2"_s);
    QVERIFY2(burns[0].voltage > 300, qPrintable(QString::number(burns[0].voltage)));
    // a burned load draws nothing, though its terminals still have the voltage
    QCOMPARE(m_simulation->loadCurrent(u"l2"), 0.0);
    QVERIFY(!m_simulation->isEnergized(u"l2"));
    QVERIFY(m_simulation->loadVoltage(u"l2") > 300);
    for (const QString &wire : m_project->cableWires(u"d1:2"_s, u"l2:L"_s))
        QVERIFY(m_simulation->wireCurrent(wire) < 1e-6);
}

void TestSurge::oneLongStepRunsSurgeAndReconnect()
{
    poweredRelayCircuit();
    const double start = m_simulation->elapsed();
    const auto at = [start](const SimulationEvent &event, double seconds) {
        if (std::abs(event.time - (start + seconds)) < 1e-9)
            return true;
        qWarning("%.12g s, expected %.12g s", event.time - start, seconds);
        return false;
    };
    QVERIFY(m_simulation->startSurge());
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    m_simulation->step(30);
    const QList<SimulationEvent> cleared = events(occurred, SimulationEvent::Kind::Cleared);
    QCOMPARE(cleared.size(), 2);
    QCOMPARE(cleared[0].ends, SimulationEvent::Kind::Surge);
    QVERIFY(at(cleared[0], 10));
    QCOMPARE(cleared[1].ends, SimulationEvent::Kind::CutOff);
    QCOMPARE(cleared[1].id, u"d2"_s);
    QVERIFY(cleared[1].voltage > 0);
    QVERIFY(at(cleared[1], 25));
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    QVERIFY(m_simulation->isEnergized(u"l4"));
    QCOMPARE(m_simulation->tripCause(SupplyBreakerId), TripCause::None);
}

void TestSurge::relayWaitsThroughItsDelays()
{
    relayCircuit(*m_project);
    QVERIFY(!m_simulation->relayWaits(u"d2")); // no power
    switchEverythingOn();
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Waiting);
    QVERIFY(m_simulation->relayWaits(u"d2"));
    m_simulation->step(5);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    QVERIFY(!m_simulation->relayWaits(u"d2"));

    QVERIFY(m_simulation->startSurge());
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::CutOff);
    QVERIFY(!m_simulation->relayWaits(u"d2"));
    m_simulation->step(10);
    QVERIFY(!m_simulation->isSurging());
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::CutOff);
    QVERIFY(m_simulation->relayWaits(u"d2"));
    m_simulation->step(15);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    QVERIFY(!m_simulation->relayWaits(u"d2"));
    QVERIFY(!m_simulation->relayWaits(u"d1"));
}

void TestSurge::withoutRelayElectronicsBurn()
{
    poweredRelayCircuit(false);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    QVERIFY(m_simulation->startSurge());
    QVERIFY(m_simulation->isBurned(u"l1"));
    QVERIFY(m_simulation->isBurned(u"l2"));
    QVERIFY(m_simulation->isBurned(u"l4"));
    QCOMPARE(events(occurred, SimulationEvent::Kind::BurnedOut).size(), 3);
    QVERIFY(!m_simulation->isBurned(u"l5"));
    QVERIFY(m_simulation->isEnergized(u"l5"));
    // the kettle is still 2000 W at 230 V, so it draws more at the higher voltage
    const double volts = m_simulation->loadVoltage(u"l5");
    QVERIFY2(volts > 330, qPrintable(QString::number(volts)));
    QVERIFY(near(m_simulation->loadCurrent(u"l5"), volts * 2000 / (230.0 * 230.0)));
}

void TestSurge::faultOnBurnedLoadStillActs()
{
    poweredRelayCircuit();
    QVERIFY(m_simulation->startSurge());
    QVERIFY(m_simulation->isBurned(u"l2"));

    QVERIFY(m_simulation->setFault(u"l2"_s, Fault::Leakage));
    QVERIFY(m_simulation->isDangerous(u"l2")); // no RCD before it
}

void TestSurge::switchedOffAppliancesDontBurn()
{
    poweredRelayCircuit(false);
    QVERIFY(m_simulation->setOn(u"l4"_s, false));

    QVERIFY(m_simulation->startSurge());
    QVERIFY(m_simulation->isBurned(u"l1"));
    QVERIFY(!m_simulation->isBurned(u"l4"));
}

void TestSurge::unpluggedAppliancesDontBurnAndMovingDoesntRepair()
{
    poweredRelayCircuit(false);
    const PlacedLoad tv = *m_project->load(u"l4");
    PlacedLoad unplugged = tv;
    unplugged.socket.clear();
    unplugged.place = 0;
    unplugged.position = QPointF(200, 400);
    QVERIFY(m_project->updateLoad(unplugged));
    QVERIFY(m_simulation->isOn(u"l4"));

    QVERIFY(m_simulation->startSurge());
    QVERIFY(m_simulation->isBurned(u"l1"));
    QVERIFY(!m_simulation->isBurned(u"l4"));
    m_simulation->step(10);
    QVERIFY(!m_simulation->isSurging());

    // the burned lamp moved, and the TV burned, unplugged and plugged in again
    PlacedLoad lamp = *m_project->load(u"l1");
    lamp.position = QPointF(200, 270);
    QVERIFY(m_project->updateLoad(lamp));
    QVERIFY(m_simulation->isBurned(u"l1"));
    QVERIFY(!m_simulation->isEnergized(u"l1"));
    QVERIFY(m_project->updateLoad(tv));
    QVERIFY(m_simulation->startSurge());
    QVERIFY(m_simulation->isBurned(u"l4"));
    m_simulation->step(10);
    QVERIFY(m_project->updateLoad(unplugged));
    QVERIFY(m_simulation->isBurned(u"l4"));
    QVERIFY(m_project->updateLoad(tv));
    QVERIFY(m_simulation->isBurned(u"l4"));
    QVERIFY(!m_simulation->isEnergized(u"l4"));
}

void TestSurge::switchingOnDuringASurge()
{
    poweredRelayCircuit();
    QVERIFY(m_simulation->setOn(u"d1"_s, false));
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    QVERIFY(m_simulation->startSurge());
    QVERIFY(events(occurred, SimulationEvent::Kind::BurnedOut).isEmpty());
    for (const char16_t *load : { u"l1", u"l2", u"l4" })
        QVERIFY(!m_simulation->isBurned(load));
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::NoPower);

    occurred.clear();
    QVERIFY(m_simulation->setOn(u"d1"_s, true));
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::CutOff);
    const QList<SimulationEvent> cutOffs = events(occurred, SimulationEvent::Kind::CutOff);
    QCOMPARE(cutOffs.size(), 1);
    QCOMPARE(cutOffs[0].limit, 250.0);
    QVERIFY(m_simulation->isBurned(u"l2"));
    QVERIFY(!m_simulation->isBurned(u"l1"));
    QVERIFY(!m_simulation->isBurned(u"l4"));
}

void TestSurge::replaceRepairs()
{
    poweredRelayCircuit();
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);
    const auto repairs = [&occurred] {
        QList<SimulationEvent> cleared = events(occurred, SimulationEvent::Kind::Cleared);
        cleared.removeIf([](const SimulationEvent &e) {
            return e.ends != SimulationEvent::Kind::BurnedOut || e.id != u"l2";
        });
        return cleared.size();
    };
    QVERIFY(m_simulation->startSurge());
    QVERIFY(m_simulation->isBurned(u"l2"));

    // still on in the surge, so it burns again
    QVERIFY(m_simulation->replace(u"l2"_s));
    QVERIFY(m_simulation->isBurned(u"l2"));
    QCOMPARE(repairs(), 1);
    const QList<SimulationEvent> burns = events(occurred, SimulationEvent::Kind::BurnedOut);
    QCOMPARE(burns.size(), 2);
    QCOMPARE(burns[1].id, u"l2"_s);

    m_simulation->step(10);
    QVERIFY(!m_simulation->isSurging());
    QVERIFY(m_simulation->isBurned(u"l2"));
    QVERIFY(m_simulation->replace(u"l2"_s));
    QVERIFY(!m_simulation->isBurned(u"l2"));
    QVERIFY(m_simulation->isEnergized(u"l2"));
    QCOMPARE(repairs(), 2);
    QCOMPARE(events(occurred, SimulationEvent::Kind::BurnedOut).size(), 2);

    QVERIFY(!m_simulation->replace(u"l1"_s));
}

void TestSurge::burnSurvivesRemoveAndUndo()
{
    poweredRelayCircuit();
    QVERIFY(m_simulation->startSurge());
    QVERIFY(m_simulation->isBurned(u"l2"));
    m_simulation->step(10); // past the surge, so nothing could burn it again
    QVERIFY(!m_simulation->isSurging());
    const PlacedLoad lamp = *m_project->load(u"l2");
    QList<Wire> wires;
    for (const Wire &w : m_project->wires()) {
        if (terminalObject(w.from) == u"l2" || terminalObject(w.to) == u"l2")
            wires << w;
    }
    QCOMPARE(wires.size(), 2);

    QVERIFY(m_project->removeLoad(u"l2"));
    QCOMPARE(m_project->addLoad(lamp), u"l2"_s);
    for (const Wire &w : std::as_const(wires))
        QCOMPARE(m_project->addWire(w), w.id);
    QVERIFY(m_simulation->isBurned(u"l2"));
    QVERIFY(m_simulation->isOn(u"l2"));
    QVERIFY(!m_simulation->isEnergized(u"l2"));
}

void TestSurge::pauseHoldsTheSurge()
{
    poweredRelayCircuit();
    const double start = m_simulation->elapsed();

    QVERIFY(m_simulation->startSurge());
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::CutOff);
    QVERIFY(m_simulation->isBurned(u"l2"));
    // a solve without a step doesn't run the surge's time
    QVERIFY(m_simulation->setOn(u"l5"_s, false));
    QVERIFY(m_simulation->isSurging());
    QCOMPARE(m_simulation->supplyVoltage(), 350.0);
    QCOMPARE(m_simulation->elapsed(), start);
}

void TestSurge::resetEndsSurgeAndBurns()
{
    poweredRelayCircuit();
    QVERIFY(m_simulation->startSurge());
    QVERIFY(m_simulation->isBurned(u"l2"));
    const QStringList on = m_simulation->switchedOn();
    Project copy(embeddedCatalog());
    copy.replace(*m_project);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    m_simulation->reset(on);
    QVERIFY(!m_simulation->isSurging());
    QCOMPARE(m_simulation->supplyVoltage(), 230.0);
    QVERIFY(!m_simulation->isBurned(u"l2"));
    QCOMPARE(occurred.count(), 0);

    m_project->replace(copy);
    QVERIFY(!m_simulation->isBurned(u"l2"));
    QVERIFY(m_simulation->isEnergized(u"l2"));
    QVERIFY(m_simulation->loadVoltage(u"l2") < 231);
    QVERIFY(events(occurred, SimulationEvent::Kind::BurnedOut).isEmpty());
}

void TestSurge::penBreakShiftsTheNeutral()
{
    using Kind = SimulationEvent::Kind;
    liveHousePanel(false);
    QVERIFY(casesVoltage() < 0.1);
    const double start = m_simulation->elapsed();
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);

    QVERIFY(m_simulation->setPenBroken(true));
    QVERIFY(m_simulation->isPenBroken());
    QCOMPARE(kinds(logged), (QList<Kind>{ Kind::PenBroken, Kind::BurnedOut, Kind::LiveCases }));
    QCOMPARE(kinds(occurred), (QList<Kind>{ Kind::BurnedOut, Kind::LiveCases }));

    const SimulationEvent burn = events(occurred, Kind::BurnedOut).first();
    QCOMPARE(burn.id, u"l6"_s);
    QVERIFY(within(burn.voltage, 344));
    QVERIFY(m_simulation->isBurned(u"l6"));

    // with the TV gone
    QVERIFY(within(m_simulation->supplyPhaseVoltage(Conductor::L1), 266));
    QVERIFY(within(m_simulation->supplyPhaseVoltage(Conductor::L2), 351));
    QVERIFY(within(m_simulation->supplyPhaseVoltage(Conductor::L3), 133));
    const SimulationEvent live = events(occurred, Kind::LiveCases).first();
    QCOMPARE(live.id, u"supply"_s);
    QVERIFY(within(live.voltage, 133));
    QCOMPARE(live.time, start);
    QVERIFY(near(live.voltage, casesVoltage()));

    // the voltage reaches the cases through the PE, past the RCD
    QVERIFY(m_simulation->isOn(u"d5"));
    QCOMPARE(m_simulation->tripCause(u"d5"), TripCause::None);
}

void TestSurge::relaysSaveFromPenBreak()
{
    liveHousePanel(true);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    QVERIFY(m_simulation->setPenBroken(true));
    m_simulation->step(1);
    QVERIFY(events(occurred, SimulationEvent::Kind::BurnedOut).isEmpty());
    QVERIFY(!m_simulation->isBurned(u"l6"));
    QStringList opened;
    for (const SimulationEvent &e : events(occurred, SimulationEvent::Kind::CutOff))
        opened << e.id;
    QVERIFY2(opened.contains(u"d2"_s) && opened.contains(u"d3"_s), qPrintable(opened.join(u' ')));
    QVERIFY(m_simulation->relayState(u"d2") != RelayState::Closed);
    QVERIFY(m_simulation->relayState(u"d3") != RelayState::Closed);
}

// A guard against an endless loop, not a benchmark.
void TestSurge::relaysCycleForAnHour()
{
    liveHousePanel(true);
    QVERIFY(m_simulation->setPenBroken(true));
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);
    const double start = m_simulation->elapsed();

    QElapsedTimer timer;
    timer.start();
    m_simulation->step(3600);
    const qint64 elapsed = timer.elapsed();
    QVERIFY2(elapsed < 20000, qPrintable(QString::number(elapsed)));
    QVERIFY(std::abs(m_simulation->elapsed() - (start + 3600)) < 1e-6);
    QVERIFY(events(logged, SimulationEvent::Kind::RelayClosed).size() > 1); // they do cycle
    QVERIFY(events(logged, SimulationEvent::Kind::BurnedOut).isEmpty());
    for (const PlacedLoad &l : m_project->loads())
        QVERIFY2(!m_simulation->isBurned(l.id), qPrintable(l.id));
}

void TestSurge::liveCasesFollowTheVoltage()
{
    using Kind = SimulationEvent::Kind;
    liveHousePanel(false);
    QVERIFY(m_simulation->setPenBroken(true));
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    // the same voltage again
    QVERIFY(m_simulation->setOn(u"d11"_s, false));
    QCOMPARE(occurred.count(), 0);

    // 2000 W each on L1 and L3: half of |230∠0° + 230∠120°|
    QVERIFY(m_simulation->setOn(u"l8"_s, false));
    QCOMPARE(kinds(occurred), (QList<Kind>{ Kind::LiveCases }));
    QCOMPARE(events(occurred, Kind::LiveCases).first().id, u"supply"_s);
    QVERIFY(within(events(occurred, Kind::LiveCases).first().voltage, 115));

    // nothing left to pull the N away from earth
    occurred.clear();
    QVERIFY(m_simulation->setOn(u"d1"_s, false));
    QCOMPARE(kinds(occurred), (QList<Kind>{ Kind::Cleared }));
    QCOMPARE(events(occurred, Kind::Cleared).first().ends, Kind::LiveCases);
    QCOMPARE(events(occurred, Kind::Cleared).first().id, u"supply"_s);
    QVERIFY(m_simulation->isPenBroken());

    occurred.clear();
    QVERIFY(m_simulation->setOn(u"d1"_s, true));
    QCOMPARE(kinds(occurred), (QList<Kind>{ Kind::LiveCases }));
}

void TestSurge::restorePenClearsLiveCases()
{
    using Kind = SimulationEvent::Kind;
    liveHousePanel(false);
    QVERIFY(m_simulation->setPenBroken(true));
    QVERIFY(casesVoltage() > TouchVoltageLimit);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);

    QVERIFY(m_simulation->setPenBroken(false));
    QVERIFY(!m_simulation->isPenBroken());
    QCOMPARE(kinds(logged), (QList<Kind>{ Kind::PenRestored, Kind::Cleared }));
    QCOMPARE(kinds(occurred), (QList<Kind>{ Kind::Cleared }));
    const SimulationEvent cleared = events(occurred, Kind::Cleared).first();
    QCOMPARE(cleared.ends, Kind::LiveCases);
    QCOMPARE(cleared.id, u"supply"_s);
    QVERIFY(casesVoltage() < 0.1);
    for (Conductor phase : { Conductor::L1, Conductor::L2, Conductor::L3 })
        QVERIFY(within(m_simulation->supplyPhaseVoltage(phase), 230));
    QVERIFY(m_simulation->isBurned(u"l6")); // until replaced
}

// Without the supply's PE wire the N shifts as before, but nothing brings it to the cases.
void TestSurge::casesWithoutPeAreNotLive()
{
    using Kind = SimulationEvent::Kind;
    liveHousePanel(false);
    Wire pe;
    for (const Wire &w : m_project->wires()) {
        if (w.from == u"supply:PE" || w.to == u"supply:PE")
            pe = w;
    }
    QVERIFY(m_project->removeWire(pe.id));
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    QVERIFY(m_simulation->setPenBroken(true));
    QVERIFY(within(casesVoltage(), 133));
    QVERIFY(m_simulation->voltageBetween(u"l3:PE"_s, u"earth"_s) < 0.1);
    QCOMPARE(kinds(occurred), (QList<Kind>{ Kind::BurnedOut }));

    // the wire comes back
    occurred.clear();
    QVERIFY(!m_project->addWire(pe).isEmpty());
    QCOMPARE(kinds(occurred), (QList<Kind>{ Kind::LiveCases }));
    QVERIFY(within(events(occurred, Kind::LiveCases).first().voltage, 133));
}

void TestSurge::resetRestoresPen()
{
    liveHousePanel(false);
    QVERIFY(m_simulation->setPenBroken(true));
    const QStringList on = m_simulation->switchedOn();
    Project copy(embeddedCatalog());
    copy.replace(*m_project);
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);

    m_simulation->reset(on);
    QVERIFY(!m_simulation->isPenBroken());
    m_project->replace(copy);
    QCOMPARE(logged.count(), 0);
    QVERIFY(casesVoltage() < 0.1);
    QVERIFY(within(m_simulation->supplyPhaseVoltage(Conductor::L2), 230));
    QVERIFY(m_simulation->isEnergized(u"l6"));
}

void TestSurge::penBreakIsThreePhaseOnly()
{
    QSignalSpy solved(m_simulation.get(), &Simulation::solved);
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);
    QVERIFY(!m_simulation->setPenBroken(true));
    QVERIFY(!m_simulation->isPenBroken());
    QCOMPARE(solved.count(), 0);
    QCOMPARE(logged.count(), 0);

    QVERIFY(m_project->setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    solved.clear();
    QVERIFY(!m_simulation->setPenBroken(false)); // not broken
    QVERIFY(m_simulation->setPenBroken(true));
    QVERIFY(!m_simulation->setPenBroken(true)); // already is
    QCOMPARE(solved.count(), 1);
    QCOMPARE(kinds(logged), (QList{ SimulationEvent::Kind::PenBroken }));
}

void TestSurge::balancedLoadsKeepCasesSafe()
{
    addHousePanel(*m_project, false);
    shortenWires(*m_project);
    for (const char *id : { "d1", "d5", "d6", "l11" })
        QVERIFY(m_simulation->setOn(QString::fromLatin1(id), true));
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    QVERIFY(m_simulation->setPenBroken(true));
    QCOMPARE(occurred.count(), 0);
    QVERIFY(casesVoltage() < 1);
    for (Conductor phase : { Conductor::L1, Conductor::L2, Conductor::L3 })
        QVERIFY(within(m_simulation->supplyPhaseVoltage(phase), 230));
    QVERIFY(m_simulation->isEnergized(u"l11"));
}

void TestSurge::leakageDuringPenBreakTripsTheRcd()
{
    liveHousePanel(false);
    QVERIFY(m_simulation->setPenBroken(true));
    QVERIFY(within(m_simulation->supplyPhaseVoltage(Conductor::L2), 351));
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    QVERIFY(m_simulation->setFault(u"l5"_s, Fault::Leakage)); // a socket on L2
    QCOMPARE(m_simulation->tripCause(u"d5"), TripCause::Leakage);
    const QList<SimulationEvent> trips = events(occurred, SimulationEvent::Kind::Tripped);
    QCOMPARE(trips.size(), 1);
    QCOMPARE(trips[0].id, u"d5"_s);
    // 230 V to earth over 1000 Ω; the 351 V to the shifted PE would trip it too, at 0.35 A
    QVERIFY(within(trips[0].current, 0.23));
}

QTEST_GUILESS_MAIN(TestSurge)
#include "tst_surge.moc"
