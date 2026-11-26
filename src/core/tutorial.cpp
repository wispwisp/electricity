// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/tutorial.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

using namespace Qt::StringLiterals;

namespace {

bool validObject(const QString &ref)
{
    static const QRegularExpression re(u"^(supply|nbar|pebar|[A-Z]+[0-9]+|[a-z-]+#[0-9]+)$"_s);
    return re.match(ref).hasMatch();
}

bool validTerminal(const QString &ref)
{
    static const QRegularExpression re(
            u"^(supply|nbar|pebar|[A-Z]+[0-9]+|[a-z-]+#[0-9]+):[A-Za-z0-9]+$"_s);
    return re.match(ref).hasMatch();
}

// Reads a reference field; records an error when it is missing or badly formed.
QString reference(const QJsonObject &o, const char *key, bool terminal, const QString &where,
                  QStringList &errors)
{
    const QString ref = o.value(QLatin1StringView(key)).toString();
    if (!(terminal ? validTerminal(ref) : validObject(ref)))
        errors << u"%1: bad reference %2"_s.arg(where, ref);
    return ref;
}

// Reads a target; records an error when it is missing or badly formed.
QString target(const QJsonObject &o, const QString &where, QStringList &errors)
{
    if (!o.contains("target")) {
        errors << u"%1: needs a target"_s.arg(where);
        return {};
    }
    return reference(o, "target", false, where, errors);
}

TutorialAction parseAction(const QJsonObject &o, const Catalog &catalog, const QString &where,
                           QStringList &errors)
{
    using Kind = TutorialAction::Kind;
    TutorialAction a;
    a.automatic = o.value("auto").toBool(false);
    a.on = o.value("on").toBool(true);
    const QString kind = o.value("do").toString();

    if (kind == u"placeDevice") {
        a.kind = Kind::PlaceDevice;
        a.preset = o.value("preset").toString();
        a.module = o.value("module").toInt();
        const auto known = std::any_of(catalog.presets.begin(), catalog.presets.end(),
                                       [&](const Preset &p) { return p.id == a.preset; });
        if (!known)
            errors << u"%1: unknown preset %2"_s.arg(where, a.preset);
    } else if (kind == u"placeLoad" || kind == u"plug") {
        a.kind = kind == u"plug" ? Kind::Plug : Kind::PlaceLoad;
        a.loadType = o.value("load").toString();
        if (!catalog.loadType(a.loadType))
            errors << u"%1: unknown load type %2"_s.arg(where, a.loadType);
        if (a.kind == Kind::PlaceLoad)
            a.position = QPointF(o.value("x").toDouble(), o.value("y").toDouble());
        else
            a.target = reference(o, "socket", false, where, errors);
    } else if (kind == u"wire" || kind == u"deleteWire") {
        a.kind = kind == u"wire" ? Kind::Wire : Kind::DeleteWire;
        if (!o.contains("from") || !o.contains("to")) {
            errors << u"%1: needs from and to"_s.arg(where);
        } else {
            a.from = reference(o, "from", true, where, errors);
            a.to = reference(o, "to", true, where, errors);
        }
        if (a.kind == Kind::Wire) {
            a.section = o.value("section").toDouble();
            if (catalog.ampacity(a.section) == 0)
                errors << u"%1: section %2 is not a wire section"_s.arg(where).arg(a.section);
        }
    } else if (kind == u"switch") {
        a.kind = Kind::Switch;
        a.target = target(o, where, errors);
    } else if (kind == u"fault") {
        a.kind = Kind::SetFault;
        a.target = target(o, where, errors);
        const QString fault = o.value("fault").toString();
        if (fault == u"none")
            a.fault = Fault::None;
        else if (fault == u"shortCircuit")
            a.fault = Fault::ShortCircuit;
        else if (fault == u"leakage")
            a.fault = Fault::Leakage;
        else if (fault == u"earthFault")
            a.fault = Fault::EarthFault;
        else
            errors << u"%1: unknown fault %2"_s.arg(where, fault);
    } else if (kind == u"replace") {
        a.kind = Kind::Replace;
        a.target = target(o, where, errors);
    } else if (kind == u"surge") {
        a.kind = Kind::Surge;
    } else if (kind == u"wait") {
        a.kind = Kind::Wait;
        a.target = target(o, where, errors);
        const QString until = o.value("until").toString();
        using Until = TutorialAction::Until;
        if (until == u"relayClosed")
            a.until = Until::RelayClosed;
        else if (until == u"relayCutOff")
            a.until = Until::RelayCutOff;
        else if (until == u"tripped")
            a.until = Until::Tripped;
        else if (until == u"burned")
            a.until = Until::Burned;
        else if (until == u"surgeOver")
            a.until = Until::SurgeOver;
        else
            errors << u"%1: unknown wait %2"_s.arg(where, until);
        if (o.contains("cause")) {
            const QString cause = o.value("cause").toString();
            if (cause == u"overload")
                a.cause = TripCause::Overload;
            else if (cause == u"shortCircuit")
                a.cause = TripCause::ShortCircuit;
            else if (cause == u"leakage")
                a.cause = TripCause::Leakage;
            else
                errors << u"%1: unknown cause %2"_s.arg(where, cause);
        }
    } else if (kind == u"save") {
        a.kind = Kind::Save;
    } else {
        errors << u"%1: unknown kind %2"_s.arg(where, kind);
    }
    return a;
}

} // namespace

TutorialLoad loadTutorial(const QByteArray &json, const Catalog &catalog)
{
    TutorialLoad load;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        load.errors << u"tutorial: %1"_s.arg(parseError.error != QJsonParseError::NoError
                                                     ? parseError.errorString()
                                                     : u"root must be an object"_s);
        return load;
    }
    if (doc.object().value("version").toInt(0) != 1) {
        load.errors << u"tutorial: version must be 1"_s;
        return load;
    }
    QSet<QString> ids;
    const QJsonArray steps = doc.object().value("steps").toArray();
    for (int i = 0; i < steps.size(); ++i) {
        const QJsonObject so = steps.at(i).toObject();
        const QString where = u"step %1"_s.arg(i + 1);
        TutorialStep step;
        step.id = so.value("id").toString();
        step.title = so.value("title").toString();
        step.text = so.value("text").toString();
        step.result = so.value("result").toString();
        if (step.id.isEmpty() || step.title.isEmpty() || step.text.isEmpty())
            load.errors << u"%1: needs id, title and text"_s.arg(where);
        else if (ids.contains(step.id))
            load.errors << u"%1: duplicate id %2"_s.arg(where, step.id);
        ids.insert(step.id);
        const QJsonArray actions = so.value("actions").toArray();
        for (int j = 0; j < actions.size(); ++j)
            step.actions << parseAction(actions.at(j).toObject(), catalog,
                                        u"%1 action %2"_s.arg(where).arg(j + 1), load.errors);
        load.steps << step;
    }
    return load;
}
