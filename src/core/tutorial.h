// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"
#include "core/simulation.h"

#include <QList>
#include <QPointF>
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
        Save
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
