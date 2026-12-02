// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/tutorial.h"
#include "core/tutorialstrings.h"
#include "core/useraction.h"

#include <QFile>
#include <QSignalSpy>
#include <QtTest>

#include <memory>

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace {

QByteArray script(const QString &steps, int version = 1)
{
    return u"{\"version\": %1, \"steps\": [%2]}"_s.arg(version).arg(steps).toUtf8();
}

QString step(const QString &actions, const QString &id = u"a"_s,
             const QString &head = u"\"title\": \"T\", \"text\": \"X\","_s)
{
    return u"{\"id\": \"%1\", %2 \"actions\": [%3]}"_s.arg(id, head, actions);
}

QString action(const QString &body)
{
    return u"{%1}"_s.arg(body);
}

using Kind = TutorialAction::Kind;

TutorialAction placeDevice(const QString &preset, int module, bool automatic = false)
{
    TutorialAction a;
    a.kind = Kind::PlaceDevice;
    a.preset = preset;
    a.module = module;
    a.automatic = automatic;
    return a;
}

TutorialAction placeLoad(const QString &type, QPointF position, bool automatic = false)
{
    TutorialAction a;
    a.kind = Kind::PlaceLoad;
    a.loadType = type;
    a.position = position;
    a.automatic = automatic;
    return a;
}

TutorialAction plug(const QString &type, const QString &socket, bool automatic = false)
{
    TutorialAction a;
    a.kind = Kind::Plug;
    a.loadType = type;
    a.target = socket;
    a.automatic = automatic;
    return a;
}

TutorialAction wire(const QString &from, const QString &to, double section = 10)
{
    TutorialAction a;
    a.kind = Kind::Wire;
    a.from = from;
    a.to = to;
    a.section = section;
    return a;
}

TutorialAction deleteWire(const QString &from, const QString &to)
{
    TutorialAction a;
    a.kind = Kind::DeleteWire;
    a.from = from;
    a.to = to;
    return a;
}

TutorialAction simple(Kind kind, const QString &target = {})
{
    TutorialAction a;
    a.kind = kind;
    a.target = target;
    return a;
}

TutorialAction turnOn(const QString &target)
{
    TutorialAction a = simple(Kind::Switch, target);
    a.on = true;
    return a;
}

TutorialAction waitFor(const QString &target, TutorialAction::Until until)
{
    TutorialAction a = simple(Kind::Wait, target);
    a.until = until;
    return a;
}

TutorialStep stepOf(const QList<TutorialAction> &actions)
{
    TutorialStep s;
    s.id = u"s"_s;
    s.title = u"T"_s;
    s.text = u"X"_s;
    s.actions = actions;
    return s;
}

QString addDevice(Project &project, const QString &preset, int module)
{
    for (const Preset &p : embeddedCatalog().presets) {
        if (p.id == preset)
            return project.addDevice(deviceFromPreset(p, 0, module));
    }
    return {};
}

QString addLoad(Project &project, const QString &type, QPointF position)
{
    return project.addLoad(loadFromType(*embeddedCatalog().loadType(type), position));
}

QString addWire(Project &project, const QString &from, const QString &to, double section)
{
    return project.addWire(Wire{ {},
                                 from,
                                 to,
                                 section,
                                 project.conductorFor(from, to),
                                 project.newWireLength(from, to) });
}

using UKind = UserAction::Kind;
using Reason = Refusal::Reason;

UserAction attempt(UKind kind)
{
    UserAction a;
    a.kind = kind;
    return a;
}

UserAction attemptPlaceDevice(const QString &preset, int module, int row = 0)
{
    UserAction a = attempt(UKind::PlaceDevice);
    a.preset = preset;
    a.module = module;
    a.row = row;
    return a;
}

UserAction attemptPlaceBusbar(const QString &preset, int module)
{
    UserAction a = attempt(UKind::PlaceBusbar);
    a.preset = preset;
    a.module = module;
    return a;
}

UserAction attemptBusbar(UKind kind, int module = 0)
{
    UserAction a = attempt(kind);
    a.id = u"b1"_s;
    a.module = module;
    return a;
}

UserAction attemptPlaceLoad(const QString &type, QPointF position, const QString &socket = {})
{
    UserAction a = attempt(UKind::PlaceLoad);
    a.loadType = type;
    a.position = position;
    a.socket = socket;
    return a;
}

UserAction attemptWire(UKind kind, const QString &from, const QString &to, double section)
{
    UserAction a = attempt(kind);
    a.from = from;
    a.to = to;
    a.section = section;
    return a;
}

UserAction attemptOn(UKind kind, const QString &id, bool on = true)
{
    UserAction a = attempt(kind);
    a.id = id;
    a.on = on;
    return a;
}

} // namespace

