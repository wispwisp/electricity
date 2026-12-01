// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/diagrampanel.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/diagram.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QSettings>
#include <QStatusBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QUndoStack>

#include <functional>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
constexpr int kModalTimeout = 5000; // ms

// Runs trigger, and callback on the first modal T that shows meanwhile (checked every 10 ms).
// Returns whether one showed. A modal the callback leaves open is closed; if none shows within
// kModalTimeout, whatever modal is open is closed instead, so a failed check cannot hang the test.
// With a name, only a modal of that object name counts.
template<typename T>
bool onModal(const std::function<void(T &)> &callback, const std::function<void()> &trigger,
             const char *name = nullptr)
{
    bool found = false;
    QTimer timer;
    const QDeadlineTimer deadline(kModalTimeout);
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        QWidget *modal = QApplication::activeModalWidget();
        auto *dialog = qobject_cast<T *>(modal);
        if (dialog && (!name || dialog->objectName() == QLatin1String(name))) {
            timer.stop();
            found = true;
            callback(*dialog);
            if (dialog->isVisible())
                dialog->close();
        } else if (deadline.hasExpired()) {
            timer.stop();
            if (modal)
                modal->close();
        }
    });
    timer.start(10);
    trigger();
    return found;
}

// The file name field once the dialog is the active window and the field has the focus, as for a
// user; nullptr if that doesn't happen.
QLineEdit *fileNameField(QFileDialog &dialog)
{
    dialog.activateWindow();
    if (!QTest::qWaitForWindowActive(&dialog)
        || !QTest::qWaitFor([&dialog] { return dialog.isActiveWindow(); }))
        return nullptr;
    auto *edit = dialog.findChild<QLineEdit *>(u"fileNameEdit"_s);
    if (edit && !edit->hasFocus()) {
        // the user clicks into the field; the offscreen mouse can ignore the click
        QTest::mouseClick(edit, Qt::LeftButton);
        if (!edit->hasFocus())
            edit->setFocus();
    }
    return edit && edit->hasFocus() ? edit : nullptr;
}

// Types path into the file dialog's file name field and presses Return.
void typeInFileDialog(QFileDialog &dialog, const QString &path)
{
    QLineEdit *edit = fileNameField(dialog);
    QVERIFY(edit);
    QTest::keyClicks(edit, path);
    QTest::keyClick(edit, Qt::Key_Return);
}

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
} // namespace

// The F16 scenario (spec, "Scenario test"): every piece of the catalog extension through the real
// window, on the tutorial panel (ADR 0016) unless a step says otherwise.
class TestCatalogExtension : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void curves();
    void tripCurrent();
    void palette();
    void busbar();
    void switchDisconnector();
    void loads();
    void partsList();
    void olderFile();

private:
    // File → New, as every step starts.
    void startProject();
    void tutorialPanel();
    // Opens a menu of the menu bar and takes the action by keyboard, which the offscreen mouse
    // sometimes ignores where the last click was.
    void clickMenuAction(const char *menu, const char *action);
    void clickFileItem(const char *action) { clickMenuAction("fileMenu", action); }
    bool chooseFile(const char *action, const QString &path);
    void turnDetailsOn();
    void switchLanguage(const char *action);
    [[nodiscard]] QPoint at(int module) const;
    [[nodiscard]] QPoint atBoundary(int boundary) const;
    [[nodiscard]] QPoint onEnd(const QString &id, bool right) const;
    [[nodiscard]] QPoint onLoad(const QString &id) const;
    [[nodiscard]] QString wireBetween(const QString &from, const QString &to) const;
    // The rail of row 0 filling the view, with room past its ends.
    void zoomOnRail();
    void clickTerminal(const QString &terminalId);
    void clickWireButton();
    void clickToolButton(const char *name);
    // A device's handle or a load's button; the click must switch it on.
    void clickSwitch(const QString &id);
    // A device's handle, whatever comes of it.
    void clickHandle(const QString &id);
    void chooseFault(const QString &loadId, const char *action);
    void typeInto(QAbstractSpinBox *spin, const QString &text);
    void clickSupply();
    // Selects the wire by clicking the middle of its longest segment, then presses Delete.
    void deleteWireByClick(const QString &wireId);
    // A wire of the given section, by the wire tool: a click on each terminal.
    void wire(const QString &from, const QString &to, double section);
    void openView(const char *action);
    [[nodiscard]] QString message() const { return window->statusBar()->currentMessage(); }
    [[nodiscard]] QString tempPath(const QString &name) const { return folder->filePath(name); }
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palettePanel = nullptr;
    std::unique_ptr<QTemporaryDir> folder; // a new one per step
    QTemporaryDir qtSettings;
};

