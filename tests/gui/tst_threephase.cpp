// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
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
#include <QDeadlineTimer>
#include <QDir>
#include <QFileDialog>
#include <QGraphicsLineItem>
#include <QImage>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPen>
#include <QSettings>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>

#include <algorithm>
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
} // namespace

// The three-phase project in the editor (F17 spec, scenario steps 1 and 2).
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
    void tutorialLocksNewThreePhase();
    void printsTheHousePanel();

private:
    void clickMenuAction(const char *menu, const char *action);
    void clickFileAction(const char *action) { clickMenuAction("fileMenu", action); }
    // File → Open with path typed into its dialog.
    void open(const QString &path);
    // The project saved to a new file of that name.
    [[nodiscard]] QString saved(const Project &project, const QString &name) const;
    [[nodiscard]] QString v1File() const;
    // The supply in the model, its picture and letters, and the palette's group all agree.
    void checkSupply(bool threePhase);
    void clickSupply(QPointF inPicture);
    void clickWireButton();
    void clickTerminal(const QString &terminalId);
    // A wire by the wire tool, a click on each terminal; its stored conductor.
    Conductor wire(const QString &from, const QString &to);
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

QString TestThreePhase::saved(const Project &project, const QString &name) const
{
    const QString path = folder->filePath(name);
    QString error;
    if (!saveProject(path, project, {}, error))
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

QPoint TestThreePhase::at(int row, int module, int modules) const
{
    return viewportPoint(canvas, scene->slotRect(row, module, modules).center());
}

// The L2 lead, half way between the cable and its terminal: a light edge, the black core and the
// other light edge, with none of them under the L1 lead above it.
void TestThreePhase::supplyPictureShowsTheBlackLead()
{
    const QString path = picturePath(u"supply-3p.svg"_s);
    for (const auto &[palette, theme] : { std::pair{ Theme::darkPalette(), u"dark"_s },
                                          std::pair{ Theme::lightPalette(), u"light"_s } }) {
        for (const int height : { 32, 460 }) {
            const QPixmap picture = svgPixmap(path, height);
            QPixmap shown(picture.size() + QSize(16, 16));
            shown.fill(palette.color(QPalette::Window));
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
            Theme::apply(Theme::Mode::Light);
            QCoreApplication::processEvents();
            QVERIFY(saveScreenshot(*window, u"f17-building"_s, u"preview-light"_s));
            Theme::apply(Theme::Mode::Dark);
            QCoreApplication::processEvents();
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

QTEST_MAIN(TestThreePhase)
#include "tst_threephase.moc"
