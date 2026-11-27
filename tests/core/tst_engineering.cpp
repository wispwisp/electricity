// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/nodalsolver.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QSignalSpy>
#include <QtTest>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

// The model worked out by hand (ADR 0007, 0008, 0030), with its constants written out.
constexpr double Contact = 0.001;   // Ω, a closed contact, also the supply N and PE ties
constexpr double FaultOhms = 0.001; // Ω, a short circuit or an earth fault
constexpr double PersonOhms = 1000; // Ω, leakage from L to earth

double wireResistance(double length, double section)
{
    return 0.0175 * length / section;
}

// The current through these resistances in series with the supply impedance.
double seriesCurrent(double resistance)
{
    return 230 / (0.4 + resistance);
}

// The base circuit from supply L to the N tie, without its load: two 1 m feeder wires, the two
// load wires, d1's contact and the N tie.
double baseResistance(double length = 15)
{
    return 2 * wireResistance(1, 2.5) + 2 * wireResistance(length, 1.5) + 2 * Contact;
}

constexpr double BreakerTau = 73; // s, breakers, RCBOs, RCDs and the stairwell breaker
constexpr double WireTau = 120;   // s

// A load is a fixed resistance U²/P.
double loadResistance(int power)
{
    return 230.0 * 230.0 / power;
}

// The current of addCooktopCircuit's circuit: its two feeder wires, its two load wires, d1's
// contact, the N tie and the cooktop, in series.
double cooktopCurrent(int power, double length = 15, double section = 1.5, double feeder = 2.5)
{
    return seriesCurrent(2 * wireResistance(1, feeder) + 2 * wireResistance(length, section)
                         + 2 * Contact + loadResistance(power));
}

// The seconds a steady current takes to bring heat (A²) from h0 to the limit:
// H = I² + (H0 − I²)·e^(−t/τ) solved for t.
double secondsToHeat(double tau, double current, double limit, double h0 = 0)
{
    return tau * std::log((current * current - h0) / (current * current - limit));
}

} // namespace

class TestEngineering : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();
    void deviceValuesValidated();
    void effectiveDeviceValues();
    void deviceTimeConstantSetsTripTime();
    void relaySettingsApplyWithoutRestartingDelay();
    void wireValuesValidated();
    void effectiveWireValues();
    void aluminiumWiresResistMore();
    void ownRatingAndTimeConstantHeatTheWire();
    void powerFactorValidated();
    void powerFactorDrawsMoreCurrent();
    void faultResistanceLimitsTheShort();
    void leakageResistanceSetsTheResidual();
    void faultResistanceFollowsTheFault();
    void supplySettingsValidated();
    void replaceTakesSupplySettings();
    void voltageAndImpedanceSetTheCurrent();
    void upstreamBreakerSetsTheStairwellTrip();
    void lampFollowsSupplyVoltage();
    void surgeReturnsToSetVoltage();
    void relayLimitsAgainstSupplyVoltage();

private:
    // ratedCurrent 0 keeps the preset's
    QString addDevice(const char *presetId, int row, int module, int ratedCurrent = 0);
    // power 0 keeps the type's default
    QString addLoad(const char *type, QPointF position, int power = 0);
    QString addWire(const QString &from, const QString &to, double length, double section);
    // d1, a 1P C10 at (0, 0), feeding the load l1 at (0, 270): supply:L → d1:1 (1 m, 2.5 mm²),
    // d1:2 → l1:L and l1:N → nbar:1 (the load wires, 1.5 mm²), nbar:2 → supply:N (1 m, 2.5 mm²).
    void addBaseCircuit(const char *loadType = "ceiling-lamp", double length = 15);
    // d1, an RCD, RCBO or voltage relay at (0, 0), feeding the lamp l1 at (0, 270): supply:L →
    // d1:1 and supply:N → d1:N1 (1 m, 2.5 mm²), d1:2 → l1:L and l1:N → d1:N2 (15 m, 1.5 mm²);
    // with pe, l1:PE → pebar:1 (15 m, 1.5 mm²) and pebar:2 → supply:PE (1 m, 2.5 mm²).
    void addRcdCircuit(const char *presetId = "rcd-2p-40-30", bool pe = true);
    // d1, a 1P C breaker of this In at (0, 0), feeding a cooktop l1 of this power at (0, 270):
    // w1 supply:L → d1:1 and w4 nbar:2 → supply:N (1 m, feeder mm²), the load wires w2 d1:2 → l1:L
    // and w3 l1:N → nbar:1 (length m, section mm²). Everything stays off.
    void addCooktopCircuit(int ratedCurrent, int power, double length = 15, double section = 1.5,
                           double feeder = 2.5);
    [[nodiscard]] bool near(double actual, double expected) const;
    // A thermal trip time worked out by hand: with the solved current off by up to near()'s
    // Gmin bound, it lies between the times for the bound's two ends, besides 1e-6 s of rounding.
    [[nodiscard]] bool nearTripTime(double actual, double current, double limit, double h0 = 0,
                                    double tau = BreakerTau) const;
    [[nodiscard]] static QList<SimulationEvent> events(const QSignalSpy &spy);
    // only those of this object
    [[nodiscard]] static QList<SimulationEvent> events(const QSignalSpy &spy, QStringView id);

    std::unique_ptr<Project> m_project;
    std::unique_ptr<Simulation> m_simulation;
};

