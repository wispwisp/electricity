// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/currenttext.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "housepanel.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDeadlineTimer>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGraphicsLineItem>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPen>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSettings>
#include <QStatusBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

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

// The supply's letters, from left to right.
QStringList supplyLetters(QGraphicsScene &scene)
{
    QMap<qreal, QString> byX;
    for (QGraphicsItem *item : scene.items()) {
        if (item->data(EditorScene::IdKey).toString() == u"supplyLetter"_s)
            byX.insert(item->x(), dynamic_cast<TextItem *>(item)->text());
    }
    return byX.values();
}

int colourDistance(const QColor &a, const QColor &b)
{
    return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue());
}

// The pixels of about that colour in the scene's region, drawn at 10 pixels per unit.
int pixelsOf(const QColor &colour, QGraphicsScene &scene, const QRectF &region)
{
    QImage image((region.size() * 10).toSize(), QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    scene.render(&painter, image.rect(), region);
    painter.end();
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            count += colourDistance(image.pixelColor(x, y), colour) <= 12;
    }
    return count;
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

constexpr std::array kCurrentLabels{ "phaseCurrentL1", "phaseCurrentL2", "phaseCurrentL3",
                                     "neutralCurrent" };
} // namespace

// The three-phase project in the editor (F17 spec, scenario steps 1 to 5).
class TestThreePhase : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void supplyPictureShowsTheBlackLead();
    void newThreePhasePanel();
    void openSwitchesSupplyBothWays();
    void editorFollowsTheSupply();
    void tripMarkFollowsTheSupply();
    void buildingByHand();
    void blackWirePreview();
    void tutorialLocksNewThreePhase();
    void printsTheHousePanel();
    void phaseCurrentsInToolbar();
    void balanceHint();
    void noHintOnHalfBuiltPanel();
    void penBreakFromSupplyMenu();
    void toolBarsFitWithWiderText();
    void supplyMenuOnlyWithDetails();
    void penRestoredWithoutDetails();
    void supplyMenuWhileTripped();
    void upstreamBreakerCaption();
    void supplyConditionsEndOnTheirOwn();
    void penBreakWithRelays();
    void newClearsPenBreak();
    void surgeButtonWithoutText();

private:
    void clickMenuAction(const char *menu, const char *action);
    void clickFileAction(const char *action) { clickMenuAction("fileMenu", action); }
    // File → Open with path typed into its dialog.
    void open(const QString &path);
    // The project saved to a new file of that name, with these switches on.
    [[nodiscard]] QString saved(const Project &project, const QString &name,
                                const QStringList &on = {}) const;
    [[nodiscard]] QString v1File() const;
    // The supply in the model, its picture and letters, and the palette's group all agree.
    void checkSupply(bool threePhase);
    void clickSupply(QPointF inPicture);
    void clickWireButton();
    void clickTerminal(const QString &terminalId);
    // A wire by the wire tool, a click on each terminal; its stored conductor.
    Conductor wire(const QString &from, const QString &to);
    // Pauses the time, then File → Open with the house panel, everything on as in the spec.
    void openHouse(bool relays);
    void clickToolButton(const char *toolBar, const char *action);
    // A device's handle or a load's button.
    void clickSwitch(const QString &id);
    // A right click on the load's picture, then the named item of its menu.
    void chooseFault(const QString &loadId, const char *action);
    // Right-clicks the supply picture; the items of the menu that shows, empty if none does.
    QStringList openSupplyMenu();
    // Right-clicks the supply picture and chooses its menu's only item, which has this text.
    void choosePen(const QString &text);
    void pressDelete();
    [[nodiscard]] QString text(const char *label) const { return named<QLabel>(label)->text(); }
    [[nodiscard]] QColor colour(const char *label) const
    {
        return named<QLabel>(label)->palette().color(QPalette::WindowText);
    }
    [[nodiscard]] QStringList logLines() const;
    // The window with its layout up to date.
    bool settledScreenshot(const QString &test, const QString &step);
    // Both toolbars share a row of a 1280 px window, with every button and label whole.
    void checkToolBarsFit();
    [[nodiscard]] QPoint at(int row, int module, int modules) const;
    [[nodiscard]] QRectF supplyRect() const;
    [[nodiscard]] QString message() const { return window->statusBar()->currentMessage(); }
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
    std::unique_ptr<QTemporaryDir> folder; // a new one per test
    QTemporaryDir qtSettings;
};

void TestThreePhase::initTestCase()
{
    useTemporarySettings();
    // Qt's file dialog keeps its own state in the native settings, which stay out of the user's.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, qtSettings.path());
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestThreePhase::init()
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

// Also when a test fails midway, the next one starts in English, in the dark theme, details off.
void TestThreePhase::cleanup()
{
    window.reset();
    folder.reset();
    Settings::saveEngineeringDetails(false);
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestThreePhase::clickMenuAction(const char *menuName, const char *actionName)
{
    auto *menu = named<QMenu>(menuName);
    auto *action = named<QAction>(actionName);
    QVERIFY2(menu && action, actionName);
    // The pointer comes from the menu's title, as a menu ignores a click where the pointer was when
    // it opened: on the same item as last time, say.
    QMenuBar *bar = window->menuBar();
    QTest::mouseMove(bar, bar->actionGeometry(menu->menuAction()).center());
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, action);
}

void TestThreePhase::open(const QString &path)
{
    QVERIFY(onModal<QFileDialog>([&path](QFileDialog &dialog) { typeInFileDialog(dialog, path); },
                                 [this] { clickFileAction("openAction"); }));
    QCOMPARE(window->filePath(), path);
}

QString TestThreePhase::saved(const Project &project, const QString &name,
                              const QStringList &on) const
{
    const QString path = folder->filePath(name);
    QString error;
    if (!saveProject(path, project, on, error))
        qFatal("%s", qPrintable(error));
    return path;
}

QString TestThreePhase::v1File() const
{
    return QDir::cleanPath(QDir::current().absoluteFilePath(u"../core/data/v1-tutorial.panel"_s));
}

QRectF TestThreePhase::supplyRect() const
{
    return sceneItem(scene, u"supply"_s)->sceneBoundingRect();
}

void TestThreePhase::checkSupply(bool threePhase)
{
    const Project &project = window->project();
    QCOMPARE(project.threePhase(), threePhase);
    QCOMPARE(supplyLetters(*scene),
             threePhase ? (QStringList{ u"L1"_s, u"L2"_s, u"L3"_s, u"N"_s, u"PE"_s })
                        : (QStringList{ u"L"_s, u"N"_s, u"PE"_s }));
    // the pictures are 18 units wide per terminal, and the first is over the first module
    const QRectF supply = supplyRect();
    QCOMPARE(supply.size(), QSizeF(threePhase ? 90 : 54, 46));
    QCOMPARE(supply.left(), scene->slotRect(0, 0, 1).left());
    QCOMPARE(countItems(scene, u"supply"_s), 1);
    QCOMPARE(countItems(scene, u"supplyTripMark"_s), 1);
    for (const TerminalSpec &terminal : project.supply().terminals) {
        const QString id = u"supply:"_s + terminal.name;
        QVERIFY2(supply.contains(scene->terminalPos(id)), qPrintable(id));
        QCOMPARE(scene->terminalAt(scene->terminalPos(id)), id);
    }
    // Nothing else is on the supply, and the view knows its place.
    QVERIFY(!supply.intersects(sceneItem(scene, u"enclosure"_s)->sceneBoundingRect()));
    QVERIFY(scene->panelRect().contains(supply));
    QCOMPARE(scene->sceneRect(), scene->panelRect().adjusted(-1000, -1000, 1000, 1000));
    QVERIFY(fullyVisible(canvas, supply));
    const QTreeWidgetItem *preset = presetItem(palette, u"breaker-3p-c25"_s);
    QCOMPARE(preset != nullptr, threePhase);
    QCOMPARE(loadItem(palette, u"cooktop-3p"_s) != nullptr, threePhase);
    if (preset)
        QCOMPARE(preset->parent()->text(0), u"Three-phase"_s);
}

void TestThreePhase::clickSupply(QPointF inPicture)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, supplyRect().topLeft() + inPicture));
}