void TestCatalogExtension::initTestCase()
{
    useTemporarySettings();
    // Qt's file dialog keeps its own state in the native settings, which stay out of the user's.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, qtSettings.path());
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestCatalogExtension::init()
{
    Settings::saveRecentFiles({});
    folder = std::make_unique<QTemporaryDir>();
    QVERIFY(folder->isValid());
    Settings::saveFileFolder(folder->path()); // the dialogs start here, whatever ran before
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = named<CanvasView>("canvasView");
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
    palettePanel = named<PaletteWidget>("paletteTree");
    QVERIFY(palettePanel);
}

// Also when a step fails midway, the next one starts in English, in the dark theme, details off.
void TestCatalogExtension::cleanup()
{
    window.reset();
    folder.reset();
    Settings::saveEngineeringDetails(false);
    Settings::savePartsListBrand(QString());
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestCatalogExtension::startProject()
{
    clickFileItem("newAction");
    QVERIFY(window->project().devices().isEmpty());
    QVERIFY(window->filePath().isEmpty());
}

void TestCatalogExtension::tutorialPanel()
{
    startProject();
    addTutorialDevices(window->project());
    addTutorialWires(window->project());
    addTutorialLoads(window->project());
}

void TestCatalogExtension::clickMenuAction(const char *menuName, const char *actionName)
{
    auto *menu = named<QMenu>(menuName);
    auto *action = named<QAction>(actionName);
    QVERIFY2(menu && action, actionName);
    // The pointer comes from the menu's title, as a menu ignores a click where the pointer was
    // when it opened.
    QMenuBar *bar = window->menuBar();
    QTest::mouseMove(bar, bar->actionGeometry(menu->menuAction()).center());
    clickMenuBarItem(*window, menu);
    for (int i = 0; i < 14 && menu->activeAction() != action; ++i)
        QTest::keyClick(menu, Qt::Key_Down);
    QCOMPARE(menu->activeAction(), action);
    QTest::keyClick(menu, Qt::Key_Return);
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

bool TestCatalogExtension::chooseFile(const char *action, const QString &path)
{
    return onModal<QFileDialog>([&path](QFileDialog &dialog) { typeInFileDialog(dialog, path); },
                                [&] { clickFileItem(action); });
}

void TestCatalogExtension::turnDetailsOn()
{
    // The third item of the Settings menu, as in tst_engineering.
    auto *settingsMenu = named<QMenu>("settingsMenu");
    clickMenuBarItem(*window, settingsMenu);
    QTest::keyClick(settingsMenu, Qt::Key_Down);
    QTest::keyClick(settingsMenu, Qt::Key_Down);
    QCOMPARE(settingsMenu->activeAction(), named<QAction>("engineeringDetailsAction"));
    QTest::keyClick(settingsMenu, Qt::Key_Return);
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

void TestCatalogExtension::switchLanguage(const char *action)
{
    auto *menu = named<QMenu>("languageMenu");
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, named<QAction>(action));
}

QPoint TestCatalogExtension::at(int module) const
{
    return viewportPoint(canvas, scene->slotRect(0, module, 1).center());
}

QPoint TestCatalogExtension::atBoundary(int boundary) const
{
    return viewportPoint(
            canvas,
            QPointF(scene->slotRect(0, boundary, 0).left(), scene->slotRect(0, 0, 1).top() + 2));
}

QPoint TestCatalogExtension::onEnd(const QString &id, bool right) const
{
    const auto *item = dynamic_cast<BusbarItem *>(sceneItem(scene, id));
    return viewportPoint(canvas, item->mapRectToScene(item->endRect(right)).center());
}

QPoint TestCatalogExtension::onLoad(const QString &id) const
{
    const auto *item = dynamic_cast<LoadItem *>(sceneItem(scene, id));
    return viewportPoint(canvas, item->mapToScene(item->shape().boundingRect().center()));
}

QString TestCatalogExtension::wireBetween(const QString &from, const QString &to) const
{
    for (const Wire &wire : window->project().wires())
        if ((wire.from == from && wire.to == to) || (wire.from == to && wire.to == from))
            return wire.id;
    return {};
}

void TestCatalogExtension::zoomOnRail()
{
    canvas->setTransform(QTransform::fromScale(2.5, 2.5));
    canvas->centerOn(scene->slotRect(0, 0, window->project().modulesPerRow()).center());
}

void TestCatalogExtension::clickTerminal(const QString &terminalId)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->terminalPos(terminalId)));
}

