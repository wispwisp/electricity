// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalogstrings.h"

#include <QtGlobal>

QStringList catalogTranslationSources()
{
    return {
        QT_TRANSLATE_NOOP("Catalog", "Protection"), QT_TRANSLATE_NOOP("Catalog", "Breaker 2P C40"),
        QT_TRANSLATE_NOOP("Catalog", "RCD 40 A 30 mA"),
        QT_TRANSLATE_NOOP("Catalog", "Breaker 1P C10"),
        QT_TRANSLATE_NOOP("Catalog", "Breaker 1P C16"),
        QT_TRANSLATE_NOOP("Catalog", "Breaker 1P C32"),
        QT_TRANSLATE_NOOP("Catalog", "RCBO C16 30 mA"),
        QT_TRANSLATE_NOOP("Catalog", "Switch-disconnector 2P 63 A"),
        QT_TRANSLATE_NOOP("Catalog", "main switch, breaker in floor panel"),
        QT_TRANSLATE_NOOP("Catalog", "Voltage relay 63 A"), QT_TRANSLATE_NOOP("Catalog", "More"),
        QT_TRANSLATE_NOOP("Catalog", "Breaker 1P B16"),
        QT_TRANSLATE_NOOP("Catalog", "long or weak supply line"),
        QT_TRANSLATE_NOOP("Catalog", "Breaker 1P D16"),
        QT_TRANSLATE_NOOP("Catalog", "motors and pumps"),
        QT_TRANSLATE_NOOP("Catalog", "RCD 63 A 100 mA"),
        QT_TRANSLATE_NOOP("Catalog", "fire protection at the entry"),
        QT_TRANSLATE_NOOP("Catalog", "RCD 40 A 30 mA type AC"),
        QT_TRANSLATE_NOOP("Catalog", "leakage protection, plain loads"),
        QT_TRANSLATE_NOOP("Catalog", "apartment main"),
        QT_TRANSLATE_NOOP("Catalog", "leakage protection"),
        QT_TRANSLATE_NOOP("Catalog", "lighting"), QT_TRANSLATE_NOOP("Catalog", "sockets"),
        QT_TRANSLATE_NOOP("Catalog", "cooktop"),
        QT_TRANSLATE_NOOP("Catalog", "sockets, breaker and RCD in one"),
        QT_TRANSLATE_NOOP("Catalog", "protects appliances from surges"),
        QT_TRANSLATE_NOOP("Catalog", "Circuit breaker"),
        QT_TRANSLATE_NOOP("Catalog", "Residual current device (RCD)"),
        QT_TRANSLATE_NOOP("Catalog", "Residual current circuit breaker (RCBO)"),
        QT_TRANSLATE_NOOP("Catalog", "Voltage relay"),
        QT_TRANSLATE_NOOP("Catalog", "Switch-disconnector"),
        // NOLINTBEGIN(bugprone-suspicious-missing-comma)
        QT_TRANSLATE_NOOP("Catalog",
                          "Switches the panel on and off by hand. It does not protect: it "
                          "never turns off by itself."),
        // NOLINTEND(bugprone-suspicious-missing-comma)
        QT_TRANSLATE_NOOP(
                "Catalog",
                "Switches a line on and off. Turns it off by itself on overload or short circuit."),
        QT_TRANSLATE_NOOP("Catalog", "Three-phase"), QT_TRANSLATE_NOOP("Catalog", "Breaker 3P C25"),
        QT_TRANSLATE_NOOP("Catalog", "house main"), QT_TRANSLATE_NOOP("Catalog", "Breaker 3P C16"),
        QT_TRANSLATE_NOOP("Catalog", "three-phase cooktop"),
        QT_TRANSLATE_NOOP("Catalog", "Breaker 4P C25"),
        QT_TRANSLATE_NOOP("Catalog", "house main, switches N too"),
        QT_TRANSLATE_NOOP("Catalog", "RCD 4P 40 A 30 mA"),
        QT_TRANSLATE_NOOP("Catalog", "leakage on all three phases"),
        QT_TRANSLATE_NOOP("Catalog", "Switch-disconnector 3P 63 A"),
        QT_TRANSLATE_NOOP("Catalog", "Switch-disconnector 4P 63 A"),
        QT_TRANSLATE_NOOP("Catalog", "main switch"), QT_TRANSLATE_NOOP("Catalog", "Loads"),
        QT_TRANSLATE_NOOP("Catalog", "Ceiling lamp"), QT_TRANSLATE_NOOP("Catalog", "Lamp"),
        QT_TRANSLATE_NOOP("Catalog", "Double socket"), QT_TRANSLATE_NOOP("Catalog", "Socket"),
        QT_TRANSLATE_NOOP("Catalog", "Kettle"), QT_TRANSLATE_NOOP("Catalog", "Washing machine"),
        QT_TRANSLATE_NOOP("Catalog", "Refrigerator"), QT_TRANSLATE_NOOP("Catalog", "TV"),
        QT_TRANSLATE_NOOP("Catalog", "Microwave"), QT_TRANSLATE_NOOP("Catalog", "Air conditioner"),
        QT_TRANSLATE_NOOP("Catalog", "Water heater"),
        QT_TRANSLATE_NOOP("Catalog", "Electric cooktop"), QT_TRANSLATE_NOOP("Catalog", "Cooktop"),
        QT_TRANSLATE_NOOP("Catalog", "Comb busbar"),
        QT_TRANSLATE_NOOP("Catalog", "joins breaker tops"),
        QT_TRANSLATE_NOOP("Catalog", "Single socket"),
        QT_TRANSLATE_NOOP("Catalog", "Electric heater"), QT_TRANSLATE_NOOP("Catalog", "Iron"),
        QT_TRANSLATE_NOOP("Catalog", "Hair dryer"), QT_TRANSLATE_NOOP("Catalog", "Vacuum cleaner"),
        QT_TRANSLATE_NOOP("Catalog", "Oven"), QT_TRANSLATE_NOOP("Catalog", "Dishwasher"),
        QT_TRANSLATE_NOOP("Catalog", "Computer"),
        QT_TRANSLATE_NOOP("Catalog", "Three-phase cooktop"),
        QT_TRANSLATE_NOOP("Catalog", "Pump motor"), QT_TRANSLATE_NOOP("Catalog", "Pump"),
        QT_TRANSLATE_NOOP("Catalog", "Underfloor heating"),
        QT_TRANSLATE_NOOP("Catalog", "Floor heating"),
        // NOLINTBEGIN(bugprone-suspicious-missing-comma)
        QT_TRANSLATE_NOOP("Catalog",
                          "Joins the top terminal of every module it covers. Drop it on the first "
                          "breaker of a row and stretch it over the others."),
        QT_TRANSLATE_NOOP("Catalog",
                          "An LED ceiling lamp. Wire it to a lighting line: L, N and PE."),
        QT_TRANSLATE_NOOP("Catalog",
                          "A double wall socket for up to two appliances. Wire it to a socket "
                          "line: L, N and PE."),
        QT_TRANSLATE_NOOP("Catalog",
                          "A 7 kW electric cooktop. It needs its own line: a C32 breaker and "
                          "6 mm² wire."),
        QT_TRANSLATE_NOOP("Catalog",
                          "A single wall socket for one appliance. Wire it to a socket line: L, N "
                          "and PE."),
        QT_TRANSLATE_NOOP("Catalog",
                          "A 7 kW cooktop on three phases, about 10 A each. Wire it to a 3P "
                          "breaker: L1, L2, L3, N and PE."),
        QT_TRANSLATE_NOOP("Catalog",
                          "A 3 kW three-phase pump. Wire it to a 3P breaker: L1, L2, L3 and PE, "
                          "no N. It stops if a phase is missing."),
        QT_TRANSLATE_NOOP("Catalog",
                          "Electric underfloor heating, 1.5 kW. Wire it to its own line behind an "
                          "RCD: L, N and PE."),
        QT_TRANSLATE_NOOP("Catalog", "An appliance. Drop it onto a socket to plug it in."),
        QT_TRANSLATE_NOOP("Catalog",
                          "Turns the power off when current leaks to earth, for example through a "
                          "person. Does not protect against overload. Type A also catches leaks "
                          "from washing machines and other electronics; type AC is the simpler "
                          "kind."),
        QT_TRANSLATE_NOOP("Catalog",
                          "Breaker and RCD in one device: turns off on overload, short circuit and "
                          "current leakage. Type A also catches leaks from washing machines and "
                          "other electronics; type AC is the simpler kind."),
        QT_TRANSLATE_NOOP("Catalog",
                          "Turns the power off when the voltage is too high or too low, and back "
                          "on by itself when it is normal again. Protects appliances from surges."),
        // NOLINTEND(bugprone-suspicious-missing-comma)
    };
}
