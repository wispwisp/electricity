// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/simulation.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QtTest>

#include <array>
#include <functional>

using namespace Qt::StringLiterals;

Q_DECLARE_METATYPE(OpenResult::Status)

namespace {

PlacedLoad load(const char *type, QPointF pos)
{
    const LoadType *t = embeddedCatalog().loadType(QString::fromLatin1(type));
    if (!t)
        qFatal("unknown load type %s", type);
    return loadFromType(*t, pos);
}

PlacedDevice preset(const char *id, int row, int module)
{
    for (const Preset &p : embeddedCatalog().presets) {
        if (p.id == QLatin1StringView(id))
            return deviceFromPreset(p, row, module);
    }
    qFatal("unknown preset %s", id);
}

QByteArray smallFile()
{
    QFile f(QStringLiteral(TEST_DATA_DIR "/small.panel"));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("cannot open small.panel");
    return f.readAll();
}

// The small file with one change made to its JSON object.
QByteArray changed(const std::function<void(QJsonObject &)> &edit)
{
    QJsonObject root = QJsonDocument::fromJson(smallFile()).object();
    edit(root);
    return QJsonDocument(root).toJson();
}

// Sets root[list][index][key] to value, or removes the key if value is undefined.
void setField(QJsonObject &root, const QString &list, int index, const QString &key,
              const QJsonValue &value)
{
    QJsonArray items = root[list].toArray();
    QJsonObject item = items[index].toObject();
    if (value.isUndefined())
        item.remove(key);
    else
        item[key] = value;
    items[index] = item;
    root[list] = items;
}

void appendTo(QJsonObject &root, const QString &list, const QJsonObject &item)
{
    QJsonArray items = root[list].toArray();
    items.append(item);
    root[list] = items;
}

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void compareModels(const Project &a, const Project &b)
{
    QCOMPARE(a.enclosure().id, b.enclosure().id);
    QCOMPARE(a.devices(), b.devices());
    QCOMPARE(a.wires(), b.wires());
    QCOMPARE(a.loads(), b.loads());
}

} // namespace

class TestProjectFile : public QObject
{
    Q_OBJECT
private:
    void fill(Project &p, QStringList &on);
private slots:
    void roundTripKeepsDesignAndSwitches();
    void writesCurrentVersionFormat();
    void refuses_data();
    void refuses();
    void ignoresUnknownFields();
    void ignoresOnForSockets();
    void savesAndOpensCyrillicPath();
    void saveFailsWithoutFolder();
    void saveFailureKeepsExistingFile();
    void openMissingFileIsNotPanelFile();
    void opensVersion1Fixture();
    void opensVersion1FixtureWithDefaults();
    void opensVersion2Fixture();
    void opensVersion2Unchanged();
    void opensVersion3Fixture();
    void roundTripKeepsBusbars();
    void roundTripKeepsEngineeringValues();
    void relayIsNeverSavedOn();
    void roundTripKeepsRelaySettings();
    void roundTripsThreePhase();
    void roundTripKeepsHandDrawnPoints();
    void roundTripKeepsTheSide();
    void opensVersion4Fixture();
    void version4WiresAreOnTheFront();
    void opensVersion5Fixture();
};

// The appliance comes before its socket in loads().
void TestProjectFile::fill(Project &p, QStringList &on)
{
    QVERIFY(p.setEnclosure(u"enclosure-24"_s));
    QCOMPARE(p.addDevice(preset("breaker-1p-c16", 1, 2)), u"d1"_s);
    PlacedLoad tv = load("tv", { 400, 400 });
    QCOMPARE(p.addLoad(tv), u"l1"_s);
    QCOMPARE(p.addLoad(load("socket", { 0, 500 })), u"l2"_s);
    tv.id = u"l1"_s;
    tv.socket = u"l2"_s;
    tv.place = 2;
    QVERIFY(p.updateLoad(tv));
    const QString lamp = p.addLoad(load("ceiling-lamp", { 200, 500 }));
    QVERIFY(!lamp.isEmpty());
    Wire w;
    w.from = u"d1:2"_s;
    w.to = terminalId(lamp, u"L"_s);
    w.section = 1.5;
    w.length = 22.5;
    QVERIFY(!p.addWire(w).isEmpty());
    on = { u"d1"_s, lamp };
}

void TestProjectFile::roundTripKeepsDesignAndSwitches()
{
    Project source(embeddedCatalog());
    QStringList on;
    fill(source, on);

    Project copy(embeddedCatalog());
    const OpenResult r = readProject(writeProject(source, on), copy);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QVERIFY(r.reason.isEmpty());
    compareModels(source, copy);
    QCOMPARE(r.on, on);
    QCOMPARE(copy.addLoad(load("kettle", { 500, 0 })), u"l4"_s);
}

