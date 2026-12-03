// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/catalogstrings.h"
#include "core/project.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QtTest>

#include <array>
#include <functional>
#include <map>

using Edit = std::function<void(CatalogSources &)>;
Q_DECLARE_METATYPE(Edit)

using namespace Qt::StringLiterals;

namespace {

// Manufacturer domains a product source may live on. Add a regional domain only after
// confirming that the global site links to it.
const std::map<QString, QStringList> kBrandDomains{
    { "IEK", { "iek.ru", "iek.global" } },
    { "EKF", { "ekfgroup.com" } },
    { "Schneider Electric", { "se.com", "schneider-electric.com" } },
    { "ABB", { "abb.com" } },
    { "Chint", { "chint.com", "chintglobal.com" } },
    { "Welrok", { "welrok.com" } },
    { "DigiTOP", { "digitop.ua" } },
};

// moc mis-lexes "//" inside raw strings, hence the escaped slashes in the JSON URL.
CatalogSources fixture()
{
    CatalogSources s;
    s.devices = R"json({
        "schemaVersion": 1,
        "deviceTypes": [{
            "id": "breaker", "name": "Circuit breaker", "description": "Protects a line.",
            "designation": "QF",
            "allowedValues": {"curve": ["C"], "ratedCurrent": [10, 16]},
            "variants": [{
                "poles": "1P", "modules": 1, "picture": "breaker-1p.svg",
                "terminals": [{"name": "1", "x": 9, "y": 8}, {"name": "2", "x": 9, "y": 82}]
            }]
        }],
        "bars": [{"id": "nbar", "picture": "nbar.svg", "pitch": 9, "terminal": {"x": 4.5, "y": 8},
                  "role": "N"}],
        "busbars": [{"id": "comb-1p", "name": "Comb busbar", "description": "Joins breakers.",
                     "picture": "comb-1p.svg"}]
    })json";
    s.enclosures = R"json({
        "schemaVersion": 1,
        "enclosures": [{"id": "enclosure-12", "modules": 12, "rows": 1, "nBarTerminals": 8,
                        "peBarTerminals": 8, "picture": "enclosure-12.svg",
                        "width": 280, "height": 244}]
    })json";
    s.presets = R"json({
        "schemaVersion": 1,
        "presets": [{"id": "breaker-1p-c16", "group": "Protection", "name": "Breaker 1P C16",
                     "purpose": "sockets", "type": "breaker", "poles": "1P",
                     "parameters": {"curve": "C", "ratedCurrent": 16}, "wireSection": 2.5},
                    {"id": "breaker-1p-c10", "group": "Protection", "name": "Breaker 1P C10",
                     "purpose": "lighting", "type": "breaker", "poles": "1P",
                     "parameters": {"curve": "C", "ratedCurrent": 10}, "engineering": true},
                    {"id": "comb-busbar-1p", "group": "Protection", "name": "Comb busbar",
                     "purpose": "joins breakers", "busbar": "comb-1p"}]
    })json";
    s.products = R"json({
        "schemaVersion": 1,
        "series": [{
            "brand": "Acme", "series": "B", "type": "breaker",
            "source": {"url": "https:\/\/example.com/b", "accessed": "2026-11-20"},
            "products": [{"model": "B16 1P", "article": "A-16", "poles": "1P",
                          "parameters": {"curve": "C", "ratedCurrent": 16}}]
        }, {
            "brand": "Acme", "series": "Boxes", "type": "enclosure-12",
            "source": {"url": "https:\/\/example.com/e", "accessed": "2026-11-20"},
            "products": [{"model": "Box 12", "article": "E-12"}]
        }, {
            "brand": "Acme", "series": "Sockets", "type": "socket1",
            "source": {"url": "https:\/\/example.com/s", "accessed": "2026-11-20"},
            "products": [{"model": "S1", "article": "S-1"}]
        }, {
            "brand": "Acme", "series": "Lamps", "type": "lamp",
            "source": {"url": "https:\/\/example.com/l", "accessed": "2026-11-20"},
            "products": [{"model": "L12", "article": "L-12", "parameters": {"power": 12}}]
        }, {
            "brand": "Acme", "series": "Combs", "type": "comb-1p",
            "source": {"url": "https:\/\/example.com/c", "accessed": "2026-11-20"},
            "products": [{"model": "C12", "article": "C-12", "parameters": {"modules": 12}}]
        }]
    })json";
    s.loads = R"json({
        "schemaVersion": 1,
        "loads": [
            {"id": "lamp", "name": "Ceiling lamp", "description": "A lamp.", "caption": "Lamp",
             "picture": "lamp.svg", "width": 36, "height": 36, "power": 10, "burnsOnSurge": true,
             "partsList": true,
             "terminals": [{"name": "L", "x": 9, "y": 4.5, "role": "L"},
                           {"name": "N", "x": 18, "y": 4.5, "role": "N"},
                           {"name": "PE", "x": 27, "y": 4.5, "role": "PE"}]},
            {"id": "socket", "name": "Double socket", "description": "A socket.",
             "caption": "Socket", "picture": "socket.svg", "width": 54, "height": 27,
             "terminals": [{"name": "L", "x": 13.5, "y": 4.5, "role": "L"},
                           {"name": "N", "x": 27, "y": 4.5, "role": "N"},
                           {"name": "PE", "x": 40.5, "y": 4.5, "role": "PE"}],
             "places": [{"x": 4.5, "y": 40.5}, {"x": 49.5, "y": 40.5}]},
            {"id": "socket1", "name": "Single socket", "description": "A socket.",
             "caption": "Socket", "picture": "socket1.svg", "width": 27, "height": 27,
             "partsList": true,
             "terminals": [{"name": "L", "x": 4.5, "y": 4.5, "role": "L"},
                           {"name": "N", "x": 13.5, "y": 4.5, "role": "N"},
                           {"name": "PE", "x": 22.5, "y": 4.5, "role": "PE"}],
             "places": [{"x": 13.5, "y": 40.5}]},
            {"id": "kettle", "name": "Kettle", "description": "An appliance.",
             "picture": "kettle.svg", "width": 36, "height": 36, "power": 2000, "plugsIn": true}
        ]
    })json";
    return s;
}

QByteArray patched(const QByteArray &json, const std::function<void(QJsonObject &)> &edit)
{
    QJsonObject root = QJsonDocument::fromJson(json).object();
    edit(root);
    return QJsonDocument(root).toJson();
}

// Edits the first element of root[key] (an array of objects).
QByteArray patchedFirst(const QByteArray &json, const QString &key,
                        const std::function<void(QJsonObject &)> &edit)
{
    return patched(json, [&](QJsonObject &root) {
        QJsonArray array = root.value(key).toArray();
        QJsonObject first = array.at(0).toObject();
        edit(first);
        array.replace(0, first);
        root.insert(key, array);
    });
}

QByteArray appendCopy(const QByteArray &json, const QString &key)
{
    return patched(json, [&](QJsonObject &root) {
        QJsonArray array = root.value(key).toArray();
        array.append(array.at(0));
        root.insert(key, array);
    });
}

// Puts a protection object on the fixture's breaker type.
QByteArray withProtection(const QByteArray &json, const QJsonObject &protection)
{
    return patchedFirst(json, u"deviceTypes"_s,
                        [&](QJsonObject &type) { type["protection"] = protection; });
}

QJsonObject goodProtection()
{
    return QJsonObject{ { "timeConstant", 73 },
                        { "tripFactor", 1.3 },
                        { "curves", QJsonObject{ { "C", QJsonArray{ 5, 10 } } } } };
}

QJsonObject withField(QJsonObject o, const QString &key, const QJsonValue &value)
{
    o[key] = value;
    return o;
}

// Adds a supply to the fixture, with an upstream breaker when one is given.
QByteArray withSupply(const QByteArray &json, const std::optional<QJsonObject> &upstream)
{
    return patched(json, [&](QJsonObject &root) {
        QJsonObject supply{
            { "id", "supply-1p" },
            { "picture", "supply-1p.svg" },
            { "terminals",
              QJsonArray{
                      QJsonObject{ { "name", "L" }, { "x", 9 }, { "y", 28 }, { "role", "L" } } } }
        };
        if (upstream)
            supply["upstreamBreaker"] = *upstream;
        root["supplies"] = QJsonArray{ supply };
    });
}

QByteArray withWires(const QByteArray &json, const QJsonObject &wires)
{
    return patched(json, [&](QJsonObject &root) { root["wires"] = wires; });
}

QJsonObject wiresWith(const QJsonArray &ratings)
{
    return QJsonObject{ { "timeConstant", 120 }, { "ratings", ratings } };
}

QJsonObject rating(double section, double ampacity)
{
    return QJsonObject{ { "section", section }, { "ampacity", ampacity } };
}

// Edits the first product of the first series.
QByteArray patchedProduct(const QByteArray &json, const std::function<void(QJsonObject &)> &edit)
{
    return patchedFirst(json, u"series"_s, [&](QJsonObject &series) {
        QJsonArray products = series.value("products").toArray();
        QJsonObject product = products.at(0).toObject();
        edit(product);
        products.replace(0, product);
        series.insert("products", products);
    });
}

QByteArray patchedParameters(const QByteArray &json, const QString &key,
                             const std::function<void(QJsonObject &)> &edit)
{
    return patchedFirst(json, key, [&](QJsonObject &entry) {
        QJsonObject parameters = entry.value("parameters").toObject();
        edit(parameters);
        entry.insert("parameters", parameters);
    });
}

// Sets "contacts" on the first variant of the first device type.
QByteArray withContacts(const QByteArray &json, const QJsonArray &contacts)
{
    return patchedFirst(json, u"deviceTypes"_s, [&](QJsonObject &type) {
        QJsonArray variants = type.value("variants").toArray();
        QJsonObject variant = variants.at(0).toObject();
        variant["contacts"] = contacts;
        variants.replace(0, variant);
        type["variants"] = variants;
    });
}

QJsonObject goodRelay()
{
    return QJsonObject{ { "upper", 250 },         { "lower", 170 },    { "upperRecover", 245 },
                        { "lowerRecover", 173 },  { "lowDelay", 0.5 }, { "powerUpDelay", 5 },
                        { "reconnectDelay", 15 }, { "noPower", 50 } };
}

