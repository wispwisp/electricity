// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editcommands.h"
#include "core/catalog.h"
#include "core/project.h"

#include <QSignalSpy>
#include <QUndoStack>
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

PlacedLoad loadOf(const char *type, QPointF position)
{
    const LoadType *loadType = embeddedCatalog().loadType(QString::fromLatin1(type));
    if (!loadType)
        qFatal("unknown load type %s", type);
    return loadFromType(*loadType, position);
}

} // namespace

class TestEditCommands : public QObject
{
    Q_OBJECT
private slots:
    void addUndoRedoKeepsId();
    void removeRestoresDeviceAndDesignations();
    void updateUndoRestoresPositionAndParameters();
    void setEnclosureUndo();
    void setEnclosureUndoRestoresPoints_data();
    void setEnclosureUndoRestoresPoints();
    void setSupplyUndoRedo();
    void addWireUndoRedoKeepsId();
    void removeWireRestoresIdAndOrder();
    void updateWireUndoRestoresSection();
    void removeDeviceRestoresItsWires();
    void addLoadUndoRedoKeepsId();
    void removeSocketRestoresWiresAndPlugs();
    void removeSocketRestoresApplianceAddedBeforeIt();
    void updateLoadUndoRestoresPlugAndPower();
    void setCableLengthUndoRestoresEachWire();
    void setEnclosureUndoMovesLoadsBack();
    void undoingShrinkMovesBackOnlyTheLoadsItMoved();
    void undoAfterUndoneShrinkFindsItsPlaceFree();
};

void TestEditCommands::addUndoRedoKeepsId()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    const QList<PlacedDevice> before = project.devices();

    auto *add = new AddDeviceCommand(project, preset("breaker-2p-c40", 0, 0));
    stack.push(add);
    QCOMPARE(add->deviceId(), u"d1"_s);
    QVERIFY(project.device(u"d1"));
    const QList<PlacedDevice> after = project.devices();

    stack.undo();
    QCOMPARE(project.devices(), before);
    QVERIFY(project.devices().isEmpty());

    stack.redo();
    QCOMPARE(project.devices(), after);
    QVERIFY(project.device(u"d1"));
}

void TestEditCommands::removeRestoresDeviceAndDesignations()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    for (int module = 0; module < 3; ++module)
        stack.push(new AddDeviceCommand(project, preset("breaker-1p-c16", 0, module)));
    const QList<PlacedDevice> before = project.devices();
    const PlacedDevice removed = *project.device(u"d2");
    QCOMPARE(project.designation(u"d2"), u"QF2"_s);
    QCOMPARE(project.designation(u"d3"), u"QF3"_s);

    stack.push(new RemoveDeviceCommand(project, u"d2"_s));
    QVERIFY(!project.device(u"d2"));
    QCOMPARE(project.designation(u"d3"), u"QF2"_s);
    const QList<PlacedDevice> after = project.devices();

    QSignalSpy changed(&project, &Project::changed);
    stack.undo();
    QCOMPARE(changed.size(), 1);
    QCOMPARE(project.devices(), before);
    QCOMPARE(*project.device(u"d2"), removed);
    QCOMPARE(project.designation(u"d2"), u"QF2"_s);
    QCOMPARE(project.designation(u"d3"), u"QF3"_s);

    stack.redo();
    QCOMPARE(project.devices(), after);
}

void TestEditCommands::updateUndoRestoresPositionAndParameters()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    stack.push(new AddDeviceCommand(project, preset("breaker-1p-c16", 0, 0)));
    const PlacedDevice original = *project.device(u"d1");

    PlacedDevice moved = original;
    moved.module = 6;
    stack.push(new UpdateDeviceCommand(project, moved));
    QCOMPARE(*project.device(u"d1"), moved);

    PlacedDevice rated = moved;
    rated.parameters["ratedCurrent"] = 25;
    stack.push(new UpdateDeviceCommand(project, rated));
    QCOMPARE(*project.device(u"d1"), rated);

    PlacedDevice twoPole = rated;
    twoPole.poles = u"2P"_s;
    stack.push(new UpdateDeviceCommand(project, twoPole));
    QCOMPARE(*project.device(u"d1"), twoPole);

    stack.undo();
    QCOMPARE(*project.device(u"d1"), rated);
    stack.undo();
    QCOMPARE(*project.device(u"d1"), moved);
    stack.undo();
    QCOMPARE(*project.device(u"d1"), original);

    stack.redo();
    stack.redo();
    stack.redo();
    QCOMPARE(*project.device(u"d1"), twoPole);
}