void TestProjectFile::writesCurrentVersionFormat()
{
    Project source(embeddedCatalog());
    QStringList on;
    fill(source, on);
    const QJsonObject o = QJsonDocument::fromJson(writeProject(source, on)).object();

    QCOMPARE(o["format"].toString(), u"electricity-panel"_s);
    QCOMPARE(o["version"].toInt(), 5);
    QCOMPARE(o["supply"].toObject()["type"].toString(), u"supply-1p"_s);
    QCOMPARE(o["enclosures"].toArray().size(), 1);
    QVERIFY(!o.contains(u"view"_s));

    const QJsonArray devices = o["devices"].toArray();
    QCOMPARE(devices.size(), 1);
    QVERIFY(devices[0].toObject()["on"].toBool());
    const QJsonArray loads = o["loads"].toArray();
    QCOMPARE(loads.size(), 3);
    const QJsonObject tv = loads[0].toObject();
    QCOMPARE(tv["socket"].toString(), u"l2"_s);
    QCOMPARE(tv["place"].toInt(), 2);
    QVERIFY(!tv.contains(u"on"_s));
    const QJsonObject socket = loads[1].toObject();
    QVERIFY(!socket.contains(u"socket"_s));
    QVERIFY(!socket.contains(u"place"_s));
    QVERIFY(!socket.contains(u"on"_s));
    QVERIFY(loads[2].toObject()["on"].toBool());
    QCOMPARE(o["wires"].toArray().size(), 1);

    const QStringList deviceKeys{ u"timeConstant"_s, u"relayUpper"_s, u"relayLower"_s,
                                  u"relayReconnectDelay"_s };
    const QStringList wireKeys{ u"material"_s, u"ampacity"_s, u"timeConstant"_s };
    for (const QString &key : deviceKeys)
        QVERIFY(!devices[0].toObject().contains(key));
    for (const QString &key : wireKeys)
        QVERIFY(!o["wires"].toArray()[0].toObject().contains(key));
    for (const QJsonValue l : loads)
        QVERIFY(!l.toObject().contains(u"powerFactor"_s));
    QCOMPARE(o["supply"].toObject().keys(), QStringList{ u"type"_s });
}