void TestThreePhase::clickWireButton()
{
    QTest::mouseClick(named<QToolBar>("editToolBar")->widgetForAction(named<QAction>("wireAction")),
                      Qt::LeftButton);
}

void TestThreePhase::clickTerminal(const QString &terminalId)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->terminalPos(terminalId)));
}

Conductor TestThreePhase::wire(const QString &from, const QString &to)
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

void TestThreePhase::openHouse(bool relays)
{
    clickToolButton("simulationToolBar", "pauseAction");
    Project house(embeddedCatalog());
    addHousePanel(house, relays);
    open(saved(house, u"house.panel"_s, housePanelOn()));
    QCOMPARE(window->simulation().switchedOn().size(), housePanelOn().size());
}

void TestThreePhase::clickToolButton(const char *toolBar, const char *action)
{
    QTest::mouseClick(named<QToolBar>(toolBar)->widgetForAction(named<QAction>(action)),
                      Qt::LeftButton);
}

void TestThreePhase::clickSwitch(const QString &id)
{
    const bool on = window->simulation().isOn(id);
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->switchSceneRect(id).center()));
    QVERIFY2(window->simulation().isOn(id) != on, qPrintable(id));
}

void TestThreePhase::chooseFault(const QString &loadId, const char *action)
{
    const QGraphicsItem *item = sceneItem(scene, loadId);
    QTest::mouseClick(
            canvas->viewport(), Qt::RightButton, {},
            viewportPoint(canvas, item->mapToScene(item->shape().boundingRect().center())));
    auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(menu && menu->isVisible());
    clickMenuItem(menu, named<QAction>(action));
}

QStringList TestThreePhase::openSupplyMenu()
{
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {},
                      viewportPoint(canvas, supplyRect().topLeft() + QPointF(45, 5)));
    QStringList items;
    const auto *menu = named<QMenu>("deviceContextMenu");
    if (menu && menu->isVisible()) {
        for (const QAction *action : menu->actions())
            items << action->text();
    }
    return items;
}