void TestEditCommands::setEnclosureUndo()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    const QList<PlacedDevice> before = project.devices();
    QCOMPARE(project.enclosure().id, u"enclosure-12"_s);

    stack.push(new SetEnclosureCommand(project, u"enclosure-24"_s));
    QCOMPARE(project.enclosure().id, u"enclosure-24"_s);

    stack.undo();
    QCOMPARE(project.enclosure().id, u"enclosure-12"_s);
    QCOMPARE(project.devices(), before);

    stack.redo();
    QCOMPARE(project.enclosure().id, u"enclosure-24"_s);
}

void TestEditCommands::setEnclosureUndoRestoresPoints_data()
{
    QTest::addColumn<QString>("before");
    QTest::addColumn<QString>("after");
    QTest::addColumn<double>("lampY");
    QTest::addColumn<QList<double>>("ys"); // of the bar wire, the load wire and the jumper
    QTest::newRow("grow") << u"enclosure-12"_s << u"enclosure-24"_s << 270.0
                          << QList<double>{ 216, 144, 216 };
    QTest::newRow("grow, load wire below the bars")
            << u"enclosure-12"_s << u"enclosure-24"_s << 270.0 << QList<double>{ 216, 216, 144 };
    QTest::newRow("shrink") << u"enclosure-24"_s << u"enclosure-12"_s << 396.0
                            << QList<double>{ 342, 270, 270 };
    QTest::newRow("shrink, wires to move a lane multiple")
            << u"enclosure-24"_s << u"enclosure-12"_s << 396.0 << QList<double>{ 270, 342, 342 };
}

void TestEditCommands::setEnclosureUndoRestoresPoints()
{
    QFETCH(QString, before);
    QFETCH(QString, after);
    QFETCH(double, lampY);
    QFETCH(QList<double>, ys);

    Project project(embeddedCatalog());
    QVERIFY(project.setEnclosure(before));
    QCOMPARE(project.addDevice(preset("breaker-1p-c10", 0, 0)), u"d1"_s);
    QCOMPARE(project.addDevice(preset("breaker-1p-c10", 0, 1)), u"d2"_s);
    PlacedLoad lamp = loadOf("ceiling-lamp", { 0, lampY });
    lamp.id = u"l1"_s;
    QCOMPARE(project.addLoad(lamp), u"l1"_s);
    const QList<QStringList> ends{ { u"pebar:1"_s, u"l1:PE"_s },
                                   { u"d1:2"_s, u"l1:L"_s },
                                   { u"d1:2"_s, u"d2:2"_s } };
    for (qsizetype i = 0; i < ends.size(); ++i) {
        Wire w{ {}, ends[i][0], ends[i][1], 2.5, project.conductorFor(ends[i][0], ends[i][1]) };
        w.points = QList<QPointF>{ { 40, ys[i] }, { 80, ys[i] } };
        QVERIFY(!project.addWire(w).isEmpty());
    }
    const QList<Wire> start = project.wires();

    QUndoStack stack;
    stack.push(new SetEnclosureCommand(project, after));
    const QList<Wire> changed = project.wires();
    QVERIFY(changed != start);

    stack.undo();
    QCOMPARE(project.wires(), start);
    stack.redo();
    QCOMPARE(project.wires(), changed);
}

void TestEditCommands::setSupplyUndoRedo()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    const SupplySettings defaults = project.supplySettings();
    const SupplySettings changed{ 200, 2, u"B"_s, 25 };

    stack.push(new SetSupplyCommand(project, changed));
    QCOMPARE(project.supplySettings(), changed);

    stack.undo();
    QCOMPARE(project.supplySettings(), defaults);

    stack.redo();
    QCOMPARE(project.supplySettings(), changed);
}

