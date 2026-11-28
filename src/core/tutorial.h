// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/useraction.h"

#include <QList>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>

#include <cstdint>

inline constexpr double TutorialSpotMargin = 20; // scene units around a load's spot
inline constexpr double TutorialWaitStep = 0.5;  // simulated s
inline constexpr double TutorialMaxWait = 3600;  // simulated s

struct TutorialAction
{
    enum class Kind : std::uint8_t {
        PlaceDevice,
        PlaceLoad,
        Plug,
        Wire,
        DeleteWire,
        Switch,
        SetFault,
        Replace,
        Surge,
        Wait,
        Save,
        OpenPartsList
    };
    enum class Until : std::uint8_t { None, RelayClosed, RelayCutOff, Tripped, Burned, SurgeOver };
    Kind kind = Kind::Wait;
    bool automatic = false; // the tutorial does it when the step reaches it
    QString preset;         // PlaceDevice
    int module = 0;         // PlaceDevice, on row 0
    QString loadType;       // PlaceLoad, Plug
    QPointF position;       // PlaceLoad: the picture's top-left
    QString target;     // Plug: the socket; Switch, SetFault, Replace, Wait: an object reference
    QString from, to;   // Wire, DeleteWire: terminal references
    double section = 0; // Wire, mm²
    bool on = true;     // Switch
    Fault fault = Fault::None;         // SetFault
    Until until = Until::None;         // Wait
    TripCause cause = TripCause::None; // Wait Tripped
};

struct TutorialStep
{
    QString id;
    QString title, text, result; // English, translated in context "Tutorial"; result may be ""
    QList<TutorialAction> actions;
};

struct TutorialLoad
{
    QList<TutorialStep> steps;
    QStringList errors;
};

TutorialLoad loadTutorial(const QByteArray &json, const Catalog &catalog);
// :/tutorial/apartment.json, loaded on first use; a broken script aborts with every error.
const QList<TutorialStep> &embeddedTutorial();

struct Refusal
{
    enum class Reason : std::uint8_t {
        None,
        NotNow,
        Locked,
        WrongPlace,
        WrongTerminal,
        WrongSection
    };
    Reason reason = Reason::None;
    double section = 0; // WrongSection: the section to choose
};

// Runs a tutorial script on a project and its simulation (ADR 0033).
class Tutorial : public QObject
{
    Q_OBJECT
public:
    Tutorial(QList<TutorialStep> steps, Project &project, Simulation &simulation,
             QObject *parent = nullptr);
    [[nodiscard]] const QList<TutorialStep> &steps() const;
    [[nodiscard]] int step() const; // 0-based
    // the next action for the learner; nullptr when the step is done
    [[nodiscard]] const TutorialAction *nextAction() const;
    [[nodiscard]] bool isStepDone() const;
    // Rebuilds the project and the simulation to the step's start: a reset, an empty project, every
    // earlier step's actions performed. False if an action couldn't be done or a wait gave up.
    bool goTo(int step);
    // Performs what is left of the current step, up to a Save action; false as for goTo.
    bool finishStep();
    // Ticks off the next action when it is OpenPartsList, which only the app sees happen; true if
    // it did (then progressed()).
    bool partsListOpened();
    // "QF1" → "d1", "socket#3" → "l5", "supply", "nbar" and "pebar" as they are; "" if absent
    [[nodiscard]] QString objectId(const QString &reference) const;
    // "QF1:2" → "d1:2", "ceiling-lamp#1:L" → "l1:L", "nbar:3" → "nbar:3"; "" if absent
    [[nodiscard]] QString terminalId(const QString &reference) const;
    // a PlaceLoad action's ringed area: QRectF(position, type size) grown by TutorialSpotMargin
    [[nodiscard]] QRectF spotArea(const TutorialAction &action) const;
    // Whether the attempt is the next action. A PlaceLoad that matches gets the spot as its
    // position.
    [[nodiscard]] Refusal check(UserAction &action) const;

signals:
    void progressed(); // the step, its next action or its done state changed

private:
    // runs tickOff() unless already performing, and emits progressed() if it moved
    void tick();
    // ticks off the actions that hold and performs the automatic ones; true if it moved
    bool tickOff();
    [[nodiscard]] bool happened(const TutorialAction &action) const;
    // does it unless it already happened; false if it couldn't be done or a wait gave up
    bool perform(const TutorialAction &action);
    bool performWait(const TutorialAction &action);
    // the ids of the wires joining the two terminals
    [[nodiscard]] QStringList wiresBetween(const TutorialAction &action) const;

    QList<TutorialStep> m_steps;
    Project &m_project;
    Simulation &m_simulation;
    int m_step = 0;
    int m_done = 0; // actions of the current step ticked off
    bool m_busy = false;
};
