// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/nodalsolver.h"
#include "core/project.h"
#include "core/results.h"
#include "core/simulation.h"
#include "core/voltagerelay.h"
#include "housepanel.h"

#include <QSignalSpy>
#include <QtTest>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;
using Kind = SimulationEvent::Kind;

namespace {

// The model worked out by hand (ADR 0007, 0008, 0030), with its constants written out.
constexpr double Contact = 0.001; // Ω, a closed contact, also the supply N and PE ties

double wireResistance(double length, double section)
{
    return 0.0175 * length / section;
}

// The current through these resistances in series with the supply impedance.
double seriesCurrent(double resistance)
{
    return 230 / (0.4 + resistance);
}

// addBaseCircuit's circuit without its load: the two feeder wires, the two load wires, d1's
// contact and the N tie.
double baseResistance()
{
    return 2 * wireResistance(1, 2.5) + 2 * wireResistance(15, 1.5) + 2 * Contact;
}

// A load is a fixed resistance U²/P.
double loadResistance(int power)
{
    return 230.0 * 230.0 / power;
}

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

const ResultRow &row(const QList<ResultRow> &rows, const QString &id)
{
    for (const ResultRow &r : rows) {
        if (r.id == id)
            return r;
    }
    qFatal("no row %s", qPrintable(id));
}

bool isLogOnly(Kind kind)
{
    return kind == Kind::SwitchedOn || kind == Kind::SwitchedOff || kind == Kind::FaultChanged
            || kind == Kind::FaultResistanceSet || kind == Kind::RelayClosed
            || kind == Kind::RelayLostPower;
}

// Within 1 %: what the loop impedance, the wires and the contacts take off a value worked out by
// hand without them. An expected 0 allows 1 mA.
bool within(double actual, double expected)
{
    if (std::abs(actual - expected) <= std::max(0.01 * expected, 0.001))
        return true;
    qWarning("%.12g, expected %.12g", actual, expected);
    return false;
}

// The least loop impedance and 0.3 m of every wire, for within().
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
    void rowsInGroupsAndOrder();
    void supplyRow();
    void stairwellTripInSupplyRow();
    void breakerRow();
    void rcdRowOverloaded();
    void relayRowStates();
    void wireRowHeats();
    void loadRowStates();
    void burnedLoadRow();
    void socketRow();
    void threePhaseSupplyRows();

private:
    [[nodiscard]] bool near(double actual, double expected) const;
    [[nodiscard]] QList<ResultRow> rows() const;

    std::unique_ptr<Project> m_project;
    std::unique_ptr<Simulation> m_simulation;
};

// Gmin draws at most Gmin · 230 V from each terminal, so a solved current can be off the hand
// worked series value by up to that much per terminal, besides rounding.
bool TestResults::near(double actual, double expected) const
{
    const double leakage = static_cast<double>(m_project->terminalIds().size()) * Gmin * 230;
    if (std::abs(actual - expected) <= 1e-9 * std::abs(expected) + leakage)
        return true;
    qWarning("%.12g, expected %.12g", actual, expected);
    return false;
}

QList<ResultRow> TestResults::rows() const
{
    return resultRows(*m_project, *m_simulation);
}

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

void TestResults::rowsInGroupsAndOrder()
{
    using Group = ResultRow::Group;
    addDevice(*m_project, "breaker-1p-c16", 0, 4);
    addDevice(*m_project, "breaker-1p-c10", 0, 0);
    addLoad(*m_project, "ceiling-lamp", QPointF(0, 270));
    addWire(*m_project, u"supply:L"_s, u"d2:1"_s, 1, 2.5);
    addWire(*m_project, u"d2:2"_s, u"l1:L"_s, 15, 1.5);

    const QList<ResultRow> list = rows();
    QList<Group> groups;
    QStringList ids;
    for (const ResultRow &r : list) {
        groups << r.group;
        ids << r.id;
    }
    QCOMPARE(groups,
             (QList<Group>{ Group::Supply, Group::Device, Group::Device, Group::Wire, Group::Wire,
                            Group::Load }));
    QCOMPARE(ids, (QStringList{ u"supply"_s, u"d2"_s, u"d1"_s, u"w1"_s, u"w2"_s, u"l1"_s }));
}

void TestResults::supplyRow()
{
    addBaseCircuit(*m_project);
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);

    const ResultRow supply = row(rows(), u"supply"_s);
    QCOMPARE(supply.group, ResultRow::Group::Supply);
    const double current = seriesCurrent(baseResistance() + loadResistance(10));
    QVERIFY(near(supply.current, current));
    QCOMPARE(supply.limit, 50.0);
    QVERIFY(supply.voltage.has_value());
    // V(supply L) = 230 − 0.4·I, V(supply N) = 0.001·I across its tie
    QVERIFY(near(supply.voltage.value_or(-1), 230 - current * (0.4 + Contact)));
    QCOMPARE(supply.state, ResultRow::State::On);
    QVERIFY(near(supply.load().value_or(-1), current / 50));

    QVERIFY(m_simulation->startSurge());
    QCOMPARE(row(rows(), u"supply"_s).state, ResultRow::State::Surge);
}

