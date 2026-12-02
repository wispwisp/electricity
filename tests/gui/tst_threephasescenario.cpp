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
#include "housepanel.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDeadlineTimer>
#include <QFile>
#include <QFileDialog>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLineF>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>

#include <algorithm>
#include <array>
#include <cmath>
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

// Types path into the file dialog's file name field and presses Return.
void typeInFileDialog(QFileDialog &dialog, const QString &path)
{
    QVERIFY(QTest::qWaitForWindowActive(&dialog));
    auto *edit = dialog.findChild<QLineEdit *>(u"fileNameEdit"_s);
    // the focus can come a moment after the window is active
    QVERIFY(edit && QTest::qWaitFor([edit] { return edit->hasFocus(); }));
    QTest::keyClicks(edit, path);
    QTest::keyClick(edit, Qt::Key_Return);
}

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// The supply's letters as the scene shows them, from left to right.
QStringList supplyLetters(QGraphicsScene &scene)
{
    QMap<qreal, QString> byX;
    for (QGraphicsItem *item : scene.items()) {
        if (item->data(EditorScene::IdKey).toString() == u"supplyLetter"_s)
            byX.insert(item->x(), dynamic_cast<TextItem *>(item)->text());
    }
    return byX.values();
}

// The numbers the pattern captures, all of them if the text has that form, else none.
QList<double> numbersIn(const QString &text, const QString &pattern)
{
    const auto match = QRegularExpression(u'^' + pattern + u'$').match(text);
    QList<double> numbers;
    for (const QString &number : match.capturedTexts().mid(1))
        numbers << number.toDouble();
    return numbers;
}

// Within 8 %: the numbers are worked out by hand before wire and supply impedance.
bool roughly(const QList<double> &actual, const QList<double> &expected)
{
    const bool ok = std::ranges::equal(
            actual, expected, [](double a, double e) { return std::abs(a - e) <= 0.08 * e; });
    if (!ok)
        qWarning() << actual << "expected" << expected;
    return ok;
}

// Whether everything the older JSON says is in the newer one, which may say more.
bool keeps(const QJsonValue &older, const QJsonValue &newer)
{
    if (older.isObject()) {
        const QJsonObject object = older.toObject();
        return std::ranges::all_of(object.keys(), [&](const QString &key) {
            return newer.toObject().contains(key) && keeps(object[key], newer[key]);
        });
    }
    if (older.isArray()) {
        const QJsonArray a = older.toArray();
        const QJsonArray b = newer.toArray();
        return std::ranges::equal(
                a, b, [](const QJsonValue &x, const QJsonValue &y) { return keeps(x, y); });
    }
    return older == newer;
}

constexpr std::array kPhaseLabels{ "phaseCurrentL1", "phaseCurrentL2", "phaseCurrentL3" };
} // namespace

// The F17 scenario (spec, "Scenario test"): three-phase panels through the real window, one step
// per function. The spec's fixture is the house panel: d1 QF1, d2 to d4 KV1 to KV3, d5 QD1, d6 to
// d11 QF2 to QF7.
class TestThreePhaseScenario : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void newProject();
    void building();
    void unbalancedLoads();
    void penBreakWithoutRelays();
    void penBreakWithRelays();
    void overloadOnOnePhase();
    void pumpMissingPhase();
    void diagram();
    void partsList();
    void files();

private:
    // Opens a menu of the menu bar and takes the action by keyboard, which the offscreen mouse
    // sometimes ignores where the last click was.
    void clickMenuAction(const char *menu, const char *action);
    void turnDetailsOn() { clickMenuAction("settingsMenu", "engineeringDetailsAction"); }
    bool chooseFile(const char *action, const char *dialog, const QString &path);
    // Pauses the time, then File → Open with the saved house panel, everything on as in the spec.
    void openHouse(bool relays);
    // Lets the time run until KV1 to KV3 have closed after their power-up delay.
    void closeRelays();
    void clickToolButton(const char *name);
    void wireMode(bool on);
    void clickTerminal(const QString &terminalId);
    // A wire by the wire tool, a click on each terminal; its stored conductor.
    Conductor wire(const QString &from, const QString &to);
    // Clicks the wire between these terminals where no other covers it, then presses Delete.
    void deleteWire(const QString &from, const QString &to);
    // A device's handle or a load's button; the click must switch it on.
    void switchOn(const QString &id);
    // Right-clicks the supply and chooses its menu's only item, which has this text.
    void choosePen(const QString &text);
    void undo(int times = 1);
    // Drops the load with the cursor at that scene point; its id, "" if it was refused.
    QString drop(const QString &type, QPointF scenePos);
    [[nodiscard]] QPoint at(int row, int module, int modules) const;
    [[nodiscard]] QString wireBetween(const QString &from, const QString &to) const;
    [[nodiscard]] QString text(const char *label) const { return named<QLabel>(label)->text(); }
    // The toolbar's readouts, A: L1, L2, L3, N.
    [[nodiscard]] QList<double> currents() const;
    [[nodiscard]] QString message() const { return window->statusBar()->currentMessage(); }
    [[nodiscard]] QStringList logLines() const;
    [[nodiscard]] QList<DiagramLabel> diagramLabels() const;
    [[nodiscard]] QStringList diagramWarnings() const;
    // The cells of the diagram's table row with this header, from left to right.
    [[nodiscard]] QStringList diagramRow(const QString &header) const;
    // The page the diagram's Export PNG… button writes, kept as a screenshot.
    void exportDiagram(const QString &step);
    // build/screenshots/f17-<step>.png of the window, its layout up to date.
    bool screenshot(const QString &step);
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
    std::unique_ptr<QTemporaryDir> folder; // a new one per step
    QTemporaryDir qtSettings;
};

