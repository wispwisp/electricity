// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/nodalsolver.h"
#include "core/voltagerelay.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <optional>

class Project;
enum class Conductor : std::uint8_t;
struct ContactSpec;
struct PlacedDevice;
struct ProtectionSpec;

inline constexpr double SupplyVoltage = 230; // V, nominal: loads' power and the energized check
inline constexpr double ContactResistance = 0.001;  // Ω, a closed contact and the supply N/PE ties
inline constexpr double CopperResistivity = 0.0175; // Ω·mm²/m
inline constexpr double AluminiumResistivity = 0.028; // Ω·mm²/m
inline constexpr double FaultResistance = 0.001;  // Ω, short circuit L–N and earth fault L–PE
inline constexpr double LeakageResistance = 1000; // Ω, L to earth: about a person (ADR 0007)
inline constexpr double MinFaultResistance = 0.001, MaxFaultResistance = 100000; // Ω
inline constexpr double TouchVoltageLimit = 50;   // V (ПУЭ 1.7.53)
inline constexpr double OverheatingFactor = 1.45; // × Iz (ADR 0008)
// Ω, a voltage relay's own draw, about 2 W at 230 V
inline constexpr double RelayInputResistance = 26450;
inline constexpr double SurgeVoltage = 350; // V, the supply's source during a surge
inline constexpr double SurgeDuration = 10; // simulated s
inline constexpr double BurnVoltage = 300;  // V across an appliance that burns
inline constexpr int MaxTripRounds = 32;
inline constexpr QStringView SupplyBreakerId = u"supply"; // the stairwell breaker

enum class Fault : std::uint8_t { None, ShortCircuit, Leakage, EarthFault };
enum class TripCause : std::uint8_t { None, Overload, ShortCircuit, Leakage, Test };
enum class WireHeat : std::uint8_t { Normal, Overloaded, Overheating };

struct SimulationEvent
{
    enum class Kind : std::uint8_t {
        Tripped,
        Overloaded,
        Overheating,
        Dangerous,
        Cleared,
        CutOff, // a voltage relay opened on a bad voltage
        Surge,
        BurnedOut,
        LiveCases, // a PEN break puts a dangerous voltage on metal cases, through their PE
        // log-only, emitted by logged() alone
        SwitchedOn, // a device or load the user switched on (not a reset)
        SwitchedOff,
        FaultChanged,       // fault: the new one, None removes it
        FaultResistanceSet, // resistance
        RelayClosed,        // a voltage relay closing after its power-up delay; voltage: its input
        RelayLostPower, // a waiting or closed relay losing power (a cut-off one: Cleared CutOff)
        PenBroken,
        PenRestored
    };
    Kind kind = Kind::Tripped;
    // Cleared: the condition it ends, Tripped, Overloaded (a wire's or an RCD's heat), Dangerous,
    // CutOff, Surge, BurnedOut or LiveCases
    Kind ends = Kind::Tripped;
    QString id;                        // a device, SupplyBreakerId, a wire or a load
    TripCause cause = TripCause::None; // Tripped
    double current = 0; // A: at the trip (residual for Leakage), in the wire or RCD, or through
                        // the person (Dangerous leakage)
    // V: touch voltage (Dangerous); the relay's input (CutOff; Cleared CutOff: as it closes again,
    // 0 if it lost power); the supply's (Surge, Cleared Surge); across the load (BurnedOut);
    // from a case to earth, the highest at the wired loads' PE (LiveCases)
    double voltage = 0;
    double limit = 0; // A: In, IΔn or the wire's ampacity; V: the relay limit crossed (CutOff)
    double time = 0;  // s, elapsed() when it happened
    Fault fault = Fault::None; // FaultChanged
    double resistance = 0;     // Ω, FaultResistanceSet
};