QString TestEngineering::addDevice(const char *presetId, int row, int module, int ratedCurrent)
{
    for (const Preset &p : embeddedCatalog().presets) {
        if (p.id == QLatin1StringView(presetId)) {
            PlacedDevice device = deviceFromPreset(p, row, module);
            if (ratedCurrent > 0)
                device.parameters[u"ratedCurrent"_s] = ratedCurrent;
            const QString id = m_project->addDevice(device);
            if (id.isEmpty())
                qFatal("device refused: %s at %d, %d", presetId, row, module);
            return id;
        }
    }
    qFatal("unknown preset %s", presetId);
}

QString TestEngineering::addLoad(const char *type, QPointF position, int power)
{
    const LoadType *t = embeddedCatalog().loadType(QString::fromLatin1(type));
    if (!t)
        qFatal("unknown load type %s", type);
    PlacedLoad load = loadFromType(*t, position);
    if (power > 0)
        load.power = power;
    const QString id = m_project->addLoad(load);
    if (id.isEmpty())
        qFatal("load refused: %s at %g, %g", type, position.x(), position.y());
    return id;
}

QString TestEngineering::addWire(const QString &from, const QString &to, double length,
                                 double section)
{
    const QString id = m_project->addWire(
            Wire{ {}, from, to, section, m_project->conductorFor(from, to), length });
    if (id.isEmpty())
        qFatal("wire refused: %s -> %s", qPrintable(from), qPrintable(to));
    return id;
}

void TestEngineering::addBaseCircuit(const char *loadType, double length)
{
    addDevice("breaker-1p-c10", 0, 0);
    addLoad(loadType, QPointF(0, 270));
    addWire(u"supply:L"_s, u"d1:1"_s, 1, 2.5);
    addWire(u"d1:2"_s, u"l1:L"_s, length, 1.5);
    addWire(u"l1:N"_s, u"nbar:1"_s, length, 1.5);
    addWire(u"nbar:2"_s, u"supply:N"_s, 1, 2.5);
}

void TestEngineering::addRcdCircuit(const char *presetId, bool pe)
{
    addDevice(presetId, 0, 0);
    addLoad("ceiling-lamp", QPointF(0, 270));
    addWire(u"supply:L"_s, u"d1:1"_s, 1, 2.5);
    addWire(u"supply:N"_s, u"d1:N1"_s, 1, 2.5);
    addWire(u"d1:2"_s, u"l1:L"_s, 15, 1.5);
    addWire(u"l1:N"_s, u"d1:N2"_s, 15, 1.5);
    if (pe) {
        addWire(u"l1:PE"_s, u"pebar:1"_s, 15, 1.5);
        addWire(u"pebar:2"_s, u"supply:PE"_s, 1, 2.5);
    }
}

void TestEngineering::addCooktopCircuit(int ratedCurrent, int power, double length, double section,
                                        double feeder)
{
    addDevice("breaker-1p-c10", 0, 0, ratedCurrent);
    addLoad("cooktop", QPointF(0, 270), power);
    addWire(u"supply:L"_s, u"d1:1"_s, 1, feeder);
    addWire(u"d1:2"_s, u"l1:L"_s, length, section);
    addWire(u"l1:N"_s, u"nbar:1"_s, length, section);
    addWire(u"nbar:2"_s, u"supply:N"_s, 1, feeder);
}