void TestThreePhaseScenario::initTestCase()
{
    useTemporarySettings();
    // Qt's file dialog keeps its own state in the native settings, which stay out of the user's.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, qtSettings.path());
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestThreePhaseScenario::init()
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
    palette = named<PaletteWidget>("paletteTree");
    QVERIFY(palette);
}

// Also when a step fails midway, the next one starts in English, in the dark theme, details off.
void TestThreePhaseScenario::cleanup()
{
    window.reset();
    folder.reset();
    Settings::saveEngineeringDetails(false);
    Settings::savePartsListBrand(QString());
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestThreePhaseScenario::clickMenuAction(const char *menuName, const char *actionName)
{
    auto *menu = named<QMenu>(menuName);
    auto *action = named<QAction>(actionName);
    QVERIFY2(menu && action, actionName);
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

bool TestThreePhaseScenario::chooseFile(const char *action, const char *dialog, const QString &path)
{
    return onModal<QFileDialog>([&path](QFileDialog &d) { typeInFileDialog(d, path); },
                                [&] { clickMenuAction("fileMenu", action); }, dialog);
}

void TestThreePhaseScenario::openHouse(bool relays)
{
    clickToolButton("pauseAction");
    Project house(embeddedCatalog());
    addHousePanel(house, relays);
    const QString path = folder->filePath(u"house.panel"_s);
    QString error;
    QVERIFY2(saveProject(path, house, housePanelOn(), error), qPrintable(error));
    QVERIFY(chooseFile("openAction", "openDialog", path));
    QCOMPARE(window->filePath(), path);
    QCOMPARE(window->project().devices(), house.devices());
    QCOMPARE(window->simulation().switchedOn().size(), housePanelOn().size());
    canvas->fitToPanel();
}

void TestThreePhaseScenario::closeRelays()
{
    clickToolButton("speed10Action");
    for (const QString &relay : { u"d2"_s, u"d3"_s, u"d4"_s })
        QTRY_COMPARE(window->simulation().relayState(relay), RelayState::Closed);
    clickToolButton("pauseAction");
}

void TestThreePhaseScenario::clickToolButton(const char *name)
{
    auto *action = named<QAction>(name);
    QVERIFY2(action, name);
    QWidget *button = named<QToolBar>("simulationToolBar")->widgetForAction(action);
    QVERIFY2(button, name);
    QTest::mouseClick(button, Qt::LeftButton);
    QVERIFY2(action->isChecked(), name);
}

void TestThreePhaseScenario::wireMode(bool on)
{
    QTest::mouseClick(named<QToolBar>("editToolBar")->widgetForAction(named<QAction>("wireAction")),
                      Qt::LeftButton);
    QCOMPARE(scene->isWireMode(), on);
}

void TestThreePhaseScenario::clickTerminal(const QString &terminalId)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->terminalPos(terminalId)));
}

Conductor TestThreePhaseScenario::wire(const QString &from, const QString &to)
{
    const qsizetype count = window->project().wires().size();
    clickTerminal(from);
    clickTerminal(to);
    const QList<Wire> &wires = window->project().wires();
    if (wires.size() != count + 1 || wires.last().from != from || wires.last().to != to) {
        QTest::qFail(qPrintable(u"no wire "_s + from + u" → "_s + to), __FILE__, __LINE__);
        return Conductor::PE;
    }
    return wires.last().conductor;
}