void TestCatalogExtension::clickWireButton()
{
    QTest::mouseClick(named<QToolBar>("editToolBar")->widgetForAction(named<QAction>("wireAction")),
                      Qt::LeftButton);
}

void TestCatalogExtension::clickToolButton(const char *name)
{
    auto *action = named<QAction>(name);
    QVERIFY2(action, name);
    QWidget *button = named<QToolBar>("simulationToolBar")->widgetForAction(action);
    QVERIFY2(button, name);
    QTest::mouseClick(button, Qt::LeftButton);
    QVERIFY2(action->isChecked(), name);
}

void TestCatalogExtension::clickHandle(const QString &id)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->switchSceneRect(id).center()));
}

void TestCatalogExtension::clickSwitch(const QString &id)
{
    clickHandle(id);
    QVERIFY2(window->simulation().isOn(id), qPrintable(id));
}

void TestCatalogExtension::chooseFault(const QString &loadId, const char *action)
{
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {}, onLoad(loadId));
    auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(menu);
    QVERIFY(QTest::qWaitFor([menu] { return menu->isVisible(); }));
    clickMenuItem(menu, named<QAction>(action));
}

void TestCatalogExtension::typeInto(QAbstractSpinBox *spin, const QString &text)
{
    QTest::mouseClick(spin, Qt::LeftButton, {}, QPoint(spin->width() / 4, spin->height() / 2));
    QVERIFY(spin->hasFocus());
    QTest::keyClick(spin, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(spin, text);
    QTest::keyClick(spin, Qt::Key_Return);
}

void TestCatalogExtension::clickSupply()
{
    const QGraphicsItem *supply = sceneItem(scene, u"supply"_s);
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, supply->mapToScene(supply->boundingRect().center())));
    QVERIFY(scene->isSupplySelected());
}

void TestCatalogExtension::deleteWireByClick(const QString &wireId)
{
    const auto *item = dynamic_cast<WireItem *>(sceneItem(scene, wireId));
    QVERIFY(item);
    QRectF longest;
    for (const QRectF &core : item->cores())
        if (core.width() + core.height() > longest.width() + longest.height())
            longest = core;
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, longest.center()));
    QCOMPARE(scene->selectedWireId(), wireId);
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!window->project().wire(wireId));
}

void TestCatalogExtension::wire(const QString &from, const QString &to, double section)
{
    auto *combo = named<QComboBox>("wireSectionCombo");
    QVERIFY(combo);
    if (!qFuzzyCompare(scene->wireSection(), section))
        chooseComboItem(combo, combo->itemText(combo->findData(section)));
    QCOMPARE(scene->wireSection(), section);
    const qsizetype wires = window->project().wires().size();
    clickTerminal(from);
    QCOMPARE(scene->wireStart(), from);
    clickTerminal(to);
    QCOMPARE(window->project().wires().size(), wires + 1);
    QVERIFY2(!wireBetween(from, to).isEmpty(), qPrintable(from + u" → "_s + to));
}

void TestCatalogExtension::openView(const char *action)
{
    clickMenuAction("viewMenu", action);
}

