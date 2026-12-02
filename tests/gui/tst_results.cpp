// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/currenttext.h"
#include "app/editorscene.h"
#include "app/eventtext.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "housepanel.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTest>
#include <QTimer>
#include <QToolBar>

#include <memory>

using namespace Qt::StringLiterals;

namespace {

QString addWire(Project &project, const QString &from, const QString &to, double length,
                double section)
{
    Wire wire{ {}, from, to, section };
    wire.conductor = project.conductorFor(from, to);
    wire.length = length;
    const QString id = project.addWire(wire);
    if (id.isEmpty())
        qFatal("wire refused: %s -> %s", qPrintable(from), qPrintable(to));
    return id;
}

// As tst_protecting's: d6, a 1P C32 at (0, 7) fed from d5:1 by 0.3 m of 6 mm², and l11, a 9 kW
// cooktop wired to d6 and the bars by 15 m of 1.5 mm². Returns the id of its L wire.
QString addCooktopCircuit(Project &project)
{
    const Preset *c32 = nullptr;
    for (const Preset &p : project.catalog().presets) {
        if (p.id == u"breaker-1p-c32"_s)
            c32 = &p;
    }
    if (!c32 || project.addDevice(deviceFromPreset(*c32, 0, 7)) != u"d6"_s)
        qFatal("no d6");
    PlacedLoad cooktop = loadFromType(*project.catalog().loadType(u"cooktop"_s), QPointF(432, 270));
    cooktop.power = 9000;
    if (project.addLoad(cooktop) != u"l11"_s)
        qFatal("no l11");
    addWire(project, u"d5:1"_s, u"d6:1"_s, 0.3, 6);
    const QString line = addWire(project, u"d6:2"_s, u"l11:L"_s, 15, 1.5);
    addWire(project, u"nbar:5"_s, u"l11:N"_s, 15, 1.5);
    addWire(project, u"pebar:5"_s, u"l11:PE"_s, 15, 1.5);
    return line;
}

// The log entries of a simulation, each taken from the project at the moment it was logged.
class Log
{
public:
    Log(const Project &project, Simulation &simulation)
        : m_project(project)
    {
        QObject::connect(
                &simulation, &Simulation::logged, &m_context,
                [this](const SimulationEvent &event) { m_entries << logEntry(m_project, event); });
    }
    [[nodiscard]] qsizetype size() const { return m_entries.size(); }
    LogEntry &entry(qsizetype i) { return m_entries[i]; }
    QString text(qsizetype i) { return logText(m_project, m_entries[i]); }
    QString last() { return text(size() - 1); }
    QStringList texts()
    {
        QStringList list;
        for (qsizetype i = 0; i < size(); ++i)
            list << text(i);
        return list;
    }
    // the index of the first entry of this kind and object; -1 if none
    [[nodiscard]] qsizetype find(SimulationEvent::Kind kind, const QString &id,
                                 SimulationEvent::Kind ends = SimulationEvent::Kind::Tripped) const
    {
        for (qsizetype i = 0; i < size(); ++i) {
            const SimulationEvent &e = m_entries[i].event;
            if (e.kind == kind && e.id == id
                && (kind != SimulationEvent::Kind::Cleared || e.ends == ends))
                return i;
        }
        return -1;
    }

private:
    const Project &m_project;
    QObject m_context;
    QList<LogEntry> m_entries;
};

} // namespace

class TestResults : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void actionTexts();
    void surgeAndReplaceTexts();
    void stairwellResetText();
    void relayTexts();
    void wireTextsNameTheConductor();
    void linesKeepTheMomentsNumbers();
    void linesNameObjectsAsNow();
    void deletedObjectKeepsItsLastName();
    void russianTexts();
    void stairwellLineKeepsItsRating();
    void panelFollowsTheSetting();
    void panelClosesAndReopens();
    void currentsTableRows();
    void overLimitColours();
    void tableKeepsSelectionAndScroll();
    void rowClickSelects();
    void logRowsAndClear();
    void clickOnGoneObjectSelectsNothing();
    void logRecordsWhileHidden();
    void logClearsOnNew();
    void tutorialStepStartsAnEmptyLog();
    void statusBarIgnoresActions();
    void logAndTableTranslate();
    void scenarioOverloadAndShort();
    void goneLoadsLineKeepsItsName();
    void clickOnGoneObjectKeepsTheSelection();
    void penBreakLeavesNoEmptyLines();
    void penBreakTexts();
    void meterBreakerTexts();
    void threePhaseSupplyRows();

private:
    void frame();
    void clickLoadButton(const QString &id);
    void chooseFault(const QString &loadId, const char *action);
    void clickTab(int index);
    // New, answering "Don't Save" to the question whether to save the changes
    void newDiscarding();
    void createWindow();
    // the tutorial panel of the window's project, zoomed to show it all
    void addWindowPanel(bool relay = false);
    void turnDetailsOn();
    void clickHandle(const QString &id);
    void switchLanguage(const char *action);
    // the row of the table whose column 0 holds this id; -1 if none
    [[nodiscard]] static int rowOf(const QTableWidget *table, const QString &id);
    // scrolls the row into view and clicks its second cell
    static void clickRow(QTableWidget *table, int row);
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;

    // the tutorial panel with or without the relay, and its loads
    void addPanel(bool relay = false);

    std::unique_ptr<Project> project;
    std::unique_ptr<Simulation> simulation;
};

void TestResults::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestResults::init()
{
    clearSettings();
    Settings::saveLanguage(Language::English);
    project = std::make_unique<Project>(embeddedCatalog());
    simulation = std::make_unique<Simulation>(*project);
}

void TestResults::cleanup()
{
    window.reset();
    simulation.reset();
    project.reset();
    installLanguage(Language::English);
}

