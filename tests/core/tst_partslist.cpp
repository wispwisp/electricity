// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/partslist.h"
#include "core/project.h"

#include <QtTest>

using namespace Qt::StringLiterals;
using Kind = PartsRow::Kind;

namespace {

// ratedCurrent 0 keeps the preset's
QString addDevice(Project &project, const char *presetId, int row, int module, int ratedCurrent = 0)
{
    for (const Preset &p : embeddedCatalog().presets) {
        if (p.id == QLatin1StringView(presetId)) {
            PlacedDevice device = deviceFromPreset(p, row, module);
            if (ratedCurrent > 0)
                device.parameters[u"ratedCurrent"_s] = ratedCurrent;
            const QString id = project.addDevice(device);
            if (id.isEmpty())
                qFatal("device refused: %s at %d, %d", presetId, row, module);
            return id;
        }
    }
    qFatal("unknown preset %s", presetId);
}

// power 0 keeps the type's default
QString addLoad(Project &project, const char *type, QPointF position, int power = 0)
{
    const LoadType *t = embeddedCatalog().loadType(QString::fromLatin1(type));
    if (!t)
        qFatal("unknown load type %s", type);
    PlacedLoad load = loadFromType(*t, position);
    if (power > 0)
        load.power = power;
    const QString id = project.addLoad(load);
    if (id.isEmpty())
        qFatal("load refused: %s at %g, %g", type, position.x(), position.y());
    return id;
}

QString plugIn(Project &project, const char *type, const QString &socket, int place)
{
    PlacedLoad load = loadFromType(*embeddedCatalog().loadType(QString::fromLatin1(type)), {});
    load.socket = socket;
    load.place = place;
    const QString id = project.addLoad(load);
    if (id.isEmpty())
        qFatal("plug refused: %s into %s", type, qPrintable(socket));
    return id;
}

QString addWire(Project &project, const QString &from, const QString &to, double length,
                double section)
{
    const QString id = project.addWire(
            Wire{ {}, from, to, section, project.conductorFor(from, to), length });
    if (id.isEmpty())
        qFatal("wire refused: %s -> %s", qPrintable(from), qPrintable(to));
    return id;
}

QString addWire(Project &project, const QString &from, const QString &to, double length,
                double section, Conductor conductor)
{
    Wire wire{ {}, from, to, section, project.conductorFor(from, to), length };
    wire.conductor = conductor;
    const QString id = project.addWire(wire);
    if (id.isEmpty())
        qFatal("wire refused: %s -> %s", qPrintable(from), qPrintable(to));
    return id;
}

// One cable of three wires from the L, N and PE terminals to the load's
void addCable(Project &project, const QString &l, const QString &n, const QString &pe,
              const QString &load, double length, double section)
{
    addWire(project, l, load + u":L"_s, length, section);
    addWire(project, n, load + u":N"_s, length, section);
    addWire(project, pe, load + u":PE"_s, length, section);
}

// Devices d1 QF1 2P C40 (0, 0), d2 QD1 2P RCD 40/30 (0, 2), d3 QF3 1P C16 (0, 5), d4 QF2 1P C10
// (0, 4) and d5 QF4 1P C16 (0, 6); nine panel wires; the lamps l1 and l2, the sockets l3 and l4,
// the kettle l5 plugged into l3 and the cooktop l6; five cables.
void smallPanel(Project &project)
{
    addDevice(project, "breaker-2p-c40", 0, 0);
    addDevice(project, "rcd-2p-40-30", 0, 2);
    addDevice(project, "breaker-1p-c16", 0, 5);
    addDevice(project, "breaker-1p-c10", 0, 4);
    addDevice(project, "breaker-1p-c16", 0, 6);
    addWire(project, u"supply:L"_s, u"d1:1"_s, 0.3, 10, Conductor::L);
    addWire(project, u"supply:N"_s, u"d1:3"_s, 0.3, 10, Conductor::N);
    addWire(project, u"d1:2"_s, u"d2:1"_s, 0.4, 10, Conductor::L);
    addWire(project, u"d1:4"_s, u"d2:N1"_s, 0.4, 10, Conductor::N);
    addWire(project, u"d2:2"_s, u"d4:1"_s, 0.5, 6, Conductor::L);
    addWire(project, u"d4:1"_s, u"d3:1"_s, 0.2, 6, Conductor::L);
    addWire(project, u"d3:1"_s, u"d5:1"_s, 0.2, 6, Conductor::L);
    addWire(project, u"d2:N2"_s, u"nbar:1"_s, 0.5, 10, Conductor::N);
    addWire(project, u"supply:PE"_s, u"pebar:1"_s, 0.6, 10, Conductor::PE);
    addLoad(project, "ceiling-lamp", QPointF(0, 270));
    addLoad(project, "ceiling-lamp", QPointF(45, 270));
    const QString socket = addLoad(project, "socket", QPointF(94.5, 270));
    addLoad(project, "socket", QPointF(175.5, 270));
    plugIn(project, "kettle", socket, 1);
    addLoad(project, "cooktop", QPointF(432, 270));
    addCable(project, u"d4:2"_s, u"nbar:2"_s, u"pebar:2"_s, u"l1"_s, 12, 1.5);
    addCable(project, u"l1:L"_s, u"l1:N"_s, u"l1:PE"_s, u"l2"_s, 5, 1.5);
    addCable(project, u"d3:2"_s, u"nbar:3"_s, u"pebar:3"_s, u"l3"_s, 15, 2.5);
    addCable(project, u"l3:L"_s, u"l3:N"_s, u"l3:PE"_s, u"l4"_s, 15, 2.5);
    addCable(project, u"d5:2"_s, u"nbar:4"_s, u"pebar:4"_s, u"l6"_s, 6, 6);
}

QString wireBetween(const Project &project, const QString &from, const QString &to)
{
    for (const Wire &w : project.wires()) {
        if (w.from == from && w.to == to)
            return w.id;
    }
    qFatal("no wire %s -> %s", qPrintable(from), qPrintable(to));
}

QList<PartsRow> rowsOfKind(const QList<PartsRow> &rows, Kind kind)
{
    QList<PartsRow> result;
    for (const PartsRow &r : rows) {
        if (r.kind == kind)
            result.append(r);
    }
    return result;
}

// The device rows' articles, "" where a row has no product
QStringList articles(const QList<PartsRow> &rows)
{
    QStringList result;
    for (const PartsRow &r : rowsOfKind(rows, Kind::Device))
        result << (r.product ? r.product->article : QString());
    return result;
}

void setDeviceParameter(Project &project, const QString &id, const QString &key,
                        const QJsonValue &value)
{
    PlacedDevice device = *project.device(id);
    device.parameters[key] = value;
    QVERIFY(project.updateDevice(device));
}

const Product &productByArticle(const Catalog &catalog, const QString &article)
{
    for (const Product &p : catalog.products) {
        if (p.article == article)
            return p;
    }
    qFatal("no product %s", qPrintable(article));
}

// The embedded catalog with its products replaced by the given ones, all of brand "Acme"
Catalog catalogWithProducts(const QList<Product> &products)
{
    Catalog catalog = embeddedCatalog();
    catalog.products = products;
    return catalog;
}

Product acme(const QString &type, const QString &article, const QJsonObject &parameters = {})
{
    Product p;
    p.brand = u"Acme"_s;
    p.type = type;
    p.model = u"Model "_s + article;
    p.article = article;
    p.parameters = parameters;
    return p;
}

QString addBusbar(Project &project, int row, int module, int modules)
{
    const QString id = project.addBusbar(Busbar{ {}, u"comb-1p"_s, row, module, modules });
    if (id.isEmpty())
        qFatal("busbar refused: %d, %d, %d", row, module, modules);
    return id;
}

} // namespace

