// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QLabel>
#include <QMap>
#include <QMenu>
#include <QStatusBar>
#include <QTableWidget>
#include <QTest>
#include <QToolBar>
#include <QUndoStack>

#include <memory>

using namespace Qt::StringLiterals;

// The comb busbar in the editor, on the tutorial panel (ADR 0016): d1 QF1 2P (modules 0–1), d2 QD1
// (2–3), d3 QF2 (4), d4 QF3 (5), d5 QF4 (6), the jumpers d3:1→d4:1 and d4:1→d5:1, and the loads.
class TestBusbarEditing : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void busbarOverJumpersIsRefused();
    void placeStretchAndFeed();
    void moveAndDelete();
    void stretchStopsAtNeighboursAndRailEnd();
    void stretchOverJumpersIsRefused();
    void escapeCancelsMoveAndStretch();
    void coveredFullTerminalHint();
    void deviceMoveUnderBusbarRefused();
    void busbarHasNoDesignationAndNoProperties();

private:
    // The centre of a module's slot on row 0, in the viewport.
    [[nodiscard]] QPoint at(int module) const;
    // A module boundary on row 0 at the height of a busbar's rail, in the viewport.
    [[nodiscard]] QPoint atBoundary(int boundary) const;
    [[nodiscard]] BusbarItem *busbarItem(const QString &id) const;
    // On the rail at the first module boundary of the busbar, clear of its ends and teeth.
    [[nodiscard]] QPoint onBody(const QString &id) const;
    [[nodiscard]] QPoint onEnd(const QString &id, bool right) const;
    [[nodiscard]] QString wireBetween(const QString &from, const QString &to) const;
    // The jumpers QF2→QF3 and QF3→QF4 removed in the model, as a test's starting point.
    void removeJumpers();
    QString addBusbar(int module, int modules);
    QString addSpare(int module);
    void clickTerminal(const QString &terminalId);
    void clickWireButton();
    void clickSwitch(const QString &id);
    [[nodiscard]] QString message() const;
    // The rail of row 0 filling the view, with room past its ends.
    void zoomOnRail();
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
};

QPoint TestBusbarEditing::at(int module) const
{
    return viewportPoint(canvas, scene->slotRect(0, module, 1).center());
}

QPoint TestBusbarEditing::atBoundary(int boundary) const
{
    return viewportPoint(
            canvas,
            QPointF(scene->slotRect(0, boundary, 0).left(), scene->slotRect(0, 0, 1).top() + 2));
}

BusbarItem *TestBusbarEditing::busbarItem(const QString &id) const
{
    return dynamic_cast<BusbarItem *>(sceneItem(scene, id));
}

QPoint TestBusbarEditing::onBody(const QString &id) const
{
    const Busbar *busbar = window->project().busbar(id);
    return viewportPoint(canvas,
                         QPointF(scene->slotRect(0, busbar->module + 1, 0).left(),
                                 busbarItem(id)->sceneBoundingRect().top() + 2));
}

QPoint TestBusbarEditing::onEnd(const QString &id, bool right) const
{
    const BusbarItem *item = busbarItem(id);
    return viewportPoint(canvas, item->mapRectToScene(item->endRect(right)).center());
}

QString TestBusbarEditing::wireBetween(const QString &from, const QString &to) const
{
    for (const Wire &wire : window->project().wires())
        if ((wire.from == from && wire.to == to) || (wire.from == to && wire.to == from))
            return wire.id;
    return {};
}

void TestBusbarEditing::removeJumpers()
{
    QVERIFY(window->project().removeWire(wireBetween(u"d3:1"_s, u"d4:1"_s)));
    QVERIFY(window->project().removeWire(wireBetween(u"d4:1"_s, u"d5:1"_s)));
}

QString TestBusbarEditing::addBusbar(int module, int modules)
{
    return window->project().addBusbar(Busbar{ {}, u"comb-1p"_s, 0, module, modules });
}

QString TestBusbarEditing::addSpare(int module)
{
    return window->project().addDevice(deviceFromPreset(preset(u"breaker-1p-c16"_s), 0, module));
}

void TestBusbarEditing::clickTerminal(const QString &terminalId)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->terminalPos(terminalId)));
}

