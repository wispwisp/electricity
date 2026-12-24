// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/panelprint.h"
#include "app/sceneitems.h"
#include "app/sectiontext.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QComboBox>
#include <QDeadlineTimer>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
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

// QTest::keyClicks handles ASCII; other characters go as key events carrying their text.
void typeText(QWidget *widget, const QString &text)
{
    for (const QChar c : text) {
        if (c.unicode() < 0x80)
            QTest::keyClicks(widget, QString(c));
        else
            QTest::sendKeyEvent(QTest::Click, widget, Qt::Key_unknown, QString(c), Qt::NoModifier);
    }
}

// The file name field once the dialog is the active window and the field has the focus, as for a
// user; nullptr if that doesn't happen.
QLineEdit *fileNameField(QFileDialog &dialog)
{
    if (!QTest::qWaitForWindowActive(&dialog))
        return nullptr;
    auto *edit = dialog.findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
    // the focus can come a moment after the window is active
    return edit && QTest::qWaitFor([edit] { return edit->hasFocus(); }) ? edit : nullptr;
}

// Types path into the file dialog's file name field and presses Return.
void typeInFileDialog(QFileDialog &dialog, const QString &path)
{
    QLineEdit *edit = fileNameField(dialog);
    QVERIFY(edit);
    typeText(edit, path);
    QTest::keyClick(edit, Qt::Key_Return);
}

// Types path into the print dialog's file field, as a user, then clicks its accept or cancel
// button.
void printTo(QPrintDialog &dialog, const QString &path, QDialogButtonBox::ButtonRole role)
{
    auto *edit = dialog.findChild<QLineEdit *>(u"filename"_s);
    QVERIFY(edit);
    edit->clear();
    typeText(edit, path);
    auto *box = dialog.findChild<QDialogButtonBox *>();
    QVERIFY(box);
    for (QAbstractButton *button : box->buttons())
        if (box->buttonRole(button) == role) {
            QTest::mouseClick(button, Qt::LeftButton);
            return;
        }
    QFAIL("the print dialog has no such button");
}

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QImage renderRegion(QGraphicsScene &scene, const QRectF &source, qreal scale)
{
    QImage image((source.size() * scale).toSize(), QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    scene.render(&painter, image.rect(), source);
    return image;
}

int darkPixels(const QImage &image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            count += qGray(image.pixel(x, y)) < 128;
    return count;
}

QImage renderPicture(QSvgRenderer &renderer)
{
    const QSizeF size = renderer.viewBoxF().size();
    QImage image(size.toSize(), QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    renderer.render(&painter, QRectF(QPointF(0, 0), size));
    return image;
}
} // namespace

class TestPrintout : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void sectionLabelTexts();
    void printedEnclosureHasLightInside();
    void printedDesignationIsBlack();
    void printedLoadIsForPaper();
    void printedLabelIsDarkOnWhite();
    void printSceneShowsDesignNotState();
    void printSceneRelayDisplayIsDark();
    void printSceneLabelsAluminium();
    void printSceneTextIsDark();
    void printSceneEnclosureIsLight();
    void printoutDrawsBusbar();
    void backWiresGoBehind();
    void layoutFitsPictureAboveTitleBlock();
    void orientationByShape();
    void titleBlockTexts();
    void pngIsA4At200Dpi();
    void pdfIsA4();
    void printPaintsThePage();
    void writeFailureReturnsError();
    void largeEnclosureFitsOnePage();
    void emptyProjectExports();
    void cleanup();
    void fileMenuHasExportAndPrint();
    void exportPdfByDialog();
    void exportPngByFilter();
    void typedPngSuffixWritesPng();
    void exportSuggestsProjectName();
    void exportLeavesCanvasAlone();
    void failedExportShowsMessage();
    void printByDialog();
    void printCancelledWritesNothing();
    void exportAndPrintWorkDuringTutorial();
    void commandsTranslate();
    void scenarioTutorialPanel();

private:
    // The File menu commands through their dialogs, as a user.
    void exportByDialog(const QString &path);
    void printByDialogTo(const QString &path);
    void relayPanelInWindow();
    // Triggers a File menu item by clicking it.
    void clickFileItem(const char *name);
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }
    std::unique_ptr<MainWindow> window;
    static std::unique_ptr<Project> panel()
    {
        auto project = std::make_unique<Project>(embeddedCatalog());
        addRelayTutorialPanel(*project);
        addTutorialLoads(*project);
        return project;
    }
    // layoutPage in millimetres for the page orientation() chose.
    static PageLayout mmLayout(const PanelPrint &print)
    {
        const bool portrait = print.orientation() == QPageLayout::Portrait;
        const QSizeF printable = portrait ? QSizeF(180, 267) : QSizeF(267, 180);
        return layoutPage(printable, print.pictureRect().size(), print.titleBlockSize(), 5);
    }
    static QSize pngSize(const PanelPrint &print)
    {
        return print.orientation() == QPageLayout::Portrait ? QSize(1654, 2339) : QSize(2339, 1654);
    }
    QTemporaryDir folder;
    QTemporaryDir qtSettings;
};

void TestPrintout::initTestCase()
{
    useTemporarySettings();
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, qtSettings.path());
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestPrintout::sectionLabelTexts()
{
    QCOMPARE(sectionLabel(2.5, Material::Copper), u"2.5"_s);
    QCOMPARE(sectionLabel(10, Material::Copper), u"10"_s);
    QCOMPARE(sectionLabel(2.5, Material::Aluminium), u"2.5 Al"_s);
    installLanguage(Language::Russian);
    QCOMPARE(sectionLabel(1.5, Material::Copper), u"1,5"_s);
    QCOMPARE(sectionLabel(2.5, Material::Aluminium), u"2,5 Al"_s);
    installLanguage(Language::Kazakh);
    QCOMPARE(sectionLabel(1.5, Material::Copper), u"1,5"_s);
    installLanguage(Language::English);
}