void TestEditCommands::addWireUndoRedoKeepsId()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    stack.push(new AddDeviceCommand(project, preset("breaker-2p-c40", 0, 0)));

    Wire wire;
    wire.from = u"supply:L"_s;
    wire.to = u"d1:1"_s;
    wire.section = 10;
    wire.conductor = Conductor::N;
    auto *add = new AddWireCommand(project, wire);
    stack.push(add);
    QCOMPARE(add->wireId(), u"w1"_s);
    const QList<Wire> after = project.wires();

    stack.undo();
    QVERIFY(project.wires().isEmpty());

    stack.redo();
    QCOMPARE(project.wires(), after);
    QCOMPARE(project.wire(u"w1")->section, 10.0);
    QCOMPARE(project.wire(u"w1")->conductor, Conductor::N);
}

void TestEditCommands::removeWireRestoresIdAndOrder()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    stack.push(new AddDeviceCommand(project, preset("breaker-2p-c40", 0, 0)));
    for (const auto &ends :
         { std::pair{ u"supply:L"_s, u"d1:1"_s }, std::pair{ u"supply:N"_s, u"d1:2"_s },
           std::pair{ u"supply:PE"_s, u"pebar:1"_s } }) {
        Wire wire;
        wire.from = ends.first;
        wire.to = ends.second;
        stack.push(new AddWireCommand(project, wire));
    }
    const QList<Wire> before = project.wires();
    QCOMPARE(before.size(), 3);

    stack.push(new RemoveWireCommand(project, before[1].id));
    QCOMPARE(project.wires().size(), 2);

    stack.undo();
    QCOMPARE(project.wires(), before);

    stack.redo();
    QCOMPARE(project.wires().size(), 2);
    QVERIFY(!project.wire(before[1].id));
}

void TestEditCommands::updateWireUndoRestoresSection()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Wire wire;
    wire.from = u"supply:PE"_s;
    wire.to = u"pebar:1"_s;
    stack.push(new AddWireCommand(project, wire));
    QCOMPARE(project.wire(u"w1")->section, 2.5);

    Wire thick = *project.wire(u"w1");
    thick.section = 10;
    stack.push(new UpdateWireCommand(project, thick));
    QCOMPARE(project.wire(u"w1")->section, 10.0);

    stack.undo();
    QCOMPARE(project.wire(u"w1")->section, 2.5);
    stack.redo();
    QCOMPARE(project.wire(u"w1")->section, 10.0);
}

void TestEditCommands::removeDeviceRestoresItsWires()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    stack.push(new AddDeviceCommand(project, preset("breaker-2p-c40", 0, 0)));
    stack.push(new AddDeviceCommand(project, preset("rcd-2p-40-30", 0, 2)));
    for (const auto &ends :
         { std::pair{ u"supply:L"_s, u"d1:1"_s }, std::pair{ u"supply:PE"_s, u"pebar:1"_s },
           std::pair{ u"d1:2"_s, u"d2:1"_s } }) {
        Wire wire;
        wire.from = ends.first;
        wire.to = ends.second;
        stack.push(new AddWireCommand(project, wire));
    }
    const QList<Wire> before = project.wires();
    QCOMPARE(before.size(), 3);

    stack.push(new RemoveDeviceCommand(project, u"d1"_s));
    QCOMPARE(project.wires().size(), 1);
    QCOMPARE(project.wires()[0].id, u"w2"_s);

    stack.undo();
    QCOMPARE(project.wires(), before);

    stack.redo();
    QCOMPARE(project.wires().size(), 1);
    stack.undo();
    QCOMPARE(project.wires(), before);
}

void TestEditCommands::addLoadUndoRedoKeepsId()
{
    Project project(embeddedCatalog());
    QUndoStack stack;

    auto *add = new AddLoadCommand(project, loadOf("ceiling-lamp", { 0, 260 }));
    stack.push(add);
    QCOMPARE(add->loadId(), u"l1"_s);
    const QList<PlacedLoad> after = project.loads();
    QCOMPARE(after.size(), 1);

    stack.undo();
    QVERIFY(project.loads().isEmpty());

    stack.redo();
    QCOMPARE(project.loads(), after);
}