// Gmin draws at most Gmin · 230 V from each terminal, so a solved current can be off the hand
// worked series value by up to that much per terminal, besides rounding.
bool TestEngineering::near(double actual, double expected) const
{
    const double leakage = static_cast<double>(m_project->terminalIds().size()) * Gmin * 230;
    if (std::abs(actual - expected) <= 1e-9 * std::abs(expected) + leakage)
        return true;
    qWarning("%.12g, expected %.12g", actual, expected);
    return false;
}

bool TestEngineering::nearTripTime(double actual, double current, double limit, double h0,
                                   double tau) const
{
    const double leakage = static_cast<double>(m_project->terminalIds().size()) * Gmin * 230;
    const double earliest = secondsToHeat(tau, current + leakage, limit, h0);
    const double latest = secondsToHeat(tau, current - leakage, limit, h0);
    if (actual >= earliest - 1e-6 && actual <= latest + 1e-6)
        return true;
    qWarning("%.12g s, expected %.12g to %.12g s", actual, earliest, latest);
    return false;
}

QList<SimulationEvent> TestEngineering::events(const QSignalSpy &spy)
{
    QList<SimulationEvent> list;
    for (const QList<QVariant> &arguments : spy)
        list << arguments.at(0).value<SimulationEvent>();
    return list;
}

QList<SimulationEvent> TestEngineering::events(const QSignalSpy &spy, QStringView id)
{
    QList<SimulationEvent> list = events(spy);
    list.removeIf([id](const SimulationEvent &event) { return event.id != id; });
    return list;
}

void TestEngineering::init()
{
    m_project = std::make_unique<Project>(embeddedCatalog());
    m_simulation = std::make_unique<Simulation>(*m_project);
}

void TestEngineering::cleanup()
{
    m_simulation.reset();
    m_project.reset();
}

void TestEngineering::deviceValuesValidated()
{
    const auto placement = [&](const char *presetId, auto set) {
        PlacedDevice device;
        for (const Preset &p : embeddedCatalog().presets) {
            if (p.id == QLatin1StringView(presetId))
                device = deviceFromPreset(p, 0, 0);
        }
        set(device);
        return m_project->placement(device);
    };
    const char *c16 = "breaker-1p-c16";
    const char *relay = "voltage-relay-63";

    QCOMPARE(placement(c16, [](PlacedDevice &d) { d.timeConstant = 0.5; }), Placement::Invalid);
    QCOMPARE(placement(c16, [](PlacedDevice &d) { d.timeConstant = 30; }), Placement::Fits);
    QCOMPARE(placement(relay, [](PlacedDevice &d) { d.timeConstant = 30; }), Placement::Fits);
    QCOMPARE(placement(relay, [](PlacedDevice &d) { d.relayUpper = 260; }), Placement::Fits);
    QCOMPARE(placement(relay, [](PlacedDevice &d) { d.relayUpper = 300; }), Placement::Invalid);
    QCOMPARE(placement(c16, [](PlacedDevice &d) { d.relayUpper = 260; }), Placement::Invalid);
    QCOMPARE(placement(relay, [](PlacedDevice &d) { d.relayLower = 119; }), Placement::Invalid);
    QCOMPARE(placement(relay, [](PlacedDevice &d) { d.relayReconnectDelay = 601; }),
             Placement::Invalid);
    QCOMPARE(placement(c16, [](PlacedDevice &d) { d.timeConstant = qQNaN(); }), Placement::Invalid);
}