// Step 1: a B16 trips at once on a short that a C16 rides through, on a weak supply line.
void TestCatalogExtension::curves()
{
    tutorialPanel();
    turnDetailsOn();
    QVERIFY(named<QAction>("engineeringDetailsAction")->isChecked());
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    canvas->fitToPanel();

    // 1. the supply's loop impedance, 2 Ω
    clickSupply();
    typeInto(named<QDoubleSpinBox>("loopImpedanceSpin"), u"2"_s);
    QCOMPARE(project.supplySettings().impedance, 2.0);

    // 2. the B16 from More at module 9, jumpered from QF4's top
    zoomOnRail();
    dropPreset(canvas, palettePanel, u"breaker-1p-b16"_s, at(9));
    QCOMPARE(project.devices().size(), 6);
    const QString b16 = project.devices().last().id;
    QCOMPARE(project.device(b16)->module, 9);
    QCOMPARE(project.device(b16)->parameters[u"curve"_s].toString(), u"B"_s);
    canvas->fitToPanel();
    clickWireButton();
    QVERIFY(scene->isWireMode());
    wire(u"d5:1"_s, b16 + u":1"_s, 6);

    // 3. a double socket below the panel, fed from the B16's bottom, a free N and a free PE hole
    dropLoad(canvas, palettePanel, u"socket"_s, viewportPoint(canvas, QPointF(450, 290)));
    QCOMPARE(project.loads().size(), 11);
    const QString socket = project.loads().last().id;
    QCOMPARE(project.load(socket)->type, u"socket"_s);
    QVERIFY(!scene->isWireMode() || scene->wireStart().isEmpty());
    wire(b16 + u":2"_s, socket + u":L"_s, 2.5);
    wire(u"nbar:5"_s, socket + u":N"_s, 2.5);
    wire(u"pebar:5"_s, socket + u":PE"_s, 2.5);
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(!scene->isWireMode());
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "1-curves-wired"));

    // 4. short the new socket: the B16 trips at once
    for (const char *id : { "d1", "d2" })
        clickSwitch(QString::fromLatin1(id));
    clickSwitch(b16);
    chooseFault(socket, "shortCircuitAction");
    QCOMPARE(simulation.tripCause(b16), TripCause::ShortCircuit);
    QVERIFY(!simulation.isOn(b16));
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "1-curves-b16-trips"));

    // 5. the fault removed, the B16 on again, then Socket 1 on QF3 (C16) shorted: no trip at once
    chooseFault(socket, "removeFaultAction");
    clickSwitch(b16);
    QCOMPARE(simulation.tripCause(b16), TripCause::None);
    clickSwitch(u"d4"_s);
    chooseFault(u"l3"_s, "shortCircuitAction");
    QCOMPARE(simulation.tripCause(u"d4"_s), TripCause::None);
    QVERIFY(simulation.isOn(u"d4"_s));
    const double current = simulation.deviceCurrent(u"d4"_s);
    QVERIFY2(current > 80 && current < 160, qPrintable(QString::number(current)));
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "1-curves-c16-rides"));
}

// Step 2: the leakage a 30 mA RCD trips on, a 100 mA one rides through.
void TestCatalogExtension::tripCurrent()
{
    tutorialPanel();
    turnDetailsOn();
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    canvas->fitToPanel();

    // 1. 4600 Ω to earth through Socket 1: 230 V / 4600 Ω = 50 mA
    clickSwitch(u"d1"_s);
    clickSwitch(u"d4"_s);
    chooseFault(u"l3"_s, "leakageAction");
    QCOMPARE(simulation.fault(u"l3"_s), Fault::Leakage);
    auto *resistance = named<QDoubleSpinBox>("faultResistanceSpin");
    QVERIFY(resistance && resistance->isVisible());
    typeInto(resistance, u"4600"_s);
    QCOMPARE(simulation.faultResistance(u"l3"_s), 4600.0);

    // 2. QD1 at 30 mA trips
    clickHandle(u"d2"_s);
    QCOMPARE(simulation.tripCause(u"d2"_s), TripCause::Leakage);
    QVERIFY(!simulation.isOn(u"d2"_s));
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "2-trip-current-30"));

    // 3. at 100 mA the same leak leaves it on
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas,
                                    sceneItem(scene, u"d2"_s)->sceneBoundingRect().center()
                                            + QPointF(0, 22)));
    QCOMPARE(scene->selectedDeviceId(), u"d2"_s);
    auto *residualCombo = named<QComboBox>("residualCombo");
    QVERIFY(residualCombo && residualCombo->isVisible());
    QCOMPARE(residualCombo->currentText(), u"30 mA"_s);
    chooseComboItem(residualCombo, u"100 mA"_s);
    QCOMPARE(project.device(u"d2"_s)->parameters[u"residualCurrent"_s].toInt(), 100);
    QCOMPARE(residualText(*project.device(u"d2"_s)), u"100 mA"_s);
    clickSwitch(u"d2"_s);
    QCOMPARE(simulation.tripCause(u"d2"_s), TripCause::None);
    QVERIFY(simulation.isOn(u"d2"_s));
    QCOMPARE(simulation.fault(u"l3"_s), Fault::Leakage);
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "2-trip-current-100"));

    // 4. Ctrl+Z restores 30 mA
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(project.device(u"d2"_s)->parameters[u"residualCurrent"_s].toInt(), 30);
    QCOMPARE(residualText(*project.device(u"d2"_s)), u"30 mA"_s);
    QCOMPARE(residualCombo->currentText(), u"30 mA"_s);
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "2-trip-current-undone"));
}

