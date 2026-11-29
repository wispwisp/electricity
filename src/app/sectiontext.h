// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

#include <cstdint>

enum class Material : std::uint8_t;
struct Catalog;

// "2.5 mm²", with the decimal separator of the current language.
QString sectionText(double section);
// A wire's label on the printout: "2.5" with the current language's decimal separator, plus " Al"
// for aluminium.
QString sectionLabel(double section, Material material);
// sectionText() plus " — <purpose>, <rating>" when a breaker preset pairs with the section.
QString sectionChoiceText(const Catalog &catalog, double section);