class TestPartsList : public QObject
{
    Q_OBJECT
private slots:
    void embeddedLoadsInPartsList();
    void rowsInOrder();
    void enclosureRow();
    void emptyProject();
    void identicalDevicesShareARow();
    void overridesDontSplitARow();
    void brandMatchesEveryParameter();
    void missingProductLeavesTheRowEmpty();
    void curveWithoutAProductLeavesTheRowEmpty();
    void matchesAfterRatingEdit();
    void residualCurrentAndTypeMustMatch();
    void severalMatchesTakeTheFirst();
    void loadsCountedAppliancesLeftOut();
    void cablesCountedOnce();
    void twoCoreCable();
    void mixedCableCountsAsWires();
    void aluminiumKeptApart();
    void panelWireTotals();
    void oneBrownRowForLAndL1();
    void productBrandsSorted();
    void csvTextFormat();
    void busbarRowsGroupedByLength();
    void busbarProductIsShortestLongEnough();
    void enclosureSocketAndLampProducts();
    void rowOrderWithBusbars();
};

void TestPartsList::embeddedLoadsInPartsList()
{
    QStringList ids;
    for (const LoadType &t : embeddedCatalog().loads) {
        if (t.inPartsList)
            ids << t.id;
    }
    QCOMPARE(ids, QStringList({ u"ceiling-lamp"_s, u"socket"_s, u"single-socket"_s }));
}

