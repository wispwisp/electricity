// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/diagram.h"
#include "core/project.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <cstdint>

// traceDiagram()'s walks: the phases followed through the wiring (Trace rules 1-3 of ADR 0038's
// plan, Merge rules 1 and 2 of ADR 0040).

// nullptr if the catalog lacks it
[[nodiscard]] const DeviceVariant *variantOf(const Project &project, const PlacedDevice &device);

// Trace rule 1: the nets, by union-find over conductor keys. A net is known by its root's index.
class Nets
{
public:
    explicit Nets(const Project &project);

    // -1 for an unknown terminal
    [[nodiscard]] int of(const QString &terminal) const;

private:
    // All holes of a bar are one conductor, as in the simulation.
    static QString conductorKey(const QString &terminal);

    void join(const QString &a, const QString &b);

    QHash<QString, int> m_index;
    QList<int> m_parent;
};

// The project's nets, what their terminals make of them, and its devices by (row, module).
struct Wiring
{
    explicit Wiring(const Project &p);

    // The nets of a wired load's phase terminals.
    [[nodiscard]] QList<int> phaseNets(const PlacedLoad &load) const;

    const Project &project;
    Nets nets;
    QSet<int> anchored;
    QSet<int> neutral; // N-anchored by the supply's N or the N bar
    QSet<int> earthed;
    QSet<int> loadNets; // holding a wired load's phase terminal
    QList<PlacedDevice> devices;
};

// The warnings as found. The nodes and lines they concern are made later, so both are known by
// their device, "" for the supply.
struct Findings
{
    // Each is given once, and PhasesJoined once for two phases; whether it is new.
    bool warn(DiagramWarning::Kind kind, const QStringList &objects,
              const QList<Conductor> &phases = {});

    struct WarnedLine
    {
        int warning; // index
        QString device;
        int net = -1;
    };

    // Its line is the device's, set and marked once the lines are made. With a net it is the line
    // of the loads on that net, as the device that feeds a three-phase load may have no line.
    void warnLine(DiagramWarning::Kind kind, const QStringList &objects, const QString &device,
                  const QList<Conductor> &phases = {}, int net = -1);

    QList<DiagramWarning> warnings;
    QSet<QString> marked; // the devices whose nodes are marked
    QList<WarnedLine> warnedLines;
};

// What the walks share (Merge rule 1), so that a net and a contact belong to one phase.
struct Reached
{
    struct Feed
    {
        Conductor phase;
        QString device; // the device whose output the net is; "" for the supply
    };
    QHash<int, Feed> nets;
    QHash<QString, QSet<qsizetype>> contacts; // device -> indexes of the contacts that feed it
    QStringList devices;                      // the devices fed, as found
};

// Trace rule 3: one phase followed from the supply's net, breadth-first.
class Walk
{
public:
    // The end of a contact the phase comes in by; the catalog lists the top one first.
    enum class End : std::uint8_t { Any, Top, Bottom };
    // What a search takes: devices by that end, from the nets with or without a load's phase
    // terminal (End::Any: from every net)
    struct Step
    {
        End end;
        bool fromLoadNets;
    };

    Walk(const Wiring &wiring, Findings &findings, Reached &reached, Conductor phase);

    // Takes the supply terminal's net; false if it is joined to N, where nothing is traced.
    bool takeSupply();

    void start();

    // Searches the nets at this depth; whether a device was entered.
    bool advance(Step step, int depth);

    // After the walks: a pole of the device that no phase took has its ends in these nets. Warns if
    // it joins a net of this phase to another phase or to N (Merge rule 2).
    void checkFreePole(const QString &deviceId, int net, int other);

    [[nodiscard]] Conductor phase() const { return m_phase; }
    [[nodiscard]] bool hasNetsAt(int depth) const { return m_netsAt.contains(depth); }
    [[nodiscard]] bool feeds(const QString &deviceId) const { return m_parent.contains(deviceId); }
    [[nodiscard]] bool feedsFrom(const QString &deviceId) const; // any device
    [[nodiscard]] bool bypassed(const QString &deviceId) const;
    // The device that feeds the device; "" for the supply.
    [[nodiscard]] QString parentOf(const QString &deviceId) const;
    // The net the device feeds, the supply's for ""; -1 if none.
    [[nodiscard]] int outputOf(const QString &deviceId) const;

private:
    void search(int net, End end);

    void reach(int net, const QString &deviceId);

    // Adds the device under the input's feeder, and its output to the nets to search if the phase
    // goes on from it.
    void feed(const QString &deviceId, int input, int output);

    // This phase and the other, in order.
    [[nodiscard]] QList<Conductor> phasesWith(Conductor other) const;

    // Merge rule 2: the device's output (the supply's terminal for "") is another phase's net.
    void joinPhases(int net, const QString &deviceId);

    // An N-anchored net the device's output (the supply's L for "") is in: joined to N if the net
    // holds the supply's N or the N bar, else the phase is only on a device's N terminal.
    void warnNeutral(int net, const QString &deviceId);

    // The first device, by (row, module), with a terminal of role N in the net; "" if none.
    [[nodiscard]] QString neutralDevice(int net) const;

    // A reached net joined to PE is a short to earth; the phase goes on through it.
    void warnEarth(int net, const QString &deviceId);

    const Wiring &m_wiring;
    Findings &m_findings;
    Reached &m_reached;
    Conductor m_phase;
    int m_start;                     // the supply terminal's net
    int m_depth = 0;                 // of the nets reached by the current search
    QHash<int, QList<int>> m_netsAt; // depth -> the nets reached there that the phase goes on from
    QHash<QString, QString> m_parent;
    QHash<QString, int> m_output;
    QSet<QString> m_bypassed;
};