void TestEngineering::effectiveDeviceValues()
{
    QCOMPARE(m_project->largestBreakerTimeConstant(), 0.0);

    const QString breaker = addDevice("breaker-1p-c16", 0, 0);
    const QString relay = addDevice("voltage-relay-63", 0, 2);
    PlacedDevice b = *m_project->device(breaker);
    PlacedDevice r = *m_project->device(relay);
    QCOMPARE(m_project->timeConstant(b), 73.0);
    b.timeConstant = 30;
    QCOMPARE(m_project->timeConstant(b), 30.0);
    QVERIFY(!m_project->relaySpec(b));

    r.relayUpper = 260;
    r.relayLower = 150;
    r.relayReconnectDelay = 30;
    const VoltageRelaySpec expected{ .upper = 260,
                                     .lower = 150,
                                     .upperRecover = 255,
                                     .lowerRecover = 153,
                                     .lowDelay = 0.5,
                                     .powerUpDelay = 5,
                                     .reconnectDelay = 30,
                                     .noPower = 50 };
    QCOMPARE(m_project->relaySpec(r), std::optional(expected));

    // the relay's own τ doesn't count, it trips on voltage, not on heat
    r.timeConstant = 200;
    QVERIFY(m_project->updateDevice(r));
    QCOMPARE(m_project->largestBreakerTimeConstant(), 73.0);
    b.timeConstant = 90;
    QVERIFY(m_project->updateDevice(b));
    QCOMPARE(m_project->largestBreakerTimeConstant(), 90.0);
}

void TestEngineering::deviceTimeConstantSetsTripTime()
{
    addCooktopCircuit(16, 7000);
    PlacedDevice breaker = *m_project->device(u"d1");
    breaker.timeConstant = 30;
    QVERIFY(m_project->updateDevice(breaker));
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);
    const double current = cooktopCurrent(7000); // about 30 A, over 1.3 · In, under the 80 A band
    QVERIFY(near(m_simulation->deviceCurrent(u"d1"), current));
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);
    m_simulation->step(1000);

    const QList<SimulationEvent> list = events(occurred, u"d1");
    QCOMPARE(list.size(), 1);
    QCOMPARE(list[0].cause, TripCause::Overload);
    QVERIFY(nearTripTime(list[0].time, current, std::pow(1.3 * 16, 2), 0, 30));
}

void TestEngineering::relaySettingsApplyWithoutRestartingDelay()
{
    addRcdCircuit("voltage-relay-63", false);
    QVERIFY(m_simulation->setOn(u"l1"_s, true));
    QVERIFY(m_simulation->startSurge());
    m_simulation->step(10); // the surge ends, the relay waits 15 s to close again
    QVERIFY(m_simulation->relayWaits(u"d1"));
    m_simulation->step(5);
    QVERIFY(m_simulation->relayWaits(u"d1"));

    PlacedDevice relay = *m_project->device(u"d1");
    relay.relayReconnectDelay = 60;
    QVERIFY(m_project->updateDevice(relay));
    m_simulation->step(9);
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::CutOff);
    m_simulation->step(1.5);
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::Closed);
}

void TestEngineering::wireValuesValidated()
{
    addCooktopCircuit(32, 3000);
    const auto check = [&](auto set) {
        Wire w = *m_project->wire(u"w2");
        set(w);
        return m_project->wireCheck(w);
    };
    QCOMPARE(check([](Wire &w) { w.material = Material::Aluminium; }),
             WireCheck::NoAluminiumRating);
    QCOMPARE(check([](Wire &w) {
                 w.material = Material::Aluminium;
                 w.section = 2.5;
             }),
             WireCheck::Ok);
    QCOMPARE(check([](Wire &w) { w.ampacity = 0.5; }), WireCheck::InvalidOverride);
    QCOMPARE(check([](Wire &w) { w.ampacity = 201; }), WireCheck::InvalidOverride);
    QCOMPARE(check([](Wire &w) { w.timeConstant = 9; }), WireCheck::InvalidOverride);
    QCOMPARE(check([](Wire &w) { w.ampacity = qQNaN(); }), WireCheck::InvalidOverride);

    Wire bad = *m_project->wire(u"w2");
    bad.ampacity = 201;
    QVERIFY(!m_project->updateWire(bad));
    bad.ampacity = {};
    bad.material = Material::Aluminium;
    QVERIFY(!m_project->updateWire(bad));
    bad.id = {};
    bad.from = u"d1:1"_s;
    QVERIFY(m_project->addWire(bad).isEmpty());
    bad.material = Material::Copper;
    bad.timeConstant = 9;
    QVERIFY(m_project->addWire(bad).isEmpty());
}