void TestPartsList::rowsInOrder()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    const QList<Kind> expected
            = { Kind::Enclosure, Kind::Device, Kind::Device, Kind::Device, Kind::Device,
                Kind::Load,      Kind::Load,   Kind::Cable,  Kind::Cable,  Kind::Cable,
                Kind::Wire,      Kind::Wire,   Kind::Wire,   Kind::Wire };
    QList<Kind> kinds;
    for (const PartsRow &r : partsList(project, QString()))
        kinds << r.kind;
    QCOMPARE(kinds, expected);
}

void TestPartsList::enclosureRow()
{
    Project project(embeddedCatalog());
    const PartsRow row = partsList(project, QString()).first();
    QCOMPARE(row.type, u"enclosure-12"_s);
    QCOMPARE(row.modules, 12);
    QCOMPARE(row.quantity, 1);
    QVERIFY(project.setEnclosure(u"enclosure-24"_s));
    QCOMPARE(partsList(project, QString()).first().modules, 24);
}

void TestPartsList::emptyProject()
{
    Project project(embeddedCatalog());
    const QList<PartsRow> rows = partsList(project, QString());
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.first().kind, Kind::Enclosure);
}

void TestPartsList::identicalDevicesShareARow()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    const QList<PartsRow> rows = rowsOfKind(partsList(project, QString()), Kind::Device);
    QCOMPARE(rows.size(), 4);

    struct Expected
    {
        QStringList designations;
        QString type, poles;
        int ratedCurrent, modules, quantity;
    };
    const QList<Expected> expected = {
        { { u"QF1"_s }, u"breaker"_s, u"2P"_s, 40, 2, 1 },
        { { u"QD1"_s }, u"rcd"_s, u"2P"_s, 40, 2, 1 },
        { { u"QF2"_s }, u"breaker"_s, u"1P"_s, 10, 1, 1 },
        { { u"QF3"_s, u"QF4"_s }, u"breaker"_s, u"1P"_s, 16, 1, 2 },
    };
    for (qsizetype i = 0; i < expected.size(); ++i) {
        QCOMPARE(rows[i].designations, expected[i].designations);
        QCOMPARE(rows[i].type, expected[i].type);
        QCOMPARE(rows[i].poles, expected[i].poles);
        QCOMPARE(rows[i].parameters.value("ratedCurrent").toInt(), expected[i].ratedCurrent);
        QCOMPARE(rows[i].modules, expected[i].modules);
        QCOMPARE(rows[i].quantity, expected[i].quantity);
        QVERIFY(!rows[i].product);
    }
}