void TestThreePhase::choosePen(const QString &text)
{
    QCOMPARE(openSupplyMenu(), QStringList{ text });
    auto *menu = named<QMenu>("deviceContextMenu");
    // By keyboard: the menu ignores a click where the last time's was.
    QTest::keyClick(menu, Qt::Key_Down);
    QTest::keyClick(menu, Qt::Key_Return);
    QVERIFY(!menu->isVisible());
    // The closed menu stays the active window offscreen.
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

// The closed popup of a drop-down or a menu stays the active window offscreen.
void TestThreePhase::pressDelete()
{
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
}

QStringList TestThreePhase::logLines() const
{
    const auto *log = named<QTableWidget>("logTable");
    QStringList lines;
    for (int row = 0; row < log->rowCount(); ++row)
        lines << log->item(row, 1)->text();
    return lines;
}

bool TestThreePhase::settledScreenshot(const QString &test, const QString &step)
{
    QCoreApplication::sendPostedEvents();
    return saveScreenshot(*window, test, step);
}

void TestThreePhase::checkToolBarsFit()
{
    QCoreApplication::sendPostedEvents(); // the toolbars' new layout
    QCOMPARE(window->width(), 1280);
    QCOMPARE(named<QToolBar>("simulationToolBar")->y(), named<QToolBar>("editToolBar")->y());
    for (const char *name : { "editToolBar", "simulationToolBar" }) {
        auto *bar = named<QToolBar>(name);
        const auto *more = bar->findChild<QWidget *>(u"qt_toolbar_ext_button"_s);
        QVERIFY2(!more || !more->isVisible(), name);
        QVERIFY2(bar->width() >= bar->sizeHint().width(), name);
    }
    for (const char *name : kCurrentLabels) {
        const auto *label = named<QLabel>(name);
        QVERIFY2(label->isVisible() && label->width() >= label->sizeHint().width(), name);
    }
}

QPoint TestThreePhase::at(int row, int module, int modules) const
{
    return viewportPoint(canvas, scene->slotRect(row, module, modules).center());
}

// The L2 lead, half way between the cable and its terminal: a light edge, the black core and the
// other light edge, with none of them under the L1 lead above it.
void TestThreePhase::supplyPictureShowsTheBlackLead()
{
    const QString path = picturePath(u"supply-3p.svg"_s);
    for (const auto &[colours, theme] : { std::pair{ Theme::darkPalette(), u"dark"_s },
                                          std::pair{ Theme::lightPalette(), u"light"_s } }) {
        for (const int height : { 32, 460 }) {
            const QPixmap picture = svgPixmap(path, height);
            QPixmap shown(picture.size() + QSize(16, 16));
            shown.fill(colours.color(QPalette::Window));
            QPainter painter(&shown);
            painter.drawPixmap(8, 8, picture);
            painter.end();
            QVERIFY(saveScreenshot(shown, u"f17-supply-picture"_s,
                                   u"%1-%2"_s.arg(theme).arg(height)));
        }
    }
    const QImage image = svgPixmap(path, 460).toImage(); // 10 pixels per unit
    const QColor edge = Theme::wireEdgeColor(Conductor::L2);
    const QColor core = Theme::conductorColor(Conductor::L2);
    QList<int> cores;
    QList<int> edges;
    for (int y = 100; y < 190; ++y) { // between the cable and the block
        const QColor colour = image.pixelColor(340, y);
        if (colour.alpha() < 255)
            continue;
        if (colourDistance(colour, edge) <= 12)
            edges << y;
        else if (!edges.isEmpty() && colourDistance(colour, core) <= 12)
            cores << y;
    }
    QVERIFY(cores.size() >= 15);
    const auto above = std::ranges::count_if(edges, [&](int y) { return y < cores.first(); });
    const auto below = std::ranges::count_if(edges, [&](int y) { return y > cores.last(); });
    QVERIFY2(above >= 4, qPrintable(QString::number(above)));
    QVERIFY2(below >= 4, qPrintable(QString::number(below)));
}

// Scenario step 1.
void TestThreePhase::newThreePhasePanel()
{
    checkSupply(false); // the first project is single-phase
    auto *fileMenu = named<QMenu>("fileMenu");
    auto *action = named<QAction>("newThreePhaseAction");
    QVERIFY(action);
    QCOMPARE(action->text(), u"New three-phase panel"_s);
    QVERIFY(action->shortcut().isEmpty());
    QCOMPARE(fileMenu->actions().indexOf(action),
             fileMenu->actions().indexOf(named<QAction>("newAction")) + 1);

    clickFileAction("newThreePhaseAction");
    checkSupply(true);
    QCOMPARE(window->project().enclosure().id, u"enclosure-24"_s);
    QCOMPARE(window->project().enclosure().modules, 24);
    QCOMPARE(window->project().supplySettings(), window->project().defaultSupplySettings());
    QVERIFY(window->project().devices().isEmpty());
    QVERIFY(!window->isWindowModified());
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(window->filePath(), QString());

    struct Texts
    {
        const char *action;
        const char *tag;
        QString item;
        QString group;
    };
    for (const Texts &texts :
         { Texts{ "languageAction_ru", "ru", u"Новый трёхфазный щит"_s, u"Трёхфазные"_s },
           Texts{ "languageAction_kk", "kk", u"Жаңа үш фазалы қалқан"_s, u"Үш фазалы"_s },
           Texts{ "languageAction_en", "en", u"New three-phase panel"_s, u"Three-phase"_s } }) {
        clickMenuAction("languageMenu", texts.action);
        QCoreApplication::sendPostedEvents(); // the toolbar's new layout
        QCOMPARE(action->text(), texts.item);
        QCOMPARE(presetItem(palette, u"breaker-3p-c25"_s)->parent()->text(0), texts.group);
        QCOMPARE(supplyLetters(*scene).size(), 5);
        const QString tag = QString::fromLatin1(texts.tag);
        QVERIFY(saveScreenshot(*window, u"f17-new"_s, tag));
        clickMenuBarItem(*window, fileMenu);
        QVERIFY(saveScreenshot(*fileMenu, u"f17-new"_s, u"menu-"_s + tag));
        QTest::keyClick(fileMenu, Qt::Key_Escape);
    }

    clickFileAction("newAction");
    checkSupply(false);
    QCOMPARE(window->project().enclosure().modules, 12);
    QVERIFY(saveScreenshot(*window, u"f17-new"_s, u"plain"_s));

    // Unsaved changes: the question comes first, and Cancel keeps the project.
    dropPreset(canvas, palette, u"breaker-1p-c16"_s, at(0, 0, 1));
    QCOMPARE(window->project().devices().size(), 1);
    const auto answer = [this](const char *button) {
        return onModal<QMessageBox>(
                [button](QMessageBox &box) {
                    auto *b = box.findChild<QAbstractButton *>(QString::fromLatin1(button));
                    QVERIFY2(b, button);
                    QTest::mouseClick(b, Qt::LeftButton);
                },
                [this] { clickFileAction("newThreePhaseAction"); }, "saveChangesBox");
    };
    QVERIFY(answer("saveChangesCancel"));
    checkSupply(false);
    QCOMPARE(window->project().devices().size(), 1);
    QVERIFY(answer("saveChangesDiscard"));
    checkSupply(true);
    QVERIFY(window->project().devices().isEmpty());
    // Nothing is unsaved now, so it doesn't ask.
    QVERIFY(!onModal<QMessageBox>([](QMessageBox &) {}, [this] { clickFileAction("newAction"); }));
    checkSupply(false);
}

void TestThreePhase::openSwitchesSupplyBothWays()
{
    Project house(embeddedCatalog());
    addHousePanel(house);
    const QString housePath = saved(house, u"house.panel"_s);
    Project old(embeddedCatalog());
    QCOMPARE(openProject(v1File(), old).status, OpenResult::Status::Opened);
    QVERIFY(!old.devices().isEmpty());

    for (int round = 1; round <= 2; ++round) {
        open(housePath);
        checkSupply(true);
        QCOMPARE(window->project().devices(), house.devices());
        QCOMPARE(window->project().wires(), house.wires());
        QVERIFY(saveScreenshot(*window, u"f17-open"_s, u"house-%1"_s.arg(round)));
        // The wires keep off the supply's picture and letters.
        QRectF supply = supplyRect();
        for (QGraphicsItem *item : scene->items()) {
            if (item->data(EditorScene::IdKey).toString() == u"supplyLetter"_s)
                supply |= item->sceneBoundingRect();
        }
        for (const Wire &w : house.wires()) {
            const auto *item = dynamic_cast<WireItem *>(sceneItem(scene, w.id));
            QVERIFY2(item && !crossesInside(item->route(), supply), qPrintable(w.id));
        }

        open(v1File());
        checkSupply(false);
        QCOMPARE(window->project().devices(), old.devices());
        QCOMPARE(window->project().wires(), old.wires());
        QVERIFY(saveScreenshot(*window, u"f17-open"_s, u"v1-%1"_s.arg(round)));
    }
}

// The selection, the wire tool and the room for loads go by the supply that is shown.
void TestThreePhase::editorFollowsTheSupply()
{
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    clickSupply({ 45, 5 });
    QVERIFY(scene->isSupplySelected());
    clickWireButton();
    clickTerminal(u"supply:L"_s);
    QCOMPARE(scene->wireStart(), u"supply:L"_s);

    clickFileAction("newThreePhaseAction");
    QVERIFY(!scene->isSupplySelected());
    QVERIFY(scene->isWireMode());
    QCOMPARE(scene->wireStart(), QString());
    clickTerminal(u"supply:L3"_s);
    QCOMPARE(scene->wireStart(), u"supply:L3"_s);
    clickWireButton();
    clickSupply({ 85, 5 }); // right of where the single-phase picture ends
    QVERIFY(scene->isSupplySelected());
    QVERIFY(named<QWidget>("supplyBox")->isVisible());
    QVERIFY(saveScreenshot(*window, u"f17-supply"_s, u"selected"_s));

    // A lamp beside the single-phase supply's caption, where the three-phase one's is.
    const QSizeF lamp = embeddedCatalog().loadType(u"ceiling-lamp"_s)->size;
    const auto lampCentre = [&] {
        return QPointF(supplyRect().left() + 103.5 + lamp.width() / 2,
                       supplyRect().top() - 9 + lamp.height() / 2);
    };
    dropLoad(canvas, palette, u"ceiling-lamp"_s, viewportPoint(canvas, lampCentre()));
    QCOMPARE(message(), u"No room here: something is in the way."_s);
    QVERIFY(window->project().loads().isEmpty());

    clickFileAction("newAction");
    QVERIFY(!scene->isSupplySelected());
    dropLoad(canvas, palette, u"ceiling-lamp"_s, viewportPoint(canvas, lampCentre()));
    QCOMPARE(window->project().loads().size(), 1);
    QVERIFY(saveScreenshot(*window, u"f17-supply"_s, u"lamp"_s));
    clickSupply({ 45, 5 });
    QVERIFY(scene->isSupplySelected());
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    QVERIFY(!scene->isSupplySelected());
    clickSupply({ 45, 5 });
    QVERIFY(!scene->isSupplySelected());
}

// A file that trips the breaker upstream as it opens shows the mark on its own supply's picture.
void TestThreePhase::tripMarkFollowsTheSupply()
{
    const auto shorted = [this](const char *supplyId, const QString &phase, const QString &name) {
        Project project(embeddedCatalog());
        if (!project.setSupply(QString::fromLatin1(supplyId))
            || !project.setEnclosure(QString::fromLatin1(Project::ThreePhaseEnclosureId))
            || project.addWire(Wire{ {}, u"supply:"_s + phase, u"supply:N"_s, 2.5 }).isEmpty())
            qFatal("no shorted project");
        return saved(project, name);
    };
    const QString three = shorted(Project::ThreePhaseSupplyId, u"L1"_s, u"three.panel"_s);
    const QString single = shorted(Project::DefaultSupplyId, u"L"_s, u"single.panel"_s);
    // The badge, 5 units from the picture's right edge, its "!" left out.
    const auto badgePixels = [this](qreal x) {
        const QPointF centre = supplyRect().topLeft() + QPointF(x, 14);
        return pixelsOf(Theme::trippedColor(), *scene,
                        QRectF(centre - QPointF(3, 1), QSizeF(1.5, 2)));
    };

    for (int round = 0; round < 2; ++round) {
        open(three);
        QCOMPARE(window->simulation().tripCause(SupplyBreakerId), TripCause::ShortCircuit);
        const QGraphicsItem *mark = sceneItem(scene, u"supplyTripMark"_s);
        QVERIFY(mark->isVisible());
        QCOMPARE(mark->sceneBoundingRect(), supplyRect());
        QCOMPARE(badgePixels(85), 300);
        QCOMPARE(badgePixels(49), 0);
        QVERIFY(saveScreenshot(*window, u"f17-tripped"_s, u"three"_s));

        open(single);
        QCOMPARE(window->simulation().tripCause(SupplyBreakerId), TripCause::ShortCircuit);
        mark = sceneItem(scene, u"supplyTripMark"_s);
        QVERIFY(mark->isVisible());
        QCOMPARE(mark->sceneBoundingRect(), supplyRect());
        QCOMPARE(badgePixels(49), 300);
        QVERIFY(saveScreenshot(*window, u"f17-tripped"_s, u"single"_s));
    }
    clickFileAction("newThreePhaseAction");
    QVERIFY(!sceneItem(scene, u"supplyTripMark"_s)->isVisible());
}

// Scenario step 2.
void TestThreePhase::buildingByHand()
{
    clickFileAction("newThreePhaseAction");
    dropPreset(canvas, palette, u"breaker-3p-c25"_s, at(0, 0, 3));
    dropPreset(canvas, palette, u"rcd-4p-40-30"_s, at(1, 0, 4));
    dropPreset(canvas, palette, u"breaker-1p-c10"_s, at(1, 4, 1));
    const Project &project = window->project();
    QCOMPARE(project.devices().size(), 3);
    QCOMPARE(project.device(u"d1")->poles, u"3P"_s);
    QCOMPARE(project.device(u"d2")->poles, u"4P"_s);
    QCOMPARE(project.designation(u"d1"), u"QF1"_s);
    QCOMPARE(project.designation(u"d2"), u"QD1"_s);
    const QPointF lampCentre(supplyRect().left() + 18,
                             project.enclosure().size.height() + 30); // below the enclosure
    canvas->fitToPanel();
    canvas->scale(0.8, 0.8);
    dropLoad(canvas, palette, u"ceiling-lamp"_s, viewportPoint(canvas, lampCentre));
    QCOMPARE(project.loads().size(), 1);
    canvas->fitToPanel();

    const int placed = window->undoStack().count();
    clickWireButton();
    QCOMPARE(wire(u"supply:L1"_s, u"d1:1"_s), Conductor::L1);
    QCOMPARE(wire(u"supply:L2"_s, u"d1:3"_s), Conductor::L2);
    QCOMPARE(wire(u"supply:L3"_s, u"d1:5"_s), Conductor::L3);
    QCOMPARE(wire(u"d1:2"_s, u"d2:1"_s), Conductor::L1);
    QCOMPARE(wire(u"d1:4"_s, u"d2:3"_s), Conductor::L2);
    QCOMPARE(wire(u"d1:6"_s, u"d2:5"_s), Conductor::L3);
    QCOMPARE(wire(u"supply:N"_s, u"d2:N1"_s), Conductor::N);
    QCOMPARE(wire(u"supply:PE"_s, u"pebar:1"_s), Conductor::PE);
    // A line on L2: black up to its breaker, and the cable to the lamp brown.
    QCOMPARE(wire(u"d2:4"_s, u"d3:1"_s), Conductor::L2);
    QCOMPARE(wire(u"d3:2"_s, u"l1:L"_s), Conductor::L);
    // The preview has the wire's colour, and a black wire's its light edge's.
    const auto *preview = dynamic_cast<QGraphicsLineItem *>(sceneItem(scene, u"wirePreview"_s));
    QVERIFY(preview);
    int module = 6;
    for (const auto &[start, colour] :
         { std::pair{ u"d2:1"_s, Theme::conductorColor(Conductor::L1) },
           std::pair{ u"d2:5"_s, Theme::conductorColor(Conductor::L3) },
           std::pair{ u"d2:3"_s, Theme::wireEdgeColor(Conductor::L2) } }) {
        clickTerminal(start);
        // Another place each time, as a move to where the pointer already is does nothing.
        QTest::mouseMove(canvas->viewport(), at(0, module++, 1));
        QVERIFY2(preview->isVisible() && preview->line().length() > 50, qPrintable(start));
        QCOMPARE(preview->pen().color(), colour);
        if (start == u"d2:3"_s) {
            QVERIFY(saveScreenshot(*window, u"f17-building"_s, u"preview"_s));
            // The same on the light theme, where the enclosure is as dark.
            Theme::apply(Theme::Mode::Light);
            QCoreApplication::processEvents();
            QCOMPARE(preview->pen().color(), colour);
            QVERIFY(saveScreenshot(*window, u"f17-building"_s, u"preview-light"_s));
            Theme::apply(Theme::Mode::Dark);
            QCoreApplication::processEvents();
            QCOMPARE(preview->pen().color(), colour);
        }
        QTest::keyClick(window.get(), Qt::Key_Escape);
    }
    clickWireButton();
    QVERIFY(!scene->isWireMode());

    // The black wire's light edge shows on both sides of its core.
    scene->clearSelection();
    const QString black = project.wires()[1].id;
    QRectF core;
    for (const QRectF &rect : dynamic_cast<WireItem *>(sceneItem(scene, black))->cores()) {
        if (rect.width() + rect.height() > core.width() + core.height())
            core = rect;
    }
    const bool upright = core.height() > core.width();
    const QSizeF across = upright ? QSizeF(2, 0.2) : QSizeF(0.2, 2);
    const QColor edge = Theme::wireEdgeColor(Conductor::L2);
    const QPointF sideways = upright ? QPointF(1, 0) : QPointF(0, 1);
    const QPointF corner(across.width() / 2, across.height() / 2);
    QVERIFY(pixelsOf(edge, *scene, QRectF(core.center() - sideways - corner, across)) > 0);
    QVERIFY(pixelsOf(edge, *scene, QRectF(core.center() + sideways - corner, across)) > 0);
    QVERIFY(pixelsOf(Theme::conductorColor(Conductor::L2), *scene,
                     QRectF(core.center() - corner, across))
            > 0);
    QVERIFY(saveScreenshot(*window, u"f17-building"_s, u"wired"_s));
    canvas->scale(3, 3);
    canvas->centerOn(core.center());
    QVERIFY(saveScreenshot(*canvas, u"f17-building"_s, u"black-wire"_s));
    canvas->fitToPanel();

    const QList<Wire> wires = project.wires();
    constexpr int drawn = 10;
    QCOMPARE(wires.size(), drawn);
    for (int i = 0; i < drawn; ++i)
        QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(window->undoStack().index(), placed);
    QVERIFY(project.wires().isEmpty());
    QCOMPARE(project.loads().size(), 1);
    for (int i = 0; i < drawn; ++i)
        QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(window->undoStack().index(), placed + drawn);
    QVERIFY(!window->undoStack().canRedo());
    QCOMPARE(project.wires(), wires);
}

// Drawn like the finished black wire, a light edge around the core, in both themes: the canvas is
// light in one, and the enclosure is dark in both.
void TestThreePhase::blackWirePreview()
{
    clickFileAction("newThreePhaseAction");
    dropPreset(canvas, palette, u"breaker-3p-c25"_s, at(0, 0, 3));
    const auto *edge = dynamic_cast<QGraphicsLineItem *>(sceneItem(scene, u"wirePreview"_s));
    const auto *core = dynamic_cast<QGraphicsLineItem *>(sceneItem(scene, u"wirePreviewCore"_s));
    QVERIFY(edge && core);
    QVERIFY(!core->isVisible());
    // dash lengths are in pen widths
    const auto dashes = [](const QPen &pen) {
        QList<qreal> lengths = pen.dashPattern();
        for (qreal &length : lengths)
            length *= pen.widthF();
        return lengths;
    };
    clickWireButton();
    QCOMPARE(wire(u"supply:L2"_s, u"d1:3"_s), Conductor::L2);
    const QPointF aboveEnclosure = supplyRect().topRight() + QPointF(90, 10);
    const QPointF underRail = scene->slotRect(0, 5, 1).bottomLeft() + QPointF(0, 15);
    const QPointF onRail = scene->slotRect(0, 7, 1).center();
    for (const auto &[theme, tag] : { std::pair{ Theme::Mode::Dark, u"dark"_s },
                                      std::pair{ Theme::Mode::Light, u"light"_s } }) {
        Theme::apply(theme);
        QCoreApplication::processEvents();
        for (const auto &[start, cursor, place] :
             { std::tuple{ u"supply:L2"_s, aboveEnclosure, u"canvas"_s },
               std::tuple{ u"d1:4"_s, underRail, u"interior"_s },
               std::tuple{ u"d1:3"_s, onRail, u"rail"_s } }) {
            clickTerminal(start);
            QTest::mouseMove(canvas->viewport(), viewportPoint(canvas, cursor));
            QVERIFY2(edge->isVisible() && core->isVisible(), qPrintable(place));
            QVERIFY2(edge->line().length() > 25, qPrintable(place));
            QCOMPARE(core->line(), edge->line());
            QCOMPARE(edge->pen().color(), Theme::wireEdgeColor(Conductor::L2));
            QCOMPARE(core->pen().color(), Theme::conductorColor(Conductor::L2));
            QVERIFY(edge->pen().widthF() > core->pen().widthF());
            QCOMPARE(dashes(edge->pen()), dashes(core->pen()));
            QCOMPARE(edge->pen().capStyle(), Qt::FlatCap); // a wider pen's other caps are longer
            QCOMPARE(core->pen().capStyle(), Qt::FlatCap);
            QVERIFY(settledScreenshot(u"f17-black-preview"_s, place + u'-' + tag));
            QTest::keyClick(window.get(), Qt::Key_Escape);
            QVERIFY(!edge->isVisible() && !core->isVisible());
        }
    }
    // Any other wire has only the line of its colour.
    clickTerminal(u"d1:5"_s);
    QTest::mouseMove(canvas->viewport(), viewportPoint(canvas, aboveEnclosure));
    QVERIFY(edge->isVisible() && !core->isVisible());
    QCOMPARE(edge->pen().color(), Theme::conductorColor(Conductor::L));
}

void TestThreePhase::tutorialLocksNewThreePhase()
{
    clickFileAction("newThreePhaseAction");
    checkSupply(true);
    // The tutorial's own project is single-phase, whatever was open.
    clickMenuAction("helpMenu", "tutorialAction");
    QVERIFY(window->isTutorialRunning());
    QCoreApplication::processEvents(); // the dock's layout is posted
    checkSupply(false);
    QCOMPARE(window->project().enclosure().modules, 12);
    QVERIFY(saveScreenshot(*window, u"f17-tutorial"_s, u"started"_s));

    window->startTutorial(5);
    const QList<PlacedDevice> devices = window->project().devices();
    QVERIFY(!devices.isEmpty());
    clickFileAction("newThreePhaseAction");
    QCOMPARE(message(), u"Not during the tutorial: finish or skip it first."_s);
    QVERIFY(window->isTutorialRunning());
    checkSupply(false);
    QCOMPARE(window->project().devices(), devices);
    QVERIFY(saveScreenshot(*window, u"f17-tutorial"_s, u"locked"_s));
}

void TestThreePhase::printsTheHousePanel()
{
    Project house(embeddedCatalog());
    addHousePanel(house);
    open(saved(house, u"house.panel"_s));
    const QString png = folder->filePath(u"house.png"_s);
    QVERIFY(onModal<QFileDialog>([&png](QFileDialog &dialog) { typeInFileDialog(dialog, png); },
                                 [this] { clickFileAction("exportPictureAction"); },
                                 "exportPictureDialog"));
    const QImage page(png);
    QVERIFY(!page.isNull());
    QVERIFY(saveScreenshot(QPixmap::fromImage(page), u"f17-printout"_s, u"house"_s));

    QUndoStack undo;
    EditorScene print(window->project(), undo, nullptr, SceneLook::Print);
    QCOMPARE(supplyLetters(print), (QStringList{ u"L1"_s, u"L2"_s, u"L3"_s, u"N"_s, u"PE"_s }));
    QCOMPARE(sceneItem(&print, u"supply"_s)->boundingRect().size(), QSizeF(90, 46));
    for (const Wire &w : house.wires()) {
        const auto *item = dynamic_cast<WireItem *>(sceneItem(&print, w.id));
        QVERIFY2(item && !item->currentText().isEmpty(), qPrintable(w.id));
    }
}

// Scenario step 3.
void TestThreePhase::phaseCurrentsInToolbar()
{
    for (const char *name : kCurrentLabels) {
        QVERIFY2(named<QLabel>(name), name);
        QVERIFY2(!named<QLabel>(name)->isVisible(), name); // the first project is single-phase
    }
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    openHouse(false);
    const QString amps = u" (\\d+\\.\\d+) A"_s;
    const auto currents = [&] {
        return numbersIn(text("phaseCurrentL1"), u"L1"_s + amps)
                + numbersIn(text("phaseCurrentL2"), u"L2"_s + amps)
                + numbersIn(text("phaseCurrentL3"), u"L3"_s + amps)
                + numbersIn(text("neutralCurrent"), u"N"_s + amps);
    };
    QVERIFY(roughly(currents(), { 8.7, 0.52, 17.4, 14.6 }));
    QCOMPARE(text("phaseCurrentL3"),
             u"L3 "_s + currentText(window->simulation().supplyCurrent(Conductor::L3)));
    QCOMPARE(text("supplyVoltageLabel"), u"Supply 230 V"_s);
    const auto *bar = named<QToolBar>("simulationToolBar");
    const auto left = [bar](const QWidget *widget) { return widget->mapTo(bar, QPoint()).x(); };
    int x = left(named<QLabel>("supplyVoltageLabel"));
    const QColor normal = window->palette().color(QPalette::WindowText);
    for (const char *name : kCurrentLabels) {
        QVERIFY2(left(named<QLabel>(name)) > x, name);
        x = left(named<QLabel>(name));
        QCOMPARE(colour(name), normal);
    }
    QVERIFY(left(bar->widgetForAction(named<QAction>("surgeAction"))) > x);
    const auto *table = named<QTableWidget>("currentsTable");
    for (int row = 0; row < 4; ++row)
        QCOMPARE(table->item(row, 0)->text().section(u' ', -1) + u' ' + table->item(row, 1)->text(),
                 text(kCurrentLabels[row]));
    for (const auto &[action, tag, unit] : { std::tuple{ "languageAction_ru", u"ru"_s, u"А"_s },
                                             std::tuple{ "languageAction_kk", u"kk"_s, u"А"_s },
                                             std::tuple{ "languageAction_en", u"en"_s, u"A"_s } }) {
        clickMenuAction("languageMenu", action);
        checkToolBarsFit();
        QVERIFY(text("phaseCurrentL3").startsWith(u"L3 "_s));
        QVERIFY2(text("phaseCurrentL3").endsWith(unit), qPrintable(text("phaseCurrentL3")));
        QVERIFY(settledScreenshot(u"f17-currents"_s, tag));
    }

    // A second socket on the kitchen line with another 4000 W: 35 A on the C25 main's L3.
    canvas->fitToPanel();
    canvas->scale(0.8, 0.8);
    const Project &project = window->project();
    const auto drop = [&](const QString &type, QPointF centre) {
        const qsizetype count = project.loads().size();
        dropLoad(canvas, palette, type, viewportPoint(canvas, centre));
        return project.loads().size() == count + 1 ? project.loads().last().id : QString();
    };
    const QString socket = drop(u"socket"_s, { 560, 412 });
    QVERIFY(!socket.isEmpty());
    const auto place
            = [&](int n) { return project.plugPlaceRect(*project.load(socket), n).center(); };
    const QString kettle = drop(u"kettle"_s, place(1));
    const QString heater = drop(u"heater"_s, place(2));
    QCOMPARE(project.load(kettle)->socket, socket);
    QCOMPARE(project.load(heater)->socket, socket);
    clickWireButton();
    for (const QString &terminal : { u":L"_s, u":N"_s, u":PE"_s })
        wire(u"l7"_s + terminal, socket + terminal);
    clickWireButton();
    clickSwitch(kettle);
    clickSwitch(heater);
    QVERIFY(currents()[2] > 30);
    QCOMPARE(colour("phaseCurrentL3"), Theme::overloadedColor());
    QCOMPARE(colour("phaseCurrentL1"), normal);
    QVERIFY(currents()[3] > 25);
    QCOMPARE(colour("neutralCurrent"), normal); // only a phase has the main breaker's limit
    QVERIFY(settledScreenshot(u"f17-currents"_s, u"overloaded"_s));

    // The limit is the main breaker's as it is now, and goes with it.
    scene->select(u"d1"_s);
    pressDelete();
    QVERIFY(!project.device(u"d1"));
    QCOMPARE(text("phaseCurrentL3"), u"L3 0.00 A"_s);
    QCOMPARE(colour("phaseCurrentL3"), normal);
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(colour("phaseCurrentL3"), Theme::overloadedColor());
    scene->select(u"d1"_s);
    chooseComboItem(named<QComboBox>("ratingCombo"), u"40 A"_s);
    QCOMPARE(colour("phaseCurrentL3"), normal);

    QVERIFY(onModal<QMessageBox>(
            [](QMessageBox &box) {
                QTest::mouseClick(box.findChild<QAbstractButton *>(u"saveChangesDiscard"_s),
                                  Qt::LeftButton);
            },
            [this] { clickFileAction("newAction"); }, "saveChangesBox"));
    for (const char *name : kCurrentLabels)
        QVERIFY2(!named<QLabel>(name)->isVisible(), name);
    QCOMPARE(text("supplyVoltageLabel"), u"Supply 230 V"_s);
    QVERIFY(settledScreenshot(u"f17-currents"_s, u"new"_s));
}

void TestThreePhase::balanceHint()
{
    const QString hint = u"L3 has the most connected. Move a line to L2."_s;
    openHouse(false);
    QCOMPARE(message(), hint);
    QVERIFY(settledScreenshot(u"f17-hint"_s, u"en"_s));
    clickSwitch(u"l4"_s);
    QCOMPARE(message(), hint);
    clickSwitch(u"l8"_s);
    QCOMPARE(message(), hint);
    clickMenuAction("languageMenu", "languageAction_ru");
    QCOMPARE(message(), u"Больше всего подключено к L3. Перенесите линию на L2."_s);
    QVERIFY(settledScreenshot(u"f17-hint"_s, u"ru"_s));
    clickMenuAction("languageMenu", "languageAction_kk");
    QCOMPARE(message(), u"Ең көп жүктеме L3 фазасында. Бір желіні L2 фазасына ауыстырыңыз."_s);
    QVERIFY(settledScreenshot(u"f17-hint"_s, u"kk"_s));
    clickMenuAction("languageMenu", "languageAction_en");

    // A condition comes first, and the hint is back when it ends.
    chooseFault(u"l3"_s, "shortCircuitAction");
    QVERIFY2(message().startsWith(u"QF4 tripped: short circuit"_s), qPrintable(message()));
    QVERIFY(settledScreenshot(u"f17-hint"_s, u"tripped"_s));
    chooseFault(u"l3"_s, "removeFaultAction");
    clickSwitch(u"d8"_s);
    QCOMPARE(message(), hint);

    // With the kitchen line off the panel, L1 has the most and L3 the least: 18.9 and 10.1 A.
    QString kitchen;
    for (const Wire &w : window->project().wires()) {
        if (w.from == u"d10:2"_s)
            kitchen = w.id;
    }
    scene->select(kitchen);
    pressDelete();
    QVERIFY(!window->project().wire(kitchen));
    QCOMPARE(message(), u"L1 has the most connected. Move a line to L3."_s);
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(message(), hint);
    clickFileAction("newAction");
    QCOMPARE(message(), u"Ready"_s);
}

void TestThreePhase::noHintOnHalfBuiltPanel()
{
    clickFileAction("newThreePhaseAction");
    QCOMPARE(message(), u"Ready"_s);
    dropPreset(canvas, palette, u"breaker-1p-c16"_s, at(0, 0, 1));
    canvas->fitToPanel();
    canvas->scale(0.7, 0.7);
    const Project &project = window->project();
    dropLoad(canvas, palette, u"socket"_s, viewportPoint(canvas, { 60, 420 }));
    QCOMPARE(project.loads().size(), 1);
    const auto place = [&](int n) {
        return viewportPoint(canvas, project.plugPlaceRect(project.loads().first(), n).center());
    };
    dropLoad(canvas, palette, u"kettle"_s, place(1));
    QCOMPARE(project.loads().size(), 2);
    clickWireButton();
    wire(u"supply:L1"_s, u"d1:1"_s);
    wire(u"d1:2"_s, u"l1:L"_s);
    wire(u"supply:N"_s, u"l1:N"_s);
    wire(u"supply:PE"_s, u"l1:PE"_s);
    clickWireButton();
    QCOMPARE(message(), u"Ready"_s);
    clickSwitch(u"d1"_s);
    clickSwitch(u"l2"_s);
    QCOMPARE(message(), u"Ready"_s);
    QVERIFY(text("phaseCurrentL1").startsWith(u"L1 8."_s));
    QVERIFY(settledScreenshot(u"f17-hint"_s, u"half-built"_s));
    // 17.4 A on L1 is worth a word.
    dropLoad(canvas, palette, u"heater"_s, place(2));
    QCOMPARE(project.loads().size(), 3);
    QCOMPARE(message(), u"L1 has the most connected. Move a line to L2."_s);
}

// Scenario step 4.
void TestThreePhase::penBreakFromSupplyMenu()
{
    const QString cases = u"Metal cases carry (\\d+) V"_s;
    openHouse(false);
    QCOMPARE(openSupplyMenu(), QStringList());
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    QCOMPARE(openSupplyMenu(), QStringList{ u"PEN break"_s });
    QVERIFY(scene->isSupplySelected());
    auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(saveScreenshot(*menu, u"f17-pen"_s, u"menu-break"_s));
    QTest::keyClick(menu, Qt::Key_Escape);
    QVERIFY(!window->simulation().isPenBroken());

    choosePen(u"PEN break"_s);
    const Simulation &live = window->simulation();
    QVERIFY(live.isPenBroken());
    QVERIFY(live.isBurned(u"l6"_s));
    QVERIFY(!live.isBurned(u"l4"_s) && !live.isBurned(u"l8"_s) && !live.isBurned(u"l9"_s));
    QCOMPARE(live.tripCause(u"d5"_s), TripCause::None);
    QVERIFY(live.isOn(u"d5"_s));
    QVERIFY(roughly(
            numbersIn(text("supplyVoltageLabel"), u"L1 (\\d+) V  L2 (\\d+) V  L3 (\\d+) V"_s),
            { 266, 351, 133 }));
    QVERIFY(roughly(numbersIn(message(), cases), { 133 }));
    const QStringList broken = logLines();
    QCOMPARE(broken.size(), 3);
    QCOMPARE(broken[0], u"PEN broken"_s);
    QVERIFY(roughly(numbersIn(broken[1], u"TV burned out at (\\d+) V"_s), { 344 }));
    QCOMPARE(broken[2], message());
    QVERIFY(!scene->isWireMode());
    // It isn't an edit.
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(!window->isWindowModified());
    for (const auto &[action, tag, item] :
         { std::tuple{ "languageAction_ru", u"ru"_s, u"Восстановить PEN"_s },
           std::tuple{ "languageAction_kk", u"kk"_s, u"PEN-ді қалпына келтіру"_s },
           std::tuple{ "languageAction_en", u"en"_s, u"Restore PEN"_s } }) {
        clickMenuAction("languageMenu", action);
        checkToolBarsFit();
        QVERIFY(settledScreenshot(u"f17-pen"_s, u"broken-"_s + tag));
        QCOMPARE(openSupplyMenu(), QStringList{ item });
        QVERIFY(saveScreenshot(*menu, u"f17-pen"_s, u"menu-restore-"_s + tag));
        QTest::keyClick(menu, Qt::Key_Escape);
    }

    choosePen(u"Restore PEN"_s);
    QVERIFY(!live.isPenBroken());
    QCOMPARE(text("supplyVoltageLabel"), u"Supply 230 V"_s);
    QCOMPARE(message(), broken[1]); // the TV is still burned out
    QCOMPARE(logLines().mid(3),
             (QStringList{ u"PEN restored"_s, u"Metal cases are safe again"_s }));
    QVERIFY(settledScreenshot(u"f17-pen"_s, u"restored"_s));
    QCOMPARE(openSupplyMenu(), QStringList{ u"PEN break"_s });
    QTest::keyClick(menu, Qt::Key_Escape);
}

// Windows draws text a little wider than Linux; full hinting widens it here in much the same way.
void TestThreePhase::toolBarsFitWithWiderText()
{
    const QFont usual = QApplication::font();
    const auto restore = qScopeGuard([&usual] { QApplication::setFont(usual); });
    QFont wider = usual;
    wider.setHintingPreference(QFont::PreferFullHinting);
    QApplication::setFont(wider);

    openHouse(false);
    window->simulation().setPenBroken(true); // three voltages on the toolbar instead of one
    for (const char *language : { "languageAction_ru", "languageAction_kk", "languageAction_en" }) {
        clickMenuAction("languageMenu", language);
        checkToolBarsFit();
    }
}

// Everything else a right click on the supply did, it still does.
void TestThreePhase::supplyMenuOnlyWithDetails()
{
    const auto menuItems = [this] {
        const auto *menu = named<QMenu>("deviceContextMenu");
        return menu && menu->isVisible() ? menu->actions() : QList<QAction *>();
    };
    // Single-phase: no menu, details on or off, and the supply isn't selected by it.
    QCOMPARE(openSupplyMenu(), QStringList());
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    QCOMPARE(openSupplyMenu(), QStringList());
    QVERIFY(!scene->isSupplySelected());

    clickFileAction("newThreePhaseAction");
    dropPreset(canvas, palette, u"breaker-3p-c25"_s, at(0, 0, 3));
    // With a wire in progress, the right click cancels it and opens nothing.
    clickWireButton();
    clickTerminal(u"supply:L2"_s);
    QCOMPARE(scene->wireStart(), u"supply:L2"_s);
    QCOMPARE(openSupplyMenu(), QStringList());
    QCOMPARE(scene->wireStart(), QString());
    QVERIFY(scene->isWireMode());
    wire(u"supply:L1"_s, u"d1:1"_s);
    clickWireButton();
    // A wire over the picture still has its own menu.
    const QPointF onWire = scene->terminalPos(u"supply:L1"_s);
    QVERIFY(supplyRect().contains(onWire));
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {}, viewportPoint(canvas, onWire));
    QCOMPARE(menuItems(), QList<QAction *>{ named<QAction>("deleteAction") });
    QVERIFY(!scene->selectedWireId().isEmpty());
    QTest::keyClick(named<QMenu>("deviceContextMenu"), Qt::Key_Escape);

    QCOMPARE(openSupplyMenu(), QStringList{ u"PEN break"_s });
    QVERIFY(scene->isSupplySelected());
    QTest::keyClick(named<QMenu>("deviceContextMenu"), Qt::Key_Escape);
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    QCOMPARE(openSupplyMenu(), QStringList());
}

