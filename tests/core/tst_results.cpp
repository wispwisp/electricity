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
using Kind = SimulationEvent::Kind;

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

// d1, a 1P C10 at (0, 0), feeding the lamp l1 at (0, 270): supply:L → d1:1 (1 m, 2.5 mm²),
// d1:2 → l1:L and l1:N → nbar:1 (15 m, 1.5 mm²), nbar:2 → supply:N (1 m, 2.5 mm²).
void addBaseCircuit(Project &project)
{
    addDevice(project, "breaker-1p-c10", 0, 0);
    addLoad(project, "ceiling-lamp", QPointF(0, 270));
    addWire(project, u"supply:L"_s, u"d1:1"_s, 1, 2.5);
    addWire(project, u"d1:2"_s, u"l1:L"_s, 15, 1.5);
    addWire(project, u"l1:N"_s, u"nbar:1"_s, 15, 1.5);
    addWire(project, u"nbar:2"_s, u"supply:N"_s, 1, 2.5);
}

// d1, a 1P C breaker of this In at (0, 0), feeding a cooktop l1 of this power at (0, 270):
// w1 supply:L → d1:1 and w4 nbar:2 → supply:N (1 m, 2.5 mm²), the load wires w2 d1:2 → l1:L and
// w3 l1:N → nbar:1 (15 m, 1.5 mm²). Everything stays off.
void addCooktopCircuit(Project &project, int ratedCurrent, int power)
{
    addDevice(project, "breaker-1p-c10", 0, 0, ratedCurrent);
    addLoad(project, "cooktop", QPointF(0, 270), power);
    addWire(project, u"supply:L"_s, u"d1:1"_s, 1, 2.5);
    addWire(project, u"d1:2"_s, u"l1:L"_s, 15, 1.5);
    addWire(project, u"l1:N"_s, u"nbar:1"_s, 15, 1.5);
    addWire(project, u"nbar:2"_s, u"supply:N"_s, 1, 2.5);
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

QList<SimulationEvent> events(const QSignalSpy &spy)
{
    QList<SimulationEvent> list;
    for (const QList<QVariant> &arguments : spy)
        list << arguments.at(0).value<SimulationEvent>();
    return list;
}

QList<Kind> kinds(const QSignalSpy &spy)
{
    QList<Kind> list;
    for (const SimulationEvent &event : events(spy))
        list << event.kind;
    return list;
}

bool isLogOnly(Kind kind)
{
    return kind == Kind::SwitchedOn || kind == Kind::SwitchedOff || kind == Kind::FaultChanged
            || kind == Kind::FaultResistanceSet || kind == Kind::RelayClosed
            || kind == Kind::RelayLostPower;
}

} // namespace

class TestResults : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();
    void switchingIsLogged();
    void faultIsLoggedBeforeItsTrip();
    void resetIsOnlyTheClearedTrip();
    void faultResistanceIsLogged();
    void relayCloseAndLossOfPowerAreLogged();
    void lossOfPowerWhileCutOffStaysTheClearedCutOff();
    void loggedCarriesEveryEventInOrder();

private:
    std::unique_ptr<Project> m_project;
    std::unique_ptr<Simulation> m_simulation;
};

void TestResults::init()
{
    m_project = std::make_unique<Project>(embeddedCatalog());
    m_simulation = std::make_unique<Simulation>(*m_project);
}

void TestResults::cleanup()
{
    m_simulation.reset();
    m_project.reset();
}

void TestResults::switchingIsLogged()
{
    addBaseCircuit(*m_project);
    m_simulation->step(2);
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    QVERIFY(m_simulation->setOn(u"d1"_s, true));
    QCOMPARE(kinds(logged), QList<Kind>{ Kind::SwitchedOn });
    QCOMPARE(events(logged)[0].id, u"d1"_s);
    QCOMPARE(events(logged)[0].time, 2.0);
    logged.clear();

    QVERIFY(m_simulation->setOn(u"l1"_s, true));
    QCOMPARE(kinds(logged), QList<Kind>{ Kind::SwitchedOn });
    QCOMPARE(events(logged)[0].id, u"l1"_s);
    QVERIFY(m_simulation->setOn(u"l1"_s, true));
    QCOMPARE(logged.count(), 1);
    logged.clear();

    QVERIFY(m_simulation->setOn(u"l1"_s, false));
    QCOMPARE(kinds(logged), QList<Kind>{ Kind::SwitchedOff });
    QCOMPARE(events(logged)[0].id, u"l1"_s);
    QCOMPARE(occurred.count(), 0);
}

void TestResults::faultIsLoggedBeforeItsTrip()
{
    addBaseCircuit(*m_project);
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    QVERIFY(m_simulation->setFault(u"l1"_s, Fault::ShortCircuit));
    QCOMPARE(kinds(logged), (QList<Kind>{ Kind::FaultChanged, Kind::Tripped }));
    QCOMPARE(events(logged)[0].id, u"l1"_s);
    QCOMPARE(events(logged)[0].fault, Fault::ShortCircuit);
    QCOMPARE(events(logged)[1].id, u"d1"_s);
    QCOMPARE(events(logged)[1].cause, TripCause::ShortCircuit);
    QCOMPARE(kinds(occurred), QList<Kind>{ Kind::Tripped });
    logged.clear();

    QVERIFY(m_simulation->setFault(u"l1"_s, Fault::ShortCircuit));
    QCOMPARE(logged.count(), 0);

    QVERIFY(m_simulation->setFault(u"l1"_s, Fault::None));
    QCOMPARE(kinds(logged), QList<Kind>{ Kind::FaultChanged });
    QCOMPARE(events(logged)[0].fault, Fault::None);
}

