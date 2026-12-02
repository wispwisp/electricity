// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStringList>

class Project;

// The house panel (F17 spec). Without relays, d2–d4 are absent and QF1 is wired straight to QD1.
void addHousePanel(Project &project, bool relays = true);
// The ids the simulation should have on: devices except relays, and the plugged-in appliances.
QStringList housePanelOn();
// Within 1 %: what the loop impedance, the wires and the contacts take off a value worked out by
// hand without them. An expected 0 allows 1 mA.
bool within(double actual, double expected);
// The least loop impedance and 0.3 m of every wire, for within().
void shortenWires(Project &project);