// The PEN can still be restored after the engineering details are turned off.
void TestThreePhase::penRestoredWithoutDetails()
{
    openHouse(false);
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    choosePen(u"PEN break"_s);
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    QVERIFY(window->simulation().isPenBroken());
    QCOMPARE(openSupplyMenu(), QStringList{ u"Restore PEN"_s });
    QVERIFY(!scene->isSupplySelected());
    auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(saveScreenshot(*menu, u"f17-pen"_s, u"menu-without-details"_s));
    QTest::keyClick(menu, Qt::Key_Escape);

    choosePen(u"Restore PEN"_s);
    QVERIFY(!window->simulation().isPenBroken());
    QVERIFY(settledScreenshot(u"f17-pen"_s, u"restored-without-details"_s));
    QCOMPARE(openSupplyMenu(), QStringList());
}

// The menu doesn't reset the breaker at the meter, and a left click still does.
void TestThreePhase::supplyMenuWhileTripped()
{
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    clickFileAction("newThreePhaseAction");
    const Simulation &live = window->simulation();
    clickWireButton();
    wire(u"supply:L1"_s, u"supply:L2"_s);
    clickWireButton();
    QCOMPARE(live.tripCause(SupplyBreakerId), TripCause::ShortCircuit);
    QCOMPARE(openSupplyMenu(), QStringList{ u"PEN break"_s });
    QCOMPARE(live.tripCause(SupplyBreakerId), TripCause::ShortCircuit);
    QVERIFY(settledScreenshot(u"f17-pen"_s, u"tripped-menu"_s));
    QTest::keyClick(named<QMenu>("deviceContextMenu"), Qt::Key_Escape);
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(window->project().wires().isEmpty());
    QCOMPARE(live.tripCause(SupplyBreakerId), TripCause::ShortCircuit);
    clickSupply({ 45, 5 });
    QCOMPARE(live.tripCause(SupplyBreakerId), TripCause::None);
}

