// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/language.h"
#include "app/sceneitems.h"
#include "app/sectiontext.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "core/catalog.h"
#include "core/project.h"
#include "editorhelpers.h"
#include "testsettings.h"

#include <QApplication>
#include <QBrush>
#include <QGraphicsScene>
#include <QImage>
#include <QPainter>
#include <QSettings>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QTest>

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

private:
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

QTEST_MAIN(TestPrintout)
#include "tst_printout.moc"