void TestProjectFile::refuses_data()
{
    QTest::addColumn<QByteArray>("data");
    QTest::addColumn<OpenResult::Status>("status");
    QTest::addColumn<QString>("prefix");

    using S = OpenResult::Status;
    const auto row = [](const char *name, const QByteArray &data, S status, const char *prefix) {
        QTest::newRow(name) << data << status << QString::fromLatin1(prefix);
    };
    const auto top = [](const QString &key, const QJsonValue &value) {
        return changed([&](QJsonObject &o) {
            if (value.isUndefined())
                o.remove(key);
            else
                o[key] = value;
        });
    };
    const auto field
            = [](const QString &list, int index, const QString &key, const QJsonValue &value) {
                  return changed([&](QJsonObject &o) { setField(o, list, index, key, value); });
              };
    const QJsonValue gone(QJsonValue::Undefined);

    row("not JSON", "{", S::NotPanelFile, "format");
    row("array", "[]", S::NotPanelFile, "format");
    row("wrong format", top(u"format"_s, u"x"_s), S::NotPanelFile, "format");
    row("no version", top(u"version"_s, gone), S::NotPanelFile, "version");
    row("version 0", top(u"version"_s, 0), S::NotPanelFile, "version");
    row("version 1.5", top(u"version"_s, 1.5), S::NotPanelFile, "version");
    row("newer", top(u"version"_s, 6), S::NewerVersion, "version");
    const QJsonObject bar{
        { "id", "b1" }, { "type", "comb-1p" }, { "row", 0 }, { "module", 0 }, { "modules", 2 }
    };
    const auto withBar = [&](const QString &key, const QJsonValue &value) {
        QJsonObject o = bar;
        if (value.isUndefined())
            o.remove(key);
        else
            o[key] = value;
        return top(u"busbars"_s, QJsonArray{ o });
    };
    row("busbars not an array", top(u"busbars"_s, u"x"_s), S::Refused,
        "busbars: missing or malformed field");
    row("busbar bad id", withBar(u"id"_s, u"x1"_s), S::Refused, "busbars[0]: bad id");
    row("busbar no row", withBar(u"row"_s, gone), S::Refused,
        "busbars[0]: missing or malformed field");
    row("busbar fractional modules", withBar(u"modules"_s, 2.5), S::Refused,
        "busbars[0]: missing or malformed field");
    row("busbar unknown type", withBar(u"type"_s, u"nope"_s), S::Refused,
        "busbars[0]: busbar is not valid here");
    row("unknown supply", top(u"supply"_s, QJsonObject{ { "type", "supply-9p" } }), S::Refused,
        "supply");
    row("two enclosures",
        top(u"enclosures"_s,
            QJsonArray{ QJsonObject{ { "type", "enclosure-12" } },
                        QJsonObject{ { "type", "enclosure-12" } } }),
        S::Refused, "enclosures");
    row("unknown enclosure",
        top(u"enclosures"_s, QJsonArray{ QJsonObject{ { "type", "enclosure-99" } } }), S::Refused,
        "enclosures");
    row("unknown device type", field(u"devices"_s, 0, u"type"_s, u"relay"_s), S::Refused,
        "devices[0]");
    row("row as text", field(u"devices"_s, 0, u"row"_s, u"0"_s), S::Refused, "devices[0]");
    row("row 0.5", field(u"devices"_s, 0, u"row"_s, 0.5), S::Refused, "devices[0]");
    row("device id x1", field(u"devices"_s, 0, u"id"_s, u"x1"_s), S::Refused, "devices[0]");
    row("device id d0", field(u"devices"_s, 0, u"id"_s, u"d0"_s), S::Refused, "devices[0]");
    row("overlapping device", changed([](QJsonObject &o) {
            appendTo(o, u"devices"_s,
                     QJsonObject{ { "id", "d2" },
                                  { "type", "breaker" },
                                  { "poles", "1P" },
                                  { "parameters",
                                    QJsonObject{ { "curve", "C" }, { "ratedCurrent", 16 } } },
                                  { "row", 0 },
                                  { "module", 0 } });
        }),
        S::Refused, "devices[1]");
    row("duplicate id", changed([](QJsonObject &o) {
            appendTo(o, u"devices"_s,
                     QJsonObject{ { "id", "d1" },
                                  { "type", "breaker" },
                                  { "poles", "1P" },
                                  { "parameters",
                                    QJsonObject{ { "curve", "C" }, { "ratedCurrent", 16 } } },
                                  { "row", 0 },
                                  { "module", 4 } });
        }),
        S::Refused, "devices[1]");
    row("unknown load type", field(u"loads"_s, 0, u"type"_s, u"fridge-xyz"_s), S::Refused,
        "loads[0]");
    row("load id d9", field(u"loads"_s, 0, u"id"_s, u"d9"_s), S::Refused, "loads[0]");
    row("plug into non-socket", field(u"loads"_s, 1, u"socket"_s, u"d1"_s), S::Refused, "loads[1]");
    row("socket without place", field(u"loads"_s, 1, u"place"_s, gone), S::Refused, "loads[1]");
    row("no devices key", top(u"devices"_s, gone), S::Refused, "devices");
    row("missing terminal", field(u"wires"_s, 0, u"to"_s, u"d1:9"_s), S::Refused, "wires[0]");
    row("length 0", field(u"wires"_s, 0, u"length"_s, 0), S::Refused, "wires[0]");
    row("length -1", field(u"wires"_s, 0, u"length"_s, -1), S::Refused, "wires[0]");
    row("length 500.5", field(u"wires"_s, 0, u"length"_s, 500.5), S::Refused, "wires[0]");
    row("unknown conductor", field(u"wires"_s, 0, u"conductor"_s, u"X"_s), S::Refused, "wires[0]");
    row("device time constant 0", field(u"devices"_s, 0, u"timeConstant"_s, 0), S::Refused,
        "devices[0]");
    row("relay upper as text", field(u"devices"_s, 0, u"relayUpper"_s, u"x"_s), S::Refused,
        "devices[0]");
    row("relay lower 100", field(u"devices"_s, 0, u"relayLower"_s, 100), S::Refused, "devices[0]");
    row("wire material gold", field(u"wires"_s, 0, u"material"_s, u"gold"_s), S::Refused,
        "wires[0]");
    row("aluminium on 1.5 mm2", changed([](QJsonObject &o) {
            setField(o, u"wires"_s, 0, u"section"_s, 1.5);
            setField(o, u"wires"_s, 0, u"material"_s, u"aluminium"_s);
        }),
        S::Refused, "wires[0]");
    const auto point = [](const QJsonValue &x) { return QJsonArray{ x, 2 }; };
    row("points as text", field(u"wires"_s, 0, u"points"_s, u"x"_s), S::Refused, "wires[0]");
    row("point of one number", field(u"wires"_s, 0, u"points"_s, QJsonArray{ QJsonArray{ 1 } }),
        S::Refused, "wires[0]");
    row("point with text", field(u"wires"_s, 0, u"points"_s, QJsonArray{ QJsonArray{ 1, "2" } }),
        S::Refused, "wires[0]");
    row("point of three numbers",
        field(u"wires"_s, 0, u"points"_s, QJsonArray{ QJsonArray{ 1, 2, 3 } }), S::Refused,
        "wires[0]");
    row("501 points",
        field(u"wires"_s, 0, u"points"_s,
              [&] {
                  QJsonArray points;
                  for (int i = 0; i <= MaxWirePoints; ++i)
                      points.append(point(1));
                  return points;
              }()),
        S::Refused, "wires[0]");
    row("point beyond 10000", field(u"wires"_s, 0, u"points"_s, QJsonArray{ point(10001) }),
        S::Refused, "wires[0]");
    row("started automatic without points", field(u"wires"_s, 0, u"startedAutomatic"_s, true),
        S::Refused, "wires[0]");
    row("started automatic as text", changed([&](QJsonObject &o) {
            setField(o, u"wires"_s, 0, u"points"_s, QJsonArray{ point(1) });
            setField(o, u"wires"_s, 0, u"startedAutomatic"_s, u"yes"_s);
        }),
        S::Refused, "wires[0]");
    row("back without points", field(u"wires"_s, 0, u"back"_s, true), S::Refused, "wires[0]");
    row("back as text", changed([&](QJsonObject &o) {
            setField(o, u"wires"_s, 0, u"points"_s, QJsonArray{ point(1) });
            setField(o, u"wires"_s, 0, u"back"_s, u"yes"_s);
        }),
        S::Refused, "wires[0]");
    row("wire ampacity as text", field(u"wires"_s, 0, u"ampacity"_s, u"x"_s), S::Refused,
        "wires[0]");
    row("load power factor 0.3", field(u"loads"_s, 0, u"powerFactor"_s, 0.3), S::Refused,
        "loads[0]");
    row("supply voltage 400",
        top(u"supply"_s, QJsonObject{ { "type", "supply-1p" }, { "voltage", 400 } }), S::Refused,
        "supply");
    row("upstream curve K",
        top(u"supply"_s,
            QJsonObject{ { "type", "supply-1p" },
                         { "upstreamBreaker",
                           QJsonObject{ { "curve", "K" }, { "ratedCurrent", 50 } } } }),
        S::Refused, "supply");
}