void TestPrintout::printedEnclosureHasLightInside()
{
    for (const QString &name :
         QStringList{ u"enclosure-12.svg"_s, u"enclosure-24.svg"_s, u"enclosure-36.svg"_s }) {
        const QString path = picturePath(name);
        const QImage printed = renderPicture(printedRenderer(path));
        const QImage screen = renderPicture(svgRenderer(path));
        QVERIFY2(qGray(printed.pixel(20, 20)) >= 230, qPrintable(name));
        QVERIFY2(qGray(screen.pixel(20, 20)) <= 80, qPrintable(name));
    }
}

void TestPrintout::printedDesignationIsBlack()
{
    QGraphicsScene scene;
    DeviceItem item(embeddedCatalog(), u"d1"_s);
    item.setDevice(deviceFromPreset(preset(u"breaker-1p-c16"_s), 0, 0), u"QF1"_s);
    scene.addItem(&item);
    const QRectF region = item.designationItem()->sceneBoundingRect();
    QCOMPARE(darkPixels(renderRegion(scene, region, 8)), 0);
    item.setPrinted(true);
    QVERIFY(darkPixels(renderRegion(scene, region, 8)) >= 10);
    scene.removeItem(&item); // the designation stays a top-level item of its own
    scene.removeItem(item.designationItem());
}

void TestPrintout::printedLoadIsForPaper()
{
    const Catalog &catalog = embeddedCatalog();
    QGraphicsScene scene;
    LoadItem lamp(catalog, u"l1"_s);
    PlacedLoad lampLoad;
    lampLoad.type = u"ceiling-lamp"_s;
    lampLoad.power = 10;
    lamp.setLoad(lampLoad, u"Lamp 1"_s, {}, {});
    lamp.setOn(true);
    scene.addItem(&lamp);

    const QRectF caption = lamp.mapRectToScene(lamp.captionRect());
    const QRectF button = lamp.mapRectToScene(lamp.buttonRect());
    QVERIFY(!caption.isEmpty());
    QVERIFY(!button.isEmpty());
    const QImage captionScreen = renderRegion(scene, caption, 8);
    const QImage buttonScreen = renderRegion(scene, button, 8);
    QVERIFY(darkPixels(captionScreen) < 10);
    lamp.setPrinted(true);
    QVERIFY(darkPixels(renderRegion(scene, caption, 8)) >= 10);
    QVERIFY(renderRegion(scene, button, 8) != buttonScreen);
    scene.removeItem(&lamp);

    LoadItem socket(catalog, u"l2"_s);
    PlacedLoad socketLoad;
    socketLoad.type = u"socket"_s;
    const QRectF place(0, 30, 36, 36);
    socket.setLoad(socketLoad, {}, { place }, {});
    scene.addItem(&socket);
    const QImage placeScreen = renderRegion(scene, socket.mapRectToScene(place), 4);
    socket.setPrinted(true);
    QVERIFY(renderRegion(scene, socket.mapRectToScene(place), 4) != placeScreen);
    scene.removeItem(&socket);
}

void TestPrintout::printedLabelIsDarkOnWhite()
{
    const auto meanGray = [](const QImage &image) {
        qint64 sum = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                sum += qGray(image.pixel(x, y));
        return double(sum) / (image.width() * image.height());
    };
    QGraphicsScene scene;
    scene.setBackgroundBrush(QColor(128, 128, 128));
    CurrentLabelItem label;
    label.setText(u"2.5"_s);
    scene.addItem(&label);
    const QRectF region = label.sceneBoundingRect();
    QVERIFY(meanGray(renderRegion(scene, region, 10)) <= 110);
    label.setPrinted(true);
    const QImage printed = renderRegion(scene, region, 10);
    QVERIFY(meanGray(printed) >= 180);
    int text = 0;
    for (int y = 0; y < printed.height(); ++y)
        for (int x = 0; x < printed.width(); ++x)
            text += qGray(printed.pixel(x, y)) <= 60;
    QVERIFY(text >= 10);
    scene.removeItem(&label);
}