void TestThreePhase::upstreamBreakerCaption()
{
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    const auto caption = [this] {
        const auto *form = named<QWidget>("supplyBox")->findChild<QFormLayout *>();
        return qobject_cast<QLabel *>(
                       form->labelForField(named<QComboBox>("upstreamCurveCombo")->parentWidget()))
                ->text();
    };
    for (const auto &[action, tag, single, three] :
         { std::tuple{ "languageAction_ru", u"ru"_s, u"Автомат в этажном щите"_s,
                       u"Автомат у счётчика"_s },
           std::tuple{ "languageAction_kk", u"kk"_s, u"Қабат қалқанындағы автомат"_s,
                       u"Есептегіш жанындағы автомат"_s },
           std::tuple{ "languageAction_en", u"en"_s, u"Upstream breaker"_s,
                       u"Breaker at the meter"_s } }) {
        clickMenuAction("languageMenu", action);
        clickFileAction("newAction");
        clickSupply({ 45, 5 });
        QCOMPARE(caption(), single);
        clickFileAction("newThreePhaseAction");
        clickSupply({ 45, 5 });
        QCOMPARE(caption(), three);
        QVERIFY(settledScreenshot(u"f17-upstream"_s, tag));
    }
    // It follows the language while the supply is selected.
    clickMenuAction("languageMenu", "languageAction_ru");
    QCOMPARE(caption(), u"Автомат у счётчика"_s);
}