void TestPartsList::overridesDontSplitARow()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    PlacedDevice d5 = *project.device(u"d5"_s);
    d5.timeConstant = 50;
    QVERIFY(project.updateDevice(d5));
    const QList<PartsRow> rows = rowsOfKind(partsList(project, QString()), Kind::Device);
    QCOMPARE(rows.size(), 4);
    QCOMPARE(rows.last().quantity, 2);
}

void TestPartsList::brandMatchesEveryParameter()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    QCOMPARE(articles(partsList(project, u"EKF"_s)),
             QStringList({ u"M634240C"_s, u"E1026MA4030"_s, u"M634110C"_s, u"M634116C"_s }));
}

void TestPartsList::missingProductLeavesTheRowEmpty()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    addDevice(project, "voltage-relay-63", 0, 7);
    const QList<PartsRow> ekf = rowsOfKind(partsList(project, u"EKF"_s), Kind::Device);
    QCOMPARE(ekf.last().product.value_or(Product()).model, u"MRVA 63A"_s);
    QCOMPARE(ekf.last().product.value_or(Product()).article, u"MRVA-63A-v2"_s);
    const QList<PartsRow> iek = rowsOfKind(partsList(project, u"IEK"_s), Kind::Device);
    QVERIFY(!iek.last().product);
    QCOMPARE(iek[3].product.value_or(Product()).article, u"MVA20-1-016-C"_s);
}

void TestPartsList::curveWithoutAProductLeavesTheRowEmpty()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    QVERIFY(rowsOfKind(partsList(project, u"Schneider Electric"_s), Kind::Device)[2].product);
    setDeviceParameter(project, u"d4"_s, u"curve"_s, u"D"_s);
    const QList<PartsRow> rows
            = rowsOfKind(partsList(project, u"Schneider Electric"_s), Kind::Device);
    QVERIFY(!rows[2].product);
}

void TestPartsList::matchesAfterRatingEdit()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    setDeviceParameter(project, u"d4"_s, u"ratedCurrent"_s, QJsonValue(25.0));
    const QList<PartsRow> rows = rowsOfKind(partsList(project, u"EKF"_s), Kind::Device);
    QCOMPARE(rows[2].product.value_or(Product()).article, u"M634125C"_s);
}

void TestPartsList::residualCurrentAndTypeMustMatch()
{
    Catalog catalog = embeddedCatalog();
    Product wrongCurrent = productByArticle(catalog, u"E1026MA4030"_s);
    wrongCurrent.parameters[u"residualCurrent"_s] = 100;
    wrongCurrent.article = u"R100"_s;
    Product wrongType = productByArticle(catalog, u"E1026MA4030"_s);
    wrongType.parameters[u"rcdType"_s] = u"AC"_s;
    wrongType.article = u"RAC"_s;
    catalog.products.prepend(wrongCurrent);
    catalog.products.prepend(wrongType);
    Project project(catalog);
    smallPanel(project);
    const QList<PartsRow> rows = rowsOfKind(partsList(project, u"EKF"_s), Kind::Device);
    QCOMPARE(rows[1].product.value_or(Product()).article, u"E1026MA4030"_s);
}

void TestPartsList::severalMatchesTakeTheFirst()
{
    Catalog catalog = embeddedCatalog();
    Product first = productByArticle(catalog, u"M634116C"_s);
    first.article = u"FIRST"_s;
    catalog.products.prepend(first);
    Project project(catalog);
    smallPanel(project);
    const QList<PartsRow> rows = rowsOfKind(partsList(project, u"EKF"_s), Kind::Device);
    QCOMPARE(rows[3].product.value_or(Product()).article, u"FIRST"_s);
}