// The live circuit of a project: on/off settings, trips, faults, heat, voltage relays and burned
// loads by object id, the surge, the PEN and the latest solve (ADR 0008, 0029, 0030, 0032). Solves
// at once, after every Project::changed() and after every setting that changes; instant trips,
// relays opening and loads burning happen inside the solve. Heat, thermal trips, relay delays and
// the surge's end move only with step().
class Simulation : public QObject
{
    Q_OBJECT
public:
    explicit Simulation(const Project &project, QObject *parent = nullptr);
    // a device's handle is up, or a load is switched on; false if never switched on or tripped,
    // and for a voltage relay, which has no handle
    [[nodiscard]] bool isOn(QStringView id) const;
    // the devices and non-socket loads that are on, in devices() then loads() order; never a relay
    [[nodiscard]] QStringList switchedOn() const;
    // forgets all live state and time, then stores exactly these ids as on, unchecked. Doesn't
    // solve: call it right before Project::replace(), whose changed() does.
    void reset(const QStringList &on);
    // a device other than a voltage relay or a non-socket load of the project; false (nothing
    // stored) otherwise. Setting the value it already has stores it and doesn't solve, unless the
    // device is tripped: that clears the trip and solves.
    bool setOn(const QString &id, bool on);
    [[nodiscard]] double wireCurrent(QStringView wireId) const;     // A; 0 if unknown
    [[nodiscard]] double deviceCurrent(QStringView deviceId) const; // A, largest contact or link
    [[nodiscard]] double loadCurrent(QStringView loadId) const;     // A, its largest line's
    // V across the terminals it draws from, the largest of a three-phase load's; 0 if it draws from
    // none
    [[nodiscard]] double loadVoltage(QStringView loadId) const;
    // it is on with more than half its voltage, a star on any phase; a delta (a motor) needs more
    // than 70 % between every two phases
    [[nodiscard]] bool isEnergized(QStringView loadId) const;
    // the cause while tripped, else None; a device id or SupplyBreakerId
    [[nodiscard]] TripCause tripCause(QStringView id) const;
    // clears the stairwell breaker's trip and solves (it may trip again); false if not tripped
    bool resetSupplyBreaker();
    // any load of the project; false (nothing stored) otherwise; the value it already has doesn't
    // solve
    bool setFault(const QString &loadId, Fault fault);
    [[nodiscard]] Fault fault(QStringView loadId) const; // None if never set
    // Ω: the stored value, else the fault's default; 0 without a fault
    [[nodiscard]] double faultResistance(QStringView loadId) const;
    // only on a load with a fault, with ohms in [MinFaultResistance, MaxFaultResistance]; false
    // (nothing stored) otherwise. Solves unless the value is unchanged. A different fault and
    // reset() forget it.
    bool setFaultResistance(const QString &loadId, double ohms);
    // trips an RCD or RCBO that is on and has power (cause Test); false otherwise
    bool pressTest(const QString &deviceId);
    [[nodiscard]] double touchVoltage(QStringView loadId) const; // V; 0 unless its fault acts
    [[nodiscard]] bool isDangerous(QStringView loadId) const;    // touchVoltage > TouchVoltageLimit
    [[nodiscard]] double elapsed() const;                        // simulated s
    // advances simulated time by seconds (> 0): heat and cooling, each thermal trip and the end of
    // each relay delay and of the surge at its exact moment
    void step(double seconds);
    [[nodiscard]] WireHeat wireHeat(QStringView wireId) const; // as of the latest step
    // 0..1: a breaker's or RCBO's heat on its way from In² to its trip point; an RCD's 1 while
    // overloaded; 0 for anything else
    [[nodiscard]] double heatLevel(QStringView deviceId) const;
    [[nodiscard]] bool isOverloaded(QStringView deviceId) const; // an RCD above In²
    // NoPower unless it's a voltage relay of the project
    [[nodiscard]] RelayState relayState(QStringView deviceId) const;
    // Waiting, or cut off with its back-on delay running; false unless it's a voltage relay of the
    // project
    [[nodiscard]] bool relayWaits(QStringView deviceId) const;
    // V from its L in (the top of its first contact) to its N in (the top of its first link), at
    // the latest solve; 0 unless it's a voltage relay of the project
    [[nodiscard]] double relayVoltage(QStringView deviceId) const;
    bool startSurge(); // false (nothing changes) during a surge
    [[nodiscard]] bool isSurging() const;
    // Breaks or restores the PEN upstream of the N–PE split, then solves; false (nothing changes)
    // in a single-phase project and if it already is so. reset() restores it.
    bool setPenBroken(bool broken);
    [[nodiscard]] bool isPenBroken() const;
    [[nodiscard]] double supplyVoltage() const; // SurgeVoltage during a surge, else the set one
    // it draws nothing until replaced, though loadVoltage still reads and its fault still acts
    [[nodiscard]] bool isBurned(QStringView loadId) const;
    bool replace(const QString &loadId); // repairs a burned load and solves; false if not burned
    // A, |E − V(supply L)| / Zs, the largest phase's; 0 if tripped
    [[nodiscard]] double supplyBreakerCurrent() const;
    // A, |the phasor sum of its wires' currents| at the supply's L, L1, L2, L3 or N; 0 if it has no
    // such terminal
    [[nodiscard]] double supplyCurrent(Conductor terminal) const;
    // V, |V(supply phase) − V(supply N)|; a phase the supply doesn't have reads 0 V
    [[nodiscard]] double supplyPhaseVoltage(Conductor phase) const;
    // V, |V(a) − V(b)| at the latest solve; an unknown terminal reads 0 V
    [[nodiscard]] double voltageBetween(const QString &a, const QString &b) const;

signals:
    void solved(); // after every solve
    // after a step that tripped and switched nothing; a step that does emits solved() instead
    void heated();
    // after the solved() or heated() of the solve or step that settled it
    void occurred(const SimulationEvent &event);
    // every event of occurred() and the log-only kinds, in the order they happened; for an event of
    // occurred(), right after it
    void logged(const SimulationEvent &event);

private:
    struct LoadResult
    {
        double current = 0; // A
        double voltage = 0; // V
        bool energized = false;
    };

