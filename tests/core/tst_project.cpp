// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/project.h"

#include <QJsonObject>
#include <QSignalSpy>
#include <QtTest>

using namespace Qt::StringLiterals;

namespace {

PlacedDevice preset(const char *id, int row, int module)
{
    for (const Preset &p : embeddedCatalog().presets) {
        if (p.id == QLatin1StringView(id))
            return deviceFromPreset(p, row, module);
    }
    qFatal("unknown preset %s", id);
}

} // namespace

Q_DECLARE_METATYPE(PlacedDevice)
Q_DECLARE_METATYPE(Placement)

class TestProject : public QObject
{
    Q_OBJECT
private slots:
    void startsWithDefaultEnclosure();
    void deviceFromPresetCopiesTypePolesAndParameters();
    void ratingText();
    void residualTextOfDevices();
    void placement_data();
    void placement();
    void addAssignsStableIdsAndSignals();
    void restoresGivenIdAndNeverReusesIds();
    void explicitIdAdvancesTheCounter();
    void addWithIdInUseIsRefused();
    void addAtIndexRestoresOrder();
    void designationsFollowPosition();
    void designationsArePerPrefix();
    void updateDeviceRules();
    void enclosureRules();
    void settingTheCurrentEnclosureEmitsNothing();
    void removeUnknownIsRefused();
    void replaceTakesEverything();
    void threePhaseSupply();
    void replaceWithNewProjectRestartsIds();
};

void TestProject::startsWithDefaultEnclosure()
{
    Project project(embeddedCatalog());
    QCOMPARE(project.enclosure().id, u"enclosure-12"_s);
    QCOMPARE(project.modulesPerRow(), 12);
    QVERIFY(project.devices().isEmpty());
}

void TestProject::deviceFromPresetCopiesTypePolesAndParameters()
{
    const PlacedDevice d = preset("breaker-2p-c40", 0, 3);
    QCOMPARE(d.type, u"breaker"_s);
    QCOMPARE(d.poles, u"2P"_s);
    QCOMPARE(d.parameters, (QJsonObject{ { "curve", "C" }, { "ratedCurrent", 40 } }));
    QCOMPARE(d.row, 0);
    QCOMPARE(d.module, 3);
    QVERIFY(d.id.isEmpty());
}

void TestProject::ratingText()
{
    QCOMPARE(::ratingText(preset("breaker-1p-c16", 0, 0)), u"C16"_s);
    QCOMPARE(::ratingText(preset("rcd-2p-40-30", 0, 0)), u"40 A"_s);
    QCOMPARE(::ratingText(preset("rcbo-c16-30", 0, 0)), u"C16"_s);
}

void TestProject::residualTextOfDevices()
{
    PlacedDevice rcd = preset("rcd-2p-40-30", 0, 0);
    QCOMPARE(::residualText(rcd), u"30 mA"_s);
    rcd.parameters["residualCurrent"] = 100;
    QCOMPARE(::residualText(rcd), u"100 mA"_s);
    QCOMPARE(::residualText(preset("breaker-1p-c16", 0, 0)), QString());
}