void TestResults::addPanel(bool relay)
{
    if (relay) {
        addRelayTutorialPanel(*project);
    } else {
        addTutorialDevices(*project);
        addTutorialWires(*project);
    }
    addTutorialLoads(*project);
}

void TestResults::actionTexts()
{
    addPanel();
    Log log(*project, *simulation);

    simulation->setOn(u"d1"_s, true);
    QCOMPARE(log.last(), u"QF1 switched on"_s);
    simulation->setOn(u"l1"_s, true);
    QCOMPARE(log.last(), u"Lamp 1 switched on"_s);
    simulation->setOn(u"l1"_s, false);
    QCOMPARE(log.last(), u"Lamp 1 switched off"_s);

    simulation->setOn(u"d2"_s, true);
    simulation->setOn(u"d4"_s, true);
    const qsizetype mark = log.size();
    simulation->setFault(u"l3"_s, Fault::ShortCircuit);
    QCOMPARE(log.text(mark), u"Socket 1: short circuit"_s);
    QCOMPARE(log.entry(mark + 1).event.kind, SimulationEvent::Kind::Tripped);
    QCOMPARE(log.text(mark + 1), eventText(*project, log.entry(mark + 1).event));
    simulation->setFault(u"l3"_s, Fault::None);
    QCOMPARE(log.last(), u"Socket 1: fault removed"_s);
    simulation->setOn(u"d4"_s, true);
    QCOMPARE(log.last(), u"QF3 reset"_s);

    simulation->setFault(u"l1"_s, Fault::Leakage);
    QCOMPARE(log.last(), u"Lamp 1: leakage"_s);
    simulation->setFault(u"l1"_s, Fault::EarthFault);
    QCOMPARE(log.last(), u"Lamp 1: earth fault"_s);
    simulation->setFaultResistance(u"l1"_s, 5);
    QCOMPARE(log.last(), u"Lamp 1: fault resistance 5 Ω"_s);
}

void TestResults::surgeAndReplaceTexts()
{
    addPanel();
    for (const char *id : { "d1", "d2", "d3", "d4", "d5", "l1", "l2", "l7", "l8", "l9", "l10" })
        QVERIFY(simulation->setOn(QString::fromLatin1(id), true));
    Log log(*project, *simulation);

    QVERIFY(simulation->startSurge());
    QVERIFY(log.texts().contains(u"Voltage surge: 350 V"_s));
    QVERIFY(log.texts().indexOf(QRegularExpression(u"^TV burned out at \\d+ V$"_s)) >= 0);
    simulation->step(10);
    QVERIFY(log.texts().contains(u"Voltage back to normal: 230 V"_s));
    QVERIFY(simulation->replace(u"l7"_s));
    QCOMPARE(log.last(), u"TV replaced"_s);
}

void TestResults::stairwellResetText()
{
    const QString bare = addWire(*project, u"supply:L"_s, u"supply:N"_s, 0.3, 2.5);
    QCOMPARE(simulation->tripCause(SupplyBreakerId), TripCause::ShortCircuit);
    QVERIFY(project->removeWire(bare));
    Log log(*project, *simulation);

    QVERIFY(simulation->resetSupplyBreaker());
    QCOMPARE(log.last(), u"Stairwell breaker reset"_s);
}

void TestResults::relayTexts()
{
    addPanel(true);
    Log log(*project, *simulation);

    simulation->setOn(u"d1"_s, true);
    QCOMPARE(log.last(), u"QF1 switched on"_s);
    simulation->step(5);
    QCOMPARE(log.last(), u"KV1 switched on: 230 V"_s);
    simulation->setOn(u"d1"_s, false);
    const QStringList texts = log.texts();
    QCOMPARE(texts.mid(texts.size() - 2),
             (QStringList{ u"QF1 switched off"_s, u"KV1 lost power"_s }));
}

void TestResults::wireTextsNameTheConductor()
{
    addPanel();
    const QString line = addCooktopCircuit(*project);
    Log log(*project, *simulation);
    for (const char *id : { "d1", "d2", "d6", "l11" })
        QVERIFY(simulation->setOn(QString::fromLatin1(id), true));
    simulation->step(400);

    const qsizetype overheating = log.find(SimulationEvent::Kind::Overheating, line);
    QVERIFY(overheating >= 0);
    const Wire &wire = *project->wire(line);
    const QString name = wireName(*project, wire);
    QCOMPARE(log.text(overheating),
             eventText(*project, log.entry(overheating).event).replace(name, name + u" L"_s));

    simulation->setOn(u"l11"_s, false);
    simulation->step(2000);
    const qsizetype cooled
            = log.find(SimulationEvent::Kind::Cleared, line, SimulationEvent::Kind::Overloaded);
    QVERIFY(cooled >= 0);
    QCOMPARE(log.text(cooled), u"Wire %1 L back to normal"_s.arg(name));
}

void TestResults::linesKeepTheMomentsNumbers()
{
    addPanel();
    const QString line = addCooktopCircuit(*project);
    Log log(*project, *simulation);
    for (const char *id : { "d1", "d2", "d4", "d6", "l11" })
        QVERIFY(simulation->setOn(QString::fromLatin1(id), true));
    simulation->step(400);
    const qsizetype overheating = log.find(SimulationEvent::Kind::Overheating, line);
    QVERIFY(overheating >= 0);
    simulation->setFault(u"l3"_s, Fault::ShortCircuit);
    const qsizetype trip = log.find(SimulationEvent::Kind::Tripped, u"d4"_s);
    QVERIFY(trip >= 0);
    const QString overheatingText = log.text(overheating);
    const QString tripText = log.text(trip);
    QVERIFY2(overheatingText.contains(u"1.5 mm²"_s), qPrintable(overheatingText));
    QVERIFY2(tripText.contains(u"on C16"_s), qPrintable(tripText));

    Wire thicker = *project->wire(line);
    thicker.section = 2.5;
    QVERIFY(project->updateWire(thicker));
    PlacedDevice bigger = *project->device(u"d4"_s);
    bigger.parameters[u"ratedCurrent"_s] = 25;
    QVERIFY(project->updateDevice(bigger));
    QCOMPARE(log.text(overheating), overheatingText);
    QCOMPARE(log.text(trip), tripText);
}

