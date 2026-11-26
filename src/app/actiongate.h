// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/useraction.h"

#include <QString>

// Lets through or refuses what the user tries (ADR 0033). Without one, everything passes.
class ActionGate
{
public:
    virtual ~ActionGate() = default;
    // "" lets it through, else why not, for the status bar; may move a PlaceLoad's position
    virtual QString refusal(UserAction &action) = 0;
};