void TestBusbarEditing::clickWireButton()
{
    QTest::mouseClick(named<QToolBar>("editToolBar")->widgetForAction(named<QAction>("wireAction")),
                      Qt::LeftButton);
}

// A device's handle or a load's button.
void TestBusbarEditing::clickSwitch(const QString &id)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->switchSceneRect(id).center()));
    QVERIFY2(window->simulation().isOn(id), qPrintable(id));
}

QString TestBusbarEditing::message() const
{
    return window->statusBar()->currentMessage();
}

void TestBusbarEditing::zoomOnRail()
{
    canvas->setTransform(QTransform::fromScale(2.5, 2.5));
    canvas->centerOn(scene->slotRect(0, 0, window->project().modulesPerRow()).center());
}

void TestBusbarEditing::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestBusbarEditing::init()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = named<CanvasView>("canvasView");
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
    palette = named<PaletteWidget>("paletteTree");
    QVERIFY(palette);
    addTutorialDevices(window->project());
    addTutorialWires(window->project());
    addTutorialLoads(window->project());
    zoomOnRail();
}

void TestBusbarEditing::cleanup()
{
    window.reset();
}

// QF2's top holds the feed from QD1 and the jumper to QF3.
void TestBusbarEditing::busbarOverJumpersIsRefused()
{
    dragPresetOver(canvas, palette, u"comb-busbar-1p"_s, at(4));
    const auto *preview = dynamic_cast<BusbarItem *>(sceneItem(scene, u"busbarPreview"_s));
    QVERIFY(preview);
    QVERIFY(preview->isRefused());
    QCOMPARE(preview->pos(), scene->slotRect(0, 4, 2).topLeft());
    QVERIFY(saveScreenshot(*window, "tst_busbarediting", "refused-preview"));

    dropPreset(canvas, palette, u"comb-busbar-1p"_s, at(4));
    QVERIFY(!sceneItem(scene, u"busbarPreview"_s));
    QVERIFY(window->project().busbars().isEmpty());
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(message(),
             u"A terminal under the busbar already holds two wires. Remove the jumpers first."_s);
    QVERIFY(saveScreenshot(*window, "tst_busbarediting", "refused"));
}