void TestResults::stairwellTripInSupplyRow()
{
    // about 571 A over the C50's 500 A
    addWire(*m_project, u"supply:L"_s, u"supply:N"_s, 0.3, 2.5);
    QCOMPARE(m_simulation->tripCause(SupplyBreakerId), TripCause::ShortCircuit);

    const ResultRow supply = row(rows(), u"supply"_s);
    QCOMPARE(supply.state, ResultRow::State::Tripped);
    QCOMPARE(supply.cause, TripCause::ShortCircuit);
    QCOMPARE(supply.current, 0.0);
}

void TestResults::breakerRow()
{
    // about 27.6 A: above 1.3 · 16 A, below the 160 A instant band
    addCooktopCircuit(*m_project, 16, 7000);
    QCOMPARE(row(rows(), u"d1"_s).state, ResultRow::State::Off);
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);

    ResultRow breaker = row(rows(), u"d1"_s);
    QCOMPARE(breaker.group, ResultRow::Group::Device);
    QCOMPARE(breaker.current, m_simulation->deviceCurrent(u"d1"));
    QCOMPARE(breaker.limit, 16.0);
    QVERIFY(!breaker.voltage.has_value());
    QCOMPARE(breaker.load().value_or(-1), breaker.current / 16);
    QVERIFY(breaker.load().value_or(-1) > 1);
    QCOMPARE(breaker.state, ResultRow::State::On);

    m_simulation->step(1000);
    breaker = row(rows(), u"d1"_s);
    QCOMPARE(breaker.state, ResultRow::State::Tripped);
    QCOMPARE(breaker.cause, TripCause::Overload);
    QCOMPARE(breaker.current, 0.0);
}

void TestResults::rcdRowOverloaded()
{
    // about 47.7 A: 230 / (0.4 + 4.408 + wires and contacts), over the RCD's In of 40 A
    addDevice(*m_project, "rcd-2p-40-30", 0, 0);
    addLoad(*m_project, "cooktop", QPointF(0, 270), 12000);
    addWire(*m_project, u"supply:L"_s, u"d1:1"_s, 1, 10);
    addWire(*m_project, u"supply:N"_s, u"d1:N1"_s, 1, 10);
    addWire(*m_project, u"d1:2"_s, u"l1:L"_s, 1, 10);
    addWire(*m_project, u"l1:N"_s, u"d1:N2"_s, 1, 10);
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);
    QCOMPARE(row(rows(), u"d1"_s).state, ResultRow::State::On);

    m_simulation->step(600);
    const ResultRow rcd = row(rows(), u"d1"_s);
    QCOMPARE(rcd.state, ResultRow::State::Overloaded);
    QCOMPARE(rcd.limit, 40.0);
    QVERIFY(rcd.load().value_or(-1) > 1);
}

void TestResults::relayRowStates()
{
    relayCircuit(*m_project);
    QCOMPARE(row(rows(), u"d2"_s).state, ResultRow::State::NoPower);
    m_simulation->setOn(u"d1"_s, true);
    QCOMPARE(row(rows(), u"d2"_s).state, ResultRow::State::Waiting);
    m_simulation->step(5);
    QCOMPARE(row(rows(), u"d2"_s).state, ResultRow::State::On);
    QVERIFY(m_simulation->startSurge());
    const ResultRow relay = row(rows(), u"d2"_s);
    QCOMPARE(relay.state, ResultRow::State::CutOff);
    QCOMPARE(relay.limit, 63.0);
}

void TestResults::wireRowHeats()
{
    // about 34.6 A on 1.5 mm² (19 A); the C32 never trips
    addCooktopCircuit(*m_project, 32, 9000);
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);

    ResultRow wire = row(rows(), u"w2"_s);
    QCOMPARE(wire.group, ResultRow::Group::Wire);
    QCOMPARE(wire.limit, 19.0);
    QCOMPARE(wire.current, m_simulation->wireCurrent(u"w2"));
    QCOMPARE(wire.load().value_or(-1), wire.current / 19);
    QCOMPARE(wire.state, ResultRow::State::Normal);
    // heat passes 19² at about 43 s and (1.45 · 19)² at about 121 s
    m_simulation->step(60);
    QCOMPARE(row(rows(), u"w2"_s).state, ResultRow::State::Overloaded);
    m_simulation->step(100);
    QCOMPARE(row(rows(), u"w2"_s).state, ResultRow::State::Overheating);
}