// Makes the fixture's breaker a voltage relay with terminals 1, 2, N1, N2.
// Compilers disagree on QJsonArray{ QJsonArray{ ... } } (nest or copy), hence the QJsonValue.
QByteArray withRelay(const QByteArray &json, const QJsonObject &relay,
                     const QJsonArray &contacts = QJsonArray{ QJsonValue(QJsonArray{ "1", "2" }) },
                     const QJsonArray &links = QJsonArray{ QJsonValue(QJsonArray{ "N1", "N2" }) })
{
    return patchedFirst(json, u"deviceTypes"_s, [&](QJsonObject &type) {
        type["voltageRelay"] = relay;
        QJsonArray variants = type.value("variants").toArray();
        QJsonObject variant = variants.at(0).toObject();
        QJsonArray terminals = variant.value("terminals").toArray();
        terminals.append(QJsonObject{ { "name", "N1" }, { "x", 18 }, { "y", 8 } });
        terminals.append(QJsonObject{ { "name", "N2" }, { "x", 18 }, { "y", 82 } });
        variant["terminals"] = terminals;
        variant["contacts"] = contacts;
        variant["links"] = links;
        variants.replace(0, variant);
        type["variants"] = variants;
    });
}

} // namespace

class TestCatalog : public QObject
{
    Q_OBJECT
private slots:
    void loadsValidCatalog();
    void loadsBusbarsAndBusbarPresets();
    void loadsEngineeringPresets();
    void loadsOnePlaceSocket();
    void loadsProductsOfEveryKind();
    void loadsDeviceContacts();
    void loadsVoltageRelayAndLinks();
    void rejectsInvalidCatalog_data();
    void rejectsInvalidCatalog();
    void embeddedCatalogLoadsWithoutErrors();
    void deviceTypesMatchSpec();
    void terminalRolesMatchSpec();
    void enclosuresMatchSpec();
    void loadsValidLoads();
    void rejectsInvalidLoads_data();
    void rejectsInvalidLoads();
    void loadTypesMatchSpec();
    void deviceContactsMatchSpec();
    void loadsProtection();
    void protectionMatchesSpec();
    void everyWireSectionHasAnAmpacity();
    void embeddedAluminiumRatings();
    void onlyTheCeilingLampIsALight();
    void enclosureSizesMatchSpec();
    void loadStringsAreRegisteredForTranslation();
    void presetsMatchSpec();
    void onlyElectronicsBurn();
    void catalogStringsAreRegisteredForTranslation();
    void catalogHasCombBusbar();
    void productsHaveProvenance();
    void everyPresetHasAProduct();
    void enclosuresHaveProducts();
    void rcdProductsCoverTypesAndTripCurrents();
    void everyAllowedRatingHasAProduct();
};

void TestCatalog::loadsValidCatalog()
{
    const CatalogLoad load = loadCatalog(fixture());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    const DeviceType *breaker = load.catalog.deviceType(u"breaker");
    QVERIFY(breaker && !load.catalog.deviceType(u"fuse"));
    QCOMPARE(breaker->name, QStringLiteral("Circuit breaker"));
    const DeviceVariant *p1 = breaker->variant(u"1P");
    QVERIFY(p1 && !breaker->variant(u"2P"));
    QCOMPARE(p1->modules, 1);
    QCOMPARE(p1->picture, QStringLiteral("breaker-1p.svg"));
    QCOMPARE(p1->terminals,
             (QList<TerminalSpec>{ { "1", { 9, 8 }, std::nullopt },
                                   { "2", { 9, 82 }, std::nullopt } }));
    QCOMPARE(load.catalog.bars.at(0).pitch, 9.0);
    QCOMPARE(load.catalog.enclosures.at(0).peBarTerminals, 8);
    const Preset &preset = load.catalog.presets.at(0);
    QCOMPARE(preset.parameters.value("ratedCurrent").toInt(), 16);
    QCOMPARE(preset.wireSection.value_or(0), 2.5);
    const Product &product = load.catalog.products.at(0);
    QCOMPARE(product.brand, QStringLiteral("Acme"));
    QCOMPARE(product.series, QStringLiteral("B"));
    QCOMPARE(product.article, QStringLiteral("A-16"));
    QCOMPARE(product.type, QStringLiteral("breaker"));
    QCOMPARE(product.sourceUrl, QStringLiteral("https://example.com/b"));
    QCOMPARE(product.accessed, QDate(2026, 11, 20));
}

void TestCatalog::loadsBusbarsAndBusbarPresets()
{
    const CatalogLoad load = loadCatalog(fixture());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    const BusbarType *comb = load.catalog.busbar(u"comb-1p");
    QVERIFY(comb && !load.catalog.busbar(u"comb-3p"));
    QCOMPARE(comb->picture, QStringLiteral("comb-1p.svg"));
    const auto preset = std::ranges::find(load.catalog.presets, u"comb-busbar-1p"_s, &Preset::id);
    QVERIFY(preset != load.catalog.presets.end());
    QCOMPARE(preset->busbar, QStringLiteral("comb-1p"));
    QVERIFY(preset->type.isEmpty());
}

void TestCatalog::loadsEngineeringPresets()
{
    const CatalogLoad load = loadCatalog(fixture());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    for (const Preset &preset : load.catalog.presets)
        QCOMPARE(preset.engineering, preset.id == u"breaker-1p-c10");
}

void TestCatalog::loadsOnePlaceSocket()
{
    const CatalogLoad load = loadCatalog(fixture());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    const LoadType *socket = load.catalog.loadType(u"socket1");
    QVERIFY(socket);
    QCOMPARE(socket->places.size(), 1);
}

void TestCatalog::loadsProductsOfEveryKind()
{
    const CatalogLoad load = loadCatalog(fixture());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    const auto product = [&](const QString &type) -> const Product * {
        const auto it = std::ranges::find(load.catalog.products, type, &Product::type);
        return it == load.catalog.products.end() ? nullptr : &*it;
    };
    QVERIFY(product(u"enclosure-12"_s));
    QVERIFY(product(u"socket1"_s));
    const Product *lamp = product(u"lamp"_s);
    QVERIFY(lamp);
    QCOMPARE(lamp->parameters, (QJsonObject{ { "power", 12 } }));
    const Product *comb = product(u"comb-1p"_s);
    QVERIFY(comb);
    QCOMPARE(comb->parameters, (QJsonObject{ { "modules", 12 } }));
}

void TestCatalog::loadsDeviceContacts()
{
    const CatalogLoad plain = loadCatalog(fixture());
    QVERIFY2(plain.errors.isEmpty(), qPrintable(plain.errors.join(u'\n')));
    QVERIFY(plain.catalog.deviceType(u"breaker")->variant(u"1P")->contacts.isEmpty());

    CatalogSources sources = fixture();
    sources.devices
            = withContacts(sources.devices, QJsonArray{ QJsonValue(QJsonArray{ "1", "2" }) });
    const CatalogLoad load = loadCatalog(sources);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    QCOMPARE(load.catalog.deviceType(u"breaker")->variant(u"1P")->contacts,
             (QList<ContactSpec>{ { "1", "2" } }));
}

void TestCatalog::loadsVoltageRelayAndLinks()
{
    const CatalogLoad plain = loadCatalog(fixture());
    QVERIFY2(plain.errors.isEmpty(), qPrintable(plain.errors.join(u'\n')));
    QVERIFY(!plain.catalog.deviceType(u"breaker")->voltageRelay);
    QVERIFY(plain.catalog.deviceType(u"breaker")->variant(u"1P")->links.isEmpty());

    CatalogSources sources = fixture();
    sources.devices = withRelay(sources.devices, goodRelay());
    const CatalogLoad load = loadCatalog(sources);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    const DeviceType *relay = load.catalog.deviceType(u"breaker");
    QCOMPARE(relay->voltageRelay,
             std::optional(VoltageRelaySpec{ 250, 170, 245, 173, 0.5, 5, 15, 50 }));
    QCOMPARE(relay->variant(u"1P")->contacts, (QList<ContactSpec>{ { "1", "2" } }));
    QCOMPARE(relay->variant(u"1P")->links, (QList<ContactSpec>{ { "N1", "N2" } }));
}

