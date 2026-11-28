// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/tutorialstrings.h"

#include <QtGlobal>

QStringList tutorialTranslationSources()
{
    return {
        // NOLINTBEGIN(bugprone-suspicious-missing-comma)
        QT_TRANSLATE_NOOP("Tutorial", "The panel"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "This is an empty apartment panel: an enclosure with a DIN rail that the "
                          "devices clip onto. The N bar joins the neutral wires, and the PE bar "
                          "joins the earth wires. The supply brings three wires into the "
                          "apartment: L (phase), N (neutral) and PE (earth)."),
        QT_TRANSLATE_NOOP("Tutorial", "Main breaker"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "A breaker switches a line off by itself on overload or on a short "
                          "circuit. QF1, the main breaker, serves the whole apartment. It is a "
                          "two-pole C40: it switches L and N together and is rated 40 A."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "QF1 is on the rail: the main breaker of the whole apartment."),
        QT_TRANSLATE_NOOP("Tutorial", "Voltage relay"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Voltage surges are common here: if the neutral breaks somewhere in the "
                          "building, an apartment can get up to 350 V instead of 230 V. The "
                          "voltage relay KV1 cuts the power above 250 V and restores it by itself "
                          "once the voltage is normal. It has no handle: it works on its own."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "KV1 is on the rail: it will guard the apartment against surges."),
        QT_TRANSLATE_NOOP("Tutorial", "RCD"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "The RCD QD1 compares the current going out on L with the current coming "
                          "back on N. If they differ, current is leaking somewhere else, perhaps "
                          "through a person. It switches off at a difference of 30 mA, which is "
                          "small enough to protect people."),
        QT_TRANSLATE_NOOP("Tutorial", "QD1 is on the rail: it will switch off on leakage."),
        QT_TRANSLATE_NOOP("Tutorial", "Line breakers"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Each line of the apartment gets its own breaker, matched to its wire. "
                          "QF2, a C10, is for the lighting on 1.5 mm² wire. QF3 and QF4, both C16, "
                          "are for the sockets on 2.5 mm² wire."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "QF2, QF3 and QF4 are on the rail: one breaker for each line."),
        QT_TRANSLATE_NOOP("Tutorial", "Wire the feed"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "Now connect the supply to QF1: L and N go to its top terminals. These wires carry "
                "the current of the whole apartment, so they are thick: 10 mm². PE, the earth, "
                "goes straight to the PE bar: it must never pass through a switch."),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "The supply is connected: L and N reach QF1, and the earth reaches the PE bar."),
        QT_TRANSLATE_NOOP("Tutorial", "Through the relay"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "The power goes from the main breaker through the voltage relay to the "
                          "RCD: QF1 → KV1 → QD1. Wire L and N the same way: from the bottom of QF1 "
                          "to the top of KV1, then from the bottom of KV1 to the top of QD1. Every "
                          "wire inside the panel is 10 mm²."),
        QT_TRANSLATE_NOOP("Tutorial", "L and N now run QF1 → KV1 → QD1."),
        QT_TRANSLATE_NOOP("Tutorial", "To the lines"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "From the bottom of QD1, L goes to QF2, and short jumpers pass it on "
                          "from QF2 to QF3 and from QF3 to QF4. A terminal holds at most two "
                          "wires, so the jumpers make a chain. N goes from QD1 to the N bar, so "
                          "the N of every line comes from behind the RCD."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "All three line breakers get L, and the N bar gets N from QD1."),
        QT_TRANSLATE_NOOP("Tutorial", "Lighting line"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "A line needs three wires: L from its breaker, N from the N bar and PE from the PE "
                "bar. Put two ceiling lamps in place and wire Lamp 1 to QF2 with 1.5 mm² wire. "
                "Lamp 2 is chained from Lamp 1: L to L, N to N, PE to PE."),
        QT_TRANSLATE_NOOP("Tutorial", "The lighting line is ready: QF2 feeds both lamps."),
        QT_TRANSLATE_NOOP("Tutorial", "Socket lines"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "The tutorial has placed four double sockets and wired them for you with 2.5 mm² "
                "wire, the same way as the lamps. QF3 feeds Sockets 1 and 2 in the rooms, and QF4 "
                "feeds Sockets 3 and 4 in the kitchen. A double socket takes two plugs. Plug in "
                "the TV, the air conditioner, the kettle and the microwave."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Four appliances are plugged in: the TV and the air conditioner on QF3, "
                          "the kettle and the microwave on QF4."),
        QT_TRANSLATE_NOOP("Tutorial", "Power on"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Switch on QF1 first. KV1 checks the voltage for 5 seconds before it "
                          "lets the power through. Then switch on QD1, the line breakers and the "
                          "appliances. Watch the currents: they add up on the way to QF1."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "The apartment has power: every lamp and appliance is working."),
        QT_TRANSLATE_NOOP("Tutorial", "Overload"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "Plug a washing machine into Socket 4 and switch it on. The kettle, the microwave "
                "and the washing machine then draw about 22 A through QF4, a 16 A breaker. It "
                "heats up and switches off after two to three minutes; press ×60 to speed time up. "
                "The fix is less load, or a line of its own for the washing machine."),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "QF4 switched off on overload; with the washing machine off, it works again."),
        QT_TRANSLATE_NOOP("Tutorial", "Short circuit"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "A short circuit is L touching N with nothing in between, for example in a damaged "
                "socket. The current becomes huge, and the breaker switches off at once. Make a "
                "short in Socket 1 and watch QF3, then remove the fault and switch QF3 back on."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "QF3 switched off instantly: that is short-circuit protection."),
        QT_TRANSLATE_NOOP("Tutorial", "Leakage"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Now the kettle gets a fault: current leaks through its case to earth, "
                          "as it would through a person who touches it. QD1 notices that less "
                          "current comes back on N than goes out on L. At 30 mA it switches off, "
                          "and everything behind it goes dark."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "QD1 switched off on leakage: that is how an RCD protects people."),
        QT_TRANSLATE_NOOP("Tutorial", "Bypassed relay"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "When a relay “keeps switching off”, some electricians bypass it with "
                          "one wire. Do the same: run a 10 mm² wire from QF1 straight to QD1, then "
                          "press Voltage surge. Above 300 V the lamps, the TV, the air conditioner "
                          "and the microwave burn out. The kettle is a plain heater and survives."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "The surge burned the lamps, the TV, the air conditioner and the "
                          "microwave but not the kettle: never bypass a relay in a real panel."),
        QT_TRANSLATE_NOOP("Tutorial", "Repair"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "First delete the bypass wire, so the relay protects the apartment again. Then "
                "bring back the burned appliances: Replace makes an appliance as good as new. "
                "Replace the TV yourself; the tutorial replaces the rest for you."),
        QT_TRANSLATE_NOOP("Tutorial", "The bypass is gone, and every appliance is as good as new."),
        QT_TRANSLATE_NOOP("Tutorial", "Relay at work"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "Wait until KV1 switches the power back on, then press Voltage surge again. This "
                "time KV1 cuts the power at once, above 250 V, and nothing burns. When the voltage "
                "is normal again, it waits 15 seconds and switches the power back on by itself."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "KV1 saved every appliance and brought the power back by itself."),
        QT_TRANSLATE_NOOP("Tutorial", "Parts list"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Before buying anything, open the parts list. It lists what this panel "
                          "needs: the enclosure, every device with its rating, the sockets and "
                          "lamps, and the lengths of cable and wire. Choose a brand at the top to "
                          "see its models and article numbers, and save the list as PDF or CSV "
                          "for the shop or the electrician."),
        QT_TRANSLATE_NOOP("Tutorial", "The parts list follows every change you make to the panel."),
        QT_TRANSLATE_NOOP("Tutorial", "Done"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "You have built and tested a real apartment panel. QF1 switches the "
                          "whole apartment, KV1 saved the appliances from a surge, QD1 switched "
                          "off on leakage, and QF2–QF4 guard their lines against overload and "
                          "short circuit. The panel is yours to keep and change: save it."),
        // NOLINTEND(bugprone-suspicious-missing-comma)
    };
}