void TestProject::placement_data()
{
    QTest::addColumn<PlacedDevice>("device");
    QTest::addColumn<Placement>("expected");

    const auto row = [](const char *name, const PlacedDevice &device, Placement expected) {
        QTest::newRow(name) << device << expected;
    };
    const auto edited = [](PlacedDevice d, const std::function<void(PlacedDevice &)> &edit) {
        edit(d);
        return d;
    };
    const PlacedDevice moved
            = edited(preset("breaker-2p-c40", 0, 3), [](PlacedDevice &d) { d.id = u"d1"_s; });
    row("left a", preset("breaker-1p-c16", 0, 0), Placement::Fits);
    row("left b", preset("breaker-1p-c16", 0, 1), Placement::Fits);
    row("on it a", preset("breaker-1p-c16", 0, 2), Placement::Overlaps);
    row("on it b", preset("breaker-1p-c16", 0, 3), Placement::Overlaps);
    row("right after", preset("breaker-1p-c16", 0, 4), Placement::Fits);
    row("2P half on", preset("breaker-2p-c40", 0, 1), Placement::Overlaps);
    row("last module", preset("breaker-1p-c16", 0, 11), Placement::Fits);
    row("past end", preset("breaker-2p-c40", 0, 11), Placement::PastRailEnd);
    row("negative module", preset("breaker-1p-c16", 0, -1), Placement::PastRailEnd);
    row("no such row", preset("breaker-1p-c16", 1, 0), Placement::NoRail);
    row("negative row", preset("breaker-1p-c16", -1, 0), Placement::NoRail);
    row("itself moved", moved, Placement::Fits);
    row("unknown variant",
        edited(preset("breaker-1p-c16", 0, 0), [](PlacedDevice &d) { d.poles = u"9P"_s; }),
        Placement::Invalid);
    row("unknown type",
        edited(preset("breaker-1p-c16", 0, 0), [](PlacedDevice &d) { d.type = u"fuse"_s; }),
        Placement::Invalid);
    row("rating not allowed",
        edited(preset("breaker-1p-c16", 0, 0),
               [](PlacedDevice &d) { d.parameters["ratedCurrent"] = 17; }),
        Placement::Invalid);
    row("missing parameter",
        edited(preset("breaker-1p-c16", 0, 0),
               [](PlacedDevice &d) { d.parameters.remove("curve"); }),
        Placement::Invalid);
}

void TestProject::placement()
{
    QFETCH(PlacedDevice, device);
    QFETCH(Placement, expected);
    Project project(embeddedCatalog());
    QCOMPARE(project.addDevice(preset("breaker-2p-c40", 0, 2)), u"d1"_s);
    QCOMPARE(project.placement(device), expected);
}

void TestProject::addAssignsStableIdsAndSignals()
{
    Project project(embeddedCatalog());
    QSignalSpy changed(&project, &Project::changed);
    QCOMPARE(project.addDevice(preset("breaker-1p-c16", 0, 0)), u"d1"_s);
    QCOMPARE(project.addDevice(preset("breaker-1p-c16", 0, 1)), u"d2"_s);
    QCOMPARE(changed.size(), 2);
    QCOMPARE(project.addDevice(preset("breaker-1p-c16", 0, 1)), QString());
    QCOMPARE(changed.size(), 2);
    QCOMPARE(project.devices().size(), 2);
}

void TestProject::restoresGivenIdAndNeverReusesIds()
{
    Project project(embeddedCatalog());
    project.addDevice(preset("breaker-1p-c16", 0, 0));
    project.addDevice(preset("breaker-1p-c16", 0, 1));
    const PlacedDevice saved = *project.device(u"d1");
    QVERIFY(project.removeDevice(u"d1"));
    QCOMPARE(project.addDevice(saved), u"d1"_s);
    QCOMPARE(*project.device(u"d1"), saved);
    QVERIFY(project.removeDevice(u"d2"));
    QCOMPARE(project.addDevice(preset("breaker-1p-c16", 0, 5)), u"d3"_s);
}

// A device loaded under its saved id must not get that id handed out again after a delete, or
// undoing the delete could no longer restore it.
void TestProject::explicitIdAdvancesTheCounter()
{
    Project project(embeddedCatalog());
    PlacedDevice loaded = preset("breaker-1p-c16", 0, 0);
    loaded.id = u"d7"_s;
    QCOMPARE(project.addDevice(loaded), u"d7"_s);
    QCOMPARE(project.addDevice(preset("breaker-1p-c16", 0, 1)), u"d8"_s);
    const PlacedDevice saved = *project.device(u"d7");
    QVERIFY(project.removeDevice(u"d7"));
    QCOMPARE(project.addDevice(preset("breaker-1p-c16", 0, 2)), u"d9"_s);
    QCOMPARE(project.addDevice(saved), u"d7"_s);
    QCOMPARE(project.addDevice(preset("breaker-1p-c16", 0, 3)), u"d10"_s);
}