void TestThreePhaseScenario::deleteWire(const QString &from, const QString &to)
{
    const QString id = wireBetween(from, to);
    const auto *item = dynamic_cast<WireItem *>(sceneItem(scene, id));
    QVERIFY2(item, qPrintable(from + u" → "_s + to));
    const QPolygonF route = item->route();
    QList<QLineF> segments;
    for (qsizetype i = 1; i < route.size(); ++i)
        segments << QLineF(route[i - 1], route[i]);
    std::ranges::stable_sort(segments, std::ranges::greater{}, &QLineF::length);
    for (const QLineF &segment : std::as_const(segments)) {
        const QPoint pos = viewportPoint(canvas, segment.center());
        const QRectF pixel = canvas->mapToScene(QRect(pos, QSize(1, 1))).boundingRect();
        QStringList wires;
        for (QGraphicsItem *hit : scene->items(pixel)) {
            if (dynamic_cast<WireItem *>(hit))
                wires << hit->data(EditorScene::IdKey).toString();
        }
        if (wires != QStringList{ id } || !canvas->viewport()->rect().contains(pos))
            continue;
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, pos);
        QCOMPARE(scene->selectedWireId(), id);
        canvas->setFocus();
        QTest::keyClick(canvas, Qt::Key_Delete);
        QVERIFY(!window->project().wire(id));
        return;
    }
    QFAIL(qPrintable(from + u" → "_s + to + u" has no segment midpoint free of other wires"_s));
}

void TestThreePhaseScenario::switchOn(const QString &id)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->switchSceneRect(id).center()));
    QVERIFY2(window->simulation().isOn(id), qPrintable(id));
}

void TestThreePhaseScenario::choosePen(const QString &text)
{
    const QPointF corner = sceneItem(scene, u"supply"_s)->sceneBoundingRect().topLeft();
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {},
                      viewportPoint(canvas, corner + QPointF(45, 5)));
    auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(menu && menu->isVisible());
    QCOMPARE(menu->actions().size(), 1);
    QCOMPARE(menu->actions().first()->text(), text);
    QTest::keyClick(menu, Qt::Key_Down);
    QTest::keyClick(menu, Qt::Key_Return);
    QVERIFY(!menu->isVisible());
    // The closed menu stays the active window offscreen.
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

void TestThreePhaseScenario::undo(int times)
{
    for (int i = 0; i < times; ++i)
        QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
}

QString TestThreePhaseScenario::drop(const QString &type, QPointF scenePos)
{
    const QList<PlacedLoad> &loads = window->project().loads();
    const qsizetype count = loads.size();
    dropLoad(canvas, palette, type, viewportPoint(canvas, scenePos));
    return loads.size() == count + 1 ? loads.last().id : QString();
}

QPoint TestThreePhaseScenario::at(int row, int module, int modules) const
{
    return viewportPoint(canvas, scene->slotRect(row, module, modules).center());
}

QString TestThreePhaseScenario::wireBetween(const QString &from, const QString &to) const
{
    for (const Wire &w : window->project().wires()) {
        if ((w.from == from && w.to == to) || (w.from == to && w.to == from))
            return w.id;
    }
    return {};
}

QList<double> TestThreePhaseScenario::currents() const
{
    const QString amps = u" (\\d+\\.\\d+) A"_s;
    QList<double> all;
    for (const char *label : kPhaseLabels)
        all << numbersIn(text(label), QLatin1String(label).right(2) + amps);
    return all << numbersIn(text("neutralCurrent"), u'N' + amps);
}

QStringList TestThreePhaseScenario::logLines() const
{
    const auto *log = named<QTableWidget>("logTable");
    QStringList lines;
    for (int row = 0; row < log->rowCount(); ++row)
        lines << log->item(row, 1)->text();
    return lines;
}

QList<DiagramLabel> TestThreePhaseScenario::diagramLabels() const
{
    return named<DiagramPanel>("diagramPanel")->drawing().labels();
}

QStringList TestThreePhaseScenario::diagramWarnings() const
{
    QStringList warnings;
    for (const DiagramLabel &label : diagramLabels()) {
        if (label.warning)
            warnings << label.text;
    }
    return warnings;
}

QStringList TestThreePhaseScenario::diagramRow(const QString &header) const
{
    const QList<DiagramLabel> labels = diagramLabels();
    const auto head = std::ranges::find(labels, header, &DiagramLabel::text);
    if (head == labels.end())
        return {};
    QMap<qreal, QString> byX;
    for (const DiagramLabel &label : labels) {
        if (std::abs(label.rect.center().y() - head->rect.center().y()) < 1)
            byX.insert(label.rect.left(), label.text);
    }
    return byX.values().mid(1);
}

void TestThreePhaseScenario::exportDiagram(const QString &step)
{
    const QString png = folder->filePath(step + u".png"_s);
    QVERIFY(onModal<QFileDialog>(
            [&png](QFileDialog &dialog) { typeInFileDialog(dialog, png); },
            [this] { QTest::mouseClick(named<QPushButton>("diagramPngButton"), Qt::LeftButton); },
            "exportDiagramPngDialog"));
    window->activateWindow(); // offscreen, the closed dialog leaves no window active
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    const QImage page(png);
    QVERIFY(!page.isNull());
    QVERIFY(saveScreenshot(QPixmap::fromImage(page), u"f17"_s, step));
}

bool TestThreePhaseScenario::screenshot(const QString &step)
{
    QCoreApplication::sendPostedEvents();
    QCoreApplication::sendPostedEvents(); // a dock's layout posts its contents'
    return saveScreenshot(*window, u"f17"_s, step);
}