void TestPrintout::printSceneShowsDesignNotState()
{
    Project project(embeddedCatalog());
    addRelayTutorialPanel(project);
    addTutorialLoads(project);
    QUndoStack undo;
    QUndoStack undo2;
    EditorScene live(project, undo);
    for (const PlacedDevice &device : project.devices())
        live.simulation().setOn(device.id, true);
    for (const PlacedLoad &load : project.loads())
        live.simulation().setOn(load.id, true);
    live.simulation().step(6);
    QString liveWireId;
    for (const Wire &wire : project.wires()) {
        const auto *item = dynamic_cast<WireItem *>(sceneItem(&live, wire.id));
        if (item && item->currentText().endsWith(u" A"_s))
            liveWireId = wire.id;
    }
    QVERIFY(!liveWireId.isEmpty());

    EditorScene print(project, undo2, nullptr, SceneLook::Print);
    for (const PlacedDevice &device : project.devices()) {
        const auto *item = dynamic_cast<DeviceItem *>(sceneItem(&print, device.id));
        QVERIFY(item);
        QVERIFY(!item->isOn());
        QVERIFY(item->currentText().isEmpty());
        QVERIFY(item->displayText().isEmpty());
    }
    for (const PlacedLoad &load : project.loads()) {
        const auto *item = dynamic_cast<LoadItem *>(sceneItem(&print, load.id));
        QVERIFY(item);
        QVERIFY(!item->isRunning());
        QVERIFY(!item->isBurned());
    }
    QList<QRectF> labels;
    for (const Wire &wire : project.wires()) {
        const auto *item = dynamic_cast<WireItem *>(sceneItem(&print, wire.id));
        QVERIFY(item);
        QCOMPARE(item->currentText(), sectionLabel(wire.section, wire.material));
        if (item->currentLabel()->isVisible())
            labels << item->currentLabel()->sceneBoundingRect();
    }
    QVERIFY(!labels.isEmpty());
    for (qsizetype i = 0; i < labels.size(); ++i)
        for (qsizetype j = i + 1; j < labels.size(); ++j)
            QVERIFY2(!labels[i].intersects(labels[j]), qPrintable(QString::number(i)));
    QVERIFY(print.selectedItems().isEmpty());

    const auto *liveWire = dynamic_cast<WireItem *>(sceneItem(&live, liveWireId));
    QVERIFY(liveWire->currentText().endsWith(u" A"_s));
    for (const PlacedDevice &device : project.devices()) {
        if (device.id == u"d6"_s) // the voltage relay has no handle, so it is never "on"
            continue;
        QVERIFY2(dynamic_cast<DeviceItem *>(sceneItem(&live, device.id))->isOn(),
                 qPrintable(device.id));
    }

    // A trip and a burned appliance are state too: the panel without the relay, where a surge
    // reaches the electronics, and a short circuit on a socket.
    Project faulty(embeddedCatalog());
    addTutorialDevices(faulty);
    addTutorialWires(faulty);
    addTutorialLoads(faulty);
    QUndoStack undo3;
    QUndoStack undo4;
    EditorScene faultyLive(faulty, undo3);
    for (const PlacedDevice &device : faulty.devices())
        faultyLive.simulation().setOn(device.id, true);
    for (const PlacedLoad &load : faulty.loads())
        faultyLive.simulation().setOn(load.id, true);
    faultyLive.simulation().step(6);
    faultyLive.simulation().setFault(u"l3"_s, Fault::ShortCircuit);
    faultyLive.simulation().step(1);
    faultyLive.simulation().startSurge();
    faultyLive.simulation().step(1);
    bool anyTripped = false;
    for (const PlacedDevice &device : faulty.devices())
        anyTripped |= dynamic_cast<DeviceItem *>(sceneItem(&faultyLive, device.id))->isTripped();
    QVERIFY(anyTripped);
    bool anyBurned = false;
    for (const PlacedLoad &load : faulty.loads())
        anyBurned |= dynamic_cast<LoadItem *>(sceneItem(&faultyLive, load.id))->isBurned();
    QVERIFY(anyBurned);

    EditorScene faultyPrint(faulty, undo4, nullptr, SceneLook::Print);
    for (const PlacedDevice &device : faulty.devices())
        QVERIFY(!dynamic_cast<DeviceItem *>(sceneItem(&faultyPrint, device.id))->isTripped());
    for (const PlacedLoad &load : faulty.loads())
        QVERIFY(!dynamic_cast<LoadItem *>(sceneItem(&faultyPrint, load.id))->isBurned());
}

void TestPrintout::printSceneRelayDisplayIsDark()
{
    Project project(embeddedCatalog());
    QVERIFY(!project.addDevice(deviceFromPreset(preset("voltage-relay-63"), 0, 2)).isEmpty());
    for (const auto &[from, to] :
         { std::pair{ u"supply:L"_s, u"d1:1"_s }, std::pair{ u"supply:N"_s, u"d1:N1"_s } })
        QVERIFY(!project.addWire(Wire{ {}, from, to, 10, project.conductorFor(from, to) })
                         .isEmpty());
    QUndoStack undo;
    QUndoStack undo2;
    EditorScene live(project, undo);
    live.simulation().step(6);
    const auto *liveItem = dynamic_cast<DeviceItem *>(sceneItem(&live, u"d1"_s));
    QVERIFY(liveItem);
    QVERIFY(!liveItem->displayText().isEmpty());

    EditorScene print(project, undo2, nullptr, SceneLook::Print);
    const auto *item = dynamic_cast<DeviceItem *>(sceneItem(&print, u"d1"_s));
    QVERIFY(item);
    QVERIFY(item->displayText().isEmpty());
    QCOMPARE(item->displayLook(), DeviceItem::DisplayLook::Dark);
}

void TestPrintout::printSceneLabelsAluminium()
{
    Project project(embeddedCatalog());
    addRelayTutorialPanel(project);
    addTutorialLoads(project);
    for (Wire wire : project.wires())
        if (wire.from == u"l3:L"_s && wire.to == u"l4:L"_s) {
            wire.material = Material::Aluminium;
            QVERIFY(project.updateWire(wire));
            QUndoStack undo;
            EditorScene print(project, undo, nullptr, SceneLook::Print);
            QCOMPARE(dynamic_cast<WireItem *>(sceneItem(&print, wire.id))->currentText(),
                     u"2.5 Al"_s);
            return;
        }
    QFAIL("no wire l3:L to l4:L");
}

void TestPrintout::printSceneTextIsDark()
{
    Project project(embeddedCatalog());
    QVERIFY(!project.addDevice(deviceFromPreset(preset(u"breaker-1p-c16"_s), 0, 0)).isEmpty());
    QUndoStack undo;
    QUndoStack undo2;
    EditorScene screen(project, undo);
    EditorScene print(project, undo2, nullptr, SceneLook::Print);
    const auto designationRegion = [&project](EditorScene &scene) {
        const auto *item
                = dynamic_cast<DeviceItem *>(sceneItem(&scene, project.devices().first().id));
        return item->designationItem()->sceneBoundingRect();
    };
    const auto darkFraction = [](const QImage &image) {
        return double(darkPixels(image)) / (image.width() * image.height());
    };
    const double printed = darkFraction(renderRegion(print, designationRegion(print), 8));
    QVERIFY(printed > 0.02);
    QVERIFY(printed < 0.5);
    QVERIFY(darkFraction(renderRegion(screen, designationRegion(screen), 8)) > 0.5);
    const QRectF letter = sceneItem(&print, u"supplyLetter"_s)->sceneBoundingRect();
    QVERIFY(darkPixels(renderRegion(print, letter, 8)) >= 5);
}