void TestProject::addWithIdInUseIsRefused()
{
    Project project(embeddedCatalog());
    project.addDevice(preset("breaker-1p-c16", 0, 0));
    QSignalSpy changed(&project, &Project::changed);
    PlacedDevice clash = preset("breaker-1p-c16", 0, 5);
    clash.id = u"d1"_s;
    QCOMPARE(project.addDevice(clash), QString());
    QCOMPARE(project.devices().size(), 1);
    QCOMPARE(project.device(u"d1")->module, 0);
    QCOMPARE(changed.size(), 0);
}

void TestProject::addAtIndexRestoresOrder()
{
    Project project(embeddedCatalog());
    for (int module = 0; module < 3; ++module)
        project.addDevice(preset("breaker-1p-c16", 0, module));
    const QList<PlacedDevice> original = project.devices();
    QVERIFY(project.removeDevice(u"d2"));
    QSignalSpy changed(&project, &Project::changed);
    QCOMPARE(project.addDevice(original[1], 1), u"d2"_s);
    QCOMPARE(project.devices(), original);
    QCOMPARE(changed.size(), 1);

    QVERIFY(project.removeDevice(u"d2"));
    changed.clear();
    QCOMPARE(project.addDevice(original[1], 3), QString());
    QCOMPARE(project.addDevice(original[1], -2), QString());
    QCOMPARE(changed.size(), 0);
    QCOMPARE(project.addDevice(original[1], 2), u"d2"_s);
    QCOMPARE(project.devices().last().id, u"d2"_s);
}

void TestProject::designationsFollowPosition()
{
    Project project(embeddedCatalog());
    const QString b4 = project.addDevice(preset("breaker-1p-c10", 0, 4));
    const QString rcd = project.addDevice(preset("rcd-2p-40-30", 0, 2));
    const QString b0 = project.addDevice(preset("breaker-2p-c40", 0, 0));
    const QString rcbo = project.addDevice(preset("rcbo-c16-30", 0, 8));
    QCOMPARE(project.designation(b4), u"QF2"_s);
    QCOMPARE(project.designation(rcd), u"QD1"_s);
    QCOMPARE(project.designation(b0), u"QF1"_s);
    QCOMPARE(project.designation(rcbo), u"QFD1"_s);
    QCOMPARE(project.designation(u"nope"), QString());

    PlacedDevice moved = *project.device(b0);
    moved.module = 5;
    QVERIFY(project.updateDevice(moved));
    QCOMPARE(project.designation(b4), u"QF1"_s);
    QCOMPARE(project.designation(b0), u"QF2"_s);

    QVERIFY(project.removeDevice(b4));
    QCOMPARE(project.designation(b0), u"QF1"_s);

    QVERIFY(project.setEnclosure(u"enclosure-24"_s));
    QCOMPARE(project.addDevice(preset("breaker-1p-c16", 0, 11)).isEmpty(), false);
    const QString second = project.addDevice(preset("breaker-1p-c16", 1, 0));
    QCOMPARE(project.designation(second), u"QF3"_s);
}

// Types sharing a prefix are numbered together: a second breaker type would also be QF.
void TestProject::designationsArePerPrefix()
{
    Catalog catalog = embeddedCatalog();
    DeviceType otherBreaker = *catalog.deviceType(u"breaker");
    otherBreaker.id = u"breaker-other"_s;
    catalog.deviceTypes << otherBreaker;
    Project project(catalog);
    PlacedDevice first = preset("breaker-1p-c16", 0, 0);
    first.type = otherBreaker.id;
    const QString a = project.addDevice(first);
    const QString b = project.addDevice(preset("breaker-1p-c16", 0, 1));
    const QString rcd = project.addDevice(preset("rcd-2p-40-30", 0, 2));
    QVERIFY(!a.isEmpty() && !b.isEmpty() && !rcd.isEmpty());
    QCOMPARE(project.designation(a), u"QF1"_s);
    QCOMPARE(project.designation(b), u"QF2"_s);
    QCOMPARE(project.designation(rcd), u"QD1"_s);
}