// Step 1: File → New three-phase panel, and plain New as before.
void TestThreePhaseScenario::newProject()
{
    const QStringList groups{ u"Protection"_s, u"Loads"_s };
    const auto paletteGroups = [this] {
        QStringList names;
        for (int i = 0; i < palette->topLevelItemCount(); ++i)
            names << palette->topLevelItem(i)->text(0);
        return names;
    };
    QVERIFY(!window->project().threePhase()); // the first launch's
    QCOMPARE(paletteGroups(), groups);

    clickMenuAction("fileMenu", "newThreePhaseAction");
    const Project &project = window->project();
    QVERIFY(project.threePhase());
    QCOMPARE(supplyLetters(*scene), (QStringList{ u"L1"_s, u"L2"_s, u"L3"_s, u"N"_s, u"PE"_s }));
    QCOMPARE(project.enclosure().modules, 24);
    QCOMPARE(paletteGroups().size(), 3);
    for (const QString &id :
         { u"breaker-3p-c25"_s, u"breaker-3p-c16"_s, u"breaker-4p-c25"_s, u"rcd-4p-40-30"_s,
           u"switch-disconnector-3p-63"_s, u"switch-disconnector-4p-63"_s }) {
        const QTreeWidgetItem *item = presetItem(palette, id);
        QVERIFY2(item, qPrintable(id));
        QCOMPARE(item->parent()->text(0), u"Three-phase"_s);
    }
    for (const QString &id : { u"cooktop-3p"_s, u"pump"_s }) {
        const QTreeWidgetItem *item = loadItem(palette, id);
        QVERIFY2(item, qPrintable(id));
        QCOMPARE(item->parent()->text(0), u"Three-phase"_s);
    }
    for (const auto &[action, tag, group] :
         { std::tuple{ "languageAction_ru", u"ru"_s, u"Трёхфазные"_s },
           std::tuple{ "languageAction_kk", u"kk"_s, u"Үш фазалы"_s },
           std::tuple{ "languageAction_en", u"en"_s, u"Three-phase"_s } }) {
        clickMenuAction("languageMenu", action);
        QCoreApplication::processEvents(); // LanguageChange is posted
        QVERIFY2(paletteGroups().contains(group), action);
        QVERIFY(screenshot(u"1-new-"_s + tag));
    }

    clickMenuAction("fileMenu", "newAction");
    QVERIFY(!project.threePhase());
    QCOMPARE(supplyLetters(*scene), (QStringList{ u"L"_s, u"N"_s, u"PE"_s }));
    QCOMPARE(project.enclosure().modules, 12);
    QCOMPARE(paletteGroups(), groups);
    QVERIFY(!presetItem(palette, u"breaker-3p-c25"_s));
    QVERIFY(!loadItem(palette, u"pump"_s));
    QVERIFY(screenshot(u"1-new-plain"_s));
}

// Step 2: QF1 and QD1 dropped and wired by hand, with the phases' colours.
void TestThreePhaseScenario::building()
{
    clickMenuAction("fileMenu", "newThreePhaseAction");
    const Project &project = window->project();
    dropPreset(canvas, palette, u"breaker-3p-c25"_s, at(0, 0, 3));
    dropPreset(canvas, palette, u"rcd-4p-40-30"_s, at(1, 0, 4));
    dropPreset(canvas, palette, u"breaker-1p-c10"_s, at(1, 4, 1));
    QCOMPARE(project.devices().size(), 3);
    QCOMPARE(project.device(u"d1")->poles, u"3P"_s);
    QCOMPARE(project.device(u"d2")->poles, u"4P"_s);
    canvas->scale(0.8, 0.8); // room below the enclosure
    const QString lamp = drop(u"ceiling-lamp"_s, { 60, project.enclosure().size.height() + 30 });
    QVERIFY(!lamp.isEmpty());
    canvas->fitToPanel();

    wireMode(true);
    QCOMPARE(wire(u"supply:L1"_s, u"d1:1"_s), Conductor::L1);
    QCOMPARE(wire(u"supply:L2"_s, u"d1:3"_s), Conductor::L2);
    QCOMPARE(wire(u"supply:L3"_s, u"d1:5"_s), Conductor::L3);
    QCOMPARE(wire(u"d1:2"_s, u"d2:1"_s), Conductor::L1);
    QCOMPARE(wire(u"d1:4"_s, u"d2:3"_s), Conductor::L2);
    QCOMPARE(wire(u"d1:6"_s, u"d2:5"_s), Conductor::L3);
    // a line on L2: black up to its breaker, and the cable to the lamp brown
    QCOMPARE(wire(u"d2:4"_s, u"d3:1"_s), Conductor::L2);
    QCOMPARE(wire(u"d3:2"_s, lamp + u":L"_s), Conductor::L);
    wireMode(false);
    for (const Wire &w : project.wires())
        QCOMPARE(dynamic_cast<WireItem *>(sceneItem(scene, w.id))->conductor(), w.conductor);

    QCOMPARE(Theme::currentMode(), Theme::Mode::Dark);
    scene->clearSelection(); // the last wire's outline covers its brown
    QVERIFY(screenshot(u"2-building"_s));
    canvas->scale(3, 3);
    canvas->centerOn(scene->terminalPos(u"d1:3"_s));
    QVERIFY(screenshot(u"2-building-black-wire"_s));
}