void TestResults::loadRowStates()
{
    addBaseCircuit(*m_project);
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);

    ResultRow lamp = row(rows(), u"l1"_s);
    QCOMPARE(lamp.group, ResultRow::Group::Load);
    QCOMPARE(lamp.current, m_simulation->loadCurrent(u"l1"));
    QVERIFY(lamp.current > 0.04);
    QCOMPARE(lamp.voltage, std::optional(m_simulation->loadVoltage(u"l1")));
    QCOMPARE(lamp.limit, 0.0);
    QVERIFY(!lamp.load().has_value());
    QCOMPARE(lamp.state, ResultRow::State::On);

    m_simulation->setOn(u"l1"_s, false);
    QCOMPARE(row(rows(), u"l1"_s).state, ResultRow::State::Off);

    m_simulation->setOn(u"d1"_s, false);
    m_simulation->setFault(u"l1"_s, Fault::ShortCircuit);
    lamp = row(rows(), u"l1"_s);
    QCOMPARE(lamp.state, ResultRow::State::Faulted);
    QCOMPARE(lamp.fault, Fault::ShortCircuit);

    m_simulation->setFault(u"l1"_s, Fault::None);
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setFault(u"l1"_s, Fault::Leakage);
    QVERIFY(m_simulation->isDangerous(u"l1"));
    lamp = row(rows(), u"l1"_s);
    QCOMPARE(lamp.state, ResultRow::State::Dangerous);
    QCOMPARE(lamp.fault, Fault::Leakage);
}

void TestResults::burnedLoadRow()
{
    relayCircuit(*m_project, false);
    for (const char *id : { "d1", "d2", "l1", "l2", "l4", "l5" })
        QVERIFY(m_simulation->setOn(QString::fromLatin1(id), true));
    QVERIFY(m_simulation->startSurge());
    QVERIFY(m_simulation->isBurned(u"l4"));
    QCOMPARE(row(rows(), u"l4"_s).state, ResultRow::State::BurnedOut);
}

void TestResults::socketRow()
{
    relayCircuit(*m_project, false);
    for (const char *id : { "d1", "d2", "l1", "l2", "l4", "l5" })
        QVERIFY(m_simulation->setOn(QString::fromLatin1(id), true));

    const ResultRow socket = row(rows(), u"l3"_s);
    QCOMPARE(socket.current, m_simulation->loadCurrent(u"l4") + m_simulation->loadCurrent(u"l5"));
    QVERIFY(socket.current > 1);
    QCOMPARE(socket.voltage, std::optional(m_simulation->voltageBetween(u"l3:L"_s, u"l3:N"_s)));
    QCOMPARE(socket.voltage.value_or(-1), m_simulation->loadVoltage(u"l4"));
    QCOMPARE(socket.state, ResultRow::State::None);
}

void TestResults::threePhaseSupplyRows()
{
    addHousePanel(*m_project, false);
    shortenWires(*m_project);
    for (const QString &id : housePanelOn())
        QVERIFY2(m_simulation->setOn(id, true), qPrintable(id));

    const QStringList ids{ u"supply:L1"_s, u"supply:L2"_s, u"supply:L3"_s, u"supply:N"_s };
    const QList<double> currents{ 8.70, 0.52, 17.39, 14.6 };
    QList<ResultRow> list = rows();
    for (qsizetype i = 0; i < ids.size(); ++i) {
        QCOMPARE(list[i].group, ResultRow::Group::Supply);
        QCOMPARE(list[i].id, ids[i]);
        QVERIFY(within(list[i].current, currents[i]));
    }
    QCOMPARE(list[4].group, ResultRow::Group::Device);
    for (const ResultRow &phase : list.first(3)) {
        QCOMPARE(phase.limit, 32.0);
        QVERIFY(within(phase.voltage.value_or(-1), 230));
        QCOMPARE(phase.state, ResultRow::State::On);
        QCOMPARE(phase.cause, TripCause::None);
    }
    QCOMPARE(list[3].limit, 0.0);
    QVERIFY(!list[3].voltage.has_value());
    QCOMPARE(list[3].state, ResultRow::State::None);

    QVERIFY(m_simulation->startSurge());
    list = rows();
    for (const ResultRow &phase : list.first(3))
        QCOMPARE(phase.state, ResultRow::State::Surge);
    QCOMPARE(list[3].state, ResultRow::State::None);

    addWire(*m_project, u"supply:L2"_s, u"supply:N"_s, 0.3, 2.5);
    list = rows();
    for (const ResultRow &phase : list.first(3)) {
        QCOMPARE(phase.state, ResultRow::State::Tripped);
        QCOMPARE(phase.cause, TripCause::ShortCircuit);
        QVERIFY(phase.current < 0.001);
    }
    QCOMPARE(list[3].state, ResultRow::State::None);
    QCOMPARE(list[3].cause, TripCause::None);
}

QTEST_APPLESS_MAIN(TestResults)
#include "tst_results.moc"