// Step 3: the palette, with the engineers' More group only on request.
void TestCatalogExtension::palette()
{
    startProject();
    auto *tree = named<QTreeWidget>("paletteTree");
    QVERIFY(tree);

    // details off
    QVERIFY(!named<QAction>("engineeringDetailsAction")->isChecked());
    QCOMPARE(tree->topLevelItemCount(), 2);
    QCOMPARE(tree->topLevelItem(0)->text(0), u"Protection"_s);
    QCOMPARE(tree->topLevelItem(1)->text(0), u"Loads"_s);
    QVERIFY(presetItem(tree, u"switch-disconnector-2p-63"_s));
    QVERIFY(presetItem(tree, u"comb-busbar-1p"_s));
    QVERIFY(!presetItem(tree, u"breaker-1p-b16"_s));
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "3-palette-details-off"));

    // details on
    turnDetailsOn();
    QCOMPARE(tree->topLevelItemCount(), 3);
    QCOMPARE(tree->topLevelItem(1)->text(0), u"More"_s);
    QVERIFY(presetItem(tree, u"breaker-1p-b16"_s));
    QVERIFY(presetItem(tree, u"rcd-2p-40-30-ac"_s));
    QVERIFY(presetItem(tree, u"switch-disconnector-2p-63"_s));
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "3-palette-en"));

    switchLanguage("languageAction_ru");
    QCOMPARE(currentLanguage(), Language::Russian);
    QCOMPARE(tree->topLevelItem(1)->text(0), u"Ещё"_s);
    QCOMPARE(presetItem(tree, u"breaker-1p-b16"_s)->text(0).section(u'\n', 0, 0),
             u"Автомат 1P B16"_s);
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "3-palette-ru"));

    switchLanguage("languageAction_kk");
    QCOMPARE(currentLanguage(), Language::Kazakh);
    QCOMPARE(tree->topLevelItem(1)->text(0), u"Тағы"_s);
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "3-palette-kk"));

    switchLanguage("languageAction_en");
    QCOMPARE(tree->topLevelItem(1)->text(0), u"More"_s);
}