// Step 3: 2000 W on L1, 120 W on L2 and 4000 W on L3.
void TestThreePhaseScenario::unbalancedLoads()
{
    turnDetailsOn();
    openHouse(false);
    QVERIFY(roughly(currents(), { 8.7, 0.52, 17.4, 14.6 }));

    const auto *tabs = named<QTabWidget>("resultsTabs");
    QTest::mouseClick(tabs->tabBar(), Qt::LeftButton, {}, tabs->tabBar()->tabRect(1).center());
    const auto *table = named<QTableWidget>("currentsTable");
    QVERIFY(table->isVisible());
    const QStringList readouts{ text("phaseCurrentL1"), text("phaseCurrentL2"),
                                text("phaseCurrentL3"), text("neutralCurrent") };
    for (int row = 0; row < 4; ++row)
        QCOMPARE(table->item(row, 0)->text() + u' ' + table->item(row, 1)->text(),
                 u"Supply "_s + readouts[row]);

    QCOMPARE(message(), u"L3 has the most connected. Move a line to L2."_s);
    QVERIFY(screenshot(u"3-unbalanced"_s));

    // what the hint compares: the cooktop and the lamps, all off, are counted too
    clickMenuAction("viewMenu", "diagramAction");
    QList<double> connected;
    for (const QString &phase : { u"L1"_s, u"L2"_s, u"L3"_s }) {
        for (const DiagramLabel &label : diagramLabels())
            connected << numbersIn(label.text, phase + u" \\d+\\.\\d kW, (\\d+\\.\\d) A"_s);
    }
    QCOMPARE(connected, (QList<double>{ 18.9, 10.7, 27.5 }));
    QVERIFY(screenshot(u"3-unbalanced-connected"_s));
}

// Step 4: the PEN breaks, and nothing cuts the house off.
void TestThreePhaseScenario::penBreakWithoutRelays()
{
    const QString cases = u"Metal cases carry (\\d+) V"_s;
    turnDetailsOn();
    openHouse(false);
    const Simulation &live = window->simulation();
    choosePen(u"PEN break"_s);
    QVERIFY(live.isPenBroken());
    QVERIFY(live.isBurned(u"l6"_s));
    const QStringList burned = logLines().filter(u"burned out"_s);
    QCOMPARE(burned.size(), 1);
    QVERIFY(roughly(numbersIn(burned.first(), u"TV burned out at (\\d+) V"_s), { 344 }));
    // settled, with the TV gone
    QVERIFY(roughly(
            numbersIn(text("supplyVoltageLabel"), u"L1 (\\d+) V  L2 (\\d+) V  L3 (\\d+) V"_s),
            { 266, 351, 133 }));
    QVERIFY(roughly(numbersIn(message(), cases), { 133 }));
    QVERIFY(live.isOn(u"d5"_s));
    QCOMPARE(live.tripCause(u"d5"_s), TripCause::None);
    QVERIFY(screenshot(u"4-pen-break"_s));

    choosePen(u"Restore PEN"_s);
    QVERIFY(!live.isPenBroken());
    QCOMPARE(text("supplyVoltageLabel"), u"Supply 230 V"_s);
    QVERIFY2(!message().startsWith(u"Metal cases"_s), qPrintable(message()));
    QCOMPARE(logLines().last(), u"Metal cases are safe again"_s);
    QVERIFY(screenshot(u"4-pen-restored"_s));
}

// Step 5: the same with KV1 to KV3 closed.
void TestThreePhaseScenario::penBreakWithRelays()
{
    turnDetailsOn();
    openHouse(true);
    Simulation &live = window->simulation();
    const auto burned = [&] {
        return std::ranges::any_of(window->project().loads(),
                                   [&](const PlacedLoad &load) { return live.isBurned(load.id); });
    };
    closeRelays();
    QVERIFY(live.elapsed() >= 5);
    QVERIFY(roughly(currents(), { 8.7, 0.52, 17.4, 14.6 }));
    QVERIFY(screenshot(u"5-relays-closed"_s));

    choosePen(u"PEN break"_s);
    QVERIFY(live.isPenBroken());
    QVERIFY(!burned());
    for (const QString &relay : { u"d2"_s, u"d3"_s, u"d4"_s })
        QVERIFY2(live.relayState(relay) != RelayState::Closed, qPrintable(relay));
    QVERIFY2(!message().startsWith(u"Metal cases"_s), qPrintable(message()));
    QVERIFY(screenshot(u"5-pen-break"_s));

    // a minute more, in which the relays try again
    const double start = live.elapsed();
    clickToolButton("speed60Action");
    QTRY_VERIFY(live.elapsed() >= start + 60);
    clickToolButton("pauseAction");
    QVERIFY(!burned());
    QCOMPARE(logLines().filter(u"burned out"_s), QStringList());
    QCOMPARE(logLines().filter(u"Metal cases"_s), QStringList());
    QVERIFY(live.isOn(u"d5"_s));
    QVERIFY(screenshot(u"5-pen-break-later"_s));
}