void TestResults::linesNameObjectsAsNow()
{
    addPanel();
    Log log(*project, *simulation);
    for (const char *id : { "d1", "d2", "d4" })
        QVERIFY(simulation->setOn(QString::fromLatin1(id), true));
    simulation->setFault(u"l3"_s, Fault::ShortCircuit);
    const qsizetype trip = log.find(SimulationEvent::Kind::Tripped, u"d4"_s);
    QVERIFY(trip >= 0);
    QVERIFY(log.text(trip).startsWith(u"QF3 tripped: short circuit"_s));

    // QF2 goes, so d4 is the second breaker from the left
    QVERIFY(project->removeDevice(u"d3"));
    QVERIFY2(log.text(trip).startsWith(u"QF2 tripped: short circuit"_s),
             qPrintable(log.text(trip)));
}

void TestResults::deletedObjectKeepsItsLastName()
{
    addPanel();
    Log log(*project, *simulation);
    simulation->setOn(u"l1"_s, true);
    QCOMPARE(log.last(), u"Lamp 1 switched on"_s);

    QVERIFY(project->removeLoad(u"l1"));
    QCOMPARE(log.last(), u"Lamp 1 switched on"_s);
    installLanguage(Language::Russian);
    QCOMPARE(log.last(), u"Lamp 1: включение"_s);
}

void TestResults::russianTexts()
{
    installLanguage(Language::Russian);
    addPanel(true);
    Log log(*project, *simulation);
    simulation->setOn(u"d1"_s, true);
    QCOMPARE(log.last(), u"QF1: включение"_s);
    simulation->step(5);
    QCOMPARE(log.last(), u"KV1: включение, 230 В"_s);
}

void TestResults::createWindow()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = named<CanvasView>("canvasView");
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
}

void TestResults::addWindowPanel(bool relay)
{
    Project &target = window->project();
    if (relay) {
        addRelayTutorialPanel(target);
    } else {
        addTutorialDevices(target);
        addTutorialWires(target);
    }
    addTutorialLoads(target);
    canvas->setTransform(QTransform::fromScale(0.6, 0.6));
    canvas->centerOn(QPointF(140, 300));
}

void TestResults::frame()
{
    canvas->setTransform(QTransform::fromScale(0.6, 0.6));
    canvas->centerOn(QPointF(140, 300));
}

void TestResults::clickLoadButton(const QString &id)
{
    const auto *item = dynamic_cast<LoadItem *>(sceneItem(scene, id));
    QVERIFY2(item, qPrintable(id));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, item->mapToScene(item->buttonRect().center())));
    QVERIFY2(window->simulation().isOn(id), qPrintable(id));
}

void TestResults::chooseFault(const QString &loadId, const char *action)
{
    const auto *item = dynamic_cast<LoadItem *>(sceneItem(scene, loadId));
    QVERIFY(item);
    QTest::mouseClick(
            canvas->viewport(), Qt::RightButton, {},
            viewportPoint(canvas, item->mapToScene(item->shape().boundingRect().center())));
    auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(menu);
    QVERIFY(QTest::qWaitFor([menu] { return menu->isVisible(); }));
    clickMenuItem(menu, named<QAction>(action));
}

void TestResults::clickTab(int index)
{
    QTabBar *bar = named<QTabWidget>("resultsTabs")->tabBar();
    QTest::mouseClick(bar, Qt::LeftButton, {}, bar->tabRect(index).center());
    QCOMPARE(named<QTabWidget>("resultsTabs")->currentIndex(), index);
}

void TestResults::newDiscarding()
{
    bool asked = false;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box || box->objectName() != u"saveChangesBox"_s)
            return;
        timer.stop();
        asked = true;
        QTest::mouseClick(box->findChild<QAbstractButton *>(u"saveChangesDiscard"_s),
                          Qt::LeftButton);
    });
    timer.start(10);
    named<QAction>("newAction")->trigger();
    QVERIFY(asked);
}

void TestResults::turnDetailsOn()
{
    auto *settingsMenu = named<QMenu>("settingsMenu");
    clickMenuBarItem(*window, settingsMenu);
    // By keyboard: the offscreen mouse leaves a menu ignoring clicks that come where the last
    // test's was.
    QTest::keyClick(settingsMenu, Qt::Key_Down);
    QTest::keyClick(settingsMenu, Qt::Key_Down);
    QCOMPARE(settingsMenu->activeAction(), named<QAction>("engineeringDetailsAction"));
    QTest::keyClick(settingsMenu, Qt::Key_Return);
    // The closed menu stays the active window offscreen, and then no field can take the focus.
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

void TestResults::clickHandle(const QString &id)
{
    const auto *item = dynamic_cast<DeviceItem *>(sceneItem(scene, id));
    QVERIFY2(item, qPrintable(id));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, item->mapToScene(item->handleRect().center())));
}

void TestResults::switchLanguage(const char *action)
{
    auto *languageMenu = named<QMenu>("languageMenu");
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu, named<QAction>(action));
}

int TestResults::rowOf(const QTableWidget *table, const QString &id)
{
    for (int row = 0; row < table->rowCount(); ++row) {
        const QTableWidgetItem *item = table->item(row, 0);
        if (item && item->data(Qt::UserRole).toString() == id)
            return row;
    }
    return -1;
}