void TestCatalog::rejectsInvalidCatalog_data()
{
    QTest::addColumn<Edit>("edit");
    QTest::addColumn<QString>("expected");

    const auto row = [](const char *name, const Edit &edit, const QString &expected) {
        QTest::newRow(name) << edit << expected;
    };
    row("bad JSON", [](CatalogSources &s) { s.devices = "{"; }, u"devices.json:"_s);
    row(
            "schema version",
            [](CatalogSources &s) {
                s.products = patched(s.products, [](QJsonObject &o) { o["schemaVersion"] = 2; });
            },
            u"products.json: unsupported schema version 2"_s);
    row(
            "missing designation",
            [](CatalogSources &s) {
                s.devices = patchedFirst(s.devices, u"deviceTypes"_s,
                                         [](QJsonObject &type) { type["designation"] = ""; });
            },
            u"breaker: missing designation"_s);
    row(
            "duplicate id",
            [](CatalogSources &s) { s.presets = appendCopy(s.presets, u"presets"_s); },
            u"duplicate id breaker-1p-c16"_s);
    row(
            "duplicate terminal",
            [](CatalogSources &s) {
                s.devices = patchedFirst(s.devices, u"deviceTypes"_s, [](QJsonObject &type) {
                    QJsonArray variants = type.value("variants").toArray();
                    QJsonObject variant = variants.at(0).toObject();
                    QJsonArray terminals = variant.value("terminals").toArray();
                    QJsonObject second = terminals.at(1).toObject();
                    second["name"] = "1";
                    terminals.replace(1, second);
                    variant["terminals"] = terminals;
                    variants.replace(0, variant);
                    type["variants"] = variants;
                });
            },
            u"duplicate terminal 1"_s);
    row(
            "contact not a pair",
            [](CatalogSources &s) {
                s.devices = withContacts(s.devices, QJsonArray{ QJsonValue(QJsonArray{ "1" }) });
            },
            u"device type breaker 1P: a contact joins two terminals"_s);
    row(
            "contact unknown terminal",
            [](CatalogSources &s) {
                s.devices
                        = withContacts(s.devices, QJsonArray{ QJsonValue(QJsonArray{ "1", "9" }) });
            },
            u"device type breaker 1P: contact terminal 9 unknown"_s);
    row(
            "contact to itself",
            [](CatalogSources &s) {
                s.devices
                        = withContacts(s.devices, QJsonArray{ QJsonValue(QJsonArray{ "1", "1" }) });
            },
            u"device type breaker 1P: contact joins 1 to itself"_s);
    row(
            "terminal in two contacts",
            [](CatalogSources &s) {
                s.devices = withContacts(
                        s.devices, QJsonArray{ QJsonArray{ "1", "2" }, QJsonArray{ "2", "1" } });
            },
            u"device type breaker 1P: terminal 2 is in two contacts"_s);
    row(
            "voltage relay order",
            [](CatalogSources &s) {
                s.devices = withRelay(s.devices, withField(goodRelay(), u"lower"_s, 260));
            },
            u"voltage relay needs 0 < noPower < lower < lowerRecover < upperRecover < upper"_s);
    row(
            "voltage relay delay",
            [](CatalogSources &s) {
                s.devices = withRelay(s.devices, withField(goodRelay(), u"powerUpDelay"_s, 0));
            },
            u"voltage relay delays must be positive"_s);
    row(
            "link unknown terminal",
            [](CatalogSources &s) {
                s.devices = withRelay(s.devices, goodRelay(),
                                      QJsonArray{ QJsonValue(QJsonArray{ "1", "2" }) },
                                      QJsonArray{ QJsonValue(QJsonArray{ "N1", "X9" }) });
            },
            u"link terminal X9 unknown"_s);
    row(
            "terminal in contact and link",
            [](CatalogSources &s) {
                s.devices = withRelay(s.devices, goodRelay(),
                                      QJsonArray{ QJsonValue(QJsonArray{ "1", "2" }) },
                                      QJsonArray{ QJsonValue(QJsonArray{ "1", "N2" }) });
            },
            u"terminal 1 is in two contacts"_s);
    row(
            "voltage relay without contact",
            [](CatalogSources &s) { s.devices = withRelay(s.devices, goodRelay(), QJsonArray{}); },
            u"a voltage relay switches at least one contact"_s);
    row(
            "voltage relay without link",
            [](CatalogSources &s) {
                s.devices
                        = withRelay(s.devices, goodRelay(),
                                    QJsonArray{ QJsonValue(QJsonArray{ "1", "2" }) }, QJsonArray{});
            },
            u"device type breaker 1P: a voltage relay needs a link for its N"_s);
    row(
            "protection time constant",
            [](CatalogSources &s) {
                s.devices = withProtection(s.devices,
                                           withField(goodProtection(), u"timeConstant"_s, 0));
            },
            u"device type breaker: protection time constant must be positive"_s);
    row(
            "trip factor",
            [](CatalogSources &s) {
                s.devices = withProtection(s.devices,
                                           withField(goodProtection(), u"tripFactor"_s, -1));
            },
            u"device type breaker: trip factor must be positive"_s);
    row(
            "curve band order",
            [](CatalogSources &s) {
                s.devices = withProtection(s.devices,
                                           withField(goodProtection(), u"curves"_s,
                                                     QJsonObject{ { "C", QJsonArray{ 10, 5 } } }));
            },
            u"device type breaker: curve C needs 0 < lower <= upper"_s);
    row(
            "curve band not two numbers",
            [](CatalogSources &s) {
                s.devices = withProtection(s.devices,
                                           withField(goodProtection(), u"curves"_s,
                                                     QJsonObject{ { "C", QJsonArray{ 5 } } }));
            },
            u"device type breaker: curve C needs 0 < lower <= upper"_s);
    row(
            "allowed curve without a band",
            [](CatalogSources &s) {
                s.devices = withProtection(s.devices,
                                           withField(goodProtection(), u"curves"_s,
                                                     QJsonObject{ { "B", QJsonArray{ 3, 5 } } }));
            },
            u"device type breaker: allowed curve C has no band"_s);
    row(
            "upstream curve unknown",
            [](CatalogSources &s) {
                s.devices = withProtection(s.devices, goodProtection());
                s.devices = withSupply(s.devices,
                                       QJsonObject{ { "curve", "D" }, { "ratedCurrent", 50 } });
            },
            u"supply supply-1p: upstream breaker curve D unknown"_s);
    row(
            "upstream rating",
            [](CatalogSources &s) {
                s.devices = withProtection(s.devices, goodProtection());
                s.devices = withSupply(s.devices,
                                       QJsonObject{ { "curve", "C" }, { "ratedCurrent", 0 } });
            },
            u"supply supply-1p: upstream breaker rating must be positive"_s);
    row(
            "wire time constant",
            [](CatalogSources &s) {
                s.devices = withWires(
                        s.devices, withField(wiresWith({ rating(1.5, 19) }), u"timeConstant"_s, 0));
            },
            u"wires: time constant must be positive"_s);
    row(
            "wire ampacity",
            [](CatalogSources &s) {
                s.devices = withWires(s.devices, wiresWith({ rating(1.5, 0) }));
            },
            u"wires: ampacity of 1.5 mm\u00b2 must be positive"_s);
    row(
            "wire duplicate section",
            [](CatalogSources &s) {
                s.devices = withWires(s.devices, wiresWith({ rating(1.5, 19), rating(1.5, 20) }));
            },
            u"wires: duplicate section 1.5"_s);
    row(
            "aluminium ampacity",
            [](CatalogSources &s) {
                s.devices
                        = withWires(s.devices,
                                    withField(wiresWith({ rating(1.5, 19) }), u"aluminiumRatings"_s,
                                              QJsonArray{ rating(2.5, 0) }));
            },
            u"wires: aluminium ampacity of 2.5 mm\u00b2 must be positive"_s);
    row(
            "aluminium duplicate section",
            [](CatalogSources &s) {
                s.devices
                        = withWires(s.devices,
                                    withField(wiresWith({ rating(1.5, 19) }), u"aluminiumRatings"_s,
                                              QJsonArray{ rating(2.5, 20), rating(2.5, 28) }));
            },
            u"wires: duplicate aluminium section 2.5"_s);
    row(
            "unknown type",
            [](CatalogSources &s) {
                s.presets = patchedFirst(s.presets, u"presets"_s,
                                         [](QJsonObject &p) { p["type"] = "fuse"; });
            },
            u"preset breaker-1p-c16: unknown device type fuse"_s);
    row(
            "unknown variant",
            [](CatalogSources &s) {
                s.presets = patchedFirst(s.presets, u"presets"_s,
                                         [](QJsonObject &p) { p["poles"] = "3P"; });
            },
            u"unknown variant 3P of breaker"_s);
    row(
            "value not allowed",
            [](CatalogSources &s) {
                s.products = patchedProduct(s.products, [](QJsonObject &p) {
                    QJsonObject parameters = p.value("parameters").toObject();
                    parameters["ratedCurrent"] = 17;
                    p["parameters"] = parameters;
                });
            },
            u"product Acme B16 1P: ratedCurrent 17 not allowed"_s);
    row(
            "number as text",
            [](CatalogSources &s) {
                s.presets = patchedParameters(s.presets, u"presets"_s, [](QJsonObject &parameters) {
                    parameters["ratedCurrent"] = "16";
                });
            },
            u"ratedCurrent \"16\" not allowed"_s);
    row(
            "missing parameter",
            [](CatalogSources &s) {
                s.presets = patchedParameters(s.presets, u"presets"_s, [](QJsonObject &parameters) {
                    parameters.remove("curve");
                });
            },
            u"missing parameter curve"_s);
    row(
            "unknown parameter",
            [](CatalogSources &s) {
                s.products = patchedProduct(s.products, [](QJsonObject &p) {
                    QJsonObject parameters = p.value("parameters").toObject();
                    parameters["colour"] = "red";
                    p["parameters"] = parameters;
                });
            },
            u"unknown parameter colour"_s);
    row(
            "missing name",
            [](CatalogSources &s) {
                s.presets = patchedFirst(s.presets, u"presets"_s,
                                         [](QJsonObject &p) { p["name"] = ""; });
            },
            u"preset breaker-1p-c16: missing name"_s);
    row(
            "missing source",
            [](CatalogSources &s) {
                s.products = patchedFirst(s.products, u"series"_s,
                                          [](QJsonObject &series) { series.remove("source"); });
            },
            u"series Acme B: missing source"_s);
    row(
            "plain http",
            [](CatalogSources &s) {
                s.products = patchedFirst(s.products, u"series"_s, [](QJsonObject &series) {
                    QJsonObject source = series.value("source").toObject();
                    source["url"] = "http://example.com/b";
                    series["source"] = source;
                });
            },
            u"source URL must start with https://"_s);
    row(
            "bad date",
            [](CatalogSources &s) {
                s.products = patchedFirst(s.products, u"series"_s, [](QJsonObject &series) {
                    QJsonObject source = series.value("source").toObject();
                    source["accessed"] = "20.11.2026";
                    series["source"] = source;
                });
            },
            u"source access date must be YYYY-MM-DD"_s);
    row(
            "duplicate product",
            [](CatalogSources &s) {
                s.products = patchedFirst(s.products, u"series"_s, [](QJsonObject &series) {
                    QJsonArray products = series.value("products").toArray();
                    products.append(products.at(0));
                    series["products"] = products;
                });
            },
            u"duplicate product Acme B16 1P"_s);
    row(
            "bad wire section",
            [](CatalogSources &s) {
                s.presets = patchedFirst(s.presets, u"presets"_s,
                                         [](QJsonObject &p) { p["wireSection"] = 0; });
            },
            u"wireSection must be positive"_s);
    row(
            "unknown terminal role",
            [](CatalogSources &s) {
                s.devices = patchedFirst(s.devices, u"deviceTypes"_s, [](QJsonObject &type) {
                    QJsonArray variants = type.value("variants").toArray();
                    QJsonObject variant = variants.at(0).toObject();
                    QJsonArray terminals = variant.value("terminals").toArray();
                    QJsonObject first = terminals.at(0).toObject();
                    first["role"] = "X";
                    terminals.replace(0, first);
                    variant["terminals"] = terminals;
                    variants.replace(0, variant);
                    type["variants"] = variants;
                });
            },
            u"device type breaker 1P: terminal 1 has unknown role X"_s);
    row(
            "bar missing role",
            [](CatalogSources &s) {
                s.devices = patchedFirst(s.devices, u"bars"_s,
                                         [](QJsonObject &bar) { bar.remove("role"); });
            },
            u"bar nbar: missing role"_s);
    row(
            "bar unknown role",
            [](CatalogSources &s) {
                s.devices = patchedFirst(s.devices, u"bars"_s,
                                         [](QJsonObject &bar) { bar["role"] = "Q"; });
            },
            u"bar nbar: unknown role Q"_s);
    row(
            "supply unknown role",
            [](CatalogSources &s) {
                s.devices = patched(s.devices, [](QJsonObject &root) {
                    root["supplies"] = QJsonArray{ QJsonObject{
                            { "id", "s" },
                            { "picture", "s.svg" },
                            { "terminals",
                              QJsonArray{ QJsonObject{ { "name", "L" },
                                                       { "x", 1 },
                                                       { "y", 2 },
                                                       { "role", "X" } } } } } };
                });
            },
            u"supply s: terminal L has unknown role X"_s);
    row(
            "supply duplicate terminal",
            [](CatalogSources &s) {
                const QJsonObject terminal{ { "name", "L" }, { "x", 1 }, { "y", 2 } };
                s.devices = patched(s.devices, [&](QJsonObject &root) {
                    root["supplies"] = QJsonArray{ QJsonObject{
                            { "id", "s" },
                            { "picture", "s.svg" },
                            { "terminals", QJsonArray{ terminal, terminal } } } };
                });
            },
            u"supply s: duplicate terminal L"_s);
    row(
            "busbar preset with a type",
            [](CatalogSources &s) {
                s.presets = patched(s.presets, [](QJsonObject &root) {
                    QJsonArray presets = root.value("presets").toArray();
                    QJsonObject comb = presets.at(2).toObject();
                    comb["type"] = "breaker";
                    presets.replace(2, comb);
                    root["presets"] = presets;
                });
            },
            u"preset comb-busbar-1p: a busbar preset has no type, poles, parameters or wire "
            "section"_s);
    row(
            "busbar preset with unknown busbar",
            [](CatalogSources &s) {
                s.presets = patched(s.presets, [](QJsonObject &root) {
                    QJsonArray presets = root.value("presets").toArray();
                    QJsonObject comb = presets.at(2).toObject();
                    comb["busbar"] = "comb-9p";
                    presets.replace(2, comb);
                    root["presets"] = presets;
                });
            },
            u"preset comb-busbar-1p: unknown busbar type comb-9p"_s);
    row(
            "busbar type without picture",
            [](CatalogSources &s) {
                s.devices = patchedFirst(s.devices, u"busbars"_s,
                                         [](QJsonObject &b) { b.remove("picture"); });
            },
            u"busbar comb-1p: missing picture"_s);
    row(
            "socket with three places",
            [](CatalogSources &s) {
                s.loads = patched(s.loads, [](QJsonObject &root) {
                    QJsonArray loads = root.value("loads").toArray();
                    QJsonObject socket = loads.at(1).toObject();
                    QJsonArray places = socket.value("places").toArray();
                    places.append(places.at(0));
                    socket["places"] = places;
                    loads.replace(1, socket);
                    root["loads"] = loads;
                });
            },
            u"load socket: a socket needs one or two places"_s);
    row(
            "lamp product without power",
            [](CatalogSources &s) {
                s.products = patched(s.products, [](QJsonObject &root) {
                    QJsonArray series = root.value("series").toArray();
                    QJsonObject lamps = series.at(3).toObject();
                    QJsonArray products = lamps.value("products").toArray();
                    QJsonObject product = products.at(0).toObject();
                    product.remove("parameters");
                    products.replace(0, product);
                    lamps["products"] = products;
                    series.replace(3, lamps);
                    root["series"] = series;
                });
            },
            u"product Acme L12: power must be an integer 1 to 15000"_s);
    row(
            "busbar product with one module",
            [](CatalogSources &s) {
                s.products = patched(s.products, [](QJsonObject &root) {
                    QJsonArray series = root.value("series").toArray();
                    QJsonObject combs = series.at(4).toObject();
                    QJsonArray products = combs.value("products").toArray();
                    QJsonObject product = products.at(0).toObject();
                    product["parameters"] = QJsonObject{ { "modules", 1 } };
                    products.replace(0, product);
                    combs["products"] = products;
                    series.replace(4, combs);
                    root["series"] = series;
                });
            },
            u"product Acme C12: modules must be an integer of at least 2"_s);
    row(
            "enclosure product with parameters",
            [](CatalogSources &s) {
                s.products = patched(s.products, [](QJsonObject &root) {
                    QJsonArray series = root.value("series").toArray();
                    QJsonObject boxes = series.at(1).toObject();
                    QJsonArray products = boxes.value("products").toArray();
                    QJsonObject product = products.at(0).toObject();
                    product["parameters"] = QJsonObject{ { "x", 1 } };
                    products.replace(0, product);
                    boxes["products"] = products;
                    series.replace(1, boxes);
                    root["series"] = series;
                });
            },
            u"product Acme Box 12: has no parameters"_s);
    row(
            "unknown product type",
            [](CatalogSources &s) {
                s.products = patchedFirst(s.products, u"series"_s,
                                          [](QJsonObject &series) { series["type"] = "kettle"; });
            },
            u"product Acme B16 1P: unknown product type kettle"_s);
    row(
            "no rows",
            [](CatalogSources &s) {
                s.enclosures = patchedFirst(s.enclosures, u"enclosures"_s,
                                            [](QJsonObject &e) { e["rows"] = 0; });
            },
            u"enclosure-12: rows must be positive"_s);
}