void TestProject::updateDeviceRules()
{
    Project project(embeddedCatalog());
    project.addDevice(preset("breaker-1p-c16", 0, 4));
    project.addDevice(preset("breaker-1p-c16", 0, 7));
    QSignalSpy changed(&project, &Project::changed);

    PlacedDevice d = *project.device(u"d1");
    const PlacedDevice original = d;
    d.module = 7;
    QVERIFY(!project.updateDevice(d));
    QCOMPARE(*project.device(u"d1"), original);
    QCOMPARE(changed.size(), 0);

    d = original;
    d.parameters["ratedCurrent"] = 25;
    QVERIFY(project.updateDevice(d));
    QCOMPARE(changed.size(), 1);
    d.parameters["ratedCurrent"] = 17;
    QVERIFY(!project.updateDevice(d));
    QCOMPARE(changed.size(), 1);

    d = *project.device(u"d1");
    d.poles = u"2P"_s;
    QCOMPARE(project.placement(d), Placement::Fits);
    QVERIFY(project.updateDevice(d));
    QCOMPARE(project.moduleWidth(*project.device(u"d1")), 2);

    d = *project.device(u"d1");
    d.module = 6;
    d.poles = u"1P"_s;
    QVERIFY(project.updateDevice(d));
    d.poles = u"2P"_s;
    QCOMPARE(project.placement(d), Placement::Overlaps);
    QVERIFY(!project.updateDevice(d));

    d = *project.device(u"d1");
    d.module = 11;
    QVERIFY(project.updateDevice(d));
    d.poles = u"2P"_s;
    QCOMPARE(project.placement(d), Placement::PastRailEnd);
    QVERIFY(!project.updateDevice(d));

    PlacedDevice unknown = original;
    unknown.id = u"d99"_s;
    QVERIFY(!project.updateDevice(unknown));
}

void TestProject::enclosureRules()
{
    Project project(embeddedCatalog());
    QSignalSpy changed(&project, &Project::changed);
    QSignalSpy enclosureChanged(&project, &Project::enclosureChanged);
    QStringList order;
    connect(&project, &Project::changed, this, [&] { order << u"changed"_s; });
    connect(&project, &Project::enclosureChanged, this, [&] { order << u"enclosureChanged"_s; });
    QVERIFY(project.setEnclosure(u"enclosure-24"_s));
    QCOMPARE(order, (QStringList{ u"changed"_s, u"enclosureChanged"_s }));
    QCOMPARE(project.modulesPerRow(), 12);

    project.addDevice(preset("breaker-1p-c16", 1, 0));
    QVERIFY(!project.fitsEnclosure(u"enclosure-12"));
    QVERIFY(!project.fitsEnclosure(u"nope"));
    const qsizetype before = changed.size();
    QVERIFY(!project.setEnclosure(u"enclosure-12"_s));
    QCOMPARE(changed.size(), before);
    QCOMPARE(enclosureChanged.size(), 1);

    QVERIFY(project.removeDevice(u"d1"));
    project.addDevice(preset("breaker-1p-c16", 0, 0));
    QVERIFY(project.fitsEnclosure(u"enclosure-12"));
    QVERIFY(project.setEnclosure(u"enclosure-12"_s));
    QVERIFY(!project.setEnclosure(u"nope"_s));
}

void TestProject::settingTheCurrentEnclosureEmitsNothing()
{
    Project project(embeddedCatalog());
    QSignalSpy changed(&project, &Project::changed);
    QSignalSpy enclosureChanged(&project, &Project::enclosureChanged);
    QVERIFY(project.setEnclosure(u"enclosure-12"_s));
    QCOMPARE(changed.size(), 0);
    QCOMPARE(enclosureChanged.size(), 0);
}

void TestProject::removeUnknownIsRefused()
{
    Project project(embeddedCatalog());
    QSignalSpy changed(&project, &Project::changed);
    QVERIFY(!project.removeDevice(u"d1"));
    QCOMPARE(changed.size(), 0);
}

QTEST_APPLESS_MAIN(TestProject)
#include "tst_project.moc"