void TestResults::clickRow(QTableWidget *table, int row)
{
    QTableWidgetItem *item = table->item(row, 1);
    QVERIFY(item);
    table->scrollToItem(item);
    QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualItemRect(item).center());
}

void TestResults::stairwellLineKeepsItsRating()
{
    Log log(*project, *simulation);
    addWire(*project, u"supply:L"_s, u"supply:N"_s, 0.3, 2.5);
    QCOMPARE(simulation->tripCause(SupplyBreakerId), TripCause::ShortCircuit);
    const qsizetype trip = log.find(SimulationEvent::Kind::Tripped, SupplyBreakerId.toString());
    QVERIFY(trip >= 0);
    const QString text = log.text(trip);
    QVERIFY2(text.endsWith(u" on C50"_s), qPrintable(text));

    SupplySettings settings = project->supplySettings();
    settings.upstreamCurve = u"B"_s;
    QVERIFY(project->setSupplySettings(settings));
    QCOMPARE(log.text(trip), text);
}

void TestResults::panelFollowsTheSetting()
{
    createWindow();
    auto *dock = named<QDockWidget>("resultsDock");
    auto *action = named<QAction>("resultsAction");
    QVERIFY(dock && action);
    QVERIFY(!dock->isVisible());
    QVERIFY(!action->isVisible());
    QVERIFY(named<QMenu>("viewMenu")->actions().contains(action));

    turnDetailsOn();
    QVERIFY(dock->isVisible());
    QVERIFY(action->isVisible());
    QVERIFY(action->isChecked());
    QCOMPARE(dock->windowTitle(), u"Results"_s);
    auto *tabs = named<QTabWidget>("resultsTabs");
    QVERIFY(tabs);
    QCOMPARE(tabs->tabText(0), u"Log"_s);
    QCOMPARE(tabs->tabText(1), u"Currents"_s);
    QVERIFY(named<QTableWidget>("logTable") && named<QPushButton>("clearLogButton"));
    QVERIFY(named<QTableWidget>("currentsTable"));
    // under the canvas only: the side docks keep their full height
    QVERIFY(dock->geometry().left() >= named<QDockWidget>("paletteDock")->geometry().right());
    QVERIFY(dock->geometry().right() <= named<QDockWidget>("propertiesDock")->geometry().left());
    QVERIFY(saveScreenshot(*window, "f12b", "panel"));

    named<QAction>("engineeringDetailsAction")->trigger();
    QVERIFY(!dock->isVisible());
    QVERIFY(!action->isVisible());
}

void TestResults::panelClosesAndReopens()
{
    createWindow();
    turnDetailsOn();
    auto *dock = named<QDockWidget>("resultsDock");
    auto *close = dock->findChild<QAbstractButton *>(u"qt_dockwidget_closebutton"_s);
    QVERIFY(close && close->isVisible());
    QTest::mouseClick(close, Qt::LeftButton);
    QVERIFY(!dock->isVisible());
    auto *action = named<QAction>("resultsAction");
    QVERIFY(!action->isChecked());

    auto *viewMenu = named<QMenu>("viewMenu");
    clickMenuBarItem(*window, viewMenu);
    clickMenuItem(viewMenu, action);
    QVERIFY(dock->isVisible());
}

void TestResults::currentsTableRows()
{
    createWindow();
    addWindowPanel();
    turnDetailsOn();
    for (const char *id : { "d1", "d2", "d5" })
        clickHandle(QString::fromLatin1(id));
    Simulation &live = window->simulation();
    QVERIFY(live.setOn(u"l9"_s, true));

    auto *table = named<QTableWidget>("currentsTable");
    QCOMPARE(table->item(0, 0)->data(Qt::UserRole).toString(), u"supply"_s);
    QCOMPARE(table->item(0, 0)->text(), u"Supply"_s);
    QCOMPARE(table->item(0, 2)->text(), u"C50"_s);

    const int qf4 = rowOf(table, u"d5"_s);
    QVERIFY(qf4 > 0);
    const double current = live.deviceCurrent(u"d5");
    QVERIFY(current > 8);
    QCOMPARE(table->item(qf4, 0)->text(), u"QF4 C16"_s);
    QCOMPARE(table->item(qf4, 1)->text(), currentText(current));
    QCOMPARE(table->item(qf4, 2)->text(), u"16 A"_s);
    QCOMPARE(table->item(qf4, 3)->text(), u"%1 %"_s.arg(std::lround(current / 16 * 100)));
    QCOMPARE(table->item(qf4, 5)->text(), u"on"_s);

    QString line;
    for (const Wire &wire : window->project().wires()) {
        if (wire.from == u"d5:2"_s && wire.to == u"l5:L"_s)
            line = wire.id;
    }
    const int lineRow = rowOf(table, line);
    QVERIFY(lineRow > qf4);
    QCOMPARE(table->item(lineRow, 0)->text(), u"QF4 → Socket 3 L 2.5 mm² Cu"_s);
    QCOMPARE(table->item(lineRow, 5)->text(), u"normal"_s);

    const int kettle = rowOf(table, u"l9"_s);
    QVERIFY(kettle > lineRow);
    QCOMPARE(table->item(kettle, 0)->text(), u"Kettle (Socket 3)"_s);
    QCOMPARE(table->item(kettle, 4)->text(), u"%1 V"_s.arg(std::lround(live.loadVoltage(u"l9"))));
    QCOMPARE(table->item(kettle, 2)->text(), QString());
    QCOMPARE(table->item(kettle, 3)->text(), QString());

    // the group headers sit before their first rows
    QCOMPARE(table->item(qf4 - 5, 0)->text(), u"Devices"_s);
    QVERIFY(table->item(qf4 - 5, 0)->data(Qt::UserRole).toString().isEmpty());
}