void TestCatalog::rejectsInvalidCatalog()
{
    QFETCH(Edit, edit);
    QFETCH(QString, expected);
    CatalogSources sources = fixture();
    edit(sources);
    const CatalogLoad load = loadCatalog(sources);
    const bool found = std::any_of(load.errors.cbegin(), load.errors.cend(),
                                   [&](const QString &e) { return e.contains(expected); });
    QVERIFY2(found,
             qPrintable(u"expected \"%1\" in:\n%2"_s.arg(expected, load.errors.join(u'\n'))));
}

void TestCatalog::embeddedCatalogLoadsWithoutErrors()
{
    const CatalogLoad load = loadCatalog(embeddedCatalogSources());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
}

void TestCatalog::deviceTypesMatchSpec()
{
    const Catalog &catalog = embeddedCatalog();
    QStringList ids;
    for (const DeviceType &type : catalog.deviceTypes)
        ids << type.id;
    QCOMPARE(ids,
             (QStringList{ "breaker", "rcd", "rcbo", "voltage-relay", "switch-disconnector" }));

    const auto numbers = [](std::initializer_list<int> values) {
        QJsonArray array;
        for (int v : values)
            array.append(v);
        return array;
    };
    const QList<TerminalSpec> twoPole{ { "1", { 9, 8 }, std::nullopt },
                                       { "3", { 27, 8 }, std::nullopt },
                                       { "2", { 9, 82 }, std::nullopt },
                                       { "4", { 27, 82 }, std::nullopt } };
    const QList<TerminalSpec> threePole{
        { "1", { 9, 8 }, std::nullopt },   { "3", { 27, 8 }, std::nullopt },
        { "5", { 45, 8 }, std::nullopt },  { "2", { 9, 82 }, std::nullopt },
        { "4", { 27, 82 }, std::nullopt }, { "6", { 45, 82 }, std::nullopt }
    };
    const QList<TerminalSpec> fourPole{
        { "1", { 9, 8 }, std::nullopt },   { "3", { 27, 8 }, std::nullopt },
        { "5", { 45, 8 }, std::nullopt },  { "7", { 63, 8 }, std::nullopt },
        { "2", { 9, 82 }, std::nullopt },  { "4", { 27, 82 }, std::nullopt },
        { "6", { 45, 82 }, std::nullopt }, { "8", { 63, 82 }, std::nullopt }
    };
    const QList<TerminalSpec> withNeutral{ { "1", { 9, 8 }, Conductor::L },
                                           { "N1", { 27, 8 }, Conductor::N },
                                           { "2", { 9, 82 }, Conductor::L },
                                           { "N2", { 27, 82 }, Conductor::N } };

    QCOMPARE(catalog.deviceType(u"breaker")->designation, QStringLiteral("QF"));
    QCOMPARE(catalog.deviceType(u"rcd")->designation, QStringLiteral("QD"));
    QCOMPARE(catalog.deviceType(u"rcbo")->designation, QStringLiteral("QFD"));
    QCOMPARE(catalog.deviceType(u"voltage-relay")->designation, QStringLiteral("KV"));
    QCOMPARE(catalog.deviceType(u"switch-disconnector")->designation, QStringLiteral("QS"));

    const DeviceType *breaker = catalog.deviceType(u"breaker");
    QCOMPARE(breaker->name, QStringLiteral("Circuit breaker"));
    QCOMPARE(breaker->allowedValues,
             (QJsonObject{ { "curve", QJsonArray{ "B", "C", "D" } },
                           { "ratedCurrent", numbers({ 6, 10, 16, 20, 25, 32, 40, 50, 63 }) } }));
    QCOMPARE(breaker->variants.size(), 4);
    const DeviceVariant *b1 = breaker->variant(u"1P");
    QCOMPARE(b1->modules, 1);
    QCOMPARE(b1->picture, QStringLiteral("breaker-1p.svg"));
    QCOMPARE(b1->terminals,
             (QList<TerminalSpec>{ { "1", { 9, 8 }, Conductor::L },
                                   { "2", { 9, 82 }, Conductor::L } }));
    const DeviceVariant *b2 = breaker->variant(u"2P");
    QCOMPARE(b2->modules, 2);
    QCOMPARE(b2->picture, QStringLiteral("breaker-2p.svg"));
    QCOMPARE(b2->terminals, twoPole);
    const DeviceVariant *b3 = breaker->variant(u"3P");
    QCOMPARE(b3->modules, 3);
    QCOMPARE(b3->picture, QStringLiteral("breaker-3p.svg"));
    QCOMPARE(b3->terminals, threePole);
    const DeviceVariant *b4 = breaker->variant(u"4P");
    QCOMPARE(b4->modules, 4);
    QCOMPARE(b4->picture, QStringLiteral("breaker-4p.svg"));
    QCOMPARE(b4->terminals, fourPole);

    const DeviceType *rcd = catalog.deviceType(u"rcd");
    QCOMPARE(rcd->name, QStringLiteral("Residual current device (RCD)"));
    QCOMPARE(rcd->allowedValues,
             (QJsonObject{ { "ratedCurrent", numbers({ 25, 32, 40, 63 }) },
                           { "residualCurrent", numbers({ 30, 100 }) },
                           { "rcdType", QJsonArray{ "A", "AC" } } }));
    QCOMPARE(rcd->variants.size(), 2);
    const DeviceVariant *r2 = rcd->variant(u"2P");
    QCOMPARE(r2->modules, 2);
    QCOMPARE(r2->picture, QStringLiteral("rcd-2p.svg"));
    QCOMPARE(r2->terminals, withNeutral);
    const DeviceVariant *r4 = rcd->variant(u"4P");
    QCOMPARE(r4->modules, 4);
    QCOMPARE(r4->picture, QStringLiteral("rcd-4p.svg"));
    QCOMPARE(r4->terminals,
             (QList<TerminalSpec>{ { "1", { 9, 8 }, std::nullopt },
                                   { "3", { 27, 8 }, std::nullopt },
                                   { "5", { 45, 8 }, std::nullopt },
                                   { "N1", { 63, 8 }, Conductor::N },
                                   { "2", { 9, 82 }, std::nullopt },
                                   { "4", { 27, 82 }, std::nullopt },
                                   { "6", { 45, 82 }, std::nullopt },
                                   { "N2", { 63, 82 }, Conductor::N } }));

    const DeviceType *rcbo = catalog.deviceType(u"rcbo");
    QCOMPARE(rcbo->name, QStringLiteral("Residual current circuit breaker (RCBO)"));
    QCOMPARE(rcbo->allowedValues,
             (QJsonObject{ { "curve", QJsonArray{ "B", "C", "D" } },
                           { "ratedCurrent", numbers({ 6, 10, 16, 20, 25, 32 }) },
                           { "residualCurrent", numbers({ 30 }) },
                           { "rcdType", QJsonArray{ "A", "AC" } } }));
    QCOMPARE(rcbo->variants.size(), 1);
    const DeviceVariant *c = rcbo->variant(u"1P+N");
    QCOMPARE(c->modules, 2);
    QCOMPARE(c->picture, QStringLiteral("rcbo-1pn.svg"));
    QCOMPARE(c->terminals, withNeutral);

    const DeviceType *relay = catalog.deviceType(u"voltage-relay");
    QCOMPARE(relay->name, QStringLiteral("Voltage relay"));
    QCOMPARE(relay->allowedValues,
             (QJsonObject{ { "ratedCurrent", numbers({ 25, 32, 40, 50, 63 }) } }));
    QCOMPARE(relay->variants.size(), 1);
    const DeviceVariant *kv = relay->variant(u"1P+N");
    QCOMPARE(kv->modules, 2);
    QCOMPARE(kv->picture, QStringLiteral("voltage-relay-1pn.svg"));
    QCOMPARE(kv->terminals, withNeutral);

    const DeviceType *qs = catalog.deviceType(u"switch-disconnector");
    QCOMPARE(qs->name, QStringLiteral("Switch-disconnector"));
    QVERIFY(!qs->protection && !qs->voltageRelay);
    QCOMPARE(qs->allowedValues,
             (QJsonObject{ { "ratedCurrent", numbers({ 32, 40, 63, 100, 125 }) } }));
    QCOMPARE(qs->variants.size(), 4);
    const DeviceVariant *q1 = qs->variant(u"1P");
    QCOMPARE(q1->modules, 1);
    QCOMPARE(q1->picture, QStringLiteral("switch-disconnector-1p.svg"));
    QCOMPARE(q1->terminals,
             (QList<TerminalSpec>{ { "1", { 9, 8 }, Conductor::L },
                                   { "2", { 9, 82 }, Conductor::L } }));
    QCOMPARE(q1->contacts, (QList<ContactSpec>{ { "1", "2" } }));
    const DeviceVariant *q2 = qs->variant(u"2P");
    QCOMPARE(q2->modules, 2);
    QCOMPARE(q2->picture, QStringLiteral("switch-disconnector-2p.svg"));
    QCOMPARE(q2->terminals, twoPole);
    QCOMPARE(q2->contacts, (QList<ContactSpec>{ { "1", "2" }, { "3", "4" } }));
    const DeviceVariant *q3 = qs->variant(u"3P");
    QCOMPARE(q3->modules, 3);
    QCOMPARE(q3->picture, QStringLiteral("switch-disconnector-3p.svg"));
    QCOMPARE(q3->terminals, threePole);
    const DeviceVariant *q4 = qs->variant(u"4P");
    QCOMPARE(q4->modules, 4);
    QCOMPARE(q4->picture, QStringLiteral("switch-disconnector-4p.svg"));
    QCOMPARE(q4->terminals, fourPole);

    QCOMPARE(catalog.bars.size(), 2);
    QCOMPARE(catalog.bars.at(0).id, QStringLiteral("nbar"));
    QCOMPARE(catalog.bars.at(0).picture, QStringLiteral("nbar.svg"));
    QCOMPARE(catalog.bars.at(1).id, QStringLiteral("pebar"));
    QCOMPARE(catalog.bars.at(1).picture, QStringLiteral("pebar.svg"));
    for (const BarType &bar : catalog.bars) {
        QCOMPARE(bar.pitch, 9.0);
        QCOMPARE(bar.terminal, QPointF(4.5, 8));
    }
}