// Step 6: QF7's line moved to L3 with 4000 W on it and the cooktop on, 44.9 A on L3 alone.
void TestThreePhaseScenario::overloadOnOnePhase()
{
    turnDetailsOn();
    openHouse(true);
    closeRelays();
    const Project &project = window->project();
    const Simulation &live = window->simulation();
    deleteWire(u"d9:1"_s, u"d11:1"_s);
    wireMode(true);
    QCOMPARE(wire(u"d10:1"_s, u"d11:1"_s), Conductor::L3);
    wireMode(false);
    const PlacedLoad socket = *project.load(u"l10");
    const QString kettle = drop(u"kettle"_s, project.plugPlaceRect(socket, 1).center());
    const QString heater = drop(u"heater"_s, project.plugPlaceRect(socket, 2).center());
    QCOMPARE(project.pluggedInto(u"l10"), (QStringList{ kettle, heater }));
    for (const QString &id : { kettle, heater, u"l11"_s })
        switchOn(id);
    for (const double current : currents())
        QVERIFY(current > 0);
    QCOMPARE(named<QLabel>("phaseCurrentL3")->palette().color(QPalette::WindowText),
             Theme::overloadedColor());
    QVERIFY(live.isOn(u"d1"_s));
    QVERIFY(screenshot(u"6-overload"_s));

    clickToolButton("speed60Action");
    QTRY_COMPARE_WITH_TIMEOUT(live.tripCause(u"d1"_s), TripCause::Overload, 10000);
    clickToolButton("pauseAction");
    QVERIFY(!live.isOn(u"d1"_s));
    QCOMPARE(text("phaseCurrentL1"), u"L1 0.00 A"_s);
    QCOMPARE(text("phaseCurrentL2"), u"L2 0.00 A"_s);
    QCOMPARE(text("phaseCurrentL3"), u"L3 0.00 A"_s);
    QCOMPARE(text("neutralCurrent"), u"N 0.00 A"_s);
    // nothing else tripped
    const QStringList trips = logLines().filter(u"tripped"_s);
    QCOMPARE(trips.size(), 1);
    QVERIFY2(trips.first().startsWith(u"QF1 tripped: overload"_s), qPrintable(trips.first()));
    QVERIFY(screenshot(u"6-overload-tripped"_s));
}

// Step 7: a pump on its own 3P breaker, and then without its L3.
void TestThreePhaseScenario::pumpMissingPhase()
{
    openHouse(true);
    closeRelays();
    const Project &project = window->project();
    const Simulation &live = window->simulation();
    dropPreset(canvas, palette, u"breaker-3p-c16"_s, at(0, 9, 3));
    QCOMPARE(project.devices().size(), 12);
    const QString breaker = project.devices().last().id;
    canvas->scale(0.8, 0.8); // room beside the cooktop
    const QString pump = drop(u"pump"_s, { 550, 412 });
    QVERIFY(!pump.isEmpty());
    canvas->fitToPanel();
    wireMode(true);
    QCOMPARE(wire(u"d8:1"_s, breaker + u":1"_s), Conductor::L1);
    QCOMPARE(wire(u"d11:1"_s, breaker + u":3"_s), Conductor::L2);
    QCOMPARE(wire(u"d10:1"_s, breaker + u":5"_s), Conductor::L3);
    QCOMPARE(wire(breaker + u":2"_s, pump + u":L1"_s), Conductor::L1);
    QCOMPARE(wire(breaker + u":4"_s, pump + u":L2"_s), Conductor::L2);
    QCOMPARE(wire(breaker + u":6"_s, pump + u":L3"_s), Conductor::L3);
    QCOMPARE(wire(u"pebar:8"_s, pump + u":PE"_s), Conductor::PE);
    wireMode(false);
    switchOn(breaker);
    switchOn(pump);
    const auto *item = dynamic_cast<LoadItem *>(sceneItem(scene, pump));
    QVERIFY(live.isEnergized(pump));
    QVERIFY(item->isRunning());
    QVERIFY(roughly({ live.loadCurrent(pump) }, { 5.4 }));
    QVERIFY(screenshot(u"7-pump-runs"_s));

    deleteWire(breaker + u":6"_s, pump + u":L3"_s);
    QVERIFY(!live.isEnergized(pump));
    QVERIFY(!item->isRunning());
    QVERIFY(live.isOn(pump));
    QVERIFY(live.loadCurrent(pump) > 0); // its other two phases still feed it
    QVERIFY(screenshot(u"7-pump-stopped"_s));
}