void TestPrintout::printSceneEnclosureIsLight()
{
    Project project(embeddedCatalog());
    QUndoStack undo;
    EditorScene print(project, undo, nullptr, SceneLook::Print);
    const QImage image = renderRegion(print, QRectF(18, 18, 4, 4), 4);
    qint64 sum = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            sum += qGray(image.pixel(x, y));
    QVERIFY(double(sum) / (image.width() * image.height()) >= 230);
}

// The tutorial panel with comb busbars instead of its jumpers, drawn as on screen (ADR 0037).
void TestPrintout::printoutDrawsBusbar()
{
    Project project(embeddedCatalog());
    addTutorialDevices(project);
    addTutorialWires(project);
    addTutorialLoads(project);
    for (const Wire &wire : QList<Wire>(project.wires()))
        if ((wire.from == u"d3:1"_s && wire.to == u"d4:1"_s)
            || (wire.from == u"d4:1"_s && wire.to == u"d5:1"_s))
            QVERIFY(project.removeWire(wire.id));
    QCOMPARE(project.wires().size(), 25);
    QVERIFY(!project.addBusbar(Busbar{ {}, u"comb-1p"_s, 0, 4, 3 }).isEmpty());
    QVERIFY(!project.addBusbar(Busbar{ {}, u"comb-1p"_s, 0, 8, 2 }).isEmpty());

    QUndoStack undo;
    EditorScene print(project, undo, nullptr, SceneLook::Print);
    for (const Busbar &busbar : project.busbars()) {
        const auto *item = dynamic_cast<BusbarItem *>(sceneItem(&print, busbar.id));
        QVERIFY2(item, qPrintable(busbar.id));
        QCOMPARE(item->pos(), print.slotRect(busbar.row, busbar.module, busbar.modules).topLeft());
        // brass on paper: red well above blue
        const QImage image = renderRegion(print, item->sceneBoundingRect(), 8);
        int brass = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                brass += qRed(image.pixel(x, y)) - qBlue(image.pixel(x, y)) > 80;
        QVERIFY2(brass > image.width() * image.height() / 4, qPrintable(busbar.id));
    }

    PanelPrint page(project, u"Flat 12"_s, QDate(2026, 12, 1));
    const QString path = folder.filePath(u"busbar.png"_s);
    QCOMPARE(page.writePng(path), QString());
    const QImage image(path);
    QVERIFY(!image.isNull());
    QVERIFY(saveScreenshot(QPixmap::fromImage(image), "f16-printout", "busbar"));
}

// A wire on the back passes behind a breaker and the rail on paper too, with its end on its own
// terminal.
void TestPrintout::backWiresGoBehind()
{
    Project project(embeddedCatalog());
    addTutorialDevices(project);
    addTutorialWires(project);
    addTutorialLoads(project);
    const auto lampWire = std::ranges::find_if(project.wires(), [](const Wire &wire) {
        return wire.from == u"d3:2" && wire.to == u"l1:L";
    });
    QVERIFY(lampWire != project.wires().end());
    Wire wire = *lampWire;
    wire.points = QList<QPointF>{ { 113, 144 }, { 194, 144 },   { 194, 99 },
                                  { -13, 99 },  { -13, 256.5 }, { 9, 256.5 } };
    QVERIFY(project.updateWire(wire));

    QUndoStack undo;
    const QRectF face(33, 62, 34, 62); // QF1 between its terminals
    const auto brownAt = [&](QPointF place) {
        EditorScene print(project, undo, nullptr, SceneLook::Print);
        const QImage image = renderRegion(print, QRectF(place, QSizeF(1, 1)), 8);
        return image.pixelColor(4, 4) == Theme::conductorColor(Conductor::L);
    };
    const auto faceOf = [&] {
        EditorScene print(project, undo, nullptr, SceneLook::Print);
        return renderRegion(print, face, 8);
    };
    QVERIFY(brownAt({ 50, 98.5 })); // on the front it runs across QF1 and the rail
    QVERIFY(brownAt({ 180, 98.5 }));
    const QImage crossed = faceOf();

    wire.back = true;
    QVERIFY(project.updateWire(wire));
    QVERIFY(!brownAt({ 50, 98.5 }));
    QVERIFY(!brownAt({ 180, 98.5 })); // the rail, where no device stands
    QVERIFY(brownAt({ -9, 98.5 }));   // outside the enclosure
    QVERIFY(brownAt({ 112.5, 134 })); // its end on QF2
    const QImage behind = faceOf();
    QVERIFY(project.removeWire(wire.id));
    QVERIFY(crossed != behind);
    QCOMPARE(behind, faceOf());

    QVERIFY(!project.addWire(wire).isEmpty());
    PanelPrint page(project, u"Flat 12"_s, QDate(2026, 12, 24));
    const QString path = folder.filePath(u"back.png"_s);
    QCOMPARE(page.writePng(path), QString());
    QVERIFY(saveScreenshot(QPixmap::fromImage(QImage(path)), "f21-printout", "back-wire"));
}