void TestPartsList::loadsCountedAppliancesLeftOut()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    struct Expected
    {
        QString type;
        int power, quantity;
    };
    const auto actual = [&project] {
        QList<Expected> result;
        for (const PartsRow &r : rowsOfKind(partsList(project, QString()), Kind::Load))
            result.append({ r.type, r.power, r.quantity });
        return result;
    };
    const auto check = [&actual](const QList<Expected> &expected) {
        const QList<Expected> rows = actual();
        QCOMPARE(rows.size(), expected.size());
        for (qsizetype i = 0; i < expected.size(); ++i) {
            QCOMPARE(rows[i].type, expected[i].type);
            QCOMPARE(rows[i].power, expected[i].power);
            QCOMPARE(rows[i].quantity, expected[i].quantity);
        }
    };
    check({ { u"ceiling-lamp"_s, 10, 2 }, { u"socket"_s, 0, 2 } });

    PlacedLoad l2 = *project.load(u"l2"_s);
    l2.power = 20;
    QVERIFY(project.updateLoad(l2));
    check({ { u"ceiling-lamp"_s, 10, 1 }, { u"ceiling-lamp"_s, 20, 1 }, { u"socket"_s, 0, 2 } });
}

namespace {

struct CableExpected
{
    int cores;
    double section;
    Material material;
    double length;
};

void checkCables(const Project &project, const QList<CableExpected> &expected)
{
    const QList<PartsRow> rows = rowsOfKind(partsList(project, QString()), Kind::Cable);
    QCOMPARE(rows.size(), expected.size());
    for (qsizetype i = 0; i < expected.size(); ++i) {
        QCOMPARE(rows[i].cores, expected[i].cores);
        QCOMPARE(rows[i].section, expected[i].section);
        QCOMPARE(rows[i].material, expected[i].material);
        QVERIFY(qFuzzyCompare(rows[i].length, expected[i].length));
    }
}

struct WireExpected
{
    double section;
    Conductor conductor;
    Material material;
    double length;
};

void checkWires(const Project &project, const QList<WireExpected> &expected)
{
    const QList<PartsRow> rows = rowsOfKind(partsList(project, QString()), Kind::Wire);
    QCOMPARE(rows.size(), expected.size());
    for (qsizetype i = 0; i < expected.size(); ++i) {
        QCOMPARE(rows[i].section, expected[i].section);
        QCOMPARE(rows[i].conductor, expected[i].conductor);
        QCOMPARE(rows[i].material, expected[i].material);
        QVERIFY(qFuzzyCompare(rows[i].length, expected[i].length));
    }
}

void makeAluminium(Project &project, const QString &from, const QString &to)
{
    Wire w = *project.wire(wireBetween(project, from, to));
    w.material = Material::Aluminium;
    QVERIFY(project.updateWire(w));
}

} // namespace

void TestPartsList::cablesCountedOnce()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    checkCables(project,
                { { 3, 1.5, Material::Copper, 17 },
                  { 3, 2.5, Material::Copper, 30 },
                  { 3, 6, Material::Copper, 6 } });
}

void TestPartsList::twoCoreCable()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    QVERIFY(project.removeWire(wireBetween(project, u"pebar:2"_s, u"l1:PE"_s)));
    checkCables(project,
                { { 2, 1.5, Material::Copper, 12 },
                  { 3, 1.5, Material::Copper, 5 },
                  { 3, 2.5, Material::Copper, 30 },
                  { 3, 6, Material::Copper, 6 } });
}

void TestPartsList::mixedCableCountsAsWires()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    Wire w = *project.wire(wireBetween(project, u"nbar:3"_s, u"l3:N"_s));
    w.section = 1.5;
    QVERIFY(project.updateWire(w));
    checkCables(project,
                { { 3, 1.5, Material::Copper, 17 },
                  { 3, 2.5, Material::Copper, 15 },
                  { 3, 6, Material::Copper, 6 } });
    checkWires(project,
               { { 1.5, Conductor::N, Material::Copper, 15 },
                 { 2.5, Conductor::L, Material::Copper, 15 },
                 { 2.5, Conductor::PE, Material::Copper, 15 },
                 { 6, Conductor::L, Material::Copper, 0.9 },
                 { 10, Conductor::L, Material::Copper, 0.7 },
                 { 10, Conductor::N, Material::Copper, 1.2 },
                 { 10, Conductor::PE, Material::Copper, 0.6 } });
}