// The scenario of the spec's step 4.
void TestBusbarEditing::placeStretchAndFeed()
{
    Project &project = window->project();
    // 1. the jumpers go, as a user deletes them
    for (const auto &[from, to] :
         { std::pair{ u"d3:1"_s, u"d4:1"_s }, std::pair{ u"d4:1"_s, u"d5:1"_s } }) {
        const QString id = wireBetween(from, to);
        QVERIFY(!id.isEmpty());
        scene->select(id);
        canvas->setFocus();
        QTest::keyClick(canvas, Qt::Key_Delete);
        QVERIFY(!project.wire(id));
    }
    // The spare breaker of step 5 goes in now, so that the three undos below are the wire, the
    // stretch and the place.
    dropPreset(canvas, palette, u"breaker-1p-c16"_s, at(9));
    QCOMPARE(project.devices().size(), 6);
    const QString spare = project.devices().last().id;
    QCOMPARE(project.device(spare)->module, 9);

    // 2. dropped on QF2
    dropPreset(canvas, palette, u"comb-busbar-1p"_s, at(4));
    QCOMPARE(project.busbars().size(), 1);
    const QString id = project.busbars().first().id;
    QVERIFY(project.busbars().first() == (Busbar{ id, u"comb-1p"_s, 0, 4, 2 }));
    QCOMPARE(scene->selectedBusbarId(), id);
    QVERIFY(busbarItem(id));
    QCOMPARE(busbarItem(id)->pos(), scene->slotRect(0, 4, 2).topLeft());

    // 3. its right end dragged over QF4
    mouseDrag(canvas->viewport(), onEnd(id, true), atBoundary(7));
    QCOMPARE(project.busbar(id)->module, 4);
    QCOMPARE(project.busbar(id)->modules, 3);
    QCOMPARE(project.busbarTerminals(*project.busbar(id)),
             (QStringList{ u"d3:1"_s, u"d4:1"_s, u"d5:1"_s }));

    // 4. everything on: the feed into QF2's top reaches QF3 and QF4 through the busbar
    canvas->fitToPanel();
    for (const char *s : { "d1", "d2", "d3", "d4", "d5", "l1", "l2", "l7", "l8", "l9", "l10" })
        clickSwitch(QString::fromLatin1(s));
    for (const char *s : { "d3", "d4", "d5" })
        QVERIFY2(window->simulation().deviceCurrent(QString::fromLatin1(s)) > 0, s);
    for (const char *s : { "l1", "l2", "l7", "l8", "l9", "l10" })
        QVERIFY2(window->simulation().isEnergized(QString::fromLatin1(s)), s);
    QVERIFY(saveScreenshot(*window, "tst_busbarediting", "fed"));

    // 5. a wire from QF3's top, which holds the busbar and has one place left
    zoomOnRail();
    const qsizetype wires = project.wires().size();
    clickWireButton();
    QVERIFY(scene->isWireMode());
    clickTerminal(u"d4:1"_s);
    QCOMPARE(scene->wireStart(), u"d4:1"_s);
    clickTerminal(spare + u":1"_s);
    QCOMPARE(project.wires().size(), wires + 1);
    const QString wire = wireBetween(u"d4:1"_s, spare + u":1"_s);
    QVERIFY(!wire.isEmpty());
    QTest::keyClick(canvas, Qt::Key_Escape); // the tool off
    QVERIFY(!scene->isWireMode());

    // 6. undo and redo
    const auto undo = [this] { QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier); };
    const auto redo = [this] {
        QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    };
    undo();
    QVERIFY(!project.wire(wire));
    QCOMPARE(project.busbar(id)->modules, 3);
    undo();
    QCOMPARE(project.busbar(id)->modules, 2);
    undo();
    QVERIFY(project.busbars().isEmpty());
    QVERIFY(!busbarItem(id));
    QVERIFY(project.device(spare));
    redo();
    QVERIFY(project.busbars() == (QList<Busbar>{ Busbar{ id, u"comb-1p"_s, 0, 4, 2 } }));
    QVERIFY(busbarItem(id));
    redo();
    QCOMPARE(project.busbar(id)->modules, 3);
    QCOMPARE(busbarItem(id)->boundingRect().width(), 3 * 18.0);
    redo();
    QVERIFY(project.wire(wire));

    // 7. the canvas, and closer, the busbar over the screws
    QVERIFY(saveScreenshot(*window, "tst_busbarediting", "placed"));
    canvas->setTransform(QTransform::fromScale(6, 6));
    canvas->centerOn(scene->slotRect(0, 4, 3).topLeft() + QPointF(27, 10));
    QVERIFY(saveScreenshot(*canvas, "tst_busbarediting", "placed-closeup"));
}

void TestBusbarEditing::moveAndDelete()
{
    removeJumpers();
    const QString id = addBusbar(4, 2);
    QVERIFY(!id.isEmpty());
    const QPoint from = onBody(id);
    const QPointF oneModule(18, 0);
    mouseDrag(canvas->viewport(), from,
              viewportPoint(canvas, canvas->mapToScene(from) + oneModule));
    QCOMPARE(window->project().busbar(id)->module, 5);
    QCOMPARE(window->project().busbar(id)->modules, 2);
    QCOMPARE(busbarItem(id)->pos(), scene->slotRect(0, 5, 2).topLeft());
    QCOMPARE(busbarItem(id)->zValue(), BusbarItem::PlacedZ);
    QCOMPARE(scene->selectedBusbarId(), id);
    QCOMPARE(window->undoStack().count(), 1);

    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(window->project().busbars().isEmpty());
    QVERIFY(!busbarItem(id));
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(window->project().busbar(id));
    QCOMPARE(window->project().busbar(id)->module, 5);

    // Its context menu deletes it too.
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {}, onBody(id));
    auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(menu);
    QTRY_VERIFY(menu->isVisible());
    QCOMPARE(scene->selectedBusbarId(), id);
    clickMenuItem(menu, named<QAction>("deleteAction"));
    QVERIFY(!window->project().busbar(id));
}

