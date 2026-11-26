// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/tutorial.h"

#include <QtTest>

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

} // namespace

class TstTutorial : public QObject
{
    Q_OBJECT
private slots:
    void loadsEveryActionKind();
    void rejectsInvalidScript_data();
    void rejectsInvalidScript();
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

QTEST_APPLESS_MAIN(TstTutorial)
#include "tst_tutorial.moc"
