// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/eventtext.h"

#include "app/currenttext.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/sectiontext.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QCoreApplication>
#include <QLocale>

#include <cmath>

namespace {
class EventText
{
    Q_DECLARE_TR_FUNCTIONS(EventText)
};

QString catalogText(const QString &source)
{
    return QCoreApplication::translate("Catalog", source.toUtf8().constData());
}

QString loadName(const Project &project, const PlacedLoad &load)
{
    const LoadType *type = project.catalog().loadType(load.type);
    return type->plugsIn ? catalogText(type->name) : loadCaption(project, load, *type);
}

QString wholeAmperes(double amperes)
{
    return QCoreApplication::translate("CurrentText", "%1 A").arg(std::lround(amperes));
}

// Below 1 A in whole milliamperes, which is how leakage is read.
QString smallCurrentText(double amperes)
{
    return amperes < 1 ? EventText::tr("%1 mA").arg(std::lround(amperes * 1000))
                       : currentText(amperes);
}

// The device's rating with In as it was at the trip, as edits don't reset a trip: "C16".
QString ratingAtTrip(const PlacedDevice &device, double ratedCurrent)
{
    PlacedDevice atTrip = device;
    atTrip.parameters[QStringLiteral("ratedCurrent")] = ratedCurrent;
    return ratingText(atTrip);
}

// What a text says about the event's object: its name, and its device or wire, either as the
// project has them now (the status bar) or as a log line keeps them.
struct Subject
{
    QString name; // "" if the object is gone
    const PlacedDevice *device = nullptr;
    const Wire *wire = nullptr;
    QString upstreamCurve; // the stairwell breaker's
};

// The object's name as the project has it now, a wire's with its conductor when asked; "" if
// it's gone.
QString currentName(const Project &project, const QString &id, bool conductor)
{
    if (const Wire *wire = project.wire(id)) {
        const QString name = wireName(project, *wire);
        return conductor ? name + u' ' + conductorLetter(wire->conductor) : name;
    }
    return objectName(project, id);
}

// The name of the hidden breaker upstream of the panel.
QString upstreamName(const Project &project)
{
    return project.threePhase() ? EventText::tr("Breaker at the meter")
                                : EventText::tr("Stairwell breaker");
}

QString trippedText(const Project &project, const Subject &subject, const SimulationEvent &event)
{
    const bool stairwell = event.id == SupplyBreakerId;
    if (!stairwell && !subject.device)
        return {};
    const QString name = stairwell ? upstreamName(project) : subject.name;
    switch (event.cause) {
    case TripCause::Leakage:
        return EventText::tr("%1 tripped: leakage %2, trips at %3")
                .arg(name, smallCurrentText(event.current), smallCurrentText(event.limit));
    case TripCause::Test:
        return EventText::tr("%1 tripped: test button").arg(name);
    default:
        break;
    }
    const QString rating = stairwell ? subject.upstreamCurve + QString::number(event.limit)
                                     : ratingAtTrip(*subject.device, event.limit);
    const QString current = currentText(event.current);
    return event.cause == TripCause::ShortCircuit
            ? EventText::tr("%1 tripped: short circuit, %2 on %3").arg(name, current, rating)
            : EventText::tr("%1 tripped: overload, %2 on %3").arg(name, current, rating);
}

QString wireText(const Subject &subject, const SimulationEvent &event)
{
    const QString current = currentText(event.current);
    const QString section = sectionText(subject.wire->section);
    const QString allowed = wholeAmperes(event.limit);
    return event.kind == SimulationEvent::Kind::Overheating
            ? EventText::tr("Wire %1 overheating: %2 on %3, allowed %4")
                      .arg(subject.name, current, section, allowed)
            : EventText::tr("Wire %1 overloaded: %2 on %3, allowed %4")
                      .arg(subject.name, current, section, allowed);
}

QString dangerText(const Subject &subject, const SimulationEvent &event)
{
    if (subject.name.isEmpty())
        return {};
    // Leakage carries the current through the person, an earth fault none.
    if (event.current > 0)
        return EventText::tr("%1: %2 through a person, no RCD turned it off")
                .arg(subject.name, smallCurrentText(event.current));
    return EventText::tr("%1: its case is live, %2")
            .arg(subject.name, EventText::tr("%1 V").arg(std::lround(event.voltage)));
}

// The text of an event that starts a condition; "" for the others.
QString startText(const Project &project, const Subject &subject, const SimulationEvent &event)
{
    using Kind = SimulationEvent::Kind;
    switch (event.kind) {
    case Kind::Tripped:
        return trippedText(project, subject, event);
    case Kind::Overloaded:
    case Kind::Overheating:
        if (subject.wire)
            return wireText(subject, event);
        if (const PlacedDevice *device = subject.device) {
            if (project.catalog().deviceType(device->type)->voltageRelay)
                return EventText::tr("%1 overloaded: %2 on %3, a voltage relay doesn't protect "
                                     "against overload")
                        .arg(subject.name, currentText(event.current), ratingText(*device));
            return EventText::tr("%1 overloaded: %2 on %3, an RCD doesn't protect against overload")
                    .arg(subject.name, currentText(event.current), ratingText(*device));
        }
        return {};
    case Kind::Dangerous:
        return dangerText(subject, event);
    case Kind::Surge:
        return EventText::tr("Voltage surge: %1 V").arg(std::lround(event.voltage));
    case Kind::CutOff:
        if (!subject.device)
            return {};
        return (event.voltage > event.limit ? EventText::tr("%1 switched off: %2 V, above %3 V")
                                            : EventText::tr("%1 switched off: %2 V, below %3 V"))
                .arg(subject.name)
                .arg(std::lround(event.voltage))
                .arg(std::lround(event.limit));
    case Kind::BurnedOut:
        if (subject.name.isEmpty())
            return {};
        return EventText::tr("%1 burned out at %2 V")
                .arg(subject.name)
                .arg(std::lround(event.voltage));
    case Kind::LiveCases:
        return EventText::tr("Metal cases carry %1 V").arg(std::lround(event.voltage));
    case Kind::Cleared:
    case Kind::SwitchedOn:
    case Kind::SwitchedOff:
    case Kind::FaultChanged:
    case Kind::FaultResistanceSet:
    case Kind::RelayClosed:
    case Kind::RelayLostPower:
    case Kind::PenBroken:
    case Kind::PenRestored:
        break;
    }
    return {};
}

// The log's line for a Cleared event.
QString clearedLogText(const Project &project, const Subject &subject, const SimulationEvent &event)
{
    using Kind = SimulationEvent::Kind;
    switch (event.ends) {
    case Kind::Tripped:
        return EventText::tr("%1 reset")
                .arg(event.id == SupplyBreakerId ? upstreamName(project) : subject.name);
    case Kind::BurnedOut:
        return EventText::tr("%1 replaced").arg(subject.name);
    case Kind::Overloaded:
        return subject.wire ? EventText::tr("Wire %1 back to normal").arg(subject.name)
                            : EventText::tr("%1 no longer overloaded").arg(subject.name);
    case Kind::Dangerous:
        return EventText::tr("%1 no longer dangerous").arg(subject.name);
    case Kind::CutOff:
        return event.voltage > 0 ? EventText::tr("%1 switched back on").arg(subject.name)
                                 : EventText::tr("%1 lost power").arg(subject.name);
    case Kind::Surge:
        return EventText::tr("Voltage back to normal: %1 V").arg(std::lround(event.voltage));
    case Kind::LiveCases:
        return EventText::tr("Metal cases are safe again");
    default:
        break;
    }
    return {};
}

QString faultText(const QString &name, Fault fault)
{
    switch (fault) {
    case Fault::ShortCircuit:
        return EventText::tr("%1: short circuit").arg(name);
    case Fault::Leakage:
        return EventText::tr("%1: leakage").arg(name);
    case Fault::EarthFault:
        return EventText::tr("%1: earth fault").arg(name);
    case Fault::None:
        break;
    }
    return EventText::tr("%1: fault removed").arg(name);
}
} // namespace