void TestEditCommands::removeSocketRestoresWiresAndPlugs()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    stack.push(new AddLoadCommand(project, loadOf("ceiling-lamp", { 100, 260 })));
    stack.push(new AddLoadCommand(project, loadOf("socket", { 0, 260 })));
    for (int place = 1; place <= 2; ++place) {
        PlacedLoad kettle = loadOf("kettle", { 0, 0 });
        kettle.socket = u"l2"_s;
        kettle.place = place;
        stack.push(new AddLoadCommand(project, kettle));
    }
    for (const auto &ends :
         { std::pair{ u"supply:L"_s, u"l2:L"_s }, std::pair{ u"supply:N"_s, u"l2:N"_s },
           std::pair{ u"pebar:1"_s, u"l2:PE"_s } }) {
        Wire wire;
        wire.from = ends.first;
        wire.to = ends.second;
        wire.length = 8;
        stack.push(new AddWireCommand(project, wire));
    }
    const QList<PlacedLoad> loadsBefore = project.loads();
    const QList<Wire> wiresBefore = project.wires();
    QCOMPARE(wiresBefore.size(), 3);

    stack.push(new RemoveLoadCommand(project, u"l2"_s));
    QVERIFY(!project.load(u"l2"));
    QVERIFY(project.wires().isEmpty());

    stack.undo();
    QCOMPARE(project.loads(), loadsBefore);
    QCOMPARE(project.wires(), wiresBefore);
    for (const Wire &wire : project.wires())
        QCOMPARE(wire.length, 8.0);
    QCOMPARE(project.pluggedInto(u"l2"), (QStringList{ u"l3"_s, u"l4"_s }));

    stack.redo();
    QVERIFY(!project.load(u"l2"));
    QVERIFY(project.wires().isEmpty());
    QVERIFY(project.load(u"l3")->socket.isEmpty());
    QVERIFY(project.load(u"l4")->socket.isEmpty());

    stack.undo();
    QCOMPARE(project.loads(), loadsBefore);
    QCOMPARE(project.wires(), wiresBefore);
}

void TestEditCommands::removeSocketRestoresApplianceAddedBeforeIt()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    stack.push(new AddLoadCommand(project, loadOf("kettle", { 200, 260 })));
    stack.push(new AddLoadCommand(project, loadOf("socket", { 0, 260 })));
    PlacedLoad kettle = *project.load(u"l1");
    kettle.socket = u"l2"_s;
    kettle.place = 1;
    stack.push(new UpdateLoadCommand(project, kettle));
    const QList<PlacedLoad> before = project.loads();
    QCOMPARE(before[0].id, u"l1"_s);

    stack.push(new RemoveLoadCommand(project, u"l2"_s));
    QCOMPARE(project.loads().size(), 1);
    QVERIFY(project.load(u"l1")->socket.isEmpty());

    stack.undo();
    QCOMPARE(project.loads(), before);

    stack.redo();
    QCOMPARE(project.loads().size(), 1);
    QVERIFY(project.load(u"l1")->socket.isEmpty());
}

void TestEditCommands::updateLoadUndoRestoresPlugAndPower()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    stack.push(new AddLoadCommand(project, loadOf("socket", { 0, 260 })));
    stack.push(new AddLoadCommand(project, loadOf("kettle", { 200, 260 })));
    const PlacedLoad loose = *project.load(u"l2");

    PlacedLoad plugged = loose;
    plugged.socket = u"l1"_s;
    plugged.place = 1;
    stack.push(new UpdateLoadCommand(project, plugged));
    QCOMPARE(*project.load(u"l2"), plugged);

    PlacedLoad stronger = plugged;
    stronger.power = 2200;
    stack.push(new UpdateLoadCommand(project, stronger));
    QCOMPARE(project.load(u"l2")->power, 2200);

    PlacedLoad unplugged = stronger;
    unplugged.socket.clear();
    unplugged.place = 0;
    unplugged.position = { 200, 300 };
    stack.push(new UpdateLoadCommand(project, unplugged));
    QCOMPARE(*project.load(u"l2"), unplugged);

    stack.undo();
    QCOMPARE(*project.load(u"l2"), stronger);
    stack.undo();
    QCOMPARE(*project.load(u"l2"), plugged);
    stack.undo();
    QCOMPARE(*project.load(u"l2"), loose);
    stack.redo();
    QCOMPARE(*project.load(u"l2"), plugged);
}