void TestCatalog::terminalRolesMatchSpec()
{
    const Catalog &catalog = embeddedCatalog();
    const auto roles = [](const DeviceVariant *variant) {
        QList<std::optional<Conductor>> result;
        for (const TerminalSpec &t : variant->terminals)
            result << t.role;
        return result;
    };
    using Roles = QList<std::optional<Conductor>>;
    const std::optional<Conductor> L = Conductor::L, N = Conductor::N;
    QCOMPARE(roles(catalog.deviceType(u"breaker")->variant(u"1P")), (Roles{ L, L }));
    QCOMPARE(roles(catalog.deviceType(u"breaker")->variant(u"2P")),
             (Roles{ std::nullopt, std::nullopt, std::nullopt, std::nullopt }));
    const std::optional<Conductor> none;
    QCOMPARE(roles(catalog.deviceType(u"breaker")->variant(u"3P")), (Roles(6, none)));
    QCOMPARE(roles(catalog.deviceType(u"breaker")->variant(u"4P")), (Roles(8, none)));
    QCOMPARE(roles(catalog.deviceType(u"switch-disconnector")->variant(u"3P")), (Roles(6, none)));
    QCOMPARE(roles(catalog.deviceType(u"switch-disconnector")->variant(u"4P")), (Roles(8, none)));
    // Terminal order of the RCD 4P is 1, 3, 5, N1, 2, 4, 6, N2.
    QCOMPARE(roles(catalog.deviceType(u"rcd")->variant(u"4P")),
             (Roles{ none, none, none, N, none, none, none, N }));
    // Terminal order is 1, N1, 2, N2.
    QCOMPARE(roles(catalog.deviceType(u"rcd")->variant(u"2P")), (Roles{ L, N, L, N }));
    QCOMPARE(roles(catalog.deviceType(u"rcbo")->variant(u"1P+N")), (Roles{ L, N, L, N }));
    QCOMPARE(catalog.bars.at(0).role, Conductor::N);
    QCOMPARE(catalog.bars.at(1).role, Conductor::PE);

    const SupplyType *supply = catalog.supply(u"supply-1p");
    QVERIFY(supply && !catalog.supply(u"nope"));
    QCOMPARE(supply->picture, QStringLiteral("supply-1p.svg"));
    QCOMPARE(supply->terminals,
             (QList<TerminalSpec>{ { "L", { 9, 28 }, Conductor::L },
                                   { "N", { 27, 28 }, Conductor::N },
                                   { "PE", { 45, 28 }, Conductor::PE } }));
    QCOMPARE(supply->upstreamCurve, QStringLiteral("C"));
    QCOMPARE(supply->upstreamRating, 50.0);
    QVERIFY(!supply->threePhase());

    const SupplyType *threePhase = catalog.supply(u"supply-3p");
    QVERIFY(threePhase);
    QCOMPARE(threePhase->picture, QStringLiteral("supply-3p.svg"));
    QCOMPARE(threePhase->terminals,
             (QList<TerminalSpec>{ { "L1", { 9, 28 }, Conductor::L1 },
                                   { "L2", { 27, 28 }, Conductor::L2 },
                                   { "L3", { 45, 28 }, Conductor::L3 },
                                   { "N", { 63, 28 }, Conductor::N },
                                   { "PE", { 81, 28 }, Conductor::PE } }));
    QCOMPARE(threePhase->upstreamCurve, QStringLiteral("C"));
    QCOMPARE(threePhase->upstreamRating, 32.0);
    QVERIFY(threePhase->threePhase());
}

void TestCatalog::enclosuresMatchSpec()
{
    const Catalog &catalog = embeddedCatalog();
    QCOMPARE(catalog.enclosures.size(), 3);
    struct Expected
    {
        const char *id;
        int modules, rows, bars;
    };
    const std::array<Expected, 3> expected = { { { "enclosure-12", 12, 1, 8 },
                                                 { "enclosure-24", 24, 2, 12 },
                                                 { "enclosure-36", 36, 3, 16 } } };
    for (int i = 0; i < 3; ++i) {
        const EnclosureType &e = catalog.enclosures.at(i);
        QCOMPARE(e.id, QString::fromLatin1(expected[i].id));
        QCOMPARE(e.modules, expected[i].modules);
        QCOMPARE(e.rows, expected[i].rows);
        QCOMPARE(e.nBarTerminals, expected[i].bars);
        QCOMPARE(e.peBarTerminals, expected[i].bars);
        QCOMPARE(e.picture, QStringLiteral("enclosure-%1.svg").arg(expected[i].modules));
    }
}

// Edits the load with the given id.
QByteArray patchedLoad(const QByteArray &json, const QString &id,
                       const std::function<void(QJsonObject &)> &edit)
{
    return patched(json, [&](QJsonObject &root) {
        QJsonArray array = root.value("loads").toArray();
        for (int i = 0; i < array.size(); ++i) {
            QJsonObject o = array.at(i).toObject();
            if (o.value("id").toString() != id)
                continue;
            edit(o);
            array.replace(i, o);
        }
        root.insert("loads", array);
    });
}