    void solve();
    // node voltages of the network as it is now
    void solveNetwork();
    // trips what the latest network solve triggers at once; false if nothing
    bool tripInstantly();
    // shows every relay of the project its voltage; true if one opened
    bool seeRelays();
    // burns the loads the latest network solve burns; false if none
    bool burnLoads();
    // a load that is on and not burned, so it has a branch where it draws from terminals
    [[nodiscard]] bool runs(const QString &loadId) const;
    // runs the delays of the project's relays; true if one switched
    bool advanceRelays(double seconds);
    // s until the first delay of the project's relays ends; infinity if none runs
    [[nodiscard]] double earliestRelayDelay() const;
    // runs the surge's time; true if it ended
    bool advanceSurge(double seconds);
    // the event of a relay's change, if it has one; before is its state before the change
    void relayEvent(const QString &id, const VoltageRelaySpec &spec, const VoltageRelay &relay,
                    RelayState before, RelayChange change);
    void trip(const SimulationEvent &event);
    // a Cleared event; false if it wasn't tripped
    bool clearTrip(const QString &id);
    void storeResults();
    // the LiveCases condition of a broken PEN, from the settled voltages
    void judgeLiveCases();
    void emitEvents();
    // the thermal trips due first within seconds, all at one moment, which seconds becomes; their
    // time is left to set
    [[nodiscard]] QList<SimulationEvent> earliestThermalTrips(double &seconds) const;
    // heat of every device, wire and the stairwell breaker over seconds of steady currents, then
    // the wire and RCD states
    void advance(double seconds);
    // the breaker type's, which the stairwell breaker uses; nullptr if the supply has none
    [[nodiscard]] const ProtectionSpec *supplyBreakerProtection() const;
    // the contacts closed now, then the links, which always are
    [[nodiscard]] QList<ContactSpec> closedContacts(const PlacedDevice &device) const;
    [[nodiscard]] Complex voltage(const QString &terminal) const; // of the latest network solve
    // of the closed contacts and links, top to bottom
    [[nodiscard]] QList<Complex> poleCurrents(const PlacedDevice &device) const;

    const Project &m_project;
    // kept after the object is removed, so an undo restores them
    QHash<QString, bool> m_on;
    QHash<QString, TripCause> m_trips; // tripped devices and the stairwell breaker
    QHash<QString, Fault> m_faults;
    QHash<QString, double> m_faultResistances; // Ω, set by the user
    QHash<QString, double> m_heat;             // A², of devices, wires and the stairwell breaker
    QHash<QString, WireHeat> m_wireHeat;
    QSet<QString> m_burned;            // loads
    std::optional<double> m_surgeLeft; // simulated s until the surge ends; none without one
    bool m_penBroken = false;
    std::optional<long> m_liveCases; // V, rounded, as last reported; none while the cases are safe
    QHash<QString, VoltageRelay> m_relays;
    QSet<QString> m_overloaded;  // RCDs
    double m_elapsed = 0;        // simulated s
    QHash<QString, int> m_nodes; // conductor key -> node of the latest network solve
    QList<Complex> m_voltages;   // V, by node
    QHash<QString, double> m_wireCurrents;
    QHash<QString, double> m_deviceCurrents;
    QHash<QString, LoadResult> m_loads;
    QHash<QString, double> m_touchVoltages;
    QMap<QString, Fault> m_dangerous; // loads and their faults, after the latest solve
    QList<SimulationEvent> m_events;  // waiting for the end of the solve
};