void TestProjectFile::refuses()
{
    QFETCH(QByteArray, data);
    QFETCH(OpenResult::Status, status);
    QFETCH(QString, prefix);

    Project project(embeddedCatalog());
    const OpenResult r = readProject(data, project);
    QCOMPARE(r.status, status);
    QVERIFY2(r.reason.startsWith(prefix), qPrintable(r.reason));
}

void TestProjectFile::ignoresUnknownFields()
{
    const QByteArray data = changed([](QJsonObject &o) {
        o["extra"] = 1;
        o["supply"] = QJsonObject{ { "type", "supply-1p" }, { "extra", true } };
        o["enclosures"] = QJsonArray{ QJsonObject{ { "type", "enclosure-12" }, { "extra", 1 } } };
        for (const QString &list : { u"devices"_s, u"loads"_s, u"wires"_s })
            setField(o, list, 0, u"extra"_s, u"x"_s);
    });
    Project project(embeddedCatalog());
    const OpenResult r = readProject(data, project);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QCOMPARE(project.devices().size(), 1);
    QCOMPARE(project.loads().size(), 2);
    QCOMPARE(project.wires().size(), 1);
}

void TestProjectFile::ignoresOnForSockets()
{
    const QByteArray data
            = changed([](QJsonObject &o) { setField(o, u"loads"_s, 0, u"on"_s, true); });
    Project project(embeddedCatalog());
    const OpenResult r = readProject(data, project);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QCOMPARE(r.on, QStringList{ u"d1"_s });
}

void TestProjectFile::savesAndOpensCyrillicPath()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Project source(embeddedCatalog());
    QStringList on;
    fill(source, on);
    const QString path = dir.filePath(u"щит кухня.panel"_s);

    QString error;
    QVERIFY2(saveProject(path, source, on, error), qPrintable(error));

    Project copy(embeddedCatalog());
    const OpenResult r = openProject(path, copy);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    compareModels(source, copy);
    QCOMPARE(r.on, on);
}

void TestProjectFile::saveFailsWithoutFolder()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Project project(embeddedCatalog());
    QString error;
    QVERIFY(!saveProject(dir.filePath(u"missing/a.panel"_s), project, {}, error));
    QVERIFY(!error.isEmpty());
}

void TestProjectFile::saveFailureKeepsExistingFile()
{
#ifdef Q_OS_WIN
    QSKIP("Folder permissions work differently on Windows");
#endif
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"a.panel"_s);
    Project first(embeddedCatalog());
    QString error;
    QVERIFY2(saveProject(path, first, {}, error), qPrintable(error));
    const QByteArray before = readAll(path);
    QVERIFY(!before.isEmpty());

    const QFileDevice::Permissions original = QFile::permissions(dir.path());
    QVERIFY(QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    // Running as root, the folder stays writable.
    QFile probe(dir.filePath(u"probe"_s));
    const bool writable = probe.open(QIODevice::WriteOnly);
    probe.close();
    probe.remove();
    if (writable) {
        QFile::setPermissions(dir.path(), original);
        QSKIP("The folder is writable despite being read-only");
    }

    Project second(embeddedCatalog());
    QVERIFY(second.setEnclosure(u"enclosure-24"_s));
    const bool saved = saveProject(path, second, {}, error);
    QFile::setPermissions(dir.path(), original);
    QVERIFY(!saved);
    QVERIFY(!error.isEmpty());
    QCOMPARE(readAll(path), before);
}

void TestProjectFile::openMissingFileIsNotPanelFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Project project(embeddedCatalog());
    const OpenResult r = openProject(dir.filePath(u"none.panel"_s), project);
    QCOMPARE(r.status, OpenResult::Status::NotPanelFile);
    QVERIFY(!r.reason.isEmpty());
}