void TestCatalog::loadsValidLoads()
{
    const CatalogLoad load = loadCatalog(fixture());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    const Catalog &catalog = load.catalog;
    QVERIFY(!catalog.loadType(u"fridge"));
    const LoadType *kettle = catalog.loadType(u"kettle");
    QVERIFY(kettle);
    QVERIFY(kettle->plugsIn);
    QCOMPARE(kettle->power, 2000);
    QCOMPARE(kettle->size, QSizeF(36, 36));
    const LoadType *socket = catalog.loadType(u"socket");
    QVERIFY(socket);
    QCOMPARE(socket->places.size(), 2);
    QCOMPARE(socket->power, 0);
    QCOMPARE(socket->terminals.size(), 3);
    QCOMPARE(socket->terminals.at(0).role, std::optional(Conductor::L));
    QCOMPARE(socket->terminals.at(1).role, std::optional(Conductor::N));
    QCOMPARE(socket->terminals.at(2).role, std::optional(Conductor::PE));
    QCOMPARE(catalog.loadType(u"lamp")->caption, QStringLiteral("Lamp"));
    QVERIFY(catalog.loadType(u"lamp")->burnsOnSurge);
    QVERIFY(!kettle->burnsOnSurge);
    QCOMPARE(catalog.enclosures.at(0).size, QSizeF(280, 244));
}

void TestCatalog::rejectsInvalidLoads_data()
{
    QTest::addColumn<Edit>("edit");
    QTest::addColumn<QString>("expected");

    const auto row = [](const char *name, const Edit &edit, const QString &expected) {
        QTest::newRow(name) << edit << expected;
    };
    const auto load = [](const QString &id, const std::function<void(QJsonObject &)> &change) {
        return Edit([=](CatalogSources &s) { s.loads = patchedLoad(s.loads, id, change); });
    };
    row("missing name", load(u"lamp"_s, [](QJsonObject &o) { o["name"] = ""; }),
        u"load lamp: missing name"_s);
    row("missing description", load(u"lamp"_s, [](QJsonObject &o) { o["description"] = ""; }),
        u"load lamp: missing description"_s);
    row("missing picture", load(u"lamp"_s, [](QJsonObject &o) { o["picture"] = ""; }),
        u"load lamp: missing picture"_s);
    row("zero width", load(u"lamp"_s, [](QJsonObject &o) { o["width"] = 0; }),
        u"load lamp: width and height must be positive"_s);
    row("negative height", load(u"lamp"_s, [](QJsonObject &o) { o["height"] = -1; }),
        u"load lamp: width and height must be positive"_s);
    row("zero power", load(u"lamp"_s, [](QJsonObject &o) { o["power"] = 0; }),
        u"load lamp: power must be 1 to 15000 W"_s);
    row("huge power", load(u"kettle"_s, [](QJsonObject &o) { o["power"] = 15001; }),
        u"load kettle: power must be 1 to 15000 W"_s);
    row("socket with power", load(u"socket"_s, [](QJsonObject &o) { o["power"] = 5; }),
        u"load socket: a socket has no power"_s);
    row("plug-in with terminals",
        load(u"kettle"_s,
             [](QJsonObject &o) {
                 o["terminals"] = QJsonArray{ QJsonObject{ { "name", "L" }, { "role", "L" } } };
             }),
        u"load kettle: a plug-in appliance has no terminals, places or caption"_s);
    row("plug-in with places",
        load(u"kettle"_s,
             [](QJsonObject &o) { o["places"] = QJsonArray{ QJsonObject{}, QJsonObject{} }; }),
        u"load kettle: a plug-in appliance has no terminals, places or caption"_s);
    row("plug-in with caption", load(u"kettle"_s, [](QJsonObject &o) { o["caption"] = "Kettle"; }),
        u"load kettle: a plug-in appliance has no terminals, places or caption"_s);
    row("two terminals",
        load(u"lamp"_s,
             [](QJsonObject &o) {
                 QJsonArray terminals = o.value("terminals").toArray();
                 terminals.removeLast();
                 o["terminals"] = terminals;
             }),
        u"load lamp: terminals must be L, N and PE, or L1, L2, L3, (N) and PE, with matching roles"_s);
    row("mismatched role",
        load(u"lamp"_s,
             [](QJsonObject &o) {
                 QJsonArray terminals = o.value("terminals").toArray();
                 QJsonObject first = terminals.at(0).toObject();
                 first["role"] = "N";
                 terminals.replace(0, first);
                 o["terminals"] = terminals;
             }),
        u"load lamp: terminals must be L, N and PE, or L1, L2, L3, (N) and PE, with matching roles"_s);
    row("L1 L2 PE",
        load(u"lamp"_s,
             [](QJsonObject &o) {
                 const auto terminal = [](const char *name, const char *role) {
                     return QJsonObject{ { "name", name }, { "role", role } };
                 };
                 o["terminals"] = QJsonArray{ terminal("L1", "L1"), terminal("L2", "L2"),
                                              terminal("PE", "PE") };
             }),
        u"load lamp: terminals must be L, N and PE, or L1, L2, L3, (N) and PE, with matching roles"_s);
    row("power factor too low", load(u"lamp"_s, [](QJsonObject &o) { o["powerFactor"] = 0.4; }),
        u"load lamp: powerFactor must be 0.5 to 1"_s);
    row("missing caption", load(u"lamp"_s, [](QJsonObject &o) { o["caption"] = ""; }),
        u"load lamp: missing caption"_s);
    row("no places",
        load(u"socket"_s,
             [](QJsonObject &o) {
                 QJsonArray places = o.value("places").toArray();
                 places = QJsonArray();
                 o["places"] = places;
             }),
        u"load socket: a socket needs one or two places"_s);
    row(
            "duplicate load", [](CatalogSources &s) { s.loads = appendCopy(s.loads, u"loads"_s); },
            u"duplicate id lamp"_s);
    row(
            "enclosure without size",
            [](CatalogSources &s) {
                s.enclosures = patchedFirst(s.enclosures, u"enclosures"_s,
                                            [](QJsonObject &e) { e["width"] = 0; });
            },
            u"enclosure-12: width and height must be positive"_s);
}

void TestCatalog::rejectsInvalidLoads()
{
    QFETCH(Edit, edit);
    QFETCH(QString, expected);
    CatalogSources sources = fixture();
    edit(sources);
    const CatalogLoad load = loadCatalog(sources);
    QVERIFY2(load.errors.contains(expected),
             qPrintable(u"expected \"%1\" in:\n%2"_s.arg(expected, load.errors.join(u'\n'))));
}

void TestCatalog::loadTypesMatchSpec()
{
    const Catalog &catalog = embeddedCatalog();
    struct Expected
    {
        const char *id, *name, *caption;
        int power;
        bool plugsIn;
        QSizeF size;
        QList<QPointF> terminals; // L, N, PE; or L1, L2, L3, (N), PE
        LoadConnection connection = LoadConnection::Single;
        double powerFactor = 1;
    };
    const QList<QPointF> noTerminals;
    const std::array<Expected, 21> expected = { {
            { "ceiling-lamp",
              "Ceiling lamp",
              "Lamp",
              10,
              false,
              { 36, 36 },
              { { 9, 4.5 }, { 18, 4.5 }, { 27, 4.5 } } },
            { "socket",
              "Double socket",
              "Socket",
              0,
              false,
              { 54, 27 },
              { { 13.5, 4.5 }, { 27, 4.5 }, { 40.5, 4.5 } } },
            { "single-socket",
              "Single socket",
              "Socket",
              0,
              false,
              { 36, 27 },
              { { 9, 4.5 }, { 18, 4.5 }, { 27, 4.5 } } },
            { "kettle", "Kettle", "", 2000, true, { 36, 36 }, noTerminals },
            { "washing-machine", "Washing machine", "", 2200, true, { 36, 36 }, noTerminals },
            { "refrigerator", "Refrigerator", "", 150, true, { 36, 36 }, noTerminals },
            { "tv", "TV", "", 120, true, { 36, 36 }, noTerminals },
            { "microwave", "Microwave", "", 1200, true, { 36, 36 }, noTerminals },
            { "air-conditioner", "Air conditioner", "", 1000, true, { 36, 36 }, noTerminals },
            { "water-heater", "Water heater", "", 2000, true, { 36, 36 }, noTerminals },
            { "heater", "Electric heater", "", 2000, true, { 36, 36 }, noTerminals },
            { "iron", "Iron", "", 2000, true, { 36, 36 }, noTerminals },
            { "hair-dryer", "Hair dryer", "", 1800, true, { 36, 36 }, noTerminals },
            { "vacuum-cleaner", "Vacuum cleaner", "", 1400, true, { 36, 36 }, noTerminals },
            { "oven", "Oven", "", 3500, true, { 36, 36 }, noTerminals },
            { "dishwasher", "Dishwasher", "", 2000, true, { 36, 36 }, noTerminals },
            { "computer", "Computer", "", 300, true, { 36, 36 }, noTerminals },
            { "cooktop",
              "Electric cooktop",
              "Cooktop",
              7000,
              false,
              { 54, 36 },
              { { 18, 4.5 }, { 27, 4.5 }, { 36, 4.5 } } },
            { "floor-heating",
              "Underfloor heating",
              "Floor heating",
              1500,
              false,
              { 54, 36 },
              { { 18, 4.5 }, { 27, 4.5 }, { 36, 4.5 } } },
            { "cooktop-3p",
              "Three-phase cooktop",
              "Cooktop",
              7000,
              false,
              { 90, 36 },
              { { 18, 4.5 }, { 31.5, 4.5 }, { 45, 4.5 }, { 58.5, 4.5 }, { 72, 4.5 } },
              LoadConnection::Star },
            { "pump",
              "Pump motor",
              "Pump",
              3000,
              false,
              { 54, 36 },
              { { 9, 4.5 }, { 21, 4.5 }, { 33, 4.5 }, { 45, 4.5 } },
              LoadConnection::Delta,
              0.8 },
    } };
    QCOMPARE(catalog.loads.size(), 21);
    for (int i = 0; i < 21; ++i) {
        const LoadType &l = catalog.loads.at(i);
        const Expected &e = expected[i];
        QCOMPARE(l.id, QString::fromLatin1(e.id));
        QCOMPARE(l.name, QString::fromLatin1(e.name));
        QCOMPARE(l.caption, QString::fromLatin1(e.caption));
        QCOMPARE(l.power, e.power);
        QCOMPARE(l.plugsIn, e.plugsIn);
        QCOMPARE(l.picture, QString::fromLatin1(e.id) + u".svg"_s);
        QCOMPARE(l.size, e.size);
        QVERIFY(!l.description.isEmpty());
        QCOMPARE(l.terminals.size(), e.terminals.size());
        QCOMPARE(l.connection(), e.connection);
        QCOMPARE(l.threePhase(), e.connection != LoadConnection::Single);
        QCOMPARE(l.powerFactor, e.powerFactor);
        QCOMPARE(l.inPartsList,
                 std::string_view(e.id) == "ceiling-lamp" || std::string_view(e.id) == "socket"
                         || std::string_view(e.id) == "single-socket");
        QList<std::pair<const char *, Conductor>> terminals
                = { { "L", Conductor::L }, { "N", Conductor::N }, { "PE", Conductor::PE } };
        if (e.connection == LoadConnection::Star)
            terminals = { { "L1", Conductor::L1 },
                          { "L2", Conductor::L2 },
                          { "L3", Conductor::L3 },
                          { "N", Conductor::N },
                          { "PE", Conductor::PE } };
        else if (e.connection == LoadConnection::Delta)
            terminals = { { "L1", Conductor::L1 },
                          { "L2", Conductor::L2 },
                          { "L3", Conductor::L3 },
                          { "PE", Conductor::PE } };
        for (int t = 0; t < e.terminals.size(); ++t) {
            QCOMPARE(l.terminals.at(t).name, QString::fromLatin1(terminals[t].first));
            QCOMPARE(l.terminals.at(t).position, e.terminals.at(t));
            QCOMPARE(l.terminals.at(t).role, std::optional(terminals[t].second));
        }
        QList<QPointF> places;
        if (l.id == u"socket")
            places = { { 4.5, 40.5 }, { 49.5, 40.5 } };
        else if (l.id == u"single-socket")
            places = { { 18, 40.5 } };
        QCOMPARE(l.places, places);
    }
}