void TestPrintout::layoutFitsPictureAboveTitleBlock()
{
    const auto near = [](const QRectF &a, const QRectF &b) {
        return qAbs(a.x() - b.x()) < 0.01 && qAbs(a.y() - b.y()) < 0.01
                && qAbs(a.width() - b.width()) < 0.01 && qAbs(a.height() - b.height()) < 0.01;
    };
    const PageLayout tall = layoutPage({ 180, 267 }, { 300, 420 }, { 80, 22 }, 5);
    QVERIFY(near(tall.picture, QRectF(4.2857, 0, 171.4286, 240)));
    QCOMPARE(tall.titleBlock, QRectF(100, 245, 80, 22));
    const PageLayout wide = layoutPage({ 180, 267 }, { 600, 300 }, { 80, 22 }, 5);
    QVERIFY(near(wide.picture, QRectF(0, 0, 180, 90)));
}

void TestPrintout::orientationByShape()
{
    QCOMPARE(bestOrientation({ 300, 420 }, { 80, 22 }), QPageLayout::Portrait);
    QCOMPARE(bestOrientation({ 600, 300 }, { 80, 22 }), QPageLayout::Landscape);
}

void TestPrintout::titleBlockTexts()
{
    const auto project = panel();
    const QDate date(2026, 11, 28);
    const QString shortDate = QLocale(u"en"_s).toString(date, QLocale::ShortFormat);
    QStringList expected{ u"Flat 12"_s, shortDate, u"Wire sections in mm²"_s };
    QCOMPARE(titleBlockLines(*project, u"Flat 12"_s, date), expected);
    {
        PanelPrint print(*project, u"Flat 12"_s, date);
        QCOMPARE(print.titleBlockSize(), QSizeF(80, 22));
    }
    Wire wire = project->wires().first();
    wire.material = Material::Aluminium;
    QVERIFY(project->updateWire(wire));
    expected << u"Al: aluminium"_s;
    QCOMPARE(titleBlockLines(*project, u"Flat 12"_s, date), expected);
    PanelPrint print(*project, u"Flat 12"_s, date);
    QCOMPARE(print.titleBlockSize(), QSizeF(80, 28));

    installLanguage(Language::Russian);
    const auto plain = panel();
    QCOMPARE(titleBlockLines(*plain, u"Flat 12"_s, date),
             (QStringList{ u"Flat 12"_s, u"28.11.2026"_s, u"Сечения проводов в мм²"_s }));
    installLanguage(Language::English);
}

void TestPrintout::pngIsA4At200Dpi()
{
    const auto project = panel();
    PanelPrint print(*project, u"Flat 12"_s, QDate(2026, 11, 28));
    const QString path = folder.filePath(u"panel.png"_s);
    QCOMPARE(print.writePng(path), QString());
    const QImage image(path);
    QCOMPARE(image.size(), pngSize(print));
    QCOMPARE(image.pixel(0, 0), QColor(Qt::white).rgb());
    QCOMPARE(image.dotsPerMeterX(), 7874);
    QVERIFY(saveScreenshot(QPixmap::fromImage(image), "f14-page", "1"));

    const int margin = qRound(15 / 25.4 * 200);
    const QSizeF printable = QSizeF(image.size() - QSize(2 * margin, 2 * margin));
    const qreal px = 200 / 25.4;
    const QSizeF block = print.titleBlockSize() * px;
    const QRectF titleBlock
            = layoutPage(printable, print.pictureRect().size(), block, 5 * px).titleBlock;
    const QImage crop = image.copy(titleBlock.translated(margin, margin).toRect());
    QVERIFY(darkPixels(crop) >= 100);

    QVERIFY(mmLayout(print).picture.width() / print.pictureRect().width() >= 0.4);
}

void TestPrintout::pdfIsA4()
{
    const auto project = panel();
    PanelPrint print(*project, u"Flat 12"_s, QDate(2026, 11, 28));
    const QString path = folder.filePath(u"panel.pdf"_s);
    QCOMPARE(print.writePdf(path), QString());
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray bytes = file.readAll();
    QVERIFY(bytes.startsWith("%PDF"));
    const QRegularExpression box(uR"(/MediaBox \[0 0 ([\d.]+) ([\d.]+)\])"_s);
    const auto match = box.match(QString::fromLatin1(bytes));
    QVERIFY(match.hasMatch());
    const bool portrait = print.orientation() == QPageLayout::Portrait;
    QVERIFY(qAbs(match.captured(1).toDouble() - (portrait ? 595.28 : 841.89)) < 1);
    QVERIFY(qAbs(match.captured(2).toDouble() - (portrait ? 841.89 : 595.28)) < 1);
}

void TestPrintout::printPaintsThePage()
{
    const auto project = panel();
    PanelPrint print(*project, u"Flat 12"_s, QDate(2026, 11, 28));
    QPrinter printer;
    printer.setOutputFormat(QPrinter::PdfFormat);
    const QString path = folder.filePath(u"printed.pdf"_s);
    printer.setOutputFileName(path);
    QVERIFY(print.print(printer));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.readAll().startsWith("%PDF"));
}

void TestPrintout::writeFailureReturnsError()
{
    const auto project = panel();
    PanelPrint print(*project, u"Flat 12"_s, QDate(2026, 11, 28));
    QVERIFY(!print.writePng(u"/nonexistent-dir/x.png"_s).isEmpty());
    QVERIFY(!print.writePdf(u"/nonexistent-dir/x.pdf"_s).isEmpty());
}

