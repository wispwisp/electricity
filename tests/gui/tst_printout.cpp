// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/panelprint.h"
#include "app/sceneitems.h"
#include "app/sectiontext.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QApplication>
#include <QBrush>
#include <QGraphicsScene>
#include <QImage>
#include <QFile>
#include <QPainter>
#include <QPixmap>
#include <QPrinter>
#include <QRegularExpression>
#include <QSettings>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QTest>
#include <QUndoStack>

using namespace Qt::StringLiterals;

namespace {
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
    void printSceneLabelsAluminium();
    void printSceneTextIsDark();
    void printSceneEnclosureIsLight();
    void layoutFitsPictureAboveTitleBlock();
    void orientationByShape();
    void titleBlockTexts();
    void pngIsA4At200Dpi();
    void pdfIsA4();
    void printPaintsThePage();
    void writeFailureReturnsError();
    void largeEnclosureFitsOnePage();
    void emptyProjectExports();

private:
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
        return print.orientation() == QPageLayout::Portrait ? QSize(1654, 2339)
                                                            : QSize(2339, 1654);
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
    const QSizeF printable = print.orientation() == QPageLayout::Portrait ? QSizeF(180, 267)
                                                                          : QSizeF(267, 180);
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

QTEST_MAIN(TestPrintout)
#include "tst_printout.moc"