// The saved tutorial panel must open in every later version of the app (ADR 0010). Each new file
// version adds its own fixture and a test like this one.
void TestProjectFile::opensVersion1Fixture()
{
    Project project(embeddedCatalog());
    const OpenResult r = openProject(TEST_DATA_DIR "/v1-tutorial.panel"_L1, project);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QCOMPARE(r.on, (QStringList{ u"d1"_s, u"d2"_s, u"d3"_s, u"l1"_s }));

    const QList<PlacedDevice> &devices = project.devices();
    QCOMPARE(devices.size(), 5);
    QCOMPARE(devices[0].id, u"d1"_s);
    QCOMPARE(devices[0].type, u"breaker"_s);
    QCOMPARE(devices[0].poles, u"2P"_s);
    QCOMPARE(devices[0].parameters, (QJsonObject{ { "curve", "C" }, { "ratedCurrent", 40 } }));
    QCOMPARE(devices[0].row, 0);
    QCOMPARE(devices[0].module, 0);
    QCOMPARE(devices[1].id, u"d2"_s);
    QCOMPARE(devices[1].type, u"rcd"_s);
    QCOMPARE(devices[1].module, 2);
    QCOMPARE(devices[2].id, u"d3"_s);
    QCOMPARE(devices[2].parameters["curve"].toString(), u"C"_s);
    QCOMPARE(devices[2].parameters["ratedCurrent"].toInt(), 10);
    QCOMPARE(devices[2].module, 4);
    for (int i = 3; i < 5; ++i) {
        QCOMPARE(devices[i].parameters["ratedCurrent"].toInt(), 16);
        QCOMPARE(devices[i].row, 0);
        QCOMPARE(devices[i].module, i + 2);
    }

    const QList<PlacedLoad> &loads = project.loads();
    QCOMPARE(loads.size(), 10);
    QCOMPARE(project.loadNumber(u"l2"), 2);
    struct Plugged
    {
        int index;
        const char *type;
        const char *socket;
        int place;
    };
    const std::array<Plugged, 4> plugged{ { { 6, "tv", "l3", 1 },
                                            { 7, "air-conditioner", "l4", 1 },
                                            { 8, "kettle", "l5", 1 },
                                            { 9, "microwave", "l5", 2 } } };
    for (const auto &p : plugged) {
        QCOMPARE(loads[p.index].id, u"l%1"_s.arg(p.index + 1));
        QCOMPARE(loads[p.index].type, QString::fromLatin1(p.type));
        QCOMPARE(loads[p.index].socket, QString::fromLatin1(p.socket));
        QCOMPARE(loads[p.index].place, p.place);
    }

    const QList<Wire> &wires = project.wires();
    QCOMPARE(wires.size(), 27);
    QCOMPARE(wires[0].from, u"supply:L"_s);
    QCOMPARE(wires[0].to, u"d1:1"_s);
    QCOMPARE(wires[0].section, 10.0);
    QCOMPARE(wires[0].conductor, Conductor::L);
    QCOMPARE(wires[0].length, 0.3);
}

void TestProjectFile::opensVersion1FixtureWithDefaults()
{
    Project project(embeddedCatalog());
    QCOMPARE(openProject(TEST_DATA_DIR "/v1-tutorial.panel"_L1, project).status,
             OpenResult::Status::Opened);
    QCOMPARE(project.supplySettings(), project.defaultSupplySettings());
    for (const PlacedDevice &d : project.devices()) {
        QVERIFY(!d.timeConstant && !d.relayUpper && !d.relayLower && !d.relayReconnectDelay);
    }
    for (const Wire &w : project.wires()) {
        QCOMPARE(w.material, Material::Copper);
        QVERIFY(!w.ampacity && !w.timeConstant);
    }
    for (const PlacedLoad &l : project.loads())
        QCOMPARE(l.powerFactor, 1.0);
}

void TestProjectFile::opensVersion2Fixture()
{
    Project project(embeddedCatalog());
    const OpenResult r = openProject(TEST_DATA_DIR "/v2-engineering.panel"_L1, project);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QCOMPARE(project.devices().size(), 5);
    QCOMPARE(project.loads().size(), 10);
    QCOMPARE(project.wires().size(), 27);

    const PlacedDevice &qf3 = project.devices()[3];
    QCOMPARE(qf3.id, u"d4"_s);
    QCOMPARE(qf3.parameters["curve"].toString(), u"B"_s);
    QCOMPARE(qf3.timeConstant, std::optional<double>(40));
    for (const PlacedDevice &d : project.devices()) {
        if (d.id != u"d4"_s)
            QVERIFY(!d.timeConstant);
    }

    for (const Wire &w : project.wires()) {
        if (w.id == u"w16"_s || w.id == u"w17"_s) {
            QCOMPARE(w.section, 2.5);
            QCOMPARE(w.material, Material::Aluminium);
            QCOMPARE(w.ampacity, std::optional<double>(18));
        } else {
            QCOMPARE(w.material, Material::Copper);
            QVERIFY(!w.ampacity);
        }
        QVERIFY(!w.timeConstant);
    }

    for (const PlacedLoad &l : project.loads())
        QCOMPARE(l.powerFactor, l.id == u"l9"_s ? 0.95 : 1.0);
    QCOMPARE(project.loads()[8].type, u"kettle"_s);

    const SupplySettings s = project.supplySettings();
    QCOMPARE(s.voltage, 220.0);
    QCOMPARE(s.impedance, 1.5);
    QCOMPARE(s.upstreamCurve, u"C"_s);
    QCOMPARE(s.upstreamRating, 40.0);
}