class TstTutorial : public QObject
{
    Q_OBJECT
private slots:
    void loadsEveryActionKind();
    void rejectsInvalidScript_data();
    void rejectsInvalidScript();
    void surgeOverWaitNeedsNoTarget();
    void init();
    void referencesResolve();
    void goToReplaysEarlierSteps();
    void goToStartsFromScratch();
    void learnerActionsTickOff();
    void automaticActionsRunWhenReached();
    void finishStepDoesTheRest();
    void waitRunsTimeUntilItHolds();
    void waitGivesUp();
    void finishStepStopsAtSave();
    void loadsOpenPartsList();
    void partsListOpenedTicksItOff();
    void partsListOpenedOnlyWhenNext();
    void finishStepPassesOpenPartsList();
    void partsListStepBeforeDone();
    void deleteWireAndReplacePerform();
    void placeDeviceMatchesPresetAndSlot();
    void placeLoadSnapsToItsSpot();
    void plugMatchesItsSocket();
    void wireIsCheckedAtBothClicks();
    void switchFaultReplaceMatchTarget();
    void deleteWireMatchesEnds();
    void lockedKinds_data();
    void lockedKinds();
    void otherKindsAreNotNow_data();
    void otherKindsAreNotNow();
    void refusesEngineeringEdits();
    void refusesBusbarActions();
    void waitAndDoneRefuseEverything();
    void embeddedScriptLoads();
    void everyTextIsRegistered();
    void everyStepReplays();
    void finishingEveryStepBuildsTheApartment();
    void demonstrationsHold();

private:
    [[nodiscard]] std::unique_ptr<Tutorial> tutorial(const QList<TutorialStep> &steps)
    {
        return std::make_unique<Tutorial>(steps, *m_project, *m_simulation);
    }
    // the first three steps of the replay scripts
    [[nodiscard]] QList<TutorialStep> replayScript() const
    {
        return { stepOf({ placeDevice(u"breaker-2p-c40"_s, 0) }),
                 stepOf({ wire(u"supply:L"_s, u"QF1:1"_s) }), stepOf({ turnOn(u"QF1"_s) }) };
    }

    std::unique_ptr<Project> m_project;
    std::unique_ptr<Simulation> m_simulation;
};

void TstTutorial::loadsEveryActionKind()
{
    const QStringList actions = {
        u"\"do\": \"placeDevice\", \"auto\": true, \"preset\": \"breaker-1p-c10\", \"module\": 2"_s,
        u"\"do\": \"placeLoad\", \"load\": \"ceiling-lamp\", \"x\": 0, \"y\": 270"_s,
        u"\"do\": \"plug\", \"load\": \"tv\", \"socket\": \"socket#1\""_s,
        u"\"do\": \"wire\", \"from\": \"QF1:2\", \"to\": \"supply:L\", \"section\": 10"_s,
        u"\"do\": \"deleteWire\", \"from\": \"nbar:1\", \"to\": \"ceiling-lamp#1:L\""_s,
        u"\"do\": \"switch\", \"target\": \"QF1\", \"on\": false"_s,
        u"\"do\": \"fault\", \"target\": \"tv#1\", \"fault\": \"leakage\""_s,
        u"\"do\": \"replace\", \"target\": \"tv#1\""_s,
        u"\"do\": \"surge\""_s,
        u"\"do\": \"wait\", \"target\": \"QF1\", \"until\": \"tripped\", \"cause\": \"overload\""_s,
        u"\"do\": \"save\""_s,
    };
    QString steps;
    for (const QString &a : actions)
        steps += (steps.isEmpty() ? u""_s : u","_s)
                + step(action(a), u"s%1"_s.arg(steps.count(u"\"id\""_s)));
    const TutorialLoad load = loadTutorial(script(steps), embeddedCatalog());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join('\n')));
    QCOMPARE(load.steps.size(), 11);
    QCOMPARE(load.steps[0].title, u"T"_s);
    QCOMPARE(load.steps[0].result, QString());

    using Kind = TutorialAction::Kind;
    const std::array kinds = { Kind::PlaceDevice, Kind::PlaceLoad, Kind::Plug,     Kind::Wire,
                               Kind::DeleteWire,  Kind::Switch,    Kind::SetFault, Kind::Replace,
                               Kind::Surge,       Kind::Wait,      Kind::Save };
    for (int i = 0; i < 11; ++i) {
        QCOMPARE(load.steps[i].actions.size(), 1);
        QCOMPARE(load.steps[i].actions[0].kind, kinds[i]);
    }
    const auto &a = [&](int i) -> const TutorialAction & { return load.steps[i].actions[0]; };
    QVERIFY(a(0).automatic);
    QVERIFY(!a(1).automatic);
    QCOMPARE(a(0).preset, u"breaker-1p-c10"_s);
    QCOMPARE(a(0).module, 2);
    QCOMPARE(a(1).loadType, u"ceiling-lamp"_s);
    QCOMPARE(a(1).position, QPointF(0, 270));
    QCOMPARE(a(2).loadType, u"tv"_s);
    QCOMPARE(a(2).target, u"socket#1"_s);
    QCOMPARE(a(3).from, u"QF1:2"_s);
    QCOMPARE(a(3).to, u"supply:L"_s);
    QCOMPARE(a(3).section, 10.0);
    QCOMPARE(a(4).from, u"nbar:1"_s);
    QVERIFY(a(3).on);
    QVERIFY(!a(5).on);
    QCOMPARE(a(5).target, u"QF1"_s);
    QCOMPARE(a(6).fault, Fault::Leakage);
    QCOMPARE(a(9).until, TutorialAction::Until::Tripped);
    QCOMPARE(a(9).cause, TripCause::Overload);
}