// The live cases, a surge and a trip of the breaker at the meter are all the supply's.
void TestThreePhase::supplyConditionsEndOnTheirOwn()
{
    const QString cases = u"Metal cases carry (\\d+) V"_s;
    // what the status bar goes back to when the hint on it is over
    const auto idle = [this] {
        window->statusBar()->clearMessage();
        return message();
    };
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    openHouse(false);
    Simulation &live = window->simulation();
    choosePen(u"PEN break"_s);
    QVERIFY(roughly(numbersIn(message(), cases), { 133 }));
    clickToolButton("simulationToolBar", "surgeAction");
    QVERIFY(logLines().contains(u"Voltage surge: 350 V"_s));
    QVERIFY(roughly(numbersIn(message(), cases), { 133.0 * 350 / 230 })); // the newest
    QCOMPARE(colour("supplyVoltageLabel"), QColor(Qt::red));
    live.step(SurgeDuration);
    QVERIFY(logLines().contains(u"Voltage back to normal: 230 V"_s));
    QVERIFY(roughly(numbersIn(message(), cases), { 133 }));

    clickToolButton("simulationToolBar", "surgeAction");
    choosePen(u"Restore PEN"_s);
    QCOMPARE(message(), u"Voltage surge: 350 V"_s);
    QCOMPARE(text("supplyVoltageLabel"), u"Supply 350 V"_s);
    live.step(SurgeDuration);
    QVERIFY2(idle().startsWith(u"TV burned out"_s), qPrintable(message()));

    // A short circuit upstream of QF1 trips the breaker at the meter, and the cases are dead.
    choosePen(u"PEN break"_s);
    clickWireButton();
    wire(u"supply:L1"_s, u"supply:L2"_s);
    clickWireButton();
    QCOMPARE(live.tripCause(SupplyBreakerId), TripCause::ShortCircuit);
    QVERIFY2(QRegularExpression(u"^Breaker at the meter tripped: short circuit, .+ A on C32$"_s)
                     .match(idle())
                     .hasMatch(),
             qPrintable(message()));
    QCOMPARE(text("supplyVoltageLabel"), u"L1 0 V  L2 0 V  L3 0 V"_s);
    QCOMPARE(logLines().last(), u"Metal cases are safe again"_s);
    QVERIFY(settledScreenshot(u"f17-pen"_s, u"tripped"_s));
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    clickSupply({ 45, 5 }); // resets it
    QCOMPARE(live.tripCause(SupplyBreakerId), TripCause::None);
    QVERIFY(logLines().contains(u"Breaker at the meter reset"_s));
    QVERIFY(roughly(numbersIn(idle(), cases), { 133 }));
    choosePen(u"Restore PEN"_s);
    QVERIFY2(idle().startsWith(u"TV burned out"_s), qPrintable(message()));
}