void TestProjectFile::opensVersion2Unchanged()
{
    Project project(embeddedCatalog());
    QVERIFY(openProject(TEST_DATA_DIR "/v2-engineering.panel"_L1, project).status
            == OpenResult::Status::Opened);
    QVERIFY(project.busbars().isEmpty());
    QCOMPARE(project.devices().size(), 5);
    QCOMPARE(project.loads().size(), 10);
    QCOMPARE(project.wires().size(), 27);
    const QJsonObject o = QJsonDocument::fromJson(writeProject(project, {})).object();
    QCOMPARE(o["version"].toInt(), 5);
    QVERIFY(o["busbars"].toArray().isEmpty());
}

void TestProjectFile::opensVersion3Fixture()
{
    Project project(embeddedCatalog());
    const OpenResult r = openProject(TEST_DATA_DIR "/v3-busbars.panel"_L1, project);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QCOMPARE(project.devices().size(), 5);
    QCOMPARE(project.loads().size(), 10);
    QCOMPARE(project.wires().size(), 27);
    QCOMPARE(project.busbars().size(), 1);
    QCOMPARE(project.busbars()[0].modules, 2);
}

void TestProjectFile::roundTripKeepsBusbars()
{
    Project source(embeddedCatalog());
    QVERIFY(source.setEnclosure(u"enclosure-24"_s));
    QCOMPARE(source.addDevice(preset("breaker-1p-c16", 0, 0)), u"d1"_s);
    QCOMPARE(source.addDevice(preset("breaker-1p-c16", 0, 1)), u"d2"_s);
    QCOMPARE(source.addBusbar(Busbar{ {}, u"comb-1p"_s, 0, 0, 2 }), u"b1"_s);
    double x = 200;
    for (const QString &terminal : { u"d1:1"_s, u"d2:1"_s }) {
        const QString lamp = source.addLoad(load("ceiling-lamp", { x += 200, 500 }));
        QVERIFY(!lamp.isEmpty());
        Wire w;
        w.from = terminal;
        w.to = terminalId(lamp, u"L"_s);
        w.section = 1.5;
        w.length = 5;
        QVERIFY(!source.addWire(w).isEmpty());
    }

    const QJsonObject o = QJsonDocument::fromJson(writeProject(source, {})).object();
    QCOMPARE(o["busbars"].toArray().size(), 1);
    QCOMPARE(o["busbars"].toArray()[0].toObject()["modules"].toInt(), 2);

    Project copy(embeddedCatalog());
    const OpenResult r = readProject(writeProject(source, {}), copy);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QCOMPARE(copy.busbars(), source.busbars());
    compareModels(source, copy);
    QCOMPARE(copy.addBusbar(Busbar{ {}, u"comb-1p"_s, 0, 2, 2 }), u"b2"_s);
}

void TestProjectFile::roundTripKeepsEngineeringValues()
{
    Project source(embeddedCatalog());
    QStringList on;
    fill(source, on);
    PlacedDevice d = source.devices()[0];
    d.timeConstant = 30;
    QVERIFY(source.updateDevice(d));
    Wire w = source.wires()[0];
    w.section = 2.5;
    w.material = Material::Aluminium;
    w.ampacity = 18;
    w.timeConstant = 60;
    QVERIFY(source.updateWire(w));
    PlacedLoad l = source.loads()[0];
    l.powerFactor = 0.8;
    QVERIFY(source.updateLoad(l));
    QVERIFY(source.setSupplySettings({ 210, 1.2, u"B"_s, 40 }));

    Project copy(embeddedCatalog());
    const OpenResult r = readProject(writeProject(source, on), copy);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    compareModels(source, copy);
    QCOMPARE(copy.supplySettings(), source.supplySettings());
    QCOMPARE(copy.devices()[0].timeConstant, std::optional<double>(30));
    QCOMPARE(copy.wires()[0].material, Material::Aluminium);
    QCOMPARE(copy.loads()[0].powerFactor, 0.8);
}