void TstTutorial::rejectsInvalidScript_data()
{
    QTest::addColumn<QByteArray>("json");
    QTest::addColumn<QString>("error");

    const auto one = [](const QString &body) { return script(step(action(body))); };
    QTest::newRow("version") << script(step(action(u"\"do\": \"surge\""_s)), 2)
                             << u"tutorial: version must be 1"_s;
    QTest::newRow("no title") << script(
            step(action(u"\"do\": \"surge\""_s), u"a"_s, u"\"text\": \"X\","_s))
                              << u"step 1: needs id, title and text"_s;
    QTest::newRow("duplicate id") << script(step(action(u"\"do\": \"surge\""_s), u"x"_s) + u","_s
                                            + step(action(u"\"do\": \"surge\""_s), u"x"_s))
                                  << u"step 2: duplicate id x"_s;
    QTest::newRow("unknown kind") << one(u"\"do\": \"jump\""_s)
                                  << u"step 1 action 1: unknown kind jump"_s;
    QTest::newRow("unknown preset")
            << one(u"\"do\": \"placeDevice\", \"preset\": \"nope\", \"module\": 0"_s)
            << u"step 1 action 1: unknown preset nope"_s;
    QTest::newRow("unknown load type")
            << one(u"\"do\": \"placeLoad\", \"load\": \"nope\", \"x\": 0, \"y\": 0"_s)
            << u"step 1 action 1: unknown load type nope"_s;
    QTest::newRow("bad section") << one(
            u"\"do\": \"wire\", \"from\": \"QF1:2\", \"to\": \"QF1:1\", \"section\": 3"_s)
                                 << u"step 1 action 1: section 3 is not a wire section"_s;
    QTest::newRow("wire ends") << one(u"\"do\": \"wire\", \"from\": \"QF1:2\", \"section\": 10"_s)
                               << u"step 1 action 1: needs from and to"_s;
    QTest::newRow("no target") << one(u"\"do\": \"switch\""_s)
                               << u"step 1 action 1: needs a target"_s;
    QTest::newRow("bad terminal ref")
            << one(u"\"do\": \"wire\", \"from\": \"QF1\", \"to\": \"QF1:1\", \"section\": 10"_s)
            << u"step 1 action 1: bad reference QF1"_s;
    QTest::newRow("bad object ref") << one(u"\"do\": \"switch\", \"target\": \"QF1:2\""_s)
                                    << u"step 1 action 1: bad reference QF1:2"_s;
    QTest::newRow("unknown fault")
            << one(u"\"do\": \"fault\", \"target\": \"QF1\", \"fault\": \"fire\""_s)
            << u"step 1 action 1: unknown fault fire"_s;
    QTest::newRow("unknown wait") << one(
            u"\"do\": \"wait\", \"target\": \"QF1\", \"until\": \"later\""_s)
                                  << u"step 1 action 1: unknown wait later"_s;
    QTest::newRow("unknown cause")
            << one(u"\"do\": \"wait\", \"target\": \"QF1\", \"until\": \"tripped\", "
                   "\"cause\": \"test\""_s)
            << u"step 1 action 1: unknown cause test"_s;
}

void TstTutorial::rejectsInvalidScript()
{
    QFETCH(QByteArray, json);
    QFETCH(QString, error);
    const TutorialLoad load = loadTutorial(json, embeddedCatalog());
    QVERIFY2(load.errors.join('\n').contains(error), qPrintable(load.errors.join('\n')));
}

void TstTutorial::surgeOverWaitNeedsNoTarget()
{
    TutorialLoad load
            = loadTutorial(script(step(action(u"\"do\": \"wait\", \"until\": \"surgeOver\""_s))),
                           embeddedCatalog());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join('\n')));
    QCOMPARE(load.steps.size(), 1);
    QCOMPARE(load.steps[0].actions.size(), 1);
    QCOMPARE(load.steps[0].actions[0].until, TutorialAction::Until::SurgeOver);

    load = loadTutorial(script(step(action(u"\"do\": \"wait\", \"until\": \"relayClosed\""_s))),
                        embeddedCatalog());
    QVERIFY2(load.errors.join('\n').contains(u"step 1 action 1: needs a target"_s),
             qPrintable(load.errors.join('\n')));
}

void TstTutorial::init()
{
    m_project = std::make_unique<Project>(embeddedCatalog());
    m_simulation = std::make_unique<Simulation>(*m_project);
}

void TstTutorial::referencesResolve()
{
    const QString qf1 = addDevice(*m_project, u"breaker-1p-c16"_s, 0);
    const QString qf2 = addDevice(*m_project, u"breaker-1p-c16"_s, 6);
    const QString lamp1 = addLoad(*m_project, u"ceiling-lamp"_s, { 0, 270 });
    addLoad(*m_project, u"ceiling-lamp"_s, { 45, 270 });
    addLoad(*m_project, u"socket"_s, { 94.5, 270 });
    const QString socket2 = addLoad(*m_project, u"socket"_s, { 175.5, 270 });
    const auto t = tutorial({});

    QCOMPARE(t->objectId(u"QF1"_s), qf1);
    QCOMPARE(t->objectId(u"QF2"_s), qf2);
    QCOMPARE(t->objectId(u"socket#2"_s), socket2);
    QCOMPARE(t->terminalId(u"ceiling-lamp#1:L"_s), lamp1 + u":L");
    QCOMPARE(t->terminalId(u"QF2:1"_s), qf2 + u":1");
    QCOMPARE(t->terminalId(u"supply:PE"_s), u"supply:PE"_s);
    QCOMPARE(t->terminalId(u"nbar:3"_s), u"nbar:3"_s);
    QCOMPARE(t->objectId(u"pebar"_s), u"pebar"_s);
    QCOMPARE(t->objectId(u"QF9"_s), QString());
    QCOMPARE(t->objectId(u"tv#1"_s), QString());
    QCOMPARE(t->terminalId(u"QF9:1"_s), QString());
}

void TstTutorial::goToReplaysEarlierSteps()
{
    const auto t = tutorial(replayScript());
    QVERIFY(t->goTo(2));
    QCOMPARE(m_project->devices().size(), 1);
    QCOMPARE(m_project->wires().size(), 1);
    QCOMPARE(m_project->wires().first().section, 10);
    QVERIFY(!m_simulation->isOn(u"d1"));
    QCOMPARE(t->step(), 2);
    QVERIFY(t->nextAction());
    QCOMPARE(t->nextAction()->kind, Kind::Switch);
}