// Step 8: the house panel's diagram, and four wiring mistakes.
void TestThreePhaseScenario::diagram()
{
    openHouse(true);
    clickMenuAction("viewMenu", "diagramAction");
    QCoreApplication::processEvents(); // the dock's layout
    canvas->fitToPanel();

    const Diagram house = named<DiagramPanel>("diagramPanel")->drawing().diagram();
    const auto below = [&house](const QString &id) {
        QStringList devices;
        for (const int child : house.nodes[nodeOf(house, id)].children)
            devices << house.nodes[child].device;
        return devices;
    };
    QCOMPARE(below(QString()), QStringList{ u"d1"_s });
    QCOMPARE(below(u"d1"_s), QStringList{ u"d2"_s });
    QCOMPARE(house.nodes[nodeOf(house, u"d2"_s)].others, (QStringList{ u"d3"_s, u"d4"_s }));
    QCOMPARE(below(u"d2"_s), QStringList{ u"d5"_s });
    QCOMPARE(below(u"d5"_s),
             (QStringList{ u"d6"_s, u"d7"_s, u"d8"_s, u"d9"_s, u"d10"_s, u"d11"_s }));
    QStringList texts;
    for (const DiagramLabel &label : diagramLabels())
        texts << label.text;
    for (const QString &shown :
         { u"QF1"_s, u"C25 3P"_s, u"KV1–KV3"_s, u"QD1"_s, u"40 A 4P"_s, u"Feed 5×6 mm²"_s })
        QCOMPARE(texts.count(shown), 1);
    QCOMPARE(diagramRow(u"Line"_s),
             (QStringList{ u"QF2 C16"_s, u"QF3 C10"_s, u"QF4 C16"_s, u"QF5 C16"_s, u"QF6 C16"_s,
                           u"QF7 C16"_s }));
    QCOMPARE(diagramRow(u"Phase"_s),
             (QStringList{ u"L1 L2 L3"_s, u"L1"_s, u"L1"_s, u"L2"_s, u"L3"_s, u"L2"_s }));
    QCOMPARE(diagramWarnings(), QStringList());
    QVERIFY(screenshot(u"8-diagram"_s));
    exportDiagram(u"8-diagram-page"_s);

    // 1. a wire in parallel with KV3
    wireMode(true);
    wire(u"d1:6"_s, u"d5:5"_s);
    QCOMPARE(diagramWarnings(),
             QStringList{ u"KV3: bypassed: a wire joins its input and output"_s });
    QVERIFY(screenshot(u"8-diagram-bypassed"_s));
    undo();
    QCOMPARE(diagramWarnings(), QStringList());

    // 2. KV3 left out, L3 straight from QF1 to QD1
    wireMode(false);
    deleteWire(u"d1:6"_s, u"d4:1"_s);
    deleteWire(u"d4:2"_s, u"d5:5"_s);
    wireMode(true);
    wire(u"d1:6"_s, u"d5:5"_s);
    QCOMPARE(diagramWarnings(),
             (QStringList{ u"L3 without a voltage relay, the other phases go through KV1, KV2"_s,
                           u"KV3: no feed"_s }));
    QVERIFY(screenshot(u"8-diagram-relay-skipped"_s));
    exportDiagram(u"8-diagram-relay-skipped-page"_s);
    undo(3);
    QCOMPARE(diagramWarnings(), QStringList());

    // 3. L1 joined to L2, by the outputs of QF4 and QF5
    wire(u"d8:2"_s, u"d9:2"_s);
    QCOMPARE(diagramWarnings(), QStringList{ u"QF4, QF5: phases L1 L2 joined"_s });
    QVERIFY(screenshot(u"8-diagram-phases-joined"_s));
    undo();
    QCOMPARE(diagramWarnings(), QStringList());

    // 4. lamp 2, its L on QF3 and L1, with its N moved to QF5's output and L2, so it has no N
    wireMode(false);
    deleteWire(u"l1:N"_s, u"l2:N"_s);
    wireMode(true);
    wire(u"d9:2"_s, u"l2:N"_s);
    QCOMPARE(diagramWarnings(),
             (QStringList{ u"Lamp 2: between phases L1 and L2, 400 V"_s, u"Lamp 2: no N"_s }));
    QVERIFY(screenshot(u"8-diagram-between-phases"_s));
    undo(2);
    QCOMPARE(diagramWarnings(), QStringList());
}