// Step 4: the comb busbar on the tutorial panel, saved, shown in the diagram and exported.
void TestCatalogExtension::busbar()
{
    tutorialPanel();
    Project &project = window->project();
    zoomOnRail();

    // 1. dropped on QF2, whose top holds two wires: refused, with the hint
    dropPreset(canvas, palettePanel, u"comb-busbar-1p"_s, at(4));
    QVERIFY(project.busbars().isEmpty());
    QCOMPARE(message(),
             u"A terminal under the busbar already holds two wires. Remove the jumpers first."_s);
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "4-busbar-refused"));

    // 2. the two jumpers deleted by clicking them
    for (const auto &[from, to] :
         { std::pair{ u"d3:1"_s, u"d4:1"_s }, std::pair{ u"d4:1"_s, u"d5:1"_s } }) {
        const QString id = wireBetween(from, to);
        QVERIFY(!id.isEmpty());
        deleteWireByClick(id);
    }

    // 3. dropped on QF2, its right end stretched over QF4
    dropPreset(canvas, palettePanel, u"comb-busbar-1p"_s, at(4));
    QCOMPARE(project.busbars().size(), 1);
    const QString id = project.busbars().first().id;
    QVERIFY(project.busbars().first() == (Busbar{ id, u"comb-1p"_s, 0, 4, 2 }));
    mouseDrag(canvas->viewport(), onEnd(id, true), atBoundary(7));
    QVERIFY(project.busbar(id)->modules == 3);
    QCOMPARE(project.busbarTerminals(*project.busbar(id)),
             (QStringList{ u"d3:1"_s, u"d4:1"_s, u"d5:1"_s }));

    // 4. all three lines carry their loads
    canvas->fitToPanel();
    for (const char *s : { "d1", "d2", "d3", "d4", "d5", "l1", "l2", "l7", "l8", "l9", "l10" })
        clickSwitch(QString::fromLatin1(s));
    for (const char *s : { "d3", "d4", "d5" })
        QVERIFY2(window->simulation().deviceCurrent(QString::fromLatin1(s)) > 0, s);
    for (const char *s : { "l1", "l2", "l7", "l8", "l9", "l10" })
        QVERIFY2(window->simulation().isEnergized(QString::fromLatin1(s)), s);
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "4-busbar-fed"));

    // 5. File → Save (the project has no file yet, so it asks for one), New, Open
    const QString path = tempPath(u"busbar.panel"_s);
    QVERIFY(chooseFile("saveAction", path));
    QVERIFY(QFile::exists(path));
    const QJsonObject saved = QJsonDocument::fromJson(readAll(path)).object();
    QCOMPARE(saved[u"version"_s].toInt(), 3);
    QCOMPARE(saved[u"busbars"_s].toArray().size(), 1);
    clickFileItem("newAction");
    QVERIFY(window->project().busbars().isEmpty());
    QVERIFY(window->project().devices().isEmpty());
    QVERIFY(chooseFile("openAction", path));
    QVERIFY(window->project().busbars() == (QList<Busbar>{ Busbar{ id, u"comb-1p"_s, 0, 4, 3 } }));
    QCOMPARE(window->project().devices().size(), 5);
    canvas->fitToPanel();
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "4-busbar-reopened"));

    // 6. the diagram: QF2, QF3 and QF4 under QD1, no warnings
    openView("diagramAction");
    const auto *panel = named<DiagramPanel>("diagramPanel");
    QVERIFY(panel);
    const Diagram &diagram = panel->drawing().diagram();
    QVERIFY(diagram.warnings.isEmpty());
    const int qd1 = nodeOf(diagram, u"d2"_s);
    QVERIFY(qd1 > 0);
    QStringList under;
    for (const int child : diagram.nodes[qd1].children)
        under << diagram.nodes[child].device;
    under.sort();
    QCOMPARE(under, (QStringList{ u"d3"_s, u"d4"_s, u"d5"_s }));
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "4-busbar-diagram"));

    // 7. File → Export panel picture… writes a PNG
    const QString png = tempPath(u"panel.png"_s);
    QVERIFY(onModal<QFileDialog>([&](QFileDialog &dialog) { typeInFileDialog(dialog, png); },
                                 [&] { clickFileItem("exportPictureAction"); },
                                 "exportPictureDialog"));
    const QImage image(png);
    QVERIFY(!image.isNull());
    QVERIFY(image.width() > 100 && image.height() > 100);
    const QString copy = QDir(QStringLiteral(SCREENSHOT_DIR))
                                 .filePath(u"tst_catalogextension-4-busbar-export.png"_s);
    QVERIFY(QDir().mkpath(QStringLiteral(SCREENSHOT_DIR)));
    QFile::remove(copy);
    QVERIFY(QFile::copy(png, copy));
}