// Scenario step 5.
void TestThreePhase::penBreakWithRelays()
{
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    openHouse(true);
    Simulation &live = window->simulation();
    live.step(5); // the power-up delay
    for (const QString &relay : { u"d2"_s, u"d3"_s, u"d4"_s })
        QCOMPARE(live.relayState(relay), RelayState::Closed);
    choosePen(u"PEN break"_s);
    for (const PlacedLoad &load : window->project().loads())
        QVERIFY2(!live.isBurned(load.id), qPrintable(load.id));
    QVERIFY(settledScreenshot(u"f17-pen"_s, u"relays"_s));
    // With the PEN still broken, a relay comes back and cuts off again, a line each.
    const qsizetype lines = logLines().size();
    for (int cycle = 0; cycle < 20; ++cycle)
        live.step(5);
    QVERIFY(logLines().size() >= lines + 30);
    for (const PlacedLoad &load : window->project().loads())
        QVERIFY2(!live.isBurned(load.id), qPrintable(load.id));
    QVERIFY(settledScreenshot(u"f17-pen"_s, u"relays-cycling"_s));
}

void TestThreePhase::newClearsPenBreak()
{
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    for (const char *action : { "newThreePhaseAction", "newAction" }) {
        openHouse(false);
        QVERIFY(!window->simulation().isPenBroken());
        QCOMPARE(text("supplyVoltageLabel"), u"Supply 230 V"_s);
        QCOMPARE(message(), u"L3 has the most connected. Move a line to L2."_s);
        choosePen(u"PEN break"_s);
        QVERIFY(message().startsWith(u"Metal cases carry"_s));
        clickFileAction(action);
        QVERIFY(!window->simulation().isPenBroken());
        QCOMPARE(text("supplyVoltageLabel"), u"Supply 230 V"_s);
        QCOMPARE(message(), u"Ready"_s);
        QVERIFY(logLines().isEmpty());
    }
    openHouse(false);
    choosePen(u"PEN break"_s);
    const QString path = window->filePath();
    open(path);
    QVERIFY(!window->simulation().isPenBroken());
    QVERIFY(!window->simulation().isBurned(u"l6"_s));
    QCOMPARE(message(), u"L3 has the most connected. Move a line to L2."_s);
}

