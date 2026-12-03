// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <optional>
#include <utility>

class Project;

// A cable of a line (ADR 0028's cable rule), by its make-up.
struct DiagramCable
{
    QList<double> sections;               // mm², one per wire, largest first
    Material material = Material::Copper; // Aluminium if any of its wires is
    friend bool operator==(const DiagramCable &, const DiagramCable &) = default;
};

// The fed loads on one output, or a Spare output (no loads).
struct DiagramLine
{
    QString device;             // the device whose output feeds it; "" for the supply
    bool ownBreaker = false;    // the device feeds no other device
    QStringList loads;          // wired loads, in loads() order
    QStringList appliances;     // plugged into those loads, in loads() order
    QList<DiagramCable> cables; // distinct make-ups
    double length = 0;          // m
    double power = 0;           // W
    double current = 0;         // A; the largest phase's
    bool marked = false;        // a warning concerns it
    QList<Conductor> phases{};  // that feed it; empty if single-phase
    QStringList others{};       // if a symbol feeds it, the symbol's devices after `device`
};

struct DiagramNode
{
    QString device;      // "" for the supply, nodes[0]
    QList<int> children; // node indexes, by (row, module)
    int line = -1;       // index in Diagram::lines of its output's line; -1 if none
    bool marked = false;
    QStringList others{};      // the devices after it in a symbol (Merge rule 4)
    QList<Conductor> phases{}; // that go through it; others and phases are empty if single-phase
};

struct DiagramWarning
{
    enum class Kind : std::uint8_t {
        Bypassed,
        Loop,
        TwoFeeds,
        LineToNeutral,
        Swapped,
        NoFeed,
        NoNeutral,
        NeutralMismatch,
        LineToEarth,
        PhaseOnNeutral,
        PhasesJoined,
        BetweenPhases,
        RelaySkipped,
        MissingPhase,
        CannotMerge
    };
    Kind kind = Kind::NoFeed;
    QStringList objects{};     // the devices or loads it names (Trace rules); none: the supply
    int line = -1;             // TwoFeeds, Swapped, NoNeutral, NeutralMismatch, BetweenPhases,
                               // PhasesJoined on a load's L, CannotMerge, RelaySkipped and
                               // MissingPhase of a load
    QStringList bypassed{};    // NeutralMismatch
    QStringList through{};     // NeutralMismatch
    QList<Conductor> phases{}; // the kinds from PhasesJoined on, except CannotMerge
    friend bool operator==(const DiagramWarning &, const DiagramWarning &) = default;
};

// The single-line diagram traced from the design (ADR 0038); switch states play no part.
struct Diagram
{
    QList<DiagramNode> nodes; // nodes[0] is the supply
    QList<DiagramLine> lines;
    QList<DiagramWarning> warnings;
    double feedSection = 0; // mm²; 0 if three-phase or if nothing is wired to supply:L
    Material feedMaterial = Material::Copper;
    double power = 0;   // W, every line
    double current = 0; // A; 0 if three-phase
    bool threePhase = false;
    DiagramCable feed{};          // the first wire at each supply terminal; empty if single-phase
    QList<double> phasePower{};   // W; L1, L2, L3; empty if single-phase
    QList<double> phaseCurrent{}; // A
};

[[nodiscard]] Diagram traceDiagram(const Project &project);
// the index in diagram.nodes of the device's node; -1 if it isn't in the tree
[[nodiscard]] int nodeOf(const Diagram &diagram, const QString &deviceId);
// The busiest and the quietest phase when they differ by more than 30 % and the busiest has 10 A.
[[nodiscard]] std::optional<std::pair<Conductor, Conductor>> phaseImbalance(const Diagram &diagram);
// The rating of the three-phase breaker everything goes through, else the upstream breaker's.
[[nodiscard]] double mainRating(const Project &project, const Diagram &diagram);