void TestCatalog::deviceContactsMatchSpec()
{
    const Catalog &catalog = embeddedCatalog();
    const auto contacts = [&](QStringView type, QStringView poles) {
        return catalog.deviceType(type)->variant(poles)->contacts;
    };
    QCOMPARE(contacts(u"breaker", u"1P"), (QList<ContactSpec>{ { "1", "2" } }));
    QCOMPARE(contacts(u"breaker", u"2P"), (QList<ContactSpec>{ { "1", "2" }, { "3", "4" } }));
    QCOMPARE(contacts(u"breaker", u"3P"),
             (QList<ContactSpec>{ { "1", "2" }, { "3", "4" }, { "5", "6" } }));
    QCOMPARE(contacts(u"breaker", u"4P"),
             (QList<ContactSpec>{ { "1", "2" }, { "3", "4" }, { "5", "6" }, { "7", "8" } }));
    QCOMPARE(contacts(u"switch-disconnector", u"3P"), contacts(u"breaker", u"3P"));
    QCOMPARE(contacts(u"switch-disconnector", u"4P"), contacts(u"breaker", u"4P"));
    QCOMPARE(contacts(u"rcd", u"4P"),
             (QList<ContactSpec>{ { "1", "2" }, { "3", "4" }, { "5", "6" }, { "N1", "N2" } }));
    QCOMPARE(contacts(u"rcd", u"2P"), (QList<ContactSpec>{ { "1", "2" }, { "N1", "N2" } }));
    QCOMPARE(contacts(u"rcbo", u"1P+N"), (QList<ContactSpec>{ { "1", "2" }, { "N1", "N2" } }));
    QVERIFY(catalog.deviceType(u"voltage-relay"));
    QCOMPARE(contacts(u"voltage-relay", u"1P+N"), (QList<ContactSpec>{ { "1", "2" } }));
    for (const DeviceType &type : catalog.deviceTypes) {
        for (const DeviceVariant &variant : type.variants) {
            const QList<ContactSpec> links = type.id == u"voltage-relay"
                    ? QList<ContactSpec>{ { "N1", "N2" } }
                    : QList<ContactSpec>();
            QCOMPARE(variant.links, links);
        }
    }
}

void TestCatalog::loadsProtection()
{
    const CatalogLoad plain = loadCatalog(fixture());
    QVERIFY2(plain.errors.isEmpty(), qPrintable(plain.errors.join(u'\n')));
    QVERIFY(!plain.catalog.deviceType(u"breaker")->protection);
    QCOMPARE(plain.catalog.wireTimeConstant, 0.0);

    CatalogSources sources = fixture();
    sources.devices = withProtection(sources.devices, goodProtection());
    sources.devices
            = withSupply(sources.devices, QJsonObject{ { "curve", "C" }, { "ratedCurrent", 50 } });
    sources.devices = patched(sources.devices, [](QJsonObject &root) {
        root["wires"] = wiresWith({ rating(1.5, 19), rating(2.5, 27) });
    });
    const CatalogLoad load = loadCatalog(sources);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    const std::optional<ProtectionSpec> &spec = load.catalog.deviceType(u"breaker")->protection;
    if (!spec)
        QFAIL("no protection spec");
    QCOMPARE(spec->timeConstant, 73.0);
    QCOMPARE(spec->tripFactor, std::optional<double>(1.3));
    QCOMPARE(spec->curves, (QMap<QString, InstantTripBand>{ { "C", { 5, 10 } } }));
    const SupplyType *supply = load.catalog.supply(u"supply-1p");
    QCOMPARE(supply->upstreamCurve, QStringLiteral("C"));
    QCOMPARE(supply->upstreamRating, 50.0);
    QCOMPARE(load.catalog.wireTimeConstant, 120.0);
    QCOMPARE(load.catalog.ampacity(2.5), 27.0);
}

void TestCatalog::protectionMatchesSpec()
{
    const Catalog &catalog = embeddedCatalog();
    const QMap<QString, InstantTripBand> curves{ { "B", { 3, 5 } },
                                                 { "C", { 5, 10 } },
                                                 { "D", { 10, 20 } } };
    for (QStringView id : { u"breaker", u"rcbo" }) {
        const std::optional<ProtectionSpec> &spec = catalog.deviceType(id)->protection;
        if (!spec)
            QFAIL("no protection spec");
        QCOMPARE(spec->timeConstant, 73.0);
        QCOMPARE(spec->tripFactor, std::optional<double>(1.3));
        QCOMPARE(spec->curves, curves);
    }
    const std::optional<ProtectionSpec> &rcd = catalog.deviceType(u"rcd")->protection;
    if (!rcd)
        QFAIL("no protection spec");
    QCOMPARE(rcd->timeConstant, 73.0);
    QVERIFY(!rcd->tripFactor);
    QVERIFY(rcd->curves.isEmpty());
    const DeviceType *relay = catalog.deviceType(u"voltage-relay");
    QVERIFY(relay);
    if (!relay->protection)
        QFAIL("no protection spec");
    QCOMPARE(relay->protection->timeConstant, 73.0);
    QVERIFY(!relay->protection->tripFactor);
    QVERIFY(relay->protection->curves.isEmpty());
    QCOMPARE(relay->voltageRelay,
             std::optional(VoltageRelaySpec{ 250, 170, 245, 173, 0.5, 5, 15, 50 }));
    QCOMPARE(catalog.supply(u"supply-1p")->upstreamCurve, QStringLiteral("C"));
    QCOMPARE(catalog.supply(u"supply-1p")->upstreamRating, 50.0);
    QCOMPARE(catalog.wireTimeConstant, 120.0);
    const QList<WireRating> expected{ { 1.5, 19 }, { 2.5, 27 }, { 4, 38 },
                                      { 6, 46 },   { 10, 70 },  { 16, 85 } };
    QCOMPARE(catalog.wireRatings.size(), expected.size());
    for (qsizetype i = 0; i < expected.size(); ++i) {
        QCOMPARE(catalog.wireRatings.at(i).section, expected.at(i).section);
        QCOMPARE(catalog.wireRatings.at(i).ampacity, expected.at(i).ampacity);
    }
}

void TestCatalog::everyWireSectionHasAnAmpacity()
{
    const Catalog &catalog = embeddedCatalog();
    for (const double section : WireSections)
        QVERIFY2(catalog.ampacity(section) > 0, qPrintable(QString::number(section)));
    QCOMPARE(catalog.ampacity(3), 0.0);
}

void TestCatalog::embeddedAluminiumRatings()
{
    const Catalog &catalog = embeddedCatalog();
    const QList<WireRating> expected{ { 2.5, 20 }, { 4, 28 }, { 6, 36 }, { 10, 50 }, { 16, 60 } };
    QCOMPARE(catalog.aluminiumRatings.size(), expected.size());
    for (qsizetype i = 0; i < expected.size(); ++i) {
        QCOMPARE(catalog.aluminiumRatings.at(i).section, expected.at(i).section);
        QCOMPARE(catalog.aluminiumRatings.at(i).ampacity, expected.at(i).ampacity);
    }
    QCOMPARE(catalog.ampacity(2.5, Material::Aluminium), 20.0);
    QCOMPARE(catalog.ampacity(1.5, Material::Aluminium), 0.0);
    QCOMPARE(catalog.ampacity(1.5), 19.0);
}

void TestCatalog::onlyTheCeilingLampIsALight()
{
    const Catalog &catalog = embeddedCatalog();
    QCOMPARE(catalog.loads.size(), 21);
    for (const LoadType &load : catalog.loads)
        QCOMPARE(load.light, load.id == u"ceiling-lamp");
}

void TestCatalog::enclosureSizesMatchSpec()
{
    const Catalog &catalog = embeddedCatalog();
    QCOMPARE(catalog.enclosures.size(), 3);
    QCOMPARE(catalog.enclosures.at(0).size, QSizeF(280, 244));
    QCOMPARE(catalog.enclosures.at(1).size, QSizeF(280, 368));
    QCOMPARE(catalog.enclosures.at(2).size, QSizeF(280, 492));
}