void TestResults::overLimitColours()
{
    createWindow();
    addWindowPanel();
    Project &target = window->project();
    PlacedLoad machine = loadFromType(*target.catalog().loadType(u"washing-machine"_s), QPointF());
    machine.socket = u"l6"_s;
    machine.place = 1;
    const QString id = target.addLoad(machine);
    QVERIFY(!id.isEmpty());
    turnDetailsOn();
    Simulation &live = window->simulation();
    for (const QString &on : { u"d1"_s, u"d2"_s, u"d5"_s, u"l9"_s, u"l10"_s, id })
        QVERIFY(live.setOn(on, true));

    auto *table = named<QTableWidget>("currentsTable");
    int qf4 = rowOf(table, u"d5"_s);
    QVERIFY(live.deviceCurrent(u"d5") > 16);
    QCOMPARE(table->item(qf4, 3)->foreground().color(), Theme::overloadedColor());

    live.step(400);
    QCOMPARE(live.tripCause(u"d5"), TripCause::Overload);
    qf4 = rowOf(table, u"d5"_s);
    QCOMPARE(table->item(qf4, 5)->text(), u"tripped: overload"_s);
    QCOMPARE(table->item(qf4, 5)->foreground().color(), Theme::trippedColor());
}

void TestResults::tableKeepsSelectionAndScroll()
{
    createWindow();
    addWindowPanel();
    turnDetailsOn();
    named<QTabWidget>("resultsTabs")->setCurrentIndex(1);
    auto *table = named<QTableWidget>("currentsTable");
    QVERIFY(table->verticalScrollBar()->maximum() > 0);
    const int kettle = rowOf(table, u"l9"_s);
    clickRow(table, kettle);
    table->verticalScrollBar()->setValue(table->verticalScrollBar()->maximum());
    const int scroll = table->verticalScrollBar()->value();

    for (int i = 0; i < 5; ++i)
        window->simulation().step(1);
    QCOMPARE(table->currentRow(), kettle);
    QCOMPARE(table->item(table->currentRow(), 0)->data(Qt::UserRole).toString(), u"l9"_s);
    QCOMPARE(table->verticalScrollBar()->value(), scroll);
}

void TestResults::rowClickSelects()
{
    createWindow();
    addWindowPanel();
    turnDetailsOn();
    named<QTabWidget>("resultsTabs")->setCurrentIndex(1);
    auto *table = named<QTableWidget>("currentsTable");

    clickRow(table, rowOf(table, u"d5"_s));
    QCOMPARE(scene->selectedDeviceId(), u"d5"_s);
    const QString wire = window->project().wires().first().id;
    clickRow(table, rowOf(table, wire));
    QCOMPARE(scene->selectedWireId(), wire);
    clickRow(table, rowOf(table, u"l9"_s));
    QCOMPARE(scene->selectedLoadId(), u"l9"_s);
    clickRow(table, rowOf(table, u"supply"_s));
    QVERIFY(scene->isSupplySelected());
}

void TestResults::logRowsAndClear()
{
    createWindow();
    addWindowPanel();
    turnDetailsOn();
    auto *log = named<QTableWidget>("logTable");
    QCOMPARE(log->rowCount(), 0);
    clickHandle(u"d1"_s);
    QCOMPARE(log->rowCount(), 1);
    QCOMPARE(log->item(0, 0)->text(), u"0.0 s"_s);
    QCOMPARE(log->item(0, 1)->text(), u"QF1 switched on"_s);

    clickRow(log, 0);
    QCOMPARE(scene->selectedDeviceId(), u"d1"_s);
    QTest::mouseClick(named<QPushButton>("clearLogButton"), Qt::LeftButton);
    QCOMPARE(log->rowCount(), 0);
}

void TestResults::clickOnGoneObjectSelectsNothing()
{
    createWindow();
    addWindowPanel();
    turnDetailsOn();
    QVERIFY(window->simulation().setOn(u"l1"_s, true));
    auto *log = named<QTableWidget>("logTable");
    QCOMPARE(log->rowCount(), 1);
    QVERIFY(window->project().removeLoad(u"l1"));
    QCOMPARE(log->item(0, 1)->text(), u"Lamp 1 switched on"_s);

    clickRow(log, 0);
    QVERIFY(scene->selectedItems().isEmpty());
}

void TestResults::logRecordsWhileHidden()
{
    createWindow();
    addWindowPanel();
    QVERIFY(window->simulation().setOn(u"d1"_s, true));
    turnDetailsOn();
    auto *log = named<QTableWidget>("logTable");
    QCOMPARE(log->rowCount(), 1);
    QCOMPARE(log->item(0, 1)->text(), u"QF1 switched on"_s);
}

void TestResults::logClearsOnNew()
{
    createWindow();
    addWindowPanel();
    turnDetailsOn();
    QVERIFY(window->simulation().setOn(u"d1"_s, true));
    auto *log = named<QTableWidget>("logTable");
    QCOMPARE(log->rowCount(), 1);
    named<QAction>("newAction")->trigger();
    QCOMPARE(log->rowCount(), 0);
}

void TestResults::tutorialStepStartsAnEmptyLog()
{
    createWindow();
    turnDetailsOn();
    // "Overload": its replay switches QF1–QF4 on in step 10, "Power on"
    window->startTutorial(11);
    QVERIFY(window->isTutorialRunning());
    QVERIFY(window->simulation().isOn(window->project().devices().first().id));
    QCOMPARE(named<QTableWidget>("logTable")->rowCount(), 0);
}