void TestProject::replaceTakesEverything()
{
    Project source(embeddedCatalog());
    QVERIFY(source.setEnclosure(u"enclosure-24"_s));
    PlacedDevice d7 = preset("breaker-1p-c10", 0, 0);
    d7.id = u"d7"_s;
    QCOMPARE(source.addDevice(d7), u"d7"_s);
    Wire w4{ u"w4"_s, u"supply:L"_s, u"d7:1"_s, 2.5, Conductor::L };
    QCOMPARE(source.addWire(w4), u"w4"_s);
    PlacedLoad l3 = loadFromType(*embeddedCatalog().loadType(u"ceiling-lamp"_s), QPointF(0, 400));
    l3.id = u"l3"_s;
    QCOMPARE(source.addLoad(l3), u"l3"_s);

    Project project(embeddedCatalog());
    QVERIFY(!project.addDevice(preset("breaker-1p-c16", 0, 0)).isEmpty());
    QSignalSpy changed(&project, &Project::changed);
    QSignalSpy enclosureChanged(&project, &Project::enclosureChanged);
    project.replace(source);

    QCOMPARE(project.enclosure().id, source.enclosure().id);
    QCOMPARE(project.devices(), source.devices());
    QCOMPARE(project.wires(), source.wires());
    QCOMPARE(project.loads(), source.loads());
    QCOMPARE(changed.size(), 1);
    QCOMPARE(enclosureChanged.size(), 1);
    QCOMPARE(project.addDevice(preset("breaker-1p-c10", 0, 4)), u"d8"_s);
}

void TestProject::threePhaseSupply()
{
    Project project(embeddedCatalog());
    QVERIFY(!project.threePhase());
    QCOMPARE(project.supply().id, QString::fromLatin1(Project::DefaultSupplyId));

    QSignalSpy changed(&project, &Project::changed);
    QVERIFY(!project.setSupply(u"nope"_s));
    QCOMPARE(changed.size(), 0);
    QVERIFY(project.setSupply(QString::fromLatin1(Project::DefaultSupplyId)));
    QCOMPARE(changed.size(), 0);

    QVERIFY(project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    QCOMPARE(changed.size(), 1);
    QVERIFY(project.threePhase());
    QCOMPARE(project.supplySettings().upstreamCurve, u"C"_s);
    QCOMPARE(project.supplySettings().upstreamRating, 32.0);
    QCOMPARE(project.terminalIds().mid(0, 5),
             (QStringList{ u"supply:L1"_s, u"supply:L2"_s, u"supply:L3"_s, u"supply:N"_s,
                           u"supply:PE"_s }));
    QCOMPARE(project.terminalRole(u"supply:L3"_s), std::optional<Conductor>(Conductor::L3));

    QVERIFY(!project.addDevice(preset("breaker-1p-c16", 0, 0)).isEmpty());
    QVERIFY(!project.setSupply(QString::fromLatin1(Project::DefaultSupplyId)));
    QVERIFY(project.threePhase());

    Project single(embeddedCatalog());
    QSignalSpy enclosureChanged(&single, &Project::enclosureChanged);
    single.replace(project);
    QVERIFY(single.threePhase());
    QCOMPARE(single.supplySettings(), project.supplySettings());
    QCOMPARE(enclosureChanged.size(), 1);
    Project back(embeddedCatalog());
    project.replace(back);
    QVERIFY(!project.threePhase());
    QCOMPARE(project.supplySettings(), back.supplySettings());
}

void TestProject::replaceWithNewProjectRestartsIds()
{
    Project project(embeddedCatalog());
    for (int i = 0; i < 3; ++i)
        QVERIFY(!project.addDevice(preset("breaker-1p-c10", 0, i * 2)).isEmpty());

    project.replace(Project(embeddedCatalog()));

    QVERIFY(project.devices().isEmpty());
    QCOMPARE(project.enclosure().id, QString::fromLatin1(Project::DefaultEnclosureId));
    QCOMPARE(project.addDevice(preset("breaker-1p-c10", 0, 0)), u"d1"_s);
    QCOMPARE(project.addWire(Wire{ {}, u"supply:L"_s, u"d1:1"_s, 2.5, Conductor::L }), u"w1"_s);
    PlacedLoad lamp = loadFromType(*embeddedCatalog().loadType(u"ceiling-lamp"_s), QPointF(0, 400));
    QCOMPARE(project.addLoad(lamp), u"l1"_s);
}