void TestResults::resetIsOnlyTheClearedTrip()
{
    addBaseCircuit(*m_project);
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);
    m_simulation->setFault(u"l1"_s, Fault::ShortCircuit);
    QCOMPARE(m_simulation->tripCause(u"d1"), TripCause::ShortCircuit);
    m_simulation->setFault(u"l1"_s, Fault::None);
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);

    QVERIFY(m_simulation->setOn(u"d1"_s, true));
    QCOMPARE(kinds(logged), QList<Kind>{ Kind::Cleared });
    QCOMPARE(events(logged)[0].ends, Kind::Tripped);
    QCOMPARE(events(logged)[0].id, u"d1"_s);
}

void TestResults::faultResistanceIsLogged()
{
    addBaseCircuit(*m_project);
    m_simulation->setFault(u"l1"_s, Fault::ShortCircuit);
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);

    QVERIFY(m_simulation->setFaultResistance(u"l1"_s, 5));
    QCOMPARE(kinds(logged), QList<Kind>{ Kind::FaultResistanceSet });
    QCOMPARE(events(logged)[0].id, u"l1"_s);
    QCOMPARE(events(logged)[0].resistance, 5.0);
    QVERIFY(m_simulation->setFaultResistance(u"l1"_s, 5));
    QCOMPARE(logged.count(), 1);

    m_simulation->setFault(u"l1"_s, Fault::None);
    logged.clear();
    QVERIFY(!m_simulation->setFaultResistance(u"l1"_s, 7));
    QCOMPARE(logged.count(), 0);
}

void TestResults::relayCloseAndLossOfPowerAreLogged()
{
    relayCircuit(*m_project);
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);

    m_simulation->setOn(u"d1"_s, true);
    QCOMPARE(kinds(logged), QList<Kind>{ Kind::SwitchedOn });
    logged.clear();

    m_simulation->step(5);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    QCOMPARE(kinds(logged), QList<Kind>{ Kind::RelayClosed });
    QCOMPARE(events(logged)[0].id, u"d2"_s);
    // its input as it closed; the solve after the close moves it by Gmin's leakage only
    QVERIFY(std::abs(events(logged)[0].voltage - m_simulation->relayVoltage(u"d2")) < 1e-3);
    QCOMPARE(events(logged)[0].time, 5.0);
    logged.clear();

    m_simulation->setOn(u"d1"_s, false);
    QCOMPARE(kinds(logged), (QList<Kind>{ Kind::SwitchedOff, Kind::RelayLostPower }));
    QCOMPARE(events(logged)[1].id, u"d2"_s);
    logged.clear();

    // still waiting when the power goes
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->step(2);
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Waiting);
    m_simulation->setOn(u"d1"_s, false);
    QCOMPARE(kinds(logged).last(), Kind::RelayLostPower);
    QCOMPARE(events(logged).last().id, u"d2"_s);
    QCOMPARE(occurred.count(), 0);
}

void TestResults::lossOfPowerWhileCutOffStaysTheClearedCutOff()
{
    relayCircuit(*m_project);
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->step(5);
    QVERIFY(m_simulation->startSurge());
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::CutOff);
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);

    m_simulation->setOn(u"d1"_s, false);
    const SimulationEvent last = events(logged).last();
    QCOMPARE(last.kind, Kind::Cleared);
    QCOMPARE(last.ends, Kind::CutOff);
    QCOMPARE(last.voltage, 0.0);
    QVERIFY(!kinds(logged).contains(Kind::RelayLostPower));
}

void TestResults::loggedCarriesEveryEventInOrder()
{
    // about 34.6 A: the 1.5 mm² wire overloads at about 43 s and overheats at about 121 s, while
    // the C32 never trips
    addCooktopCircuit(*m_project, 32, 9000);
    QSignalSpy logged(m_simulation.get(), &Simulation::logged);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);
    m_simulation->step(400);

    QList<SimulationEvent> fromLog = events(logged);
    fromLog.removeIf([](const SimulationEvent &event) { return isLogOnly(event.kind); });
    const QList<SimulationEvent> fromOccurred = events(occurred);
    QVERIFY(fromOccurred.size() >= 2);
    QCOMPARE(fromLog.size(), fromOccurred.size());
    for (qsizetype i = 0; i < fromLog.size(); ++i) {
        QCOMPARE(fromLog[i].kind, fromOccurred[i].kind);
        QCOMPARE(fromLog[i].id, fromOccurred[i].id);
        QCOMPARE(fromLog[i].current, fromOccurred[i].current);
        QCOMPARE(fromLog[i].time, fromOccurred[i].time);
    }
    QCOMPARE(kinds(logged).first(), Kind::SwitchedOn);
}

QTEST_APPLESS_MAIN(TestResults)
#include "tst_results.moc"