void TestResults::statusBarIgnoresActions()
{
    createWindow();
    addWindowPanel();
    turnDetailsOn();
    clickHandle(u"d1"_s);
    QCOMPARE(named<QTableWidget>("logTable")->rowCount(), 1);
    QCOMPARE(window->statusBar()->currentMessage(), u"Ready"_s);
}

void TestResults::logAndTableTranslate()
{
    createWindow();
    addWindowPanel();
    turnDetailsOn();
    clickHandle(u"d1"_s);
    switchLanguage("languageAction_ru");
    auto *tabs = named<QTabWidget>("resultsTabs");
    QCOMPARE(tabs->tabText(0), u"Журнал"_s);
    QCOMPARE(tabs->tabText(1), u"Токи"_s);
    QCOMPARE(named<QTableWidget>("logTable")->item(0, 1)->text(), u"QF1: включение"_s);
    QCOMPARE(named<QDockWidget>("resultsDock")->windowTitle(), u"Результаты"_s);
    auto *table = named<QTableWidget>("currentsTable");
    QCOMPARE(table->item(0, 0)->text(), u"Ввод"_s);
    QCOMPARE(table->item(rowOf(table, u"d1"_s), 5)->text(), u"вкл."_s);
}

void TestResults::scenarioOverloadAndShort()
{
    createWindow();
    addWindowPanel(true);
    Simulation &live = window->simulation();
    auto *dock = named<QDockWidget>("resultsDock");
    auto *log = named<QTableWidget>("logTable");
    auto *table = named<QTableWidget>("currentsTable");
    const auto logTexts = [log] {
        QStringList texts;
        for (int row = 0; row < log->rowCount(); ++row)
            texts << log->item(row, 1)->text();
        return texts;
    };

    // 1. Details off.
    QVERIFY(!dock->isVisible());
    QVERIFY(!named<QAction>("resultsAction")->isVisible());
    QVERIFY(saveScreenshot(*window, "f12b-scenario", "1-off"));

    // 2. Details on.
    turnDetailsOn();
    frame();
    QVERIFY(dock->isVisible());
    QCOMPARE(named<QTabWidget>("resultsTabs")->count(), 2);
    QVERIFY(saveScreenshot(*window, "f12b-scenario", "2-on"));

    // 3. The washing machine on QF4's line, everything switched on by clicks, KV1 closes.
    auto *pause = named<QAction>("pauseAction");
    QTest::mouseClick(named<QToolBar>("simulationToolBar")->widgetForAction(pause), Qt::LeftButton);
    QVERIFY(pause->isChecked());
    const auto *socket4 = dynamic_cast<LoadItem *>(sceneItem(scene, u"l6"_s));
    QVERIFY(socket4);
    dropLoad(canvas, named<PaletteWidget>("paletteTree"), u"washing-machine"_s,
             viewportPoint(canvas, socket4->mapToScene(QPointF(18, 13.5))));
    const QString machine = window->project().loads().last().id;
    QCOMPARE(window->project().load(machine)->socket, u"l6"_s);
    for (const char *id : { "d1", "d2", "d5" })
        clickHandle(QString::fromLatin1(id));
    for (const QString &id : { u"l9"_s, u"l10"_s, machine })
        clickLoadButton(id);
    QSignalSpy occurred(&live, &Simulation::occurred);
    live.step(5);
    QCOMPARE(live.relayState(u"d6"), RelayState::Closed);
    clickTab(1);
    const int qf4 = rowOf(table, u"d5"_s);
    QVERIFY(live.deviceCurrent(u"d5") > 16);
    QCOMPARE(table->item(qf4, 3)->foreground().color(), Theme::overloadedColor());
    for (const PlacedLoad &load : window->project().loads())
        QVERIFY2(!table->item(rowOf(table, load.id), 4)->text().isEmpty(), qPrintable(load.id));
    QVERIFY(saveScreenshot(*window, "f12b-scenario", "3-currents"));

    // 4. QF4 trips on the overload.
    for (int i = 0; i < 400 && live.tripCause(u"d5") == TripCause::None; ++i)
        live.step(1);
    QCOMPARE(live.tripCause(u"d5"), TripCause::Overload);
    double tripTime = -1;
    for (const QList<QVariant> &arguments : occurred) {
        const auto event = arguments.at(0).value<SimulationEvent>();
        if (event.kind == SimulationEvent::Kind::Tripped && event.id == u"d5"_s)
            tripTime = event.time;
    }
    QVERIFY(tripTime > 100);
    clickTab(0);
    const QStringList texts = logTexts();
    QCOMPARE(texts.size(), 8);
    QCOMPARE(texts.mid(0, 6),
             (QStringList{ u"QF1 switched on"_s, u"QD1 switched on"_s, u"QF4 switched on"_s,
                           u"Kettle switched on"_s, u"Microwave switched on"_s,
                           u"Washing machine switched on"_s }));
    QVERIFY2(QRegularExpression(u"^KV1 switched on: \\d+ V$"_s).match(texts[6]).hasMatch(),
             qPrintable(texts[6]));
    QVERIFY2(QRegularExpression(u"^QF4 tripped: overload, .+ on C16$"_s).match(texts[7]).hasMatch(),
             qPrintable(texts[7]));
    QCOMPARE(log->item(6, 0)->text(), u"5.0 s"_s);
    QCOMPARE(log->item(7, 0)->text(), u"%1 s"_s.arg(QLocale(u"en"_s).toString(tripTime, 'f', 1)));
    QCOMPARE(table->item(rowOf(table, u"d5"_s), 5)->text(), u"tripped: overload"_s);
    QVERIFY(saveScreenshot(*window, "f12b-scenario", "4-overload"));

    // 5. A short circuit on Socket 1 trips QF3 at once.
    clickHandle(u"d4"_s);
    chooseFault(u"l3"_s, "shortCircuitAction");
    QCOMPARE(live.tripCause(u"d4"), TripCause::ShortCircuit);
    const int last = log->rowCount() - 1;
    QCOMPARE(log->item(last - 1, 1)->text(), u"Socket 1: short circuit"_s);
    QVERIFY2(QRegularExpression(u"^QF3 tripped: short circuit, .+ on C16$"_s)
                     .match(log->item(last, 1)->text())
                     .hasMatch(),
             qPrintable(log->item(last, 1)->text()));
    QCOMPARE(log->item(last - 1, 0)->text(), log->item(last, 0)->text());
    QVERIFY(saveScreenshot(*window, "f12b-scenario", "5-short"));

    // 6. A click on the trip line selects QF3; the dock closes and comes back.
    clickRow(log, last);
    QCOMPARE(scene->selectedDeviceId(), u"d4"_s);
    QTest::mouseClick(dock->findChild<QAbstractButton *>(u"qt_dockwidget_closebutton"_s),
                      Qt::LeftButton);
    QVERIFY(!dock->isVisible());
    auto *viewMenu = named<QMenu>("viewMenu");
    clickMenuBarItem(*window, viewMenu);
    clickMenuItem(viewMenu, named<QAction>("resultsAction"));
    QVERIFY(dock->isVisible());

    // 7. Russian and Kazakh, then Clear and New.
    switchLanguage("languageAction_ru");
    QTest::qWait(50); // the retranslated layout settles before the screenshots
    QCOMPARE(logTexts().first(), u"QF1: включение"_s);
    QVERIFY(saveScreenshot(*window, "f12b-scenario", "7-ru"));
    clickTab(1);
    QVERIFY(saveScreenshot(*window, "f12b-scenario", "7-ru-currents"));
    switchLanguage("languageAction_kk");
    QTest::qWait(50); // the retranslated layout settles before the screenshots
    clickTab(0);
    QCOMPARE(logTexts().first(), u"QF1: қосылды"_s);
    QVERIFY(saveScreenshot(*window, "f12b-scenario", "7-kk"));
    clickTab(1);
    QVERIFY(saveScreenshot(*window, "f12b-scenario", "7-kk-currents"));
    clickTab(0);
    QTest::mouseClick(named<QPushButton>("clearLogButton"), Qt::LeftButton);
    QCOMPARE(log->rowCount(), 0);
    clickHandle(u"d3"_s);
    QCOMPARE(log->rowCount(), 1);
    newDiscarding();
    QCOMPARE(log->rowCount(), 0);
}