// Step 9: EKF's 3P and 4P devices, and the cooktop's 5-core cable.
void TestThreePhaseScenario::partsList()
{
    openHouse(true);
    const Project &project = window->project();
    clickMenuAction("viewMenu", "partsListAction");
    chooseComboItem(named<QComboBox>("brandCombo"), u"EKF"_s);
    auto *table = named<QTableWidget>("partsTable");
    QVERIFY(table->isVisible());
    const auto rowWith = [table](int column, const QString &text) {
        for (int row = 0; row < table->rowCount(); ++row) {
            if (table->item(row, column)->text() == text)
                return row;
        }
        return -1;
    };
    const auto cell = [table](int row, int column) { return table->item(row, column)->text(); };

    for (const auto &[id, item] :
         { std::pair{ u"d1"_s, u"Circuit breaker 3P C25"_s },
           std::pair{ u"d6"_s, u"Circuit breaker 3P C16"_s },
           std::pair{ u"d5"_s, u"Residual current device (RCD) 4P 40 A, 30 mA, type A"_s } }) {
        const PlacedDevice &device = *project.device(id);
        const QList<Product> &products = project.catalog().products;
        const auto product = std::ranges::find_if(products, [&device](const Product &p) {
            return p.brand == u"EKF"_s && p.type == device.type && p.poles == device.poles
                    && p.parameters == device.parameters;
        });
        QVERIFY2(product != products.end(), qPrintable(id));
        const int row = rowWith(1, project.designation(id));
        QVERIFY2(row >= 0, qPrintable(id));
        QCOMPARE(cell(row, 0), item);
        QCOMPARE(cell(row, 5), product->model);
        QCOMPARE(cell(row, 6), product->article);
        QVERIFY(!product->model.isEmpty() && !product->article.isEmpty());
    }
    QVERIFY(screenshot(u"9-parts-list"_s));
    const int cable = rowWith(0, u"Cable 5×2.5 mm²"_s);
    QVERIFY(cable >= 0);
    QCOMPARE(cell(cable, 3), u"15.0"_s);
    QCOMPARE(cell(cable, 4), u"m"_s);
    table->scrollToItem(table->item(cable, 0));
    QVERIFY(screenshot(u"9-parts-list-cable"_s));
}

// Step 10: Save, New, Open, and the files of the versions before.
void TestThreePhaseScenario::files()
{
    openHouse(true);
    dropPreset(canvas, palette, u"breaker-3p-c16"_s, at(0, 9, 3)); // something to save
    Project saved(embeddedCatalog());
    saved.replace(window->project());
    QCOMPARE(saved.devices().size(), 12);
    const QStringList on = window->simulation().switchedOn();
    const QString path = folder->filePath(u"saved.panel"_s);
    QVERIFY(chooseFile("saveAsAction", "saveDialog", path));
    QCOMPARE(QJsonDocument::fromJson(readAll(path)).object()[u"version"_s].toInt(), 4);
    clickMenuAction("fileMenu", "newAction");
    const Project &project = window->project();
    QVERIFY(!project.threePhase());
    QVERIFY(project.devices().isEmpty());
    QVERIFY(chooseFile("openAction", "openDialog", path));
    QVERIFY(project.threePhase());
    QCOMPARE(project.supply().id, saved.supply().id);
    QCOMPARE(project.supplySettings(), saved.supplySettings());
    QCOMPARE(project.enclosure().id, saved.enclosure().id);
    QCOMPARE(project.devices(), saved.devices());
    QCOMPARE(project.busbars(), saved.busbars());
    QCOMPARE(project.wires(), saved.wires());
    QCOMPARE(project.loads(), saved.loads());
    QCOMPARE(window->simulation().switchedOn(), on);
    QVERIFY(screenshot(u"10-reopened"_s));

    // Each older file, as a copy, opened and saved: version 4 with everything it said.
    for (const QString &name :
         { u"v1-tutorial.panel"_s, u"v2-engineering.panel"_s, u"v3-busbars.panel"_s }) {
        const QString copy = folder->filePath(name);
        QVERIFY(QFile::copy(u"../core/data/"_s + name, copy));
        QJsonObject older = QJsonDocument::fromJson(readAll(copy)).object();
        QVERIFY2(chooseFile("openAction", "openDialog", copy), qPrintable(name));
        QCOMPARE(window->filePath(), copy);
        QVERIFY(!project.threePhase());
        QCOMPARE(project.devices().size(), 5);
        QVERIFY(screenshot(u"10-older-"_s + name.first(2)));
        clickMenuAction("fileMenu", "saveAction");
        const QJsonObject newer = QJsonDocument::fromJson(readAll(copy)).object();
        QCOMPARE(newer[u"version"_s].toInt(), 4);
        QCOMPARE(older.take(u"version"_s).toInt(), name[1].digitValue());
        QVERIFY2(keeps(older, newer), qPrintable(name));
    }
}

QTEST_MAIN(TestThreePhaseScenario)
#include "tst_threephasescenario.moc"