void TstTutorial::goToStartsFromScratch()
{
    const auto t = tutorial(replayScript());
    QVERIFY(t->goTo(2));
    QVERIFY(t->finishStep());
    QVERIFY(m_simulation->isOn(u"d1"));
    QVERIFY(t->goTo(0));
    QVERIFY(m_project->devices().isEmpty());
    QVERIFY(m_project->wires().isEmpty());
    QVERIFY(m_simulation->switchedOn().isEmpty());
    QCOMPARE(m_simulation->elapsed(), 0.0);
    QCOMPARE(t->step(), 0);
}

void TstTutorial::learnerActionsTickOff()
{
    const auto t = tutorial(replayScript());
    QVERIFY(t->goTo(0));
    QVERIFY(!t->isStepDone());
    QSignalSpy progressed(t.get(), &Tutorial::progressed);
    addDevice(*m_project, u"breaker-2p-c40"_s, 0);
    QVERIFY(t->isStepDone());
    QCOMPARE(progressed.size(), 1);
    QVERIFY(!t->nextAction());
}

void TstTutorial::automaticActionsRunWhenReached()
{
    const auto t = tutorial({ stepOf(
            { placeLoad(u"socket"_s, { 94.5, 270 }, true), plug(u"tv"_s, u"socket#1"_s) }) });
    QSignalSpy progressed(t.get(), &Tutorial::progressed);
    QVERIFY(t->goTo(0));
    QCOMPARE(progressed.size(), 1);
    QCOMPARE(m_project->loads().size(), 1);
    QCOMPARE(t->nextAction()->kind, Kind::Plug);
}

void TstTutorial::finishStepDoesTheRest()
{
    addDevice(*m_project, u"breaker-2p-c40"_s, 0);
    const auto t
            = tutorial({ stepOf({ wire(u"supply:L"_s, u"QF1:1"_s), wire(u"supply:N"_s, u"QF1:3"_s),
                                  wire(u"QF1:2"_s, u"nbar:1"_s) }) });
    addWire(*m_project, u"supply:L"_s, u"d1:1"_s, 10);
    QVERIFY(!t->isStepDone());
    QSignalSpy progressed(t.get(), &Tutorial::progressed);
    QVERIFY(t->finishStep());
    QCOMPARE(progressed.size(), 1);
    QCOMPARE(m_project->wires().size(), 3);
    QVERIFY(t->isStepDone());
}

void TstTutorial::waitRunsTimeUntilItHolds()
{
    addDevice(*m_project, u"breaker-2p-c40"_s, 0);
    addDevice(*m_project, u"voltage-relay-63"_s, 2);
    addWire(*m_project, u"supply:L"_s, u"d1:1"_s, 10);
    addWire(*m_project, u"supply:N"_s, u"d1:3"_s, 10);
    addWire(*m_project, u"d1:2"_s, u"d2:1"_s, 10);
    addWire(*m_project, u"d1:4"_s, u"d2:N1"_s, 10);
    const auto t = tutorial({ stepOf(
            { turnOn(u"QF1"_s), waitFor(u"KV1"_s, TutorialAction::Until::RelayClosed) }) });
    QVERIFY(t->finishStep());
    QCOMPARE(m_simulation->relayState(u"d2"), RelayState::Closed);
    QVERIFY(m_simulation->elapsed() >= 5);
    QVERIFY(m_simulation->elapsed() <= 5.5);
    QVERIFY(t->isStepDone());
}

void TstTutorial::waitGivesUp()
{
    addDevice(*m_project, u"voltage-relay-63"_s, 2);
    const auto t = tutorial({ stepOf({ waitFor(u"KV1"_s, TutorialAction::Until::RelayClosed) }) });
    QVERIFY(!t->finishStep());
    QVERIFY(m_simulation->elapsed() >= TutorialMaxWait);
    QVERIFY(t->isStepDone());
}

void TstTutorial::finishStepStopsAtSave()
{
    const auto t = tutorial({ stepOf({ simple(Kind::Save) }) });
    QVERIFY(t->goTo(0));
    QVERIFY(t->finishStep());
    QVERIFY(!t->isStepDone());
    QCOMPARE(t->nextAction()->kind, Kind::Save);
}

void TstTutorial::loadsOpenPartsList()
{
    const TutorialLoad load = loadTutorial(
            script(step(action(u"\"do\": \"openPartsList\""_s), u"s1"_s)), embeddedCatalog());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join('\n')));
    QCOMPARE(load.steps.size(), 1);
    QCOMPARE(load.steps[0].actions.size(), 1);
    QCOMPARE(load.steps[0].actions[0].kind, Kind::OpenPartsList);
}

void TstTutorial::partsListOpenedTicksItOff()
{
    const auto t = tutorial({ stepOf({ simple(Kind::OpenPartsList), simple(Kind::Save) }) });
    QVERIFY(t->goTo(0));
    QCOMPARE(t->nextAction()->kind, Kind::OpenPartsList);
    QVERIFY(t->partsListOpened());
    QCOMPARE(t->nextAction()->kind, Kind::Save);
    QVERIFY(!t->partsListOpened());
}

void TstTutorial::partsListOpenedOnlyWhenNext()
{
    const auto t = tutorial({ stepOf({ turnOn(u"QF1"_s) }) });
    QVERIFY(t->goTo(0));
    QVERIFY(!t->partsListOpened());
    QCOMPARE(t->nextAction()->kind, Kind::Switch);
}

void TstTutorial::finishStepPassesOpenPartsList()
{
    const auto t = tutorial({ stepOf({ simple(Kind::OpenPartsList), simple(Kind::Save) }) });
    QVERIFY(t->goTo(0));
    QVERIFY(t->finishStep());
    QCOMPARE(t->nextAction()->kind, Kind::Save);
}