void TestResults::goneLoadsLineKeepsItsName()
{
    createWindow();
    // a lamp behind a breaker and no RCD, so leakage on it is dangerous
    Project &target = window->project();
    target.addDevice(deviceFromPreset(preset(u"breaker-1p-c10"_s), 0, 0));
    target.addLoad(loadFromType(*target.catalog().loadType(u"ceiling-lamp"_s), QPointF(0, 270)));
    addWire(target, u"supply:L"_s, u"d1:1"_s, 1, 2.5);
    addWire(target, u"d1:2"_s, u"l1:L"_s, 15, 1.5);
    addWire(target, u"l1:N"_s, u"nbar:1"_s, 15, 1.5);
    addWire(target, u"nbar:2"_s, u"supply:N"_s, 1, 2.5);
    turnDetailsOn();
    Simulation &live = window->simulation();
    QVERIFY(live.setOn(u"d1"_s, true));
    QVERIFY(live.setFault(u"l1"_s, Fault::Leakage));
    QVERIFY(live.isDangerous(u"l1"));

    QVERIFY(target.removeLoad(u"l1"));
    auto *log = named<QTableWidget>("logTable");
    QCOMPARE(log->item(log->rowCount() - 1, 1)->text(), u"Lamp 1 no longer dangerous"_s);
}

void TestResults::clickOnGoneObjectKeepsTheSelection()
{
    createWindow();
    addWindowPanel();
    turnDetailsOn();
    QVERIFY(window->simulation().setOn(u"l1"_s, true));
    QVERIFY(window->project().removeLoad(u"l1"));
    scene->select(u"d5"_s);
    QCOMPARE(scene->selectedDeviceId(), u"d5"_s);

    clickRow(named<QTableWidget>("logTable"), 0);
    QCOMPARE(scene->selectedDeviceId(), u"d5"_s);
}

void TestResults::penBreakLeavesNoEmptyLines()
{
    createWindow();
    addHousePanel(window->project(), false);
    turnDetailsOn();
    Simulation &live = window->simulation();
    for (const QString &id : housePanelOn())
        QVERIFY2(live.setOn(id, true), qPrintable(id));
    auto *log = named<QTableWidget>("logTable");
    const auto noEmptyLines = [&] {
        for (int row = 0; row < log->rowCount(); ++row) {
            if (log->item(row, 1)->text().isEmpty())
                return false;
        }
        return !window->statusBar()->currentMessage().isEmpty();
    };

    QVERIFY(live.setPenBroken(true));
    QVERIFY(live.isBurned(u"l6"));
    QCoreApplication::sendPostedEvents(); // the toolbar's new layout
    QVERIFY(saveScreenshot(*window, "f17-pen-lines", "broken"));
    QVERIFY(noEmptyLines());
    const QString status = window->statusBar()->currentMessage();
    QVERIFY2(QRegularExpression(u"^Metal cases carry \\d+ V$"_s).match(status).hasMatch(),
             qPrintable(status));
    QCOMPARE(log->findItems(status, Qt::MatchExactly).size(), 1);
    QCOMPARE(log->findItems(u"^TV burned out at \\d+ V$"_s, Qt::MatchRegularExpression).size(), 1);
    QVERIFY(live.setPenBroken(false));
    QVERIFY(saveScreenshot(*window, "f17-pen-lines", "restored"));
    QVERIFY(noEmptyLines());
}

