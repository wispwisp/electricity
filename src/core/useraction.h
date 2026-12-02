// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/simulation.h"

#include <QPointF>
#include <QString>

#include <cstdint>

// What the user tries to do to the panel or the simulation, as the gate in front of the editor
// sees it (ADR 0033). Selecting, viewing, time, settings, language, quitting and resetting the
// stairwell breaker never ask.
struct UserAction
{
    enum class Kind : std::uint8_t {
        PlaceDevice,  // preset, row, module
        MoveDevice,   // id, row, module
        EditDevice,   // id
        DeleteDevice, // id
        PlaceBusbar,  // preset, row, module
        MoveBusbar,   // id, row, module
        EditBusbar,   // id
        DeleteBusbar, // id
        PlaceLoad,    // loadType, position (picture top-left); socket and place for a plug-in
        MoveLoad,     // id, position; socket and place
        EditLoad,     // id
        DeleteLoad,   // id
        StartWire,    // from, section
        AddWire,      // from, to, section
        EditWire,     // id
        DeleteWire,   // id
        EditEnclosure,
        EditSupply,
        Switch,             // id, on (the setting it would get)
        PressTest,          // id
        SetFault,           // id, fault (None removes)
        SetFaultResistance, // id
        Replace,            // id
        Surge,
        New,
        Open,
        Save,
        Undo,
        Redo,
        SetPenBreak // on
    };
    Kind kind = Kind::New;
    // Each initialized, so that a designated initializer may leave it out.
    QString preset{}, loadType{}, id{}, socket{}, from{}, to{};
    int row = 0, module = 0, place = 0;
    QPointF position{};
    double section = 0;
    bool on = false;
    Fault fault = Fault::None;
};