void TestPrintout::largeEnclosureFitsOnePage()
{
    Project project(embeddedCatalog());
    QVERIFY(project.setEnclosure(u"enclosure-36"_s));
    for (int row = 0; row < 3; ++row)
        QVERIFY(!project.addDevice(deviceFromPreset(preset(u"breaker-1p-c16"_s), row, 0))
                         .isEmpty());
    PanelPrint print(project, u"Big"_s, QDate(2026, 11, 28));
    const PageLayout layout = mmLayout(print);
    const QSizeF printable
            = print.orientation() == QPageLayout::Portrait ? QSizeF(180, 267) : QSizeF(267, 180);
    QVERIFY(QRectF(QPointF(0, 0), printable).contains(layout.picture));
    QVERIFY(!layout.picture.intersects(layout.titleBlock));
    const QString path = folder.filePath(u"big.png"_s);
    QCOMPARE(print.writePng(path), QString());
    QCOMPARE(QImage(path).size(), pngSize(print));
}

void TestPrintout::emptyProjectExports()
{
    Project project(embeddedCatalog());
    PanelPrint print(project, u"Empty"_s, QDate(2026, 11, 28));
    const QString png = folder.filePath(u"empty.png"_s);
    QCOMPARE(print.writePng(png), QString());
    QCOMPARE(print.writePdf(folder.filePath(u"empty.pdf"_s)), QString());
    QCOMPARE(QImage(png).pixel(0, 0), QColor(Qt::white).rgb());
}

void TestPrintout::cleanup()
{
    window.reset();
    installLanguage(Language::English);
}

void TestPrintout::relayPanelInWindow()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    addRelayTutorialPanel(window->project());
    addTutorialLoads(window->project());
}

void TestPrintout::clickFileItem(const char *name)
{
    auto *fileMenu = named<QMenu>("fileMenu");
    clickMenuBarItem(*window, fileMenu);
    // By keyboard if the click is ignored: the offscreen mouse does that where the last test's was.
    auto *action = named<QAction>(name);
    for (int i = 0; i < 12 && fileMenu->activeAction() != action; ++i)
        QTest::keyClick(fileMenu, Qt::Key_Down);
    QCOMPARE(fileMenu->activeAction(), action);
    QTest::keyClick(fileMenu, Qt::Key_Return);
    window->activateWindow();
}

void TestPrintout::fileMenuHasExportAndPrint()
{
    relayPanelInWindow();
    QStringList names;
    for (const QAction *action : named<QMenu>("fileMenu")->actions())
        names << (action->isSeparator() ? u"-"_s : action->objectName());
    QCOMPARE(names.mid(names.indexOf(u"saveAsAction"_s)),
             (QStringList{ u"saveAsAction"_s, u"-"_s, u"exportPictureAction"_s, u"printAction"_s,
                           u"-"_s, u"quitAction"_s }));
    QCOMPARE(named<QAction>("printAction")->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_P));
    QVERIFY(named<QAction>("exportPictureAction")->shortcut().isEmpty());
    QCOMPARE(named<QAction>("exportPictureAction")->text(), u"Export panel picture…"_s);
    QCOMPARE(named<QAction>("printAction")->text(), u"Print…"_s);
}

void TestPrintout::exportPdfByDialog()
{
    relayPanelInWindow();
    const QString path = folder.filePath(u"dlg.pdf"_s);
    const bool modified = window->isWindowModified();
    QVERIFY(onModal<QFileDialog>([&](QFileDialog &dialog) { typeInFileDialog(dialog, path); },
                                 [&] { clickFileItem("exportPictureAction"); },
                                 "exportPictureDialog"));
    QVERIFY(readAll(path).startsWith("%PDF"));
    QCOMPARE(window->isWindowModified(), modified);
    saveScreenshot(*window, u"printout"_s, u"exported"_s);
}

void TestPrintout::exportPngByFilter()
{
    relayPanelInWindow();
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) {
                auto *combo = dialog.findChild<QComboBox *>(u"fileTypeCombo"_s);
                QVERIFY(combo);
                chooseComboItem(combo, u"PNG images (*.png)"_s);
                QTRY_VERIFY(!combo->view()->isVisible());
                QTRY_COMPARE(combo->currentText(), u"PNG images (*.png)"_s);
                // the new filter changed the suggested suffix and the selection with it; the combo
                // has the focus now, so the user clicks into the name field
                auto *field = dialog.findChild<QLineEdit *>(u"fileNameEdit"_s);
                QVERIFY(field);
                dialog.activateWindow();
                QTest::mouseClick(field, Qt::LeftButton);
                // the offscreen mouse can ignore the click, as for the menu in clickFileItem
                if (!field->hasFocus())
                    field->setFocus();
                QLineEdit *edit = fileNameField(dialog);
                QVERIFY(edit);
                edit->selectAll();
                typeInFileDialog(dialog, folder.filePath(u"byfilter"_s));
            },
            [&] { clickFileItem("exportPictureAction"); }, "exportPictureDialog"));
    QVERIFY(QFile::exists(folder.filePath(u"byfilter.png"_s)));
    QVERIFY(!QImage(folder.filePath(u"byfilter.png"_s)).isNull());
}

void TestPrintout::typedPngSuffixWritesPng()
{
    relayPanelInWindow();
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) { typeInFileDialog(dialog, folder.filePath(u"typed.png"_s)); },
            [&] { clickFileItem("exportPictureAction"); }, "exportPictureDialog"));
    QVERIFY(!QImage(folder.filePath(u"typed.png"_s)).isNull());
    QVERIFY(!QFile::exists(folder.filePath(u"typed.png.pdf"_s)));
}