void TestEngineering::effectiveWireValues()
{
    Wire w{ {}, u"supply:L"_s, u"d1:1"_s, 2.5, Conductor::L, 1 };
    QCOMPARE(m_project->ampacity(w), 27.0);
    QCOMPARE(m_project->timeConstant(w), 120.0);
    w.material = Material::Aluminium;
    QCOMPARE(m_project->ampacity(w), 20.0);
    w.ampacity = 24;
    QCOMPARE(m_project->ampacity(w), 24.0);
    w.timeConstant = 60;
    QCOMPARE(m_project->timeConstant(w), 60.0);
}

void TestEngineering::aluminiumWiresResistMore()
{
    addCooktopCircuit(32, 7000, 15, 2.5);
    for (const QString &id : { u"w2"_s, u"w3"_s }) {
        Wire w = *m_project->wire(id);
        w.material = Material::Aluminium;
        QVERIFY(m_project->updateWire(w));
    }
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);
    QVERIFY(near(m_simulation->loadCurrent(u"l1"),
                 seriesCurrent(2 * wireResistance(1, 2.5) + 2 * 0.028 * 15 / 2.5 + 2 * Contact
                               + loadResistance(7000))));
}

void TestEngineering::ownRatingAndTimeConstantHeatTheWire()
{
    addCooktopCircuit(32, 3000, 15, 1.5);
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);
    const double current = cooktopCurrent(3000);
    m_simulation->step(1000);
    QCOMPARE(m_simulation->wireHeat(u"w2"), WireHeat::Normal);

    Wire w = *m_project->wire(u"w2");
    w.ampacity = 10;
    QVERIFY(m_project->updateWire(w));
    m_simulation->step(1000);
    QCOMPARE(m_simulation->wireHeat(u"w2"), WireHeat::Overloaded);

    // a fresh run: the heat starts from zero
    m_simulation = std::make_unique<Simulation>(*m_project);
    w.ampacity = 8;
    w.timeConstant = 20;
    QVERIFY(m_project->updateWire(w));
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);
    const double seconds = secondsToHeat(20, current, std::pow(1.45 * 8, 2));
    m_simulation->step(seconds - 1);
    QVERIFY(m_simulation->wireHeat(u"w2") != WireHeat::Overheating);
    m_simulation->step(2);
    QCOMPARE(m_simulation->wireHeat(u"w2"), WireHeat::Overheating);
}

void TestEngineering::powerFactorValidated()
{
    PlacedLoad load = loadFromType(*embeddedCatalog().loadType(u"cooktop"_s), QPointF(0, 270));
    for (const auto &[factor, expected] :
         { std::pair{ 0.49, LoadPlacement::Invalid }, std::pair{ 0.5, LoadPlacement::Fits },
           std::pair{ 1.01, LoadPlacement::Invalid },
           std::pair{ std::nan(""), LoadPlacement::Invalid } }) {
        load.powerFactor = factor;
        QCOMPARE(m_project->loadPlacement(load), expected);
    }
}

void TestEngineering::powerFactorDrawsMoreCurrent()
{
    addCooktopCircuit(32, 3000, 15, 2.5);
    PlacedLoad load = *m_project->load(u"l1");
    load.powerFactor = 0.8;
    QVERIFY(m_project->updateLoad(load));
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setOn(u"l1"_s, true);
    const double series = 2 * wireResistance(1, 2.5) + 2 * wireResistance(15, 2.5) + 2 * Contact;
    const Complex y = 3000 / (230.0 * 230.0) * Complex(1, -0.75);
    const double current = std::abs(230.0 / (0.4 + series + 1.0 / y));
    QVERIFY(near(m_simulation->loadCurrent(u"l1"), current));
    QVERIFY(near(m_simulation->deviceCurrent(u"d1"), current));
}

void TestEngineering::faultResistanceLimitsTheShort()
{
    addBaseCircuit();
    m_simulation->setOn(u"d1"_s, true);
    m_simulation->setFault(u"l1"_s, Fault::ShortCircuit);
    QVERIFY(!m_simulation->isOn(u"d1"));
    QCOMPARE(m_simulation->tripCause(u"d1"), TripCause::ShortCircuit);

    m_simulation->setOn(u"d1"_s, false);
    QVERIFY(m_simulation->setFaultResistance(u"l1"_s, 5));
    m_simulation->setOn(u"d1"_s, true);
    QVERIFY(m_simulation->isOn(u"d1"));
    QVERIFY(near(m_simulation->deviceCurrent(u"d1"), 230 / (0.4 + baseResistance() + 5)));
}