QString conductorLetter(Conductor conductor)
{
    switch (conductor) {
    case Conductor::N:
        return QStringLiteral("N");
    case Conductor::PE:
        return QStringLiteral("PE");
    case Conductor::L:
    case Conductor::L1:
    case Conductor::L2:
    case Conductor::L3:
        break;
    }
    return phaseName(conductor);
}

QString objectName(const Project &project, const QString &object)
{
    if (object == QLatin1String("supply"))
        return EventText::tr("Supply");
    if (object == QLatin1String("nbar"))
        return EventText::tr("N bar");
    if (object == QLatin1String("pebar"))
        return EventText::tr("PE bar");
    if (const PlacedLoad *load = project.load(object))
        return loadName(project, *load);
    return project.designation(object);
}

QString wireName(const Project &project, const Wire &wire)
{
    return objectName(project, terminalObject(wire.from)) + QStringLiteral(" → ")
            + objectName(project, terminalObject(wire.to));
}

QString eventText(const Project &project, const SimulationEvent &event)
{
    const Subject subject{ .name = currentName(project, event.id, false),
                           .device = project.device(event.id),
                           .wire = project.wire(event.id),
                           .upstreamCurve = project.supplySettings().upstreamCurve };
    return startText(project, subject, event);
}

LogEntry logEntry(const Project &project, const SimulationEvent &event)
{
    LogEntry entry{ .event = event, .name = currentName(project, event.id, true) };
    if (const PlacedDevice *device = project.device(event.id))
        entry.device = *device;
    if (const Wire *wire = project.wire(event.id))
        entry.wire = *wire;
    if (event.id == SupplyBreakerId)
        entry.upstreamCurve = project.supplySettings().upstreamCurve;
    return entry;
}