void TestPrintout::exportSuggestsProjectName()
{
    relayPanelInWindow();
    QString suggested;
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) { suggested = dialog.selectedFiles().value(0); },
            [&] { clickFileItem("exportPictureAction"); }, "exportPictureDialog"));
    QVERIFY2(suggested.endsWith(u"Untitled - panel.pdf"_s), qPrintable(suggested));

    const QString project = folder.filePath(u"ул. Абая 10.panel"_s);
    QVERIFY(onModal<QFileDialog>([&](QFileDialog &dialog) { typeInFileDialog(dialog, project); },
                                 [&] { clickFileItem("saveAsAction"); }));
    QVERIFY(QFile::exists(project));
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) { suggested = dialog.selectedFiles().value(0); },
            [&] { clickFileItem("exportPictureAction"); }, "exportPictureDialog"));
    QVERIFY2(suggested.endsWith(u"ул. Абая 10 - panel.pdf"_s), qPrintable(suggested));
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) {
                typeInFileDialog(dialog, folder.filePath(u"ул. Абая 10"_s));
            },
            [&] { clickFileItem("exportPictureAction"); }, "exportPictureDialog"));
    QVERIFY(QFile::exists(folder.filePath(u"ул. Абая 10.pdf"_s)));
}

void TestPrintout::exportLeavesCanvasAlone()
{
    relayPanelInWindow();
    Project &project = window->project();
    // Relay-driven devices and loads without a switch refuse; the rest go on.
    for (const PlacedDevice &device : project.devices())
        window->simulation().setOn(device.id, true);
    for (const PlacedLoad &load : project.loads())
        window->simulation().setOn(load.id, true);
    window->simulation().step(6);
    auto *scene = qobject_cast<EditorScene *>(window->findChild<QGraphicsView *>()->scene());
    QVERIFY(scene);
    scene->select(u"d4"_s);
    // Devices the simulation keeps off, such as an unpowered relay, stay as they are.
    const auto devicesOn = [&] {
        int count = 0;
        for (QGraphicsItem *item : scene->items()) {
            const auto *device = dynamic_cast<DeviceItem *>(item);
            count += device && device->isOn();
        }
        return count;
    };
    const int before = devicesOn();
    QVERIFY(before > 0);
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) { typeInFileDialog(dialog, folder.filePath(u"alone.png"_s)); },
            [&] { clickFileItem("exportPictureAction"); }, "exportPictureDialog"));
    QVERIFY(QFile::exists(folder.filePath(u"alone.png"_s)));
    QCOMPARE(scene->selectedDeviceId(), u"d4"_s);
    QCOMPARE(devicesOn(), before);
    bool anyCurrent = false;
    for (QGraphicsItem *item : scene->items()) {
        if (const auto *wire = dynamic_cast<WireItem *>(item))
            anyCurrent |= wire->currentText().endsWith(u" A"_s);
    }
    QVERIFY(anyCurrent);
}

void TestPrintout::failedExportShowsMessage()
{
    relayPanelInWindow();
    bool result = true;
    QString text;
    QVERIFY(onModal<QMessageBox>(
            [&](QMessageBox &box) { text = box.text(); },
            [&] { result = window->exportPanelPicture(u"/nonexistent-dir/x.pdf"_s); },
            "fileErrorBox"));
    QVERIFY(!result);
    QVERIFY2(text.startsWith(u"Can't save x.pdf:"_s), qPrintable(text));
}

void TestPrintout::printByDialog()
{
#ifdef Q_OS_WIN
    QSKIP("The Windows print dialog is native and can't be driven by a test");
#endif
    relayPanelInWindow();
    const QString path = folder.filePath(u"dialog-printed.pdf"_s);
    // Qt's own print dialog on Linux without CUPS; its file field is named "filename".
    QVERIFY(onModal<QPrintDialog>(
            [&](QPrintDialog &dialog) { printTo(dialog, path, QDialogButtonBox::AcceptRole); },
            [&] { clickFileItem("printAction"); }, "printDialog"));
    QVERIFY(readAll(path).startsWith("%PDF"));
}

void TestPrintout::printCancelledWritesNothing()
{
#ifdef Q_OS_WIN
    QSKIP("The Windows print dialog is native and can't be driven by a test");
#endif
    relayPanelInWindow();
    const QString path = folder.filePath(u"printed-cancel.pdf"_s);
    QVERIFY(onModal<QPrintDialog>(
            [&](QPrintDialog &dialog) { printTo(dialog, path, QDialogButtonBox::RejectRole); },
            [&] { clickFileItem("printAction"); }, "printDialog"));
    QVERIFY(!QApplication::activeModalWidget());
    QVERIFY(!QFile::exists(path));
}

void TestPrintout::exportAndPrintWorkDuringTutorial()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    window->startTutorial(5);
    auto *label = named<QLabel>("tutorialStepLabel");
    QVERIFY(label);
    const QString step = label->text();
    QVERIFY(!step.isEmpty());
    const QString png = folder.filePath(u"tutorial.png"_s);
    QVERIFY(onModal<QFileDialog>([&](QFileDialog &dialog) { typeInFileDialog(dialog, png); },
                                 [&] { clickFileItem("exportPictureAction"); },
                                 "exportPictureDialog"));
    QVERIFY(QFile::exists(png));
    const QString pdf = folder.filePath(u"tutorial.pdf"_s);
#ifndef Q_OS_WIN // the Windows print dialog is native and can't be driven by a test
    QVERIFY(onModal<QPrintDialog>(
            [&](QPrintDialog &dialog) { printTo(dialog, pdf, QDialogButtonBox::AcceptRole); },
            [&] { clickFileItem("printAction"); }, "printDialog"));
    QVERIFY(QFile::exists(pdf));
#endif
    QCOMPARE(label->text(), step);
}

void TestPrintout::commandsTranslate()
{
    relayPanelInWindow();
    installLanguage(Language::Russian);
    QCoreApplication::sendPostedEvents();
    QCOMPARE(named<QAction>("exportPictureAction")->text(), u"Экспорт изображения щита…"_s);
    QCOMPARE(named<QAction>("printAction")->text(), u"Печать…"_s);
}