void TestResults::penBreakTexts()
{
    addHousePanel(*project, false);
    for (const QString &id : housePanelOn())
        QVERIFY2(simulation->setOn(id, true), qPrintable(id));
    Log log(*project, *simulation);
    QVERIFY(simulation->setPenBroken(true));
    QVERIFY(simulation->setPenBroken(false));
    const qsizetype live = log.find(SimulationEvent::Kind::LiveCases, u"supply"_s);
    QVERIFY(live >= 0);
    const SimulationEvent &event = log.entry(live).event;
    const QString volts = QString::number(std::lround(event.voltage));

    struct Texts
    {
        Language language;
        QString broken, live, restored, safe;
    };
    for (const Texts &texts :
         { Texts{ Language::English, u"PEN broken"_s, u"Metal cases carry %1 V"_s,
                  u"PEN restored"_s, u"Metal cases are safe again"_s },
           Texts{ Language::Russian, u"Обрыв PEN"_s, u"На металлических корпусах %1 В"_s,
                  u"PEN восстановлен"_s, u"Металлические корпуса снова безопасны"_s },
           Texts{ Language::Kazakh, u"PEN үзілді"_s, u"Металл корпустарда %1 В"_s,
                  u"PEN қалпына келтірілді"_s, u"Металл корпустар қайтадан қауіпсіз"_s } }) {
        installLanguage(texts.language);
        const QStringList lines = log.texts();
        QCOMPARE(lines.size(), 5); // the TV's line is the second
        QCOMPARE(lines[0], texts.broken);
        QCOMPARE(lines[2], texts.live.arg(volts));
        QCOMPARE(eventText(*project, event), texts.live.arg(volts));
        QCOMPARE(lines[3], texts.restored);
        QCOMPARE(lines[4], texts.safe);
    }
}

// A house has no stairwell, so the breaker upstream is the one at the meter.
void TestResults::meterBreakerTexts()
{
    QVERIFY(project->setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    Log log(*project, *simulation);
    const QString bare = addWire(*project, u"supply:L1"_s, u"supply:N"_s, 0.3, 2.5);
    QCOMPARE(simulation->tripCause(SupplyBreakerId), TripCause::ShortCircuit);
    const qsizetype trip = log.find(SimulationEvent::Kind::Tripped, u"supply"_s);
    QVERIFY(trip >= 0);
    const QRegularExpression tripped(u"^Breaker at the meter tripped: short circuit, .+ on C32$"_s);
    QVERIFY2(tripped.match(log.text(trip)).hasMatch(), qPrintable(log.text(trip)));
    QCOMPARE(eventText(*project, log.entry(trip).event), log.text(trip));
    QVERIFY(project->removeWire(bare));
    QVERIFY(simulation->resetSupplyBreaker());
    QCOMPARE(log.last(), u"Breaker at the meter reset"_s);
    installLanguage(Language::Russian);
    QVERIFY2(log.last().startsWith(u"Автомат у счётчика"_s), qPrintable(log.last()));
    installLanguage(Language::Kazakh);
    QVERIFY2(log.last().startsWith(u"Есептегіш жанындағы автомат"_s), qPrintable(log.last()));
}

void TestResults::threePhaseSupplyRows()
{
    createWindow();
    addHousePanel(window->project(), false);
    turnDetailsOn();
    for (const QString &id : housePanelOn())
        QVERIFY2(window->simulation().setOn(id, true), qPrintable(id));
    clickTab(1);
    auto *table = named<QTableWidget>("currentsTable");
    const auto firstRows = [table](int column) {
        QStringList texts;
        for (int row = 0; row < 4; ++row)
            texts << table->item(row, column)->text();
        return texts;
    };
    QCOMPARE(rowOf(table, u"supply"_s), -1);
    QCOMPARE(firstRows(0),
             (QStringList{ u"Supply L1"_s, u"Supply L2"_s, u"Supply L3"_s, u"Supply N"_s }));
    QCOMPARE(firstRows(2), (QStringList{ u"C32"_s, u"C32"_s, u"C32"_s, QString() }));
    const Simulation &live = window->simulation();
    QCOMPARE(firstRows(1),
             (QStringList{ currentText(live.supplyCurrent(Conductor::L1)),
                           currentText(live.supplyCurrent(Conductor::L2)),
                           currentText(live.supplyCurrent(Conductor::L3)),
                           currentText(live.supplyCurrent(Conductor::N)) }));
    QCOMPARE(firstRows(5), (QStringList{ u"on"_s, u"on"_s, u"on"_s, QString() }));
    QCoreApplication::sendPostedEvents(); // the toolbar's new layout
    QVERIFY(saveScreenshot(*window, "f17-supply-rows", "en"));

    // Each selects the supply, as the single-phase row does.
    for (int row = 0; row < 4; ++row) {
        scene->select(u"d5"_s);
        QVERIFY(!scene->isSupplySelected());
        clickRow(table, row);
        QVERIFY2(scene->isSupplySelected(), qPrintable(QString::number(row)));
    }

    switchLanguage("languageAction_ru");
    QCOMPARE(firstRows(0), (QStringList{ u"Ввод L1"_s, u"Ввод L2"_s, u"Ввод L3"_s, u"Ввод N"_s }));
    switchLanguage("languageAction_kk");
    QCOMPARE(firstRows(0),
             (QStringList{ u"Кіріс L1"_s, u"Кіріс L2"_s, u"Кіріс L3"_s, u"Кіріс N"_s }));
}

QTEST_MAIN(TestResults)
#include "tst_results.moc"