void TestPartsList::aluminiumKeptApart()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    makeAluminium(project, u"l3:L"_s, u"l4:L"_s);
    makeAluminium(project, u"l3:N"_s, u"l4:N"_s);
    makeAluminium(project, u"l3:PE"_s, u"l4:PE"_s);
    makeAluminium(project, u"d2:2"_s, u"d4:1"_s);
    checkCables(project,
                { { 3, 1.5, Material::Copper, 17 },
                  { 3, 2.5, Material::Copper, 15 },
                  { 3, 2.5, Material::Aluminium, 15 },
                  { 3, 6, Material::Copper, 6 } });
    checkWires(project,
               { { 6, Conductor::L, Material::Copper, 0.4 },
                 { 6, Conductor::L, Material::Aluminium, 0.5 },
                 { 10, Conductor::L, Material::Copper, 0.7 },
                 { 10, Conductor::N, Material::Copper, 1.2 },
                 { 10, Conductor::PE, Material::Copper, 0.6 } });
}

void TestPartsList::panelWireTotals()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    checkWires(project,
               { { 6, Conductor::L, Material::Copper, 0.9 },
                 { 10, Conductor::L, Material::Copper, 0.7 },
                 { 10, Conductor::N, Material::Copper, 1.2 },
                 { 10, Conductor::PE, Material::Copper, 0.6 } });
}