void TestProjectFile::roundTripsThreePhase()
{
    Project source(embeddedCatalog());
    QVERIFY(source.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    QVERIFY(source.setSupplySettings({ 235, 0.2, u"B"_s, 25 }));
    const std::array<std::pair<QString, Conductor>, 3> feeds{ { { u"supply:L1"_s, Conductor::L1 },
                                                                { u"supply:L2"_s, Conductor::L2 },
                                                                { u"supply:L3"_s,
                                                                  Conductor::L3 } } };
    int module = 0;
    for (const auto &[terminal, conductor] : feeds) {
        const QString id = source.addDevice(preset("breaker-1p-c16", 0, module++));
        QVERIFY(!id.isEmpty());
        QVERIFY(!source.addWire(Wire{ {}, terminal, id + u":1"_s, 2.5, conductor }).isEmpty());
    }

    const QByteArray data = writeProject(source, {});
    const QJsonObject o = QJsonDocument::fromJson(data).object();
    QCOMPARE(o["version"].toInt(), 5);
    QCOMPARE(o["wires"].toArray()[2].toObject()["conductor"].toString(), u"L3"_s);

    Project copy(embeddedCatalog());
    QCOMPARE(readProject(data, copy).status, OpenResult::Status::Opened);
    QVERIFY(copy.threePhase());
    QCOMPARE(copy.supplySettings(), source.supplySettings());
    compareModels(source, copy);
    QCOMPARE(copy.wires()[1].conductor, Conductor::L2);
}

void TestProjectFile::roundTripKeepsHandDrawnPoints()
{
    Project source(embeddedCatalog());
    QVERIFY(source.setEnclosure(u"enclosure-24"_s));
    for (int i = 0; i < 3; ++i) {
        const QString device = source.addDevice(preset("breaker-1p-c16", 0, i));
        const QString lamp = source.addLoad(load("ceiling-lamp", { 200.0 * i, 500 }));
        QVERIFY(!device.isEmpty() && !lamp.isEmpty());
        Wire w;
        w.from = device + u":2"_s;
        w.to = terminalId(lamp, u"L"_s);
        w.section = 1.5;
        w.length = 5;
        if (i > 0)
            w.points = QList<QPointF>();
        if (i == 2) {
            w.points = QList<QPointF>{ { 40.5, 144 }, { 80, 144 }, { 80, 162.5 } };
            w.startedAutomatic = true;
        }
        QVERIFY(!source.addWire(w).isEmpty());
    }

    const QByteArray data = writeProject(source, {});
    const QJsonArray wires = QJsonDocument::fromJson(data).object()["wires"].toArray();
    const QJsonObject first = wires[0].toObject();
    QVERIFY(!first.contains(u"points"_s));
    QVERIFY(!first.contains(u"startedAutomatic"_s));
    QCOMPARE(wires[1].toObject()["points"].toArray(), QJsonArray());
    QVERIFY(wires[1].toObject().contains(u"points"_s));
    QVERIFY(!wires[1].toObject().contains(u"startedAutomatic"_s));
    QCOMPARE(wires[2].toObject()["points"].toArray().size(), 3);
    QVERIFY(wires[2].toObject()["startedAutomatic"].toBool());

    Project copy(embeddedCatalog());
    QCOMPARE(readProject(data, copy).status, OpenResult::Status::Opened);
    compareModels(source, copy);
}

void TestProjectFile::roundTripKeepsTheSide()
{
    Project source(embeddedCatalog());
    for (int i = 0; i < 3; ++i) {
        const QString device = source.addDevice(preset("breaker-1p-c16", 0, i));
        const QString lamp = source.addLoad(load("ceiling-lamp", { 200.0 * i, 500 }));
        QVERIFY(!device.isEmpty() && !lamp.isEmpty());
        Wire w;
        w.from = device + u":2"_s;
        w.to = terminalId(lamp, u"L"_s);
        w.section = 1.5;
        w.length = 5;
        if (i > 0)
            w.points = QList<QPointF>{ { 40.5, 144 }, { 80, 144 } };
        w.back = i == 2;
        QVERIFY(!source.addWire(w).isEmpty());
    }

    const QByteArray data = writeProject(source, {});
    const QJsonArray wires = QJsonDocument::fromJson(data).object()["wires"].toArray();
    QVERIFY(!wires[0].toObject().contains(u"back"_s));
    QVERIFY(!wires[1].toObject().contains(u"back"_s));
    QCOMPARE(wires[2].toObject()["back"], QJsonValue(true));

    Project copy(embeddedCatalog());
    QCOMPARE(readProject(data, copy).status, OpenResult::Status::Opened);
    QCOMPARE(copy.wires(), source.wires());
}

void TestProjectFile::version4WiresAreOnTheFront()
{
    Project project(embeddedCatalog());
    QCOMPARE(openProject(TEST_DATA_DIR "/v4-house.panel"_L1, project).status,
             OpenResult::Status::Opened);
    for (const Wire &w : project.wires())
        QVERIFY(!w.back);
}

// The tutorial panel with two wires drawn by hand, the one to Lamp 1 on the back.
void TestProjectFile::opensVersion5Fixture()
{
    Project project(embeddedCatalog());
    const OpenResult r = openProject(TEST_DATA_DIR "/v5-back.panel"_L1, project);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QStringList back;
    QStringList front;
    for (const Wire &w : project.wires()) {
        if (w.points)
            (w.back ? back : front) << w.from + u'|' + w.to;
    }
    QCOMPARE(back, QStringList{ u"d3:2|l1:L"_s });
    QCOMPARE(front, QStringList{ u"d1:2|d2:1"_s });
    QCOMPARE(QJsonDocument::fromJson(writeProject(project, r.on)).object(),
             QJsonDocument::fromJson(readAll(TEST_DATA_DIR "/v5-back.panel"_L1)).object());
}

void TestProjectFile::opensVersion4Fixture()
{
    Project project(embeddedCatalog());
    const OpenResult r = openProject(TEST_DATA_DIR "/v4-house.panel"_L1, project);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QCOMPARE(project.wires().size(), 46);
    for (const Wire &w : project.wires()) {
        QVERIFY(!w.points);
        QVERIFY(!w.startedAutomatic);
    }
    QJsonObject expected
            = QJsonDocument::fromJson(readAll(TEST_DATA_DIR "/v4-house.panel"_L1)).object();
    QCOMPARE(expected["version"].toInt(), 4);
    expected["version"] = 5;
    QCOMPARE(QJsonDocument::fromJson(writeProject(project, r.on)).object(), expected);
}

void TestProjectFile::roundTripKeepsRelaySettings()
{
    Project source(embeddedCatalog());
    QCOMPARE(source.addDevice(preset("voltage-relay-63", 0, 0)), u"d1"_s);
    PlacedDevice d = source.devices()[0];
    d.relayUpper = 260;
    d.relayLower = 150;
    d.relayReconnectDelay = 30;
    QVERIFY(source.updateDevice(d));

    const QByteArray data = writeProject(source, {});
    Project copy(embeddedCatalog());
    QCOMPARE(readProject(data, copy).status, OpenResult::Status::Opened);
    QCOMPARE(copy.devices()[0], source.devices()[0]);
    QCOMPARE(copy.devices()[0].relayUpper, std::optional<double>(260));
    QCOMPARE(copy.devices()[0].relayLower, std::optional<double>(150));
    QCOMPARE(copy.devices()[0].relayReconnectDelay, std::optional<double>(30));

    QJsonObject root = QJsonDocument::fromJson(data).object();
    setField(root, u"devices"_s, 0, u"relayLower"_s, 100);
    Project refused(embeddedCatalog());
    QCOMPARE(readProject(QJsonDocument(root).toJson(), refused).status,
             OpenResult::Status::Refused);
}

// The relay has no switch: it is never saved on, and an "on" in a file doesn't switch it.
void TestProjectFile::relayIsNeverSavedOn()
{
    Project source(embeddedCatalog());
    QCOMPARE(source.addDevice(preset("breaker-2p-c40", 0, 0)), u"d1"_s);
    QCOMPARE(source.addDevice(preset("voltage-relay-63", 0, 2)), u"d2"_s);
    QCOMPARE(source.addLoad(load("ceiling-lamp", { 0, 270 })), u"l1"_s);
    const std::array<std::array<const char *, 2>, 6> wires{ { { "supply:L", "d1:1" },
                                                              { "supply:N", "d1:3" },
                                                              { "d1:2", "d2:1" },
                                                              { "d1:4", "d2:N1" },
                                                              { "d2:2", "l1:L" },
                                                              { "d2:N2", "l1:N" } } };
    for (const auto &[from, to] : wires) {
        Wire w;
        w.from = QString::fromLatin1(from);
        w.to = QString::fromLatin1(to);
        w.conductor = source.conductorFor(w.from, w.to);
        w.length = 1;
        QVERIFY(!source.addWire(w).isEmpty());
    }
    Simulation simulation(source);
    for (const QString &id : { u"d1"_s, u"d2"_s, u"l1"_s })
        simulation.setOn(id, true);

    const QByteArray data = writeProject(source, simulation.switchedOn());
    const QJsonArray devices = QJsonDocument::fromJson(data).object()["devices"].toArray();
    QVERIFY(devices[0].toObject()["on"].toBool());
    QVERIFY(!devices[1].toObject().contains(u"on"_s));
    Project reopened(embeddedCatalog());
    QCOMPARE(readProject(data, reopened).status, OpenResult::Status::Opened);
    compareModels(source, reopened);

    QJsonObject root = QJsonDocument::fromJson(data).object();
    setField(root, u"devices"_s, 1, u"on"_s, true);
    Project opened(embeddedCatalog());
    const OpenResult r = readProject(QJsonDocument(root).toJson(), opened);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QVERIFY(r.on.contains(u"d2"_s));

    Project shown(embeddedCatalog());
    Simulation live(shown);
    live.reset(r.on);
    shown.replace(opened);
    QVERIFY(live.switchedOn().contains(u"d1"_s));
    QVERIFY(!live.switchedOn().contains(u"d2"_s));
    QVERIFY(!live.isOn(u"d2"));
}

QTEST_APPLESS_MAIN(TestProjectFile)
#include "tst_projectfile.moc"