void TestPrintout::exportByDialog(const QString &path)
{
    QVERIFY(onModal<QFileDialog>([&](QFileDialog &dialog) { typeInFileDialog(dialog, path); },
                                 [&] { clickFileItem("exportPictureAction"); },
                                 "exportPictureDialog"));
}

void TestPrintout::printByDialogTo(const QString &path)
{
    QVERIFY(onModal<QPrintDialog>(
            [&](QPrintDialog &dialog) { printTo(dialog, path, QDialogButtonBox::AcceptRole); },
            [&] { clickFileItem("printAction"); }, "printDialog"));
}

void TestPrintout::scenarioTutorialPanel()
{
    relayPanelInWindow();
    Project &project = window->project();
    for (const PlacedDevice &device : project.devices())
        window->simulation().setOn(device.id, true);
    for (const PlacedLoad &load : project.loads())
        window->simulation().setOn(load.id, true);
    window->simulation().step(6);
    auto *scene = qobject_cast<EditorScene *>(window->findChild<QGraphicsView *>()->scene());
    QVERIFY(scene);
    scene->select(u"d4"_s);
    saveScreenshot(*window, u"f14"_s, u"live"_s);

    const auto devicesOn = [&] {
        int count = 0;
        for (QGraphicsItem *item : scene->items()) {
            const auto *device = dynamic_cast<DeviceItem *>(item);
            count += device && device->isOn();
        }
        return count;
    };
    // The unit follows the language, so only that a current is shown counts.
    const auto currentsShown = [&] {
        for (QGraphicsItem *item : scene->items()) {
            const auto *wire = dynamic_cast<WireItem *>(item);
            if (wire && !wire->currentText().isEmpty())
                return true;
        }
        return false;
    };
    const int on = devicesOn();
    QVERIFY(on > 0);
    QVERIFY(currentsShown());
    const auto lampLit = [&] {
        const auto *lamp = dynamic_cast<LoadItem *>(sceneItem(scene, u"l1"_s));
        return lamp && lamp->isRunning();
    };
    QVERIFY(lampLit());
    const auto canvasUnchanged = [&] {
        QCOMPARE(scene->selectedDeviceId(), u"d4"_s);
        QCOMPARE(devicesOn(), on);
        QVERIFY(currentsShown());
        QVERIFY(lampLit());
    };
    const QDate today = QDate::currentDate();
    const PanelPrint print(project, u"Untitled"_s, today);

    // 2. PNG by the dialog
    const QString png = folder.filePath(u"scenario.png"_s);
    exportByDialog(png);
    QImage image(png);
    QCOMPARE(image.size(), pngSize(print));
    QCOMPARE(image.pixel(0, 0), QColor(Qt::white).rgb());
    canvasUnchanged();
    saveScreenshot(QPixmap::fromImage(image), u"f14"_s, u"printout-en"_s);

    // 3. PDF by the dialog
    const QString pdf = folder.filePath(u"scenario.pdf"_s);
    exportByDialog(pdf);
    const QByteArray pdfData = readAll(pdf);
    QVERIFY(pdfData.startsWith("%PDF"));
    const QRegularExpression box(uR"(/MediaBox \[0 0 ([\d.]+) ([\d.]+)\])"_s);
    const auto match = box.match(QString::fromLatin1(pdfData));
    QVERIFY(match.hasMatch());
    const bool portrait = print.orientation() == QPageLayout::Portrait;
    QVERIFY(qAbs(match.captured(1).toDouble() - (portrait ? 595.28 : 841.89)) < 1);
    QVERIFY(qAbs(match.captured(2).toDouble() - (portrait ? 841.89 : 595.28)) < 1);

    // 4. Print to a file
#ifndef Q_OS_WIN // the Windows print dialog is native and can't be driven by a test
    const QString printed = folder.filePath(u"scenario-print.pdf"_s);
    printByDialogTo(printed);
    QVERIFY(readAll(printed).startsWith("%PDF"));
#endif

    // 5. A failed write is reported
    bool result = true;
    QVERIFY(onModal<QMessageBox>(
            [](QMessageBox &) {},
            [&] { result = window->exportPanelPicture(u"/nonexistent-dir/x.png"_s); },
            "fileErrorBox"));
    QVERIFY(!result);

    // 6. Russian and Kazakh
    for (const auto &[language, step] : { std::pair{ Language::Russian, u"printout-ru"_s },
                                          std::pair{ Language::Kazakh, u"printout-kk"_s } }) {
        installLanguage(language);
        QCoreApplication::sendPostedEvents();
        const QString path = folder.filePath(step + u".png"_s);
        exportByDialog(path);
        const QImage translated(path);
        QCOMPARE(translated.size(), pngSize(print));
        saveScreenshot(QPixmap::fromImage(translated), u"f14"_s, step);
        canvasUnchanged();
    }
    installLanguage(Language::English);
    QCoreApplication::sendPostedEvents();

    // 7. During the tutorial the step stays
    window->startTutorial(5);
    auto *label = named<QLabel>("tutorialStepLabel");
    QVERIFY(label);
    const QString stepText = label->text();
    QVERIFY(!stepText.isEmpty());
    exportByDialog(folder.filePath(u"scenario-tutorial.png"_s));
    QVERIFY(QFile::exists(folder.filePath(u"scenario-tutorial.png"_s)));
#ifndef Q_OS_WIN // the Windows print dialog is native and can't be driven by a test
    printByDialogTo(folder.filePath(u"scenario-tutorial.pdf"_s));
    QVERIFY(QFile::exists(folder.filePath(u"scenario-tutorial.pdf"_s)));
#endif
    QCOMPARE(label->text(), stepText);
}

QTEST_MAIN(TestPrintout)
#include "tst_printout.moc"