void TestCatalog::loadStringsAreRegisteredForTranslation()
{
    const QStringList registered = catalogTranslationSources();
    const auto check
            = [&](const QString &text) { QVERIFY2(registered.contains(text), qPrintable(text)); };
    check(u"Loads"_s);
    for (const LoadType &l : embeddedCatalog().loads) {
        check(l.name);
        check(l.description);
        if (!l.caption.isEmpty())
            check(l.caption);
    }
}

void TestCatalog::presetsMatchSpec()
{
    const Catalog &catalog = embeddedCatalog();
    const auto params
            = [](const QString &curve, int rated, int residual = 0, const QString &rcdType = {}) {
                  QJsonObject o;
                  if (!curve.isEmpty())
                      o.insert("curve", curve);
                  o.insert("ratedCurrent", rated);
                  if (residual)
                      o.insert("residualCurrent", residual);
                  if (!rcdType.isEmpty())
                      o.insert("rcdType", rcdType);
                  return o;
              };
    struct Expected
    {
        const char *id, *name, *purpose, *type, *poles;
        QJsonObject parameters;
        std::optional<double> wireSection;
        const char *busbar = "";
    };
    const std::array<Expected, 19> expected = { {
            { "breaker-2p-c40", "Breaker 2P C40", "apartment main", "breaker", "2P",
              params("C", 40), 10 },
            { "switch-disconnector-2p-63", "Switch-disconnector 2P 63 A",
              "main switch, breaker in floor panel", "switch-disconnector", "2P", params({}, 63),
              std::nullopt },
            { "voltage-relay-63", "Voltage relay 63 A", "protects appliances from surges",
              "voltage-relay", "1P+N", params({}, 63), std::nullopt },
            { "rcd-2p-40-30", "RCD 40 A 30 mA", "leakage protection", "rcd", "2P",
              params({}, 40, 30, "A"), std::nullopt },
            { "breaker-1p-c10", "Breaker 1P C10", "lighting", "breaker", "1P", params("C", 10),
              1.5 },
            { "breaker-1p-c16", "Breaker 1P C16", "sockets", "breaker", "1P", params("C", 16),
              2.5 },
            { "breaker-1p-c32", "Breaker 1P C32", "cooktop", "breaker", "1P", params("C", 32), 6 },
            { "rcbo-c16-30", "RCBO C16 30 mA", "sockets, breaker and RCD in one", "rcbo", "1P+N",
              params("C", 16, 30, "A"), 2.5 },
            { "comb-busbar-1p",
              "Comb busbar",
              "joins breaker tops",
              "",
              "",
              {},
              std::nullopt,
              "comb-1p" },
            { "breaker-1p-b16", "Breaker 1P B16", "long or weak supply line", "breaker", "1P",
              params("B", 16), 2.5 },
            { "breaker-1p-d16", "Breaker 1P D16", "motors and pumps", "breaker", "1P",
              params("D", 16), 2.5 },
            { "rcd-2p-63-100-ac", "RCD 63 A 100 mA", "fire protection at the entry", "rcd", "2P",
              params({}, 63, 100, "AC"), std::nullopt },
            { "rcd-2p-40-30-ac", "RCD 40 A 30 mA type AC", "leakage protection, plain loads", "rcd",
              "2P", params({}, 40, 30, "AC"), std::nullopt },
            { "breaker-3p-c25", "Breaker 3P C25", "house main", "breaker", "3P", params("C", 25),
              6 },
            { "rcd-4p-40-30", "RCD 4P 40 A 30 mA", "leakage on all three phases", "rcd", "4P",
              params({}, 40, 30, "A"), std::nullopt },
            { "breaker-3p-c16", "Breaker 3P C16", "three-phase cooktop", "breaker", "3P",
              params("C", 16), 2.5 },
            { "breaker-4p-c25", "Breaker 4P C25", "house main, switches N too", "breaker", "4P",
              params("C", 25), 6 },
            { "switch-disconnector-3p-63", "Switch-disconnector 3P 63 A", "main switch",
              "switch-disconnector", "3P", params({}, 63), std::nullopt },
            { "switch-disconnector-4p-63", "Switch-disconnector 4P 63 A", "main switch",
              "switch-disconnector", "4P", params({}, 63), std::nullopt },
    } };
    QCOMPARE(catalog.presets.size(), 19);
    for (int i = 0; i < 19; ++i) {
        const Preset &p = catalog.presets.at(i);
        QCOMPARE(p.id, QString::fromLatin1(expected[i].id));
        QCOMPARE(p.group,
                 i < 9            ? QStringLiteral("Protection")
                         : i < 13 ? QStringLiteral("More")
                                  : QStringLiteral("Three-phase"));
        QCOMPARE(p.engineering, i >= 9 && i < 13);
        QCOMPARE(p.threePhase, i >= 13);
        QCOMPARE(p.name, QString::fromLatin1(expected[i].name));
        QCOMPARE(p.purpose, QString::fromLatin1(expected[i].purpose));
        QCOMPARE(p.type, QString::fromLatin1(expected[i].type));
        QCOMPARE(p.poles, QString::fromLatin1(expected[i].poles));
        QCOMPARE(p.parameters, expected[i].parameters);
        QCOMPARE(p.wireSection, expected[i].wireSection);
        QCOMPARE(p.busbar, QString::fromLatin1(expected[i].busbar));
    }
}

void TestCatalog::onlyElectronicsBurn()
{
    QStringList burning;
    for (const LoadType &load : embeddedCatalog().loads)
        if (load.burnsOnSurge)
            burning << load.id;
    QCOMPARE(burning,
             (QStringList{ "ceiling-lamp", "washing-machine", "refrigerator", "tv", "microwave",
                           "air-conditioner", "hair-dryer", "vacuum-cleaner", "oven", "dishwasher",
                           "computer" }));
}

void TestCatalog::catalogStringsAreRegisteredForTranslation()
{
    const Catalog &catalog = embeddedCatalog();
    const QStringList registered = catalogTranslationSources();
    const auto check
            = [&](const QString &text) { QVERIFY2(registered.contains(text), qPrintable(text)); };
    for (const DeviceType &type : catalog.deviceTypes) {
        check(type.name);
        check(type.description);
    }
    for (const Preset &preset : catalog.presets) {
        check(preset.group);
        check(preset.name);
        check(preset.purpose);
    }
    for (const BusbarType &busbar : catalog.busbars) {
        check(busbar.name);
        check(busbar.description);
    }
}

void TestCatalog::catalogHasCombBusbar()
{
    const Catalog &catalog = embeddedCatalog();
    QCOMPARE(catalog.busbars.size(), 1);
    const BusbarType &comb = catalog.busbars.at(0);
    QCOMPARE(comb.id, QStringLiteral("comb-1p"));
    QCOMPARE(comb.name, QStringLiteral("Comb busbar"));
    QCOMPARE(comb.picture, QStringLiteral("comb-1p.svg"));
    QCOMPARE(comb.description,
             QStringLiteral("Joins the top terminal of every module it covers. Drop it on the "
                            "first breaker of a row and stretch it over the others."));
    QVERIFY(catalogTranslationSources().contains(comb.name));
    QVERIFY(catalogTranslationSources().contains(comb.description));
}

void TestCatalog::productsHaveProvenance()
{
    for (const Product &product : embeddedCatalog().products) {
        const QString label = product.brand + u' ' + product.model;
        const auto brand = kBrandDomains.find(product.brand);
        QVERIFY2(brand != kBrandDomains.end(), qPrintable(u"unknown brand: "_s + label));
        const QString host = QUrl(product.sourceUrl).host();
        const bool official = std::any_of(brand->second.cbegin(), brand->second.cend(),
                                          [&](const QString &domain) {
                                              return host == domain || host.endsWith(u'.' + domain);
                                          });
        QVERIFY2(official, qPrintable(label + u": source not on the brand's domain: "_s + host));
    }
}

void TestCatalog::everyPresetHasAProduct()
{
    const Catalog &catalog = embeddedCatalog();
    for (const Preset &preset : catalog.presets) {
        const bool found = std::any_of(catalog.products.cbegin(), catalog.products.cend(),
                                       [&](const Product &p) {
                                           if (!preset.busbar.isEmpty())
                                               return p.type == preset.busbar;
                                           return p.type == preset.type && p.poles == preset.poles
                                                   && p.parameters == preset.parameters;
                                       });
        QVERIFY2(found, qPrintable(u"no product for preset "_s + preset.id));
    }
}

void TestCatalog::enclosuresHaveProducts()
{
    const Catalog &catalog = embeddedCatalog();
    for (const EnclosureType &enclosure : catalog.enclosures) {
        const bool found = std::any_of(catalog.products.cbegin(), catalog.products.cend(),
                                       [&](const Product &p) { return p.type == enclosure.id; });
        QVERIFY2(found, qPrintable(u"no product for enclosure "_s + enclosure.id));
    }
}

void TestCatalog::rcdProductsCoverTypesAndTripCurrents()
{
    const Catalog &catalog = embeddedCatalog();
    const auto has = [&](const QString &type, int residual, const QString &rcdType) {
        return std::any_of(
                catalog.products.cbegin(), catalog.products.cend(), [&](const Product &p) {
                    return p.type == type && p.parameters.value("residualCurrent") == residual
                            && p.parameters.value("rcdType") == rcdType;
                });
    };
    QVERIFY(has("rcd", 30, "AC"));
    QVERIFY(has("rcd", 100, "AC"));
    QVERIFY(has("rcd", 100, "A"));
    QVERIFY(has("rcbo", 30, "AC"));
}

void TestCatalog::everyAllowedRatingHasAProduct()
{
    const Catalog &catalog = embeddedCatalog();
    QStringList missing;
    for (const DeviceType &type : catalog.deviceTypes) {
        for (const DeviceVariant &variant : type.variants) {
            for (const QJsonValue rating : type.allowedValues.value("ratedCurrent").toArray()) {
                const bool found = std::any_of(
                        catalog.products.cbegin(), catalog.products.cend(), [&](const Product &p) {
                            return p.type == type.id && p.poles == variant.poles
                                    && p.parameters.value("ratedCurrent") == rating;
                        });
                if (!found)
                    missing << u"%1 %2 %3 A"_s.arg(type.id, variant.poles).arg(rating.toInt());
            }
        }
    }
    QVERIFY2(missing.isEmpty(), qPrintable(u"no product for: "_s + missing.join(u", "_s)));
}

QTEST_APPLESS_MAIN(TestCatalog)
#include "tst_catalog.moc"
