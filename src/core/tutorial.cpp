// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/tutorial.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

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
        if (a.until != Until::SurgeOver) // the surge belongs to no object
            a.target = target(o, where, errors);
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
    } else if (kind == u"openPartsList") {
        a.kind = Kind::OpenPartsList;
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

const QList<TutorialStep> &embeddedTutorial()
{
    static const QList<TutorialStep> steps = [] {
        QFile file(u":/tutorial/apartment.json"_s);
        if (!file.open(QIODevice::ReadOnly))
            qFatal("missing embedded tutorial");
        const TutorialLoad load = loadTutorial(file.readAll(), embeddedCatalog());
        if (!load.errors.isEmpty())
            qFatal("broken embedded tutorial:\n%s", qPrintable(load.errors.join(u'\n')));
        return load.steps;
    }();
    return steps;
}

namespace {

// the part of a reference before the last ':'
QString objectPart(const QString &ref)
{
    return ref.left(ref.lastIndexOf(u':'));
}

} // namespace

Tutorial::Tutorial(QList<TutorialStep> steps, Project &project, Simulation &simulation,
                   QObject *parent)
    : QObject(parent)
    , m_steps(std::move(steps))
    , m_project(project)
    , m_simulation(simulation)
{
    connect(&m_project, &Project::changed, this, &Tutorial::tick);
    connect(&m_simulation, &Simulation::solved, this, &Tutorial::tick);
    connect(&m_simulation, &Simulation::heated, this, &Tutorial::tick);
}

const QList<TutorialStep> &Tutorial::steps() const
{
    return m_steps;
}

int Tutorial::step() const
{
    return m_step;
}

const TutorialAction *Tutorial::nextAction() const
{
    if (m_step < 0 || m_step >= m_steps.size())
        return nullptr;
    const auto &actions = m_steps.at(m_step).actions;
    return m_done < actions.size() ? &actions.at(m_done) : nullptr;
}

bool Tutorial::isStepDone() const
{
    return nextAction() == nullptr;
}

bool Tutorial::goTo(int step)
{
    if (step < 0 || step >= m_steps.size())
        return false;
    const bool wasBusy = std::exchange(m_busy, true);
    bool ok = true;
    m_simulation.reset({});
    m_project.replace(Project(m_project.catalog()));
    for (int i = 0; i < step; ++i) {
        for (const TutorialAction &action : m_steps.at(i).actions) {
            if (action.kind != TutorialAction::Kind::Save)
                ok = perform(action) && ok;
        }
    }
    m_step = step;
    m_done = 0;
    tickOff();
    m_busy = wasBusy;
    emit progressed();
    return ok;
}

bool Tutorial::finishStep()
{
    const bool wasBusy = std::exchange(m_busy, true);
    bool ok = true;
    while (const TutorialAction *action = nextAction()) {
        if (action->kind == TutorialAction::Kind::Save)
            break;
        ok = perform(*action) && ok;
        ++m_done;
    }
    m_busy = wasBusy;
    emit progressed();
    return ok;
}

bool Tutorial::partsListOpened()
{
    const TutorialAction *action = nextAction();
    if (!action || action->kind != TutorialAction::Kind::OpenPartsList)
        return false;
    const bool wasBusy = std::exchange(m_busy, true);
    ++m_done;
    tickOff();
    m_busy = wasBusy;
    emit progressed();
    return true;
}

QString Tutorial::objectId(const QString &reference) const
{
    if (reference == u"supply" || reference == u"nbar" || reference == u"pebar")
        return reference;
    const qsizetype hash = reference.indexOf(u'#');
    if (hash < 0) {
        for (const PlacedDevice &d : m_project.devices()) {
            if (m_project.designation(d.id) == reference)
                return d.id;
        }
        return {};
    }
    const QString type = reference.left(hash);
    const int number = reference.mid(hash + 1).toInt();
    for (const PlacedLoad &l : m_project.loads()) {
        if (l.type == type && m_project.loadNumber(l.id) == number)
            return l.id;
    }
    return {};
}

QString Tutorial::terminalId(const QString &reference) const
{
    const QString object = objectId(objectPart(reference));
    if (object.isEmpty() || !reference.contains(u':'))
        return {};
    return ::terminalId(object, reference.mid(reference.lastIndexOf(u':') + 1));
}

QRectF Tutorial::spotArea(const TutorialAction &action) const
{
    const LoadType *type = m_project.catalog().loadType(action.loadType);
    if (!type)
        return {};
    return QRectF(action.position, type->size)
            .adjusted(-TutorialSpotMargin, -TutorialSpotMargin, TutorialSpotMargin,
                      TutorialSpotMargin);
}

Refusal Tutorial::check(UserAction &action) const
{
    using Reason = Refusal::Reason;
    using UKind = UserAction::Kind;
    using Kind = TutorialAction::Kind;
    const TutorialAction *next = nextAction();

    switch (action.kind) {
    case UKind::New:
    case UKind::Open:
    case UKind::Undo:
    case UKind::Redo:
        return { Reason::Locked };
    case UKind::Save:
        return { next && next->kind == Kind::Save ? Reason::None : Reason::Locked };
    default:
        break;
    }
    if (!next)
        return { Reason::NotNow };

    switch (action.kind) {
    case UKind::PlaceDevice:
        if (next->kind != Kind::PlaceDevice || next->preset != action.preset)
            return { Reason::NotNow };
        return { action.row == 0 && action.module == next->module ? Reason::None
                                                                  : Reason::WrongPlace };
    case UKind::PlaceLoad:
        if (action.socket.isEmpty()) {
            if (next->kind == Kind::Plug && next->loadType == action.loadType)
                return { Reason::WrongPlace }; // the appliance goes into the socket
            if (next->kind != Kind::PlaceLoad || next->loadType != action.loadType)
                return { Reason::NotNow };
            const LoadType *type = m_project.catalog().loadType(action.loadType);
            if (!type || !spotArea(*next).contains(QRectF(action.position, type->size).center()))
                return { Reason::WrongPlace };
            action.position = next->position;
            return {};
        }
        if (next->kind != Kind::Plug || next->loadType != action.loadType)
            return { Reason::NotNow };
        return { action.socket == objectId(next->target) ? Reason::None : Reason::WrongPlace };
    case UKind::StartWire: {
        if (next->kind != Kind::Wire)
            return { Reason::NotNow };
        if (!qFuzzyCompare(action.section, next->section))
            return { Reason::WrongSection, next->section };
        const bool end
                = action.from == terminalId(next->from) || action.from == terminalId(next->to);
        return { end ? Reason::None : Reason::WrongTerminal };
    }
    case UKind::AddWire: {
        if (next->kind != Kind::Wire)
            return { Reason::NotNow };
        const QString from = terminalId(next->from);
        const QString to = terminalId(next->to);
        if (!((action.from == from && action.to == to) || (action.from == to && action.to == from)))
            return { Reason::WrongTerminal };
        if (!qFuzzyCompare(action.section, next->section))
            return { Reason::WrongSection, next->section };
        return {};
    }
    case UKind::DeleteWire:
        return { next->kind == Kind::DeleteWire && wiresBetween(*next).contains(action.id)
                         ? Reason::None
                         : Reason::NotNow };
    case UKind::Switch:
        return { next->kind == Kind::Switch && action.id == objectId(next->target)
                                 && action.on == next->on
                         ? Reason::None
                         : Reason::NotNow };
    case UKind::SetFault:
        return { next->kind == Kind::SetFault && action.id == objectId(next->target)
                                 && action.fault == next->fault
                         ? Reason::None
                         : Reason::NotNow };
    case UKind::Replace:
        return { next->kind == Kind::Replace && action.id == objectId(next->target)
                         ? Reason::None
                         : Reason::NotNow };
    case UKind::Surge:
        return { next->kind == Kind::Surge ? Reason::None : Reason::NotNow };
    default:
        return { Reason::NotNow };
    }
}

void Tutorial::tick()
{
    if (m_busy)
        return;
    m_busy = true;
    const bool moved = tickOff();
    m_busy = false;
    if (moved)
        emit progressed();
}

bool Tutorial::tickOff()
{
    const int before = m_done;
    while (const TutorialAction *action = nextAction()) {
        if (action->automatic) {
            if (!perform(*action))
                break;
        } else if (!happened(*action)) {
            break;
        }
        ++m_done;
    }
    return m_done != before;
}

bool Tutorial::happened(const TutorialAction &action) const
{
    using Kind = TutorialAction::Kind;
    using Until = TutorialAction::Until;
    switch (action.kind) {
    case Kind::PlaceDevice: {
        const auto preset
                = std::ranges::find(m_project.catalog().presets, action.preset, &Preset::id);
        if (preset == m_project.catalog().presets.end())
            return false;
        const PlacedDevice wanted = deviceFromPreset(*preset, 0, action.module);
        return std::ranges::any_of(m_project.devices(), [&](PlacedDevice d) {
            d.id = wanted.id;
            return d == wanted;
        });
    }
    case Kind::PlaceLoad:
        return std::ranges::any_of(m_project.loads(), [&](const PlacedLoad &l) {
            return l.type == action.loadType && l.position == action.position && l.socket.isEmpty();
        });
    case Kind::Plug: {
        const QString socket = objectId(action.target);
        return !socket.isEmpty()
                && std::ranges::any_of(m_project.loads(), [&](const PlacedLoad &l) {
                       return l.type == action.loadType && l.socket == socket;
                   });
    }
    case Kind::Wire: {
        const QString from = terminalId(action.from);
        const QString to = terminalId(action.to);
        if (from.isEmpty() || to.isEmpty())
            return false;
        return std::ranges::any_of(m_project.wires(), [&](const Wire &w) {
            return ((w.from == from && w.to == to) || (w.from == to && w.to == from))
                    && qFuzzyCompare(w.section, action.section);
        });
    }
    case Kind::DeleteWire:
        return !terminalId(action.from).isEmpty() && !terminalId(action.to).isEmpty()
                && wiresBetween(action).isEmpty();
    case Kind::Switch: {
        const QString id = objectId(action.target);
        return !id.isEmpty() && m_simulation.isOn(id) == action.on;
    }
    case Kind::SetFault: {
        const QString id = objectId(action.target);
        return !id.isEmpty() && m_simulation.fault(id) == action.fault;
    }
    case Kind::Replace: {
        const QString id = objectId(action.target);
        return !id.isEmpty() && !m_simulation.isBurned(id);
    }
    case Kind::Surge:
        return m_simulation.isSurging();
    case Kind::Wait: {
        const QString id = objectId(action.target);
        if (action.until == Until::SurgeOver)
            return !m_simulation.isSurging();
        if (id.isEmpty())
            return false;
        switch (action.until) {
        case Until::RelayClosed:
            return m_simulation.relayState(id) == RelayState::Closed;
        case Until::RelayCutOff:
            return m_simulation.relayState(id) == RelayState::CutOff;
        case Until::Tripped:
            return m_simulation.tripCause(id) == action.cause;
        case Until::Burned:
            return m_simulation.isBurned(id);
        case Until::None:
        case Until::SurgeOver:
            break;
        }
        return false;
    }
    case Kind::Save:
    case Kind::OpenPartsList:
        return false;
    }
    return false;
}

bool Tutorial::perform(const TutorialAction &action)
{
    using Kind = TutorialAction::Kind;
    if (action.kind == Kind::Wait)
        return performWait(action);
    if (happened(action))
        return true;
    switch (action.kind) {
    case Kind::PlaceDevice: {
        const auto preset
                = std::ranges::find(m_project.catalog().presets, action.preset, &Preset::id);
        return preset != m_project.catalog().presets.end()
                && !m_project.addDevice(deviceFromPreset(*preset, 0, action.module)).isEmpty();
    }
    case Kind::PlaceLoad: {
        const LoadType *type = m_project.catalog().loadType(action.loadType);
        return type && !m_project.addLoad(loadFromType(*type, action.position)).isEmpty();
    }
    case Kind::Plug: {
        const LoadType *type = m_project.catalog().loadType(action.loadType);
        const QString socket = objectId(action.target);
        if (!type || socket.isEmpty())
            return false;
        PlacedLoad load = loadFromType(*type, {});
        load.socket = socket;
        load.place = 1;
        for (const QString &id : m_project.pluggedInto(socket)) {
            if (m_project.load(id)->place == load.place)
                ++load.place;
        }
        return !m_project.addLoad(load).isEmpty();
    }
    case Kind::Wire: {
        const QString from = terminalId(action.from);
        const QString to = terminalId(action.to);
        if (from.isEmpty() || to.isEmpty())
            return false;
        return !m_project
                        .addWire(Wire{ {},
                                       from,
                                       to,
                                       action.section,
                                       m_project.conductorFor(from, to),
                                       m_project.newWireLength(from, to) })
                        .isEmpty();
    }
    case Kind::DeleteWire: {
        if (terminalId(action.from).isEmpty() || terminalId(action.to).isEmpty())
            return false;
        bool ok = true;
        for (const QString &id : wiresBetween(action))
            ok = m_project.removeWire(id) && ok;
        return ok;
    }
    case Kind::Switch: {
        const QString id = objectId(action.target);
        return !id.isEmpty() && m_simulation.setOn(id, action.on);
    }
    case Kind::SetFault: {
        const QString id = objectId(action.target);
        return !id.isEmpty() && m_simulation.setFault(id, action.fault);
    }
    case Kind::Replace: {
        const QString id = objectId(action.target);
        return !id.isEmpty() && m_simulation.replace(id);
    }
    case Kind::Surge:
        return m_simulation.startSurge();
    case Kind::OpenPartsList:
        return true;
    case Kind::Wait:
    case Kind::Save:
        break;
    }
    return false;
}

bool Tutorial::performWait(const TutorialAction &action)
{
    for (double waited = 0; !happened(action); waited += TutorialWaitStep) {
        if (waited >= TutorialMaxWait)
            return false;
        m_simulation.step(TutorialWaitStep);
    }
    return true;
}

QStringList Tutorial::wiresBetween(const TutorialAction &action) const
{
    const QString from = terminalId(action.from);
    const QString to = terminalId(action.to);
    QStringList ids;
    for (const Wire &w : m_project.wires()) {
        if ((w.from == from && w.to == to) || (w.from == to && w.to == from))
            ids << w.id;
    }
    return ids;
}