// Both are brown, so a shop sells one wire for them.
void TestPartsList::oneBrownRowForLAndL1()
{
    Project project(embeddedCatalog());
    QVERIFY(project.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    addDevice(project, "breaker-3p-c25", 0, 0);
    addDevice(project, "breaker-1p-c16", 0, 3);
    addDevice(project, "breaker-1p-c16", 0, 4);
    addWire(project, u"d2:1"_s, u"d3:1"_s, 0.2, 6); // before L1 reaches them
    addWire(project, u"supply:L1"_s, u"d1:1"_s, 0.5, 6);
    addWire(project, u"supply:L2"_s, u"d1:3"_s, 0.6, 6);
    addWire(project, u"supply:L3"_s, u"d1:5"_s, 0.7, 6);
    QCOMPARE(project.wires()[0].conductor, Conductor::L);
    QCOMPARE(project.wires()[1].conductor, Conductor::L1);
    checkWires(project,
               { { 6, Conductor::L, Material::Copper, 0.7 },
                 { 6, Conductor::L2, Material::Copper, 0.6 },
                 { 6, Conductor::L3, Material::Copper, 0.7 } });
}

void TestPartsList::productBrandsSorted()
{
    QCOMPARE(productBrands(embeddedCatalog()),
             QStringList({ u"ABB"_s, u"Chint"_s, u"DigiTOP"_s, u"EKF"_s, u"IEK"_s,
                           u"Schneider Electric"_s, u"Welrok"_s }));
}

void TestPartsList::csvTextFormat()
{
    QCOMPARE(csvText({ { u"a"_s, u"b;c"_s },
                       { u"x\"y"_s, u"line\nbreak"_s },
                       { u"0,3"_s, QString() } }),
             QByteArray("\xEF\xBB\xBF"
                        "a;\"b;c\"\r\n\"x\"\"y\";\"line\nbreak\"\r\n0,3;\r\n"));
}

void TestPartsList::busbarRowsGroupedByLength()
{
    Project project(embeddedCatalog());
    addBusbar(project, 0, 0, 3);
    addBusbar(project, 0, 4, 3);
    addBusbar(project, 0, 8, 4);
    const QList<PartsRow> rows = rowsOfKind(partsList(project, QString()), Kind::Busbar);
    QCOMPARE(rows.size(), 2);
    QCOMPARE(rows[0].type, u"comb-1p"_s);
    QCOMPARE(rows[0].modules, 3);
    QCOMPARE(rows[0].quantity, 2);
    QCOMPARE(rows[1].modules, 4);
    QCOMPARE(rows[1].quantity, 1);
}

void TestPartsList::busbarProductIsShortestLongEnough()
{
    Catalog catalog = catalogWithProducts({ acme(u"comb-1p"_s, u"B57"_s, { { "modules", 57 } }),
                                            acme(u"comb-1p"_s, u"B12"_s, { { "modules", 12 } }) });
    catalog.enclosures[0].modules = 60; // one row long enough for the 13-module busbar
    Project project(catalog);
    addBusbar(project, 0, 0, 3);
    addBusbar(project, 0, 4, 13);
    const QList<PartsRow> rows = rowsOfKind(partsList(project, u"Acme"_s), Kind::Busbar);
    QCOMPARE(rows.size(), 2);
    QVERIFY(rows[0].product && rows[1].product);
    QCOMPARE(rows[0].product.value_or(Product()).article, u"B12"_s);
    QCOMPARE(rows[1].product.value_or(Product()).article, u"B57"_s);
    QVERIFY(!rowsOfKind(partsList(project, QString()), Kind::Busbar)[0].product);
    QVERIFY(!rowsOfKind(partsList(project, u"Other"_s), Kind::Busbar)[0].product);
}

void TestPartsList::enclosureSocketAndLampProducts()
{
    const Catalog catalog = catalogWithProducts(
            { acme(u"enclosure-12"_s, u"E12"_s), acme(u"enclosure-12"_s, u"E12b"_s),
              acme(u"socket"_s, u"S2"_s), acme(u"single-socket"_s, u"S1"_s),
              acme(u"ceiling-lamp"_s, u"L8"_s, { { "power", 8 } }) });
    Project project(catalog);
    const auto place = [&](const char *type, QPointF at, int power = 0) {
        PlacedLoad load = loadFromType(*catalog.loadType(QString::fromLatin1(type)), at);
        if (power > 0)
            load.power = power;
        QVERIFY(!project.addLoad(load).isEmpty());
    };
    place("socket", QPointF(0, 270));
    place("single-socket", QPointF(100, 270));
    place("ceiling-lamp", QPointF(200, 270), 8);
    place("ceiling-lamp", QPointF(250, 270));
    const QList<PartsRow> rows = partsList(project, u"Acme"_s);
    QVERIFY(rows.first().product);
    QCOMPARE(rows.first().product.value_or(Product()).article, u"E12"_s);
    const QList<PartsRow> loads = rowsOfKind(rows, Kind::Load);
    QCOMPARE(loads.size(), 4);
    QMap<QString, QString> articles;
    for (const PartsRow &r : loads)
        articles.insert(r.type + u'/' + QString::number(r.power),
                        r.product ? r.product->article : QString());
    QCOMPARE(articles.value(u"socket/0"_s), u"S2"_s);
    QCOMPARE(articles.value(u"single-socket/0"_s), u"S1"_s);
    QCOMPARE(articles.value(u"ceiling-lamp/8"_s), u"L8"_s);
    QCOMPARE(articles.value(u"ceiling-lamp/10"_s), QString());
    for (const PartsRow &r : partsList(project, QString()))
        QVERIFY(!r.product);
}

void TestPartsList::rowOrderWithBusbars()
{
    Project project(embeddedCatalog());
    smallPanel(project);
    addBusbar(project, 0, 7, 2);
    QList<Kind> kinds;
    for (const PartsRow &r : partsList(project, QString())) {
        if (kinds.isEmpty() || kinds.last() != r.kind)
            kinds << r.kind;
    }
    QCOMPARE(kinds,
             QList<Kind>({ Kind::Enclosure, Kind::Device, Kind::Busbar, Kind::Load, Kind::Cable,
                           Kind::Wire }));
}

QTEST_APPLESS_MAIN(TestPartsList)
#include "tst_partslist.moc"