void TstTutorial::partsListStepBeforeDone()
{
    const QList<TutorialStep> &steps = embeddedTutorial();
    QCOMPARE(steps.size(), 19);
    QCOMPARE(steps[17].id, u"parts-list"_s);
    QCOMPARE(steps[17].actions.size(), 1);
    QCOMPARE(steps[17].actions[0].kind, Kind::OpenPartsList);
}

void TstTutorial::deleteWireAndReplacePerform()
{
    const auto t = tutorial(
            { stepOf({ placeLoad(u"socket"_s, { 94.5, 270 }),
                       wire(u"supply:L"_s, u"socket#1:L"_s, 2.5),
                       wire(u"supply:N"_s, u"socket#1:N"_s, 2.5), plug(u"tv"_s, u"socket#1"_s),
                       turnOn(u"tv#1"_s), simple(Kind::Surge),
                       waitFor(u"tv#1"_s, TutorialAction::Until::Burned),
                       waitFor({}, TutorialAction::Until::SurgeOver) }),
              stepOf({ simple(Kind::Replace, u"tv#1"_s) }),
              stepOf({ deleteWire(u"socket#1:L"_s, u"supply:L"_s) }) });
    QVERIFY(t->goTo(1));
    QVERIFY(m_simulation->isBurned(u"l2"));
    QVERIFY(t->finishStep());
    QVERIFY(!m_simulation->isBurned(u"l2"));
    QVERIFY(t->goTo(2));
    QCOMPARE(m_project->wires().size(), 2);
    QVERIFY(t->finishStep());
    QCOMPARE(m_project->wires().size(), 1);
}

void TstTutorial::placeDeviceMatchesPresetAndSlot()
{
    const auto t = tutorial({ stepOf({ placeDevice(u"breaker-2p-c40"_s, 0) }) });
    QVERIFY(t->goTo(0));
    UserAction a = attemptPlaceDevice(u"breaker-2p-c40"_s, 0);
    QCOMPARE(t->check(a).reason, Reason::None);
    a = attemptPlaceDevice(u"breaker-2p-c40"_s, 2);
    QCOMPARE(t->check(a).reason, Reason::WrongPlace);
    a = attemptPlaceDevice(u"breaker-2p-c40"_s, 0, 1);
    QCOMPARE(t->check(a).reason, Reason::WrongPlace);
    a = attemptPlaceDevice(u"breaker-1p-c10"_s, 0);
    QCOMPARE(t->check(a).reason, Reason::NotNow);
}

void TstTutorial::placeLoadSnapsToItsSpot()
{
    const auto t = tutorial({ stepOf({ placeLoad(u"ceiling-lamp"_s, { 0, 270 }) }) });
    QVERIFY(t->goTo(0));
    UserAction a = attemptPlaceLoad(u"ceiling-lamp"_s, { 10, 262 });
    QCOMPARE(t->check(a).reason, Reason::None);
    QCOMPARE(a.position, QPointF(0, 270));
    a = attemptPlaceLoad(u"ceiling-lamp"_s, { 60, 270 });
    QCOMPARE(t->check(a).reason, Reason::WrongPlace);
    a = attemptPlaceLoad(u"socket"_s, { 0, 270 });
    QCOMPARE(t->check(a).reason, Reason::NotNow);
}

void TstTutorial::plugMatchesItsSocket()
{
    const auto t = tutorial({ stepOf({ placeLoad(u"socket"_s, { 94.5, 270 }),
                                       placeLoad(u"socket"_s, { 175.5, 270 }) }),
                              stepOf({ plug(u"tv"_s, u"socket#1"_s) }) });
    QVERIFY(t->goTo(1));
    const QString socket1 = t->objectId(u"socket#1"_s);
    const QString socket2 = t->objectId(u"socket#2"_s);
    UserAction a = attemptPlaceLoad(u"tv"_s, {}, socket1);
    QCOMPARE(t->check(a).reason, Reason::None);
    a = attemptPlaceLoad(u"tv"_s, {}, socket2);
    QCOMPARE(t->check(a).reason, Reason::WrongPlace);
    a = attemptPlaceLoad(u"kettle"_s, {}, socket1);
    QCOMPARE(t->check(a).reason, Reason::NotNow);
    // The right appliance on bare floor: the ringed socket is the place.
    a = attemptPlaceLoad(u"tv"_s, { 300, 400 });
    QCOMPARE(t->check(a).reason, Reason::WrongPlace);
    a = attemptPlaceLoad(u"kettle"_s, { 300, 400 });
    QCOMPARE(t->check(a).reason, Reason::NotNow);
}

void TstTutorial::wireIsCheckedAtBothClicks()
{
    const auto t = tutorial({ stepOf({ placeDevice(u"breaker-2p-c40"_s, 0) }),
                              stepOf({ wire(u"supply:L"_s, u"QF1:1"_s) }) });
    QVERIFY(t->goTo(1));
    UserAction a = attemptWire(UKind::StartWire, u"d1:1"_s, {}, 10);
    QCOMPARE(t->check(a).reason, Reason::None);
    a = attemptWire(UKind::StartWire, u"supply:L"_s, {}, 10);
    QCOMPARE(t->check(a).reason, Reason::None);
    a = attemptWire(UKind::StartWire, u"supply:L"_s, {}, 2.5);
    Refusal r = t->check(a);
    QCOMPARE(r.reason, Reason::WrongSection);
    QCOMPARE(r.section, 10.0);
    a = attemptWire(UKind::StartWire, u"supply:N"_s, {}, 10);
    QCOMPARE(t->check(a).reason, Reason::WrongTerminal);
    a = attemptWire(UKind::AddWire, u"d1:1"_s, u"supply:L"_s, 10);
    QCOMPARE(t->check(a).reason, Reason::None);
    a = attemptWire(UKind::AddWire, u"supply:L"_s, u"d1:3"_s, 10);
    QCOMPARE(t->check(a).reason, Reason::WrongTerminal);
    a = attemptWire(UKind::AddWire, u"d1:1"_s, u"supply:L"_s, 6);
    r = t->check(a);
    QCOMPARE(r.reason, Reason::WrongSection);
    QCOMPARE(r.section, 10.0);
}