void TestEngineering::leakageResistanceSetsTheResidual()
{
    addRcdCircuit();
    m_simulation->setFault(u"l1"_s, Fault::Leakage);
    QVERIFY(m_simulation->setFaultResistance(u"l1"_s, 23000));
    m_simulation->setOn(u"d1"_s, true);
    QVERIFY(m_simulation->isOn(u"d1"));

    m_simulation->setOn(u"d1"_s, false);
    m_simulation->reset({});
    m_simulation->setFault(u"l1"_s, Fault::Leakage);
    m_simulation->setOn(u"d1"_s, true);
    QVERIFY(!m_simulation->isOn(u"d1"));
    QCOMPARE(m_simulation->tripCause(u"d1"), TripCause::Leakage);
}

void TestEngineering::faultResistanceFollowsTheFault()
{
    addBaseCircuit();
    QCOMPARE(m_simulation->faultResistance(u"l1"), 0.0);
    QVERIFY(!m_simulation->setFaultResistance(u"l1"_s, 5));
    m_simulation->setFault(u"l1"_s, Fault::ShortCircuit);
    QCOMPARE(m_simulation->faultResistance(u"l1"), 0.001);
    QVERIFY(m_simulation->setFaultResistance(u"l1"_s, 5));
    QCOMPARE(m_simulation->faultResistance(u"l1"), 5.0);
    m_simulation->setFault(u"l1"_s, Fault::Leakage);
    QCOMPARE(m_simulation->faultResistance(u"l1"), 1000.0);
    m_simulation->setFault(u"l1"_s, Fault::None);
    QCOMPARE(m_simulation->faultResistance(u"l1"), 0.0);
    m_simulation->setFault(u"l1"_s, Fault::ShortCircuit);
    QVERIFY(!m_simulation->setFaultResistance(u"l1"_s, 0.0005));
    QVERIFY(!m_simulation->setFaultResistance(u"l1"_s, 100001));
    QVERIFY(m_simulation->setFaultResistance(u"l1"_s, 5));
    m_simulation->reset({});
    QCOMPARE(m_simulation->faultResistance(u"l1"), 0.0);
    m_simulation->setFault(u"l1"_s, Fault::ShortCircuit);
    QCOMPARE(m_simulation->faultResistance(u"l1"), 0.001);
}

void TestEngineering::supplySettingsValidated()
{
    QCOMPARE(m_project->supplySettings(), (SupplySettings{ 230, 0.4, u"C"_s, 50 }));
    QCOMPARE(m_project->defaultSupplySettings(), m_project->supplySettings());
    const auto refused = [&](auto set) {
        SupplySettings s = m_project->supplySettings();
        set(s);
        return !m_project->setSupplySettings(s);
    };
    QVERIFY(refused([](SupplySettings &s) { s.voltage = 99; }));
    QVERIFY(refused([](SupplySettings &s) { s.voltage = 301; }));
    QVERIFY(refused([](SupplySettings &s) { s.impedance = 0.009; }));
    QVERIFY(refused([](SupplySettings &s) { s.impedance = 10.5; }));
    QVERIFY(refused([](SupplySettings &s) { s.upstreamCurve = u"K"_s; }));
    QVERIFY(refused([](SupplySettings &s) { s.upstreamRating = 7; }));
    QVERIFY(refused([](SupplySettings &s) { s.voltage = std::nan(""); }));
    QCOMPARE(m_project->supplySettings(), m_project->defaultSupplySettings());

    QSignalSpy changed(m_project.get(), &Project::changed);
    const SupplySettings other{ 200, 2, u"B"_s, 25 };
    QVERIFY(m_project->setSupplySettings(other));
    QCOMPARE(m_project->supplySettings(), other);
    QCOMPARE(changed.size(), 1);
    QVERIFY(m_project->setSupplySettings(other));
    QCOMPARE(changed.size(), 1);
}

void TestEngineering::replaceTakesSupplySettings()
{
    Project source(embeddedCatalog());
    const SupplySettings other{ 200, 2, u"B"_s, 25 };
    QVERIFY(source.setSupplySettings(other));
    m_project->replace(source);
    QCOMPARE(m_project->supplySettings(), other);
    m_project->replace(Project(embeddedCatalog()));
    QCOMPARE(m_project->supplySettings(), m_project->defaultSupplySettings());
}