// Step 5: a switch-disconnector ahead of a breaker.
void TestCatalogExtension::switchDisconnector()
{
    startProject();
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    canvas->fitToPanel();

    dropPreset(canvas, palettePanel, u"switch-disconnector-2p-63"_s, at(0));
    QCOMPARE(project.devices().size(), 1);
    const QString qs = project.devices().last().id;
    QCOMPARE(project.device(qs)->module, 0);
    QCOMPARE(project.device(qs)->type, u"switch-disconnector"_s);
    dropPreset(canvas, palettePanel, u"breaker-1p-c16"_s, at(2));
    QCOMPARE(project.devices().size(), 2);
    const QString qf = project.devices().last().id;
    QCOMPARE(project.device(qf)->module, 2);
    dropLoad(canvas, palettePanel, u"socket"_s, viewportPoint(canvas, QPointF(100, 290)));
    QCOMPARE(project.loads().size(), 1);
    const QString socket = project.loads().last().id;
    dropLoad(canvas, palettePanel, u"kettle"_s, onLoad(socket) + QPoint(0, 0));
    QCOMPARE(project.loads().size(), 2);
    const QString kettle = project.loads().last().id;
    QCOMPARE(project.load(kettle)->socket, socket);

    // supply → QS1 → QF1 → the socket, N and PE through the bars
    clickWireButton();
    QVERIFY(scene->isWireMode());
    wire(u"supply:L"_s, qs + u":1"_s, 2.5);
    wire(qs + u":2"_s, qf + u":1"_s, 2.5);
    wire(qf + u":2"_s, socket + u":L"_s, 2.5);
    wire(u"supply:N"_s, qs + u":3"_s, 2.5);
    wire(qs + u":4"_s, u"nbar:1"_s, 2.5);
    wire(u"nbar:2"_s, socket + u":N"_s, 2.5);
    wire(u"supply:PE"_s, u"pebar:1"_s, 2.5);
    wire(u"pebar:2"_s, socket + u":PE"_s, 2.5);
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(!scene->isWireMode());

    // QS1 off: no current; on: the kettle's
    clickSwitch(qf);
    clickSwitch(kettle);
    QVERIFY(!simulation.isOn(qs));
    QCOMPARE(simulation.deviceCurrent(qs), 0.0);
    QCOMPARE(simulation.deviceCurrent(qf), 0.0);
    QVERIFY(!simulation.isEnergized(kettle));
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "5-qs-off"));
    clickSwitch(qs);
    QVERIFY(simulation.isEnergized(kettle));
    // 2000 W at 230 V is 8.7 A; the wires' drop lowers the kettle's voltage a little
    const double kettleCurrent = simulation.loadCurrent(kettle);
    QVERIFY2(kettleCurrent > 8 && kettleCurrent < 8.7, qPrintable(QString::number(kettleCurrent)));
    QVERIFY2(qAbs(simulation.deviceCurrent(qs) - kettleCurrent) < 0.01,
             qPrintable(QString::number(simulation.deviceCurrent(qs))));
    QCOMPARE(simulation.tripCause(qs), TripCause::None);
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "5-qs-on"));

    // the diagram shows QS1
    openView("diagramAction");
    const auto *panel = named<DiagramPanel>("diagramPanel");
    QVERIFY(panel);
    QVERIFY(nodeOf(panel->drawing().diagram(), qs) > 0);
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "5-qs-diagram"));
}

// Step 6: an oven and a heater in one socket overload a C16.
void TestCatalogExtension::loads()
{
    tutorialPanel();
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    canvas->fitToPanel();

    // Socket 4 (l6) is on QF4; the kettle and the microwave in Socket 3 stay off
    dropLoad(canvas, palettePanel, u"oven"_s,
             viewportPoint(canvas, sceneItem(scene, u"l6"_s)->mapToScene(QPointF(9, 13.5))));
    const QString oven = project.loads().last().id;
    QCOMPARE(project.load(oven)->type, u"oven"_s);
    QCOMPARE(project.load(oven)->socket, u"l6"_s);
    QCOMPARE(project.load(oven)->power, 3500);
    dropLoad(canvas, palettePanel, u"heater"_s,
             viewportPoint(canvas, sceneItem(scene, u"l6"_s)->mapToScene(QPointF(45, 13.5))));
    const QString heater = project.loads().last().id;
    QCOMPARE(project.load(heater)->type, u"heater"_s);
    QCOMPARE(project.load(heater)->socket, u"l6"_s);
    QCOMPARE(project.load(heater)->power, 2000);
    QVERIFY(project.load(oven)->place != project.load(heater)->place);

    // paused while switching on, so that QF4 starts cold
    clickToolButton("pauseAction");
    for (const QString &id : { u"d1"_s, u"d2"_s, u"d5"_s, oven, heater })
        clickSwitch(id);
    // 3500 W + 2000 W at 230 V is 23.9 A; the sag of the supply and wires lowers it a little
    const double current = simulation.deviceCurrent(u"d5"_s);
    QVERIFY2(current > 21 && current < 24, qPrintable(QString::number(current)));
    QCOMPARE(simulation.tripCause(u"d5"_s), TripCause::None);
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "6-loads-on"));

    clickToolButton("speed60Action");
    QTRY_COMPARE_WITH_TIMEOUT(simulation.tripCause(u"d5"_s), TripCause::Overload, 10000);
    QVERIFY(!simulation.isOn(u"d5"_s));
    QVERIFY(message().startsWith(u"QF4 tripped: overload"_s));
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "6-loads-overload"));
}