void TstTutorial::switchFaultReplaceMatchTarget()
{
    TutorialAction fault = simple(Kind::SetFault, u"tv#1"_s);
    fault.fault = Fault::Leakage;
    const QList<TutorialAction> setup
            = { placeLoad(u"socket"_s, { 94.5, 270 }), wire(u"supply:L"_s, u"socket#1:L"_s, 2.5),
                wire(u"supply:N"_s, u"socket#1:N"_s, 2.5), plug(u"tv"_s, u"socket#1"_s) };
    const auto t = tutorial({ stepOf(setup), stepOf({ turnOn(u"tv#1"_s) }), stepOf({ fault }),
                              stepOf({ turnOn(u"tv#1"_s), simple(Kind::Surge),
                                       waitFor(u"tv#1"_s, TutorialAction::Until::Burned),
                                       waitFor({}, TutorialAction::Until::SurgeOver) }),
                              stepOf({ simple(Kind::Replace, u"tv#1"_s) }) });
    const QString tv = u"l2"_s;
    const QString socket = u"l1"_s;
    QVERIFY(t->goTo(1));
    UserAction a = attemptOn(UKind::Switch, tv, true);
    QCOMPARE(t->check(a).reason, Reason::None);
    a = attemptOn(UKind::Switch, tv, false);
    QCOMPARE(t->check(a).reason, Reason::NotNow);
    a = attemptOn(UKind::Switch, socket, true);
    QCOMPARE(t->check(a).reason, Reason::NotNow);

    QVERIFY(t->goTo(2));
    a = attempt(UKind::SetFault);
    a.id = tv;
    a.fault = Fault::Leakage;
    QCOMPARE(t->check(a).reason, Reason::None);
    a.fault = Fault::None;
    QCOMPARE(t->check(a).reason, Reason::NotNow);
    a.fault = Fault::Leakage;
    a.id = socket;
    QCOMPARE(t->check(a).reason, Reason::NotNow);

    QVERIFY(t->goTo(4));
    a = attempt(UKind::Replace);
    a.id = tv;
    QCOMPARE(t->check(a).reason, Reason::None);
    a.id = socket;
    QCOMPARE(t->check(a).reason, Reason::NotNow);
}

void TstTutorial::deleteWireMatchesEnds()
{
    const auto t = tutorial(
            { stepOf({ placeDevice(u"breaker-2p-c40"_s, 0), wire(u"supply:L"_s, u"QF1:1"_s) }),
              stepOf({ deleteWire(u"QF1:1"_s, u"supply:L"_s) }) });
    QVERIFY(t->goTo(1));
    const QString bypass = m_project->wires().first().id;
    const QString other = addWire(*m_project, u"supply:N"_s, u"d1:2"_s, 10);
    QVERIFY(!other.isEmpty());
    UserAction a = attempt(UKind::DeleteWire);
    a.id = bypass;
    QCOMPARE(t->check(a).reason, Reason::None);
    a.id = other;
    QCOMPARE(t->check(a).reason, Reason::NotNow);
}

void TstTutorial::lockedKinds_data()
{
    QTest::addColumn<UKind>("kind");
    QTest::addColumn<bool>("saveNext");
    QTest::addColumn<Reason>("reason");
    QTest::newRow("new") << UKind::New << false << Reason::Locked;
    QTest::newRow("open") << UKind::Open << false << Reason::Locked;
    QTest::newRow("undo") << UKind::Undo << false << Reason::Locked;
    QTest::newRow("redo") << UKind::Redo << false << Reason::Locked;
    QTest::newRow("new at save") << UKind::New << true << Reason::Locked;
    QTest::newRow("save") << UKind::Save << false << Reason::Locked;
    QTest::newRow("save when next") << UKind::Save << true << Reason::None;
}

void TstTutorial::lockedKinds()
{
    QFETCH(UKind, kind);
    QFETCH(bool, saveNext);
    QFETCH(Reason, reason);
    const auto t = tutorial({ stepOf({ saveNext ? simple(Kind::Save) : turnOn(u"QF1"_s) }) });
    QVERIFY(t->goTo(0));
    UserAction a = attempt(kind);
    QCOMPARE(t->check(a).reason, reason);
}

void TstTutorial::otherKindsAreNotNow_data()
{
    QTest::addColumn<UKind>("kind");
    for (const auto &[name, kind] : { std::pair{ "moveDevice", UKind::MoveDevice },
                                      { "editDevice", UKind::EditDevice },
                                      { "deleteDevice", UKind::DeleteDevice },
                                      { "moveLoad", UKind::MoveLoad },
                                      { "editLoad", UKind::EditLoad },
                                      { "deleteLoad", UKind::DeleteLoad },
                                      { "editWire", UKind::EditWire },
                                      { "editEnclosure", UKind::EditEnclosure },
                                      { "pressTest", UKind::PressTest },
                                      { "surge", UKind::Surge },
                                      { "setPenBreak", UKind::SetPenBreak } })
        QTest::newRow(name) << kind;
}