void TestBusbarEditing::stretchStopsAtNeighboursAndRailEnd()
{
    removeJumpers();
    const QString first = addBusbar(4, 2);
    const QString second = addBusbar(8, 2);
    QVERIFY(!first.isEmpty() && !second.isEmpty());

    mouseDrag(canvas->viewport(), onEnd(first, true), atBoundary(11));
    QCOMPARE(window->project().busbar(first)->module, 4);
    QCOMPARE(window->project().busbar(first)->modules, 4); // modules 4–7, short of the second

    mouseDrag(canvas->viewport(), onEnd(second, true), atBoundary(14));
    QCOMPARE(window->project().busbar(second)->module, 8);
    QCOMPARE(window->project().busbar(second)->modules, 4); // modules 8–11, the rail's last
    QCOMPARE(window->project().modulesPerRow(), 12);

    // The left end keeps to the rail too, and the busbar to two modules.
    mouseDrag(canvas->viewport(), onEnd(first, false), atBoundary(-3));
    QCOMPARE(window->project().busbar(first)->module, 0);
    QCOMPARE(window->project().busbar(first)->modules, 8);
    mouseDrag(canvas->viewport(), onEnd(second, false), atBoundary(13));
    QCOMPARE(window->project().busbar(second)->module, 10);
    QCOMPARE(window->project().busbar(second)->modules, 2);
    QCOMPARE(window->undoStack().count(), 4);
    QVERIFY(saveScreenshot(*window, "tst_busbarediting", "stretched"));
}

// A busbar right of QF4 stretched left over QF3, whose top still holds two jumpers.
void TestBusbarEditing::stretchOverJumpersIsRefused()
{
    const QString id = addBusbar(7, 2);
    QVERIFY(!id.isEmpty());
    QWidget *viewport = canvas->viewport();
    QTest::mousePress(viewport, Qt::LeftButton, {}, onEnd(id, false));
    QTest::mouseMove(viewport, atBoundary(5));
    QVERIFY(busbarItem(id)->isRefused());
    QCOMPARE(busbarItem(id)->boundingRect().width(), 4 * 18.0);
    QVERIFY(saveScreenshot(*window, "tst_busbarediting", "stretch-refused"));
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, atBoundary(5));
    QVERIFY(*window->project().busbar(id) == (Busbar{ id, u"comb-1p"_s, 0, 7, 2 }));
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(message(),
             u"A terminal under the busbar already holds two wires. Remove the jumpers first."_s);
    QVERIFY(!busbarItem(id)->isRefused());
    QCOMPARE(busbarItem(id)->boundingRect().width(), 2 * 18.0);

    // Over QF4 alone, whose top holds one jumper, it fits.
    mouseDrag(viewport, onEnd(id, false), atBoundary(6));
    QVERIFY(*window->project().busbar(id) == (Busbar{ id, u"comb-1p"_s, 0, 6, 3 }));
}

void TestBusbarEditing::escapeCancelsMoveAndStretch()
{
    removeJumpers();
    const QString id = addBusbar(4, 2);
    QWidget *viewport = canvas->viewport();
    BusbarItem *item = busbarItem(id);

    QTest::mousePress(viewport, Qt::LeftButton, {}, onEnd(id, true));
    QTest::mouseMove(viewport, atBoundary(9));
    QCOMPARE(item->boundingRect().width(), 5 * 18.0);
    QCOMPARE(item->zValue(), BusbarItem::LiftedZ);
    QCOMPARE(QApplication::focusWidget(), canvas);
    QTest::keyClick(canvas, Qt::Key_Escape);
    QCOMPARE(item->boundingRect().width(), 2 * 18.0);
    QCOMPARE(item->zValue(), BusbarItem::PlacedZ);
    QTest::mouseMove(viewport, atBoundary(10)); // the rest of the drag does nothing
    QCOMPARE(item->boundingRect().width(), 2 * 18.0);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, atBoundary(10));

    const QPoint from = onBody(id);
    QTest::mousePress(viewport, Qt::LeftButton, {}, from);
    QTest::mouseMove(viewport, viewportPoint(canvas, canvas->mapToScene(from) + QPointF(54, 0)));
    QCOMPARE(item->pos(), scene->slotRect(0, 7, 2).topLeft());
    QTest::keyClick(canvas, Qt::Key_Escape);
    QCOMPARE(item->pos(), scene->slotRect(0, 4, 2).topLeft());
    QTest::mouseRelease(viewport, Qt::LeftButton, {},
                        viewportPoint(canvas, canvas->mapToScene(from) + QPointF(54, 0)));

    QVERIFY(*window->project().busbar(id) == (Busbar{ id, u"comb-1p"_s, 0, 4, 2 }));
    QCOMPARE(window->undoStack().count(), 0);
}

