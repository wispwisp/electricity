// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/diagram.h"

#include <QString>
#include <QStringList>

class Project;

// All texts of the single-line diagram, in the current language.

// "Lamp 1–2", "Socket 1–2 (TV, Air conditioner)", "Lamp 1; Socket 1, 3"
[[nodiscard]] QString loadsText(const Project &project, const QStringList &loads,
                                const QStringList &appliances = {});
// "3×2.5", "2×2.5+1×1.5", then " Al" when aluminium
[[nodiscard]] QString cableText(const DiagramCable &cable);
// {"QF1", "C40 2P"}, {"QD1", "40 A 2P", "30 mA, type A"}; a symbol's, with its others:
// {"KV1–KV3", "63 A 1P+N"}, or a line for each device where they differ: "KV2 40 A 1P+N",
// "QD2 63 A 2P, 100 mA, type A"
[[nodiscard]] QStringList deviceLabel(const Project &project, const QString &deviceId,
                                      const QStringList &others = {});
// {"Supply 230 V", "Feed 10 mm²", "Total 4340 W, 18.9 A"}; no Feed line when nothing is wired;
// three-phase: {"Supply 400 V", "Feed 5×6 mm²", "L1 4.4 kW, 18.9 A", …, "Total 13.1 kW"}
[[nodiscard]] QStringList supplyLines(const Project &project, const Diagram &diagram);
// {"Line", "Purpose", "Cable", "Length", "Power", "Current"}; three-phase: "Phase" second
[[nodiscard]] QStringList rowHeaders(bool threePhase = false);
// in rowHeaders() order; the Line cell is empty unless ownBreaker; a Spare line has only the
// Line, Phase and Purpose cells filled
[[nodiscard]] QStringList lineCells(const Project &project, const DiagramLine &line);
// the object's name + ": " + the problem
[[nodiscard]] QString warningText(const Project &project, const Diagram &diagram,
                                  const DiagramWarning &warning);