void TstTutorial::otherKindsAreNotNow()
{
    QFETCH(UKind, kind);
    const auto t = tutorial({ stepOf({ placeDevice(u"breaker-2p-c40"_s, 0) }) });
    QVERIFY(t->goTo(0));
    UserAction a = attempt(kind);
    QCOMPARE(t->check(a).reason, Reason::NotNow);
}

void TstTutorial::refusesEngineeringEdits()
{
    const auto t = tutorial({ stepOf({ placeDevice(u"breaker-2p-c40"_s, 0) }) });
    QVERIFY(t->goTo(0));
    UserAction a = attempt(UKind::EditSupply);
    QCOMPARE(t->check(a).reason, Reason::NotNow);
    a = attempt(UKind::SetFaultResistance);
    a.id = u"l1"_s;
    QCOMPARE(t->check(a).reason, Reason::NotNow);
    a = attempt(UKind::EditDevice);
    QCOMPARE(t->check(a).reason, Reason::NotNow);
}

// No tutorial step expects a comb busbar: the tutorial panel keeps its jumper wires.
void TstTutorial::refusesBusbarActions()
{
    const auto t = tutorial(embeddedTutorial());
    for (int n = 0; n < 19; ++n) {
        QVERIFY2(t->goTo(n), qPrintable(u"step %1"_s.arg(n + 1)));
        for (UserAction a :
             { attemptPlaceBusbar(u"comb-busbar-1p"_s, 4), attemptBusbar(UKind::MoveBusbar, 5),
               attemptBusbar(UKind::EditBusbar), attemptBusbar(UKind::DeleteBusbar) })
            QVERIFY2(t->check(a).reason == Reason::NotNow,
                     qPrintable(u"step %1, kind %2"_s.arg(n + 1).arg(int(a.kind))));
    }
}

void TstTutorial::waitAndDoneRefuseEverything()
{
    const auto t = tutorial({ stepOf({ placeDevice(u"breaker-2p-c40"_s, 0) }),
                              stepOf({ waitFor(u"QF1"_s, TutorialAction::Until::RelayClosed) }),
                              stepOf({ placeDevice(u"breaker-1p-c10"_s, 2) }) });
    QVERIFY(t->goTo(1));
    QCOMPARE(t->nextAction()->kind, Kind::Wait);
    UserAction a = attemptOn(UKind::Switch, u"d1"_s, true);
    QCOMPARE(t->check(a).reason, Reason::NotNow);

    QVERIFY(t->goTo(0));
    QVERIFY(t->finishStep());
    QVERIFY(t->isStepDone());
    a = attemptPlaceDevice(u"breaker-2p-c40"_s, 0);
    QCOMPARE(t->check(a).reason, Reason::NotNow);
}

void TstTutorial::embeddedScriptLoads()
{
    QFile file(u":/tutorial/apartment.json"_s);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const TutorialLoad load = loadTutorial(file.readAll(), embeddedCatalog());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join('\n')));
    QStringList ids;
    for (const TutorialStep &s : load.steps)
        ids << s.id;
    QCOMPARE(ids,
             (QStringList{ u"panel"_s, u"main-breaker"_s, u"voltage-relay"_s, u"rcd"_s,
                           u"line-breakers"_s, u"feed"_s, u"relay-wiring"_s, u"lines"_s,
                           u"lighting"_s, u"sockets"_s, u"power-on"_s, u"overload"_s,
                           u"short-circuit"_s, u"leakage"_s, u"bypass"_s, u"repair"_s,
                           u"relay-at-work"_s, u"parts-list"_s, u"done"_s }));
}

void TstTutorial::everyTextIsRegistered()
{
    const QStringList registered = tutorialTranslationSources();
    const auto check
            = [&](const QString &text) { QVERIFY2(registered.contains(text), qPrintable(text)); };
    for (const TutorialStep &s : embeddedTutorial()) {
        check(s.title);
        check(s.text);
        if (!s.result.isEmpty())
            check(s.result);
    }
}

void TstTutorial::everyStepReplays()
{
    for (int n = 0; n < 19; ++n) {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        Tutorial t(embeddedTutorial(), project, simulation);
        QVERIFY2(t.goTo(n), qPrintable(u"step %1"_s.arg(n + 1)));
    }
}