void TestBusbarEditing::coveredFullTerminalHint()
{
    removeJumpers();
    QVERIFY(!addBusbar(4, 3).isEmpty());
    const QString spare = addSpare(9);
    QVERIFY(!window->project()
                     .addWire(Wire{ {}, u"d4:1"_s, spare + u":1"_s, 2.5, Conductor::L })
                     .isEmpty());
    QCOMPARE(window->project().placesUsed(u"d4:1"_s), 2);

    clickWireButton();
    clickTerminal(u"d4:1"_s);
    QCOMPARE(scene->wireStart(), QString());
    QCOMPARE(message(), u"This terminal already holds the comb busbar and a wire."_s);
    QVERIFY(saveScreenshot(*window, "tst_busbarediting", "covered-full"));

    // QF4's top holds only the busbar: a wire may start there.
    clickTerminal(u"d5:1"_s);
    QCOMPARE(scene->wireStart(), u"d5:1"_s);
}

// QF3's top holds both jumpers, so it can't go under a busbar.
void TestBusbarEditing::deviceMoveUnderBusbarRefused()
{
    QVERIFY(!addBusbar(8, 2).isEmpty());
    const QPointF label = scene->slotRect(0, 5, 1).topLeft() + QPointF(9, 28);
    const QPointF threeModules(54, 0);
    QWidget *viewport = canvas->viewport();
    QTest::mousePress(viewport, Qt::LeftButton, {}, viewportPoint(canvas, label));
    QTest::mouseMove(viewport, viewportPoint(canvas, label + threeModules));
    auto *item = dynamic_cast<DeviceItem *>(sceneItem(scene, u"d4"_s));
    QVERIFY(item);
    QCOMPARE(item->pos(), scene->slotRect(0, 8, 1).topLeft());
    QVERIFY(item->isRefused());
    QVERIFY(saveScreenshot(*window, "tst_busbarediting", "device-under-busbar"));
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, viewportPoint(canvas, label + threeModules));

    QCOMPARE(window->project().device(u"d4"_s)->module, 5);
    QCOMPARE(item->pos(), scene->slotRect(0, 5, 1).topLeft());
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(message(), u"A terminal with two wires would be under a comb busbar."_s);
}

void TestBusbarEditing::busbarHasNoDesignationAndNoProperties()
{
    removeJumpers();
    const QString id = addBusbar(4, 3);
    QVERIFY(!id.isEmpty());
    const auto designations = [this] {
        QMap<QString, QString> result;
        for (const PlacedDevice &device : window->project().devices()) {
            result.insert(device.id, window->project().designation(device.id));
            result.insert(device.id + u" item"_s,
                          dynamic_cast<DeviceItem *>(sceneItem(scene, device.id))->designation());
        }
        return result;
    };
    const QMap<QString, QString> before = designations();

    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, onBody(id));
    QCOMPARE(scene->selectedBusbarId(), id);
    QCOMPARE(scene->selectedDeviceId(), QString());
    QCOMPARE(designations(), before);
    QVERIFY(named<QLabel>("propertiesHint")->isVisible());
    QVERIFY(!named<QLabel>("designationLabel")->isVisible());
    QVERIFY(named<QAction>("deleteAction")->isEnabled());

    auto *currents = named<QTableWidget>("currentsTable");
    QVERIFY(currents);
    QVERIFY(currents->rowCount() > 0);
    for (int row = 0; row < currents->rowCount(); ++row) {
        const QTableWidgetItem *object = currents->item(row, 0);
        const QString key = object ? object->data(Qt::UserRole).toString() : QString();
        QVERIFY2(key != id, qPrintable(key));
        QVERIFY2(!key.startsWith(u'b'), qPrintable(key));
    }
    QVERIFY(saveScreenshot(*window, "tst_busbarediting", "selected"));
}

QTEST_MAIN(TestBusbarEditing)
#include "tst_busbarediting.moc"