void TestEngineering::voltageAndImpedanceSetTheCurrent()
{
    QVERIFY(m_project->setSupplySettings({ 230, 2, u"D"_s, 63 }));
    const QString bare = addWire(u"supply:L"_s, u"supply:N"_s, 0.3, 2.5);
    QCOMPARE(m_simulation->tripCause(SupplyBreakerId), TripCause::None);
    QVERIFY(near(m_simulation->wireCurrent(bare), 230 / (2 + wireResistance(0.3, 2.5) + Contact)));
}

void TestEngineering::upstreamBreakerSetsTheStairwellTrip()
{
    addWire(u"supply:L"_s, u"supply:N"_s, 0.3, 2.5);
    QCOMPARE(m_simulation->tripCause(SupplyBreakerId), TripCause::ShortCircuit);

    init();
    QVERIFY(m_project->setSupplySettings({ 230, 0.4, u"D"_s, 63 }));
    addWire(u"supply:L"_s, u"supply:N"_s, 0.3, 2.5);
    QCOMPARE(m_simulation->tripCause(SupplyBreakerId), TripCause::None);
}

void TestEngineering::lampFollowsSupplyVoltage()
{
    addBaseCircuit();
    QVERIFY(m_simulation->setOn(u"d1"_s, true));
    QVERIFY(m_simulation->setOn(u"l1"_s, true));
    const double volts = m_simulation->loadVoltage(u"l1");
    const double current = m_simulation->loadCurrent(u"l1");
    QVERIFY(m_project->setSupplySettings({ 200, 0.4, u"C"_s, 50 }));
    QVERIFY(near(m_simulation->loadVoltage(u"l1"), volts * 200 / 230));
    QVERIFY(near(m_simulation->loadCurrent(u"l1"), current * 200 / 230));
}

void TestEngineering::surgeReturnsToSetVoltage()
{
    QVERIFY(m_project->setSupplySettings({ 210, 0.4, u"C"_s, 50 }));
    QCOMPARE(m_simulation->supplyVoltage(), 210.0);
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);
    QVERIFY(m_simulation->startSurge());
    QCOMPARE(m_simulation->supplyVoltage(), 350.0);
    m_simulation->step(10);
    QCOMPARE(m_simulation->supplyVoltage(), 210.0);
    const QList<SimulationEvent> list = events(occurred);
    QCOMPARE(list.last().kind, SimulationEvent::Kind::Cleared);
    QCOMPARE(list.last().ends, SimulationEvent::Kind::Surge);
    QCOMPARE(list.last().voltage, 210.0);
}

void TestEngineering::relayLimitsAgainstSupplyVoltage()
{
    // a relay powers up outside its limits cut off at once; the closed relay is what a change
    // of voltage is measured against
    const auto closedRelay = [&](std::optional<double> upper, std::optional<double> lower) {
        init();
        addRcdCircuit("voltage-relay-63", false);
        PlacedDevice relay = *m_project->device(u"d1");
        relay.relayUpper = upper;
        relay.relayLower = lower;
        QVERIFY(m_project->updateDevice(relay));
        QVERIFY(m_simulation->setOn(u"l1"_s, true));
        m_simulation->step(5);
        QCOMPARE(m_simulation->relayState(u"d1"), RelayState::Closed);
    };

    closedRelay({}, {});
    QVERIFY(m_project->setSupplySettings({ 255, 0.4, u"C"_s, 50 }));
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::CutOff);
    closedRelay(260, {});
    QVERIFY(m_project->setSupplySettings({ 255, 0.4, u"C"_s, 50 }));
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::Closed);

    closedRelay({}, {});
    QVERIFY(m_project->setSupplySettings({ 160, 0.4, u"C"_s, 50 }));
    m_simulation->step(0.4);
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::Closed);
    m_simulation->step(0.2);
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::CutOff);
    closedRelay({}, 150);
    QVERIFY(m_project->setSupplySettings({ 160, 0.4, u"C"_s, 50 }));
    m_simulation->step(5);
    QCOMPARE(m_simulation->relayState(u"d1"), RelayState::Closed);
}

QTEST_APPLESS_MAIN(TestEngineering)
#include "tst_engineering.moc"