void TestEditCommands::setCableLengthUndoRestoresEachWire()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    stack.push(new AddLoadCommand(project, loadOf("ceiling-lamp", { 0, 260 })));
    for (const auto &ends :
         { std::pair{ u"supply:L"_s, u"l1:L"_s }, std::pair{ u"supply:N"_s, u"l1:N"_s },
           std::pair{ u"pebar:1"_s, u"l1:PE"_s } }) {
        Wire wire;
        wire.from = ends.first;
        wire.to = ends.second;
        wire.length = 15;
        stack.push(new AddWireCommand(project, wire));
    }

    stack.push(new SetCableLengthCommand(project, u"w1"_s, 8));
    for (const Wire &wire : project.wires())
        QCOMPARE(wire.length, 8.0);

    stack.undo();
    for (const Wire &wire : project.wires())
        QCOMPARE(wire.length, 15.0);

    stack.redo();
    for (const Wire &wire : project.wires())
        QCOMPARE(wire.length, 8.0);
}

void TestEditCommands::setEnclosureUndoMovesLoadsBack()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    stack.push(new AddLoadCommand(project, loadOf("ceiling-lamp", { 0, 260 })));

    stack.push(new SetEnclosureCommand(project, u"enclosure-24"_s));
    QCOMPARE(project.load(u"l1")->position, QPointF(0, 384));

    stack.undo();
    QCOMPARE(project.load(u"l1")->position, QPointF(0, 260));
}

// A lamp beside the enclosure reaching below its 12-module bottom edge stays put on the shrink, and
// so on its undo, though it is then below the edge.
void TestEditCommands::undoingShrinkMovesBackOnlyTheLoadsItMoved()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    stack.push(new SetEnclosureCommand(project, u"enclosure-24"_s));
    stack.push(new AddLoadCommand(project, loadOf("ceiling-lamp", { 300, 300 }))); // beside
    stack.push(new AddLoadCommand(project, loadOf("ceiling-lamp", { 0, 400 })));   // below

    stack.push(new SetEnclosureCommand(project, u"enclosure-12"_s));
    QCOMPARE(project.load(u"l1")->position, QPointF(300, 300));
    QCOMPARE(project.load(u"l2")->position, QPointF(0, 276));

    stack.undo();
    QCOMPARE(project.enclosure().id, u"enclosure-24"_s);
    QCOMPARE(project.load(u"l1")->position, QPointF(300, 300));
    QCOMPARE(project.load(u"l2")->position, QPointF(0, 400));

    stack.redo();
    QCOMPARE(project.enclosure().id, u"enclosure-12"_s);
    QCOMPARE(project.load(u"l1")->position, QPointF(300, 300));
    QCOMPARE(project.load(u"l2")->position, QPointF(0, 276));
}

// The lamp beside stays where it was, so an earlier move undone after the shrink's undo finds its
// old place free.
void TestEditCommands::undoAfterUndoneShrinkFindsItsPlaceFree()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    stack.push(new SetEnclosureCommand(project, u"enclosure-24"_s));
    stack.push(new AddLoadCommand(project, loadOf("ceiling-lamp", { 300, 300 }))); // beside
    stack.push(new AddLoadCommand(project, loadOf("ceiling-lamp", { 300, 424 }))); // below it
    PlacedLoad aside = *project.load(u"l2");
    aside.position = { 400, 0 };
    stack.push(new UpdateLoadCommand(project, aside));
    stack.push(new SetEnclosureCommand(project, u"enclosure-12"_s));

    stack.undo();
    stack.undo();
    QCOMPARE(project.load(u"l2")->position, QPointF(300, 424));
    QCOMPARE(project.load(u"l1")->position, QPointF(300, 300));
}

QTEST_MAIN(TestEditCommands)
#include "tst_editcommands.moc"