// Step 7: the parts list with EKF products for what F16 added.
void TestCatalogExtension::partsList()
{
    tutorialPanel();
    Project &project = window->project();
    // QS1 at module 9, and the busbar over QF2 to QF4 in place of the jumpers
    QVERIFY(!project.addDevice(deviceFromPreset(preset(u"switch-disconnector-2p-63"_s), 0, 9))
                     .isEmpty());
    QVERIFY(project.removeWire(wireBetween(u"d3:1"_s, u"d4:1"_s)));
    QVERIFY(project.removeWire(wireBetween(u"d4:1"_s, u"d5:1"_s)));
    QVERIFY(!project.addBusbar(Busbar{ {}, u"comb-1p"_s, 0, 4, 3 }).isEmpty());

    openView("partsListAction");
    QVERIFY(named<QDockWidget>("partsListDock")->isVisible());
    chooseComboItem(named<QComboBox>("brandCombo"), u"EKF"_s);
    auto *table = named<QTableWidget>("partsTable");
    QVERIFY(table);

    // what EKF makes, from the catalog
    const Catalog &catalog = project.catalog();
    const auto firstEkf
            = [&catalog](const QString &type, const std::function<bool(const Product &)> &ok) {
                  for (const Product &p : catalog.products)
                      if (p.brand == u"EKF"_s && p.type == type && ok(p))
                          return p;
                  return Product{};
              };
    const auto any = [](const Product &) { return true; };
    const Product disconnector = firstEkf(u"switch-disconnector"_s, [](const Product &p) {
        return p.poles == u"2P"_s && p.parameters[u"ratedCurrent"_s].toInt() == 63;
    });
    Product comb; // the shortest that covers the three modules
    for (const Product &p : catalog.products) {
        const int length = p.parameters[u"modules"_s].toInt();
        if (p.brand == u"EKF"_s && p.type == u"comb-1p"_s && length >= 3
            && (comb.model.isEmpty() || length < comb.parameters[u"modules"_s].toInt()))
            comb = p;
    }
    const Product enclosure = firstEkf(project.enclosure().id, any);
    const Product socket = firstEkf(u"socket"_s, any);
    for (const Product *p :
         std::initializer_list<const Product *>{ &disconnector, &comb, &enclosure, &socket })
        QVERIFY(!p->model.isEmpty());

    // each of them is a row with that model and article
    const auto hasRow = [table](const Product &p, const QString &designation) {
        for (int row = 0; row < table->rowCount(); ++row) {
            if (table->item(row, 5)->text() == p.model && table->item(row, 6)->text() == p.article
                && (designation.isEmpty() || table->item(row, 1)->text() == designation))
                return true;
        }
        return false;
    };
    QVERIFY(hasRow(disconnector, u"QS1"_s));
    QVERIFY(hasRow(comb, {}));
    QVERIFY(hasRow(enclosure, {}));
    QVERIFY(hasRow(socket, {}));
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "7-parts-list"));
}

// Step 8: a version 2 file opens, with no busbars.
void TestCatalogExtension::olderFile()
{
    startProject();
    const QString path = QDir::cleanPath(
            QDir::current().absoluteFilePath(u"../core/data/v2-engineering.panel"_s));
    QVERIFY(QFile::exists(path));
    Project expected(window->project().catalog());
    QCOMPARE(openProject(path, expected).status, OpenResult::Status::Opened);
    QCOMPARE(expected.devices().size(), 5);

    QVERIFY(chooseFile("openAction", path));
    QCOMPARE(window->filePath(), path);
    QCOMPARE(window->project().devices(), expected.devices());
    QCOMPARE(window->project().wires(), expected.wires());
    QCOMPARE(window->project().loads(), expected.loads());
    QCOMPARE(window->project().devices().size(), 5);
    QVERIFY(window->project().busbars().isEmpty());
    canvas->fitToPanel();
    QVERIFY(saveScreenshot(*window, "tst_catalogextension", "8-older-file"));
}

QTEST_MAIN(TestCatalogExtension)
#include "tst_catalogextension.moc"