// Its name moves to the tooltip where the toolbar has no room for it.
void TestThreePhase::surgeButtonWithoutText()
{
    const QString tip
            = u"Raises the supply to 350 V for 10 s, as when the neutral breaks in the building."_s;
    const auto *button = qobject_cast<QToolButton *>(
            named<QToolBar>("simulationToolBar")->widgetForAction(named<QAction>("surgeAction")));
    QVERIFY(button);
    QCOMPARE(button->toolButtonStyle(), Qt::ToolButtonTextBesideIcon);
    QCOMPARE(button->text(), u"Voltage surge"_s);
    QCOMPARE(button->toolTip(), tip);

    clickFileAction("newThreePhaseAction");
    QCOMPARE(button->toolButtonStyle(), Qt::ToolButtonIconOnly);
    QCOMPARE(button->toolTip(), u"Voltage surge\n"_s + tip);
    clickMenuAction("languageMenu", "languageAction_ru");
    QVERIFY2(button->toolTip().startsWith(u"Скачок напряжения\nПоднимает"_s),
             qPrintable(button->toolTip()));

    clickFileAction("newAction");
    QCOMPARE(button->toolButtonStyle(), Qt::ToolButtonTextBesideIcon);
    QVERIFY2(button->toolTip().startsWith(u"Поднимает"_s), qPrintable(button->toolTip()));
    clickMenuAction("languageMenu", "languageAction_en");
    QCOMPARE(button->toolTip(), tip);
}

QTEST_MAIN(TestThreePhase)
#include "tst_threephase.moc"