QString logText(const Project &project, LogEntry &entry)
{
    using Kind = SimulationEvent::Kind;
    const QString now = currentName(project, entry.event.id, true);
    if (!now.isEmpty())
        entry.name = now;
    const Subject subject{ .name = entry.name,
                           .device = entry.device ? &*entry.device : nullptr,
                           .wire = entry.wire ? &*entry.wire : nullptr,
                           .upstreamCurve = entry.upstreamCurve };
    const SimulationEvent &event = entry.event;
    switch (event.kind) {
    case Kind::SwitchedOn:
        return EventText::tr("%1 switched on").arg(subject.name);
    case Kind::SwitchedOff:
        return EventText::tr("%1 switched off").arg(subject.name);
    case Kind::FaultChanged:
        return faultText(subject.name, event.fault);
    case Kind::FaultResistanceSet:
        return EventText::tr("%1: fault resistance %2")
                .arg(subject.name,
                     EventText::tr("%1 Ω").arg(
                             QLocale(languageCode(currentLanguage())).toString(event.resistance)));
    case Kind::RelayClosed:
        return EventText::tr("%1 switched on: %2 V")
                .arg(subject.name)
                .arg(std::lround(event.voltage));
    case Kind::RelayLostPower:
        return EventText::tr("%1 lost power").arg(subject.name);
    case Kind::PenBroken:
        return EventText::tr("PEN broken");
    case Kind::PenRestored:
        return EventText::tr("PEN restored");
    case Kind::Cleared:
        return clearedLogText(project, subject, event);
    default:
        break;
    }
    return startText(project, subject, event);
}

QString clearedText(const Project &project, const SimulationEvent &event)
{
    if (event.ends == SimulationEvent::Kind::Surge)
        return EventText::tr("Voltage back to normal: %1 V").arg(std::lround(event.voltage));
    if (event.ends == SimulationEvent::Kind::CutOff && event.voltage > 0)
        return EventText::tr("%1 switched back on").arg(project.designation(event.id));
    return {};
}