void TstTutorial::finishingEveryStepBuildsTheApartment()
{
    const auto t = tutorial(embeddedTutorial());
    QVERIFY(t->goTo(0));
    for (int step = 0; step < 19; ++step) {
        QVERIFY2(t->finishStep(), qPrintable(u"step %1"_s.arg(step + 1)));
        if (step < 18)
            QVERIFY2(t->goTo(step + 1), qPrintable(u"step %1"_s.arg(step + 2)));
    }
    QVERIFY(t->nextAction());
    QCOMPARE(t->nextAction()->kind, Kind::Save);

    struct Expected
    {
        QString designation, preset;
        int module;
    };
    const QList<Expected> devices = {
        { u"QF1"_s, u"breaker-2p-c40"_s, 0 }, { u"KV1"_s, u"voltage-relay-63"_s, 2 },
        { u"QD1"_s, u"rcd-2p-40-30"_s, 4 },   { u"QF2"_s, u"breaker-1p-c10"_s, 6 },
        { u"QF3"_s, u"breaker-1p-c16"_s, 7 }, { u"QF4"_s, u"breaker-1p-c16"_s, 8 },
    };
    QCOMPARE(m_project->devices().size(), devices.size());
    for (const Expected &e : devices) {
        const PlacedDevice *device = m_project->device(t->objectId(e.designation));
        QVERIFY2(device, qPrintable(e.designation));
        const auto preset = std::ranges::find(embeddedCatalog().presets, e.preset, &Preset::id);
        QVERIFY(preset != embeddedCatalog().presets.end());
        PlacedDevice wanted = deviceFromPreset(*preset, 0, e.module);
        wanted.id = device->id;
        QVERIFY2(*device == wanted, qPrintable(e.designation));
    }

    const QSet<QString> bypass = { t->terminalId(u"QF1:2"_s), t->terminalId(u"QD1:1"_s) };
    QMap<double, int> sections;
    for (const Wire &w : m_project->wires()) {
        QVERIFY2(QSet<QString>({ w.from, w.to }) != bypass, qPrintable(w.id));
        ++sections[w.section];
    }
    QCOMPARE(m_project->wires().size(), 29);
    QCOMPARE(sections, (QMap<double, int>{ { 1.5, 6 }, { 2.5, 12 }, { 10, 11 } }));

    QMap<QString, int> types;
    for (const PlacedLoad &l : m_project->loads()) {
        ++types[l.type];
        QVERIFY2(!m_simulation->isBurned(l.id), qPrintable(l.id));
    }
    QCOMPARE(m_project->loads().size(), 11);
    QCOMPARE(types,
             (QMap<QString, int>{ { u"air-conditioner"_s, 1 },
                                  { u"ceiling-lamp"_s, 2 },
                                  { u"kettle"_s, 1 },
                                  { u"microwave"_s, 1 },
                                  { u"socket"_s, 4 },
                                  { u"tv"_s, 1 },
                                  { u"washing-machine"_s, 1 } }));
    const PlacedLoad *washer = m_project->load(t->objectId(u"washing-machine#1"_s));
    QVERIFY(washer);
    QCOMPARE(washer->socket, t->objectId(u"socket#4"_s));
    QVERIFY(!m_simulation->isOn(washer->id));
    QCOMPARE(m_simulation->relayState(t->objectId(u"KV1"_s)), RelayState::Closed);
}

void TstTutorial::demonstrationsHold()
{
    using EventKind = SimulationEvent::Kind;
    const auto t = tutorial(embeddedTutorial());
    QSignalSpy occurred(m_simulation.get(), &Simulation::occurred);
    // the first trip of the object since the spy was cleared; an empty event if none
    const auto tripOf = [&](const QString &reference) {
        for (const auto &args : occurred) {
            auto e = args.at(0).value<SimulationEvent>();
            if (e.kind == EventKind::Tripped && e.id == t->objectId(reference))
                return e;
        }
        return SimulationEvent{};
    };

    // step 12: overload
    QVERIFY(t->goTo(11));
    double switchedOn = -1;
    const auto connection = connect(m_simulation.get(), &Simulation::solved, this, [&] {
        const QString washer = t->objectId(u"washing-machine#1"_s);
        if (switchedOn < 0 && !washer.isEmpty() && m_simulation->isOn(washer))
            switchedOn = m_simulation->elapsed();
    });
    occurred.clear();
    QVERIFY(t->finishStep());
    disconnect(connection);
    SimulationEvent trip = tripOf(u"QF4"_s);
    QCOMPARE(trip.cause, TripCause::Overload);
    QVERIFY(switchedOn >= 0);
    const double tripAfter = trip.time - switchedOn;
    QVERIFY2(tripAfter >= 147 && tripAfter <= 180, qPrintable(QString::number(tripAfter)));

    // step 13: short circuit
    QVERIFY(t->goTo(12));
    const double faultAt = m_simulation->elapsed();
    occurred.clear();
    QVERIFY(t->finishStep());
    trip = tripOf(u"QF3"_s);
    QCOMPARE(trip.cause, TripCause::ShortCircuit);
    QCOMPARE(trip.time, faultAt);
    QVERIFY(tripOf(SupplyBreakerId.toString()).id.isEmpty());
    QCOMPARE(m_simulation->tripCause(SupplyBreakerId), TripCause::None);

    // step 14: leakage
    QVERIFY(t->goTo(13));
    occurred.clear();
    QVERIFY(t->finishStep());
    trip = tripOf(u"QD1"_s);
    QCOMPARE(trip.cause, TripCause::Leakage);

    // step 15: the bypassed relay
    QVERIFY(t->goTo(14));
    QVERIFY(t->finishStep());
    for (const QString &load : { u"ceiling-lamp#1"_s, u"ceiling-lamp#2"_s, u"tv#1"_s,
                                 u"air-conditioner#1"_s, u"microwave#1"_s })
        QVERIFY2(m_simulation->isBurned(t->objectId(load)), qPrintable(load));
    const QString kettle = t->objectId(u"kettle#1"_s);
    QVERIFY(!m_simulation->isBurned(kettle));
    QVERIFY(m_simulation->isEnergized(kettle));

    // step 17: the relay at work
    QVERIFY(t->goTo(16));
    occurred.clear();
    QVERIFY(t->finishStep());
    const QString kv1 = t->objectId(u"KV1"_s);
    bool surged = false;
    bool cutOff = false;
    for (const auto &args : occurred) {
        const auto e = args.at(0).value<SimulationEvent>();
        surged = surged || e.kind == EventKind::Surge;
        cutOff = cutOff || (surged && e.kind == EventKind::CutOff && e.id == kv1);
    }
    QVERIFY(cutOff);
    for (const PlacedLoad &l : m_project->loads())
        QVERIFY2(!m_simulation->isBurned(l.id), qPrintable(l.id));
    QVERIFY(!m_simulation->isSurging());
    QCOMPARE(m_simulation->relayState(kv1), RelayState::Closed);
}

QTEST_GUILESS_MAIN(TstTutorial)
#include "tst_tutorial.moc"
