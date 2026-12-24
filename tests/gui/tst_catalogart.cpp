// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/sceneitems.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/project.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QApplication>
#include <QFile>
#include <QGraphicsScene>
#include <QImage>
#include <QPainter>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QTest>

#include <algorithm>
#include <array>
#include <cmath>

class TestCatalogArt : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void everyPictureExistsAndFollowsArtRules();
    void devicePicturesMatchCatalog();
    void barAndEnclosurePicturesMatchCatalog();
    void busbarPictureMatchesCatalog();
    void barsHeightMatchesThePictures();
    void deviceBackFitsEveryDevice();
    void rendersAtDevicePixelRatio();
    void rendersEveryPictureAt32px();
    void loadPicturesFollowArtRulesAndMatchCatalog();
    void enclosurePicturesMatchCatalogSize();
    void rendersLoadPicturesAt32px();
    void switchedOffPicturesMoveOnlyTheHandle();
    void residualLabelOnRcdPictures();
    void trippedLookOnBothThemes();
};

namespace {

QStringList pictures()
{
    const Catalog &catalog = embeddedCatalog();
    QStringList result;
    for (const DeviceType &type : catalog.deviceTypes)
        for (const DeviceVariant &variant : type.variants)
            result << variant.picture;
    for (const BarType &bar : catalog.bars)
        result << bar.picture;
    for (const BusbarType &busbar : catalog.busbars)
        result << busbar.picture;
    for (const EnclosureType &enclosure : catalog.enclosures)
        result << enclosure.picture;
    return result;
}

QRectF mappedBounds(const QSvgRenderer &renderer, const QString &id)
{
    return renderer.transformForElement(id).mapRect(renderer.boundsOnElement(id));
}

bool hasOpaquePixel(const QPixmap &pixmap)
{
    const QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (qAlpha(image.pixel(x, y)) == 255)
                return true;
    return false;
}

// The items in a row, 8 px apart on the background.
QPixmap row(const QList<QPixmap> &items, const QColor &background, int height)
{
    const int gap = 8;
    int width = gap;
    for (const QPixmap &item : items)
        width += item.width() + gap;
    QPixmap result(width, height + 2 * gap);
    result.fill(background);
    QPainter painter(&result);
    int x = gap;
    for (const QPixmap &item : items) {
        painter.drawPixmap(x, gap, item);
        x += item.width() + gap;
    }
    return result;
}

// Every picture in a row, then each bar tiled 8 times, 8 px apart on the background.
QPixmap sheet(const QColor &background, int height)
{
    QList<QPixmap> items;
    for (const QString &picture : pictures())
        items << svgPixmap(picturePath(picture), height);
    for (const BarType &bar : embeddedCatalog().bars) {
        const QPixmap cell = svgPixmap(picturePath(bar.picture), height);
        QPixmap strip(cell.width() * 8, height);
        strip.fill(Qt::transparent);
        QPainter painter(&strip);
        for (int i = 0; i < 8; ++i)
            painter.drawPixmap(i * cell.width(), 0, cell);
        painter.end();
        items << strip;
    }
    return row(items, background, height);
}

// The renderer's picture at `height` pixels, on a transparent background.
QPixmap rendered(QSvgRenderer &renderer, int height)
{
    const QRectF box = renderer.viewBoxF();
    QPixmap pixmap(qRound(height * box.width() / box.height()), height);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter, QRectF(pixmap.rect()));
    return pixmap;
}

// Every load picture in palette order, 8 px apart on the background.
QPixmap loadSheet(const QColor &background, int height)
{
    QList<QPixmap> items;
    for (const LoadType &type : embeddedCatalog().loads)
        items << svgPixmap(loadPicturePath(type.picture), height);
    return row(items, background, height);
}

} // namespace

void TestCatalogArt::initTestCase()
{
    useTemporarySettings();
    setupApplication(*qApp);
}

void TestCatalogArt::everyPictureExistsAndFollowsArtRules()
{
    QTest::failOnWarning(QRegularExpression(QStringLiteral(".*")));
    const std::array forbidden
            = { "<text", "<style", "style=", "<image", "<filter", "<script", "<foreignObject" };
    QStringList paths;
    for (const QString &picture : pictures())
        paths << picturePath(picture);
    const QString supply = QStringLiteral(":/svg/devices/supply-1p.svg");
    paths << supply << QStringLiteral(":/svg/ui/undo.svg") << QStringLiteral(":/svg/ui/redo.svg")
          << QStringLiteral(":/svg/ui/wire.svg") << QStringLiteral(":/svg/ui/pause.svg")
          << QStringLiteral(":/svg/ui/surge.svg") << QStringLiteral(":/svg/ui/burned.svg");
    for (const QString &path : paths) {
        QVERIFY2(QFile::exists(path), qPrintable(path));
        QVERIFY2(QSvgRenderer(path).isValid(), qPrintable(path));

        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray text = file.readAll();
        QVERIFY2(text.contains("SPDX-License-Identifier: GPL-3.0-or-later"), qPrintable(path));
        for (const char *word : forbidden)
            QVERIFY2(!text.contains(word), qPrintable(path + QStringLiteral(": ") + word));
    }
    const QSvgRenderer supplyRenderer(supply);
    for (const char *id : { "terminal-L", "terminal-N", "terminal-PE" })
        QVERIFY2(supplyRenderer.elementExists(QLatin1StringView(id)), id);
}

void TestCatalogArt::devicePicturesMatchCatalog()
{
    QStringList checked;
    for (const DeviceType &type : embeddedCatalog().deviceTypes) {
        for (const DeviceVariant &variant : type.variants) {
            const QSvgRenderer r(picturePath(variant.picture));
            checked << variant.picture;
            const auto where = [&](const QString &what) {
                return (variant.picture + QStringLiteral(": ") + what).toLocal8Bit();
            };
            QVERIFY2(r.viewBoxF() == QRectF(0, 0, 18 * variant.modules, 90),
                     where(QStringLiteral("viewBox")).constData());
            // A voltage relay switches by itself: a display where a switch has its handle.
            const bool relay = type.voltageRelay.has_value();
            for (const char *id : { "body", relay ? "display" : "handle", "label" })
                QVERIFY2(r.elementExists(QLatin1StringView(id)),
                         where(QLatin1StringView(id)).constData());
            if (relay) {
                for (const char *id : { "handle", "test-button" })
                    QVERIFY2(!r.elementExists(QLatin1StringView(id)),
                             where(QLatin1StringView(id)).constData());
            }
            for (const TerminalSpec &terminal : variant.terminals) {
                const QString id = QStringLiteral("terminal-") + terminal.name;
                QVERIFY2(r.elementExists(id), where(id).constData());
                QVERIFY2(mappedBounds(r, id).contains(terminal.position), where(id).constData());
            }
            if (type.id == QLatin1StringView("rcd") || type.id == QLatin1StringView("rcbo"))
                QVERIFY2(r.elementExists(QStringLiteral("test-button")),
                         where(QStringLiteral("test-button")).constData());
            if (type.id == QLatin1StringView("switch-disconnector")) {
                QVERIFY2(!r.elementExists(QStringLiteral("test-button")),
                         where(QStringLiteral("test-button")).constData());
                // a wide lever: most of the picture's width, unlike a breaker's narrow handles
                const QString handle = QStringLiteral("handle");
                QVERIFY2(mappedBounds(r, handle).width() >= 0.6 * 18 * variant.modules,
                         where(handle).constData());
            }
        }
    }
    QVERIFY(checked.contains(QStringLiteral("switch-disconnector-1p.svg")));
    QVERIFY(checked.contains(QStringLiteral("switch-disconnector-2p.svg")));
}

void TestCatalogArt::barAndEnclosurePicturesMatchCatalog()
{
    for (const BarType &bar : embeddedCatalog().bars) {
        const QSvgRenderer r(picturePath(bar.picture));
        QVERIFY2(r.viewBoxF().width() == bar.pitch, qPrintable(bar.picture));
        QVERIFY2(r.elementExists(QStringLiteral("terminal")), qPrintable(bar.picture));
        QVERIFY2(mappedBounds(r, QStringLiteral("terminal")).contains(bar.terminal),
                 qPrintable(bar.picture));
    }
    for (const EnclosureType &enclosure : embeddedCatalog().enclosures) {
        const QSvgRenderer r(picturePath(enclosure.picture));
        for (int row = 1; row <= enclosure.rows; ++row) {
            const QString id = QStringLiteral("rail-%1").arg(row);
            QVERIFY2(r.elementExists(id), qPrintable(enclosure.picture + u' ' + id));
            QVERIFY2(mappedBounds(r, id).width() >= 216, qPrintable(enclosure.picture + u' ' + id));
        }
        QVERIFY2(r.elementExists(QStringLiteral("nbar-mount")), qPrintable(enclosure.picture));
        QVERIFY2(r.elementExists(QStringLiteral("pebar-mount")), qPrintable(enclosure.picture));
    }
}

void TestCatalogArt::barsHeightMatchesThePictures()
{
    for (const EnclosureType &enclosure : embeddedCatalog().enclosures) {
        const QSvgRenderer r(picturePath(enclosure.picture));
        QCOMPARE(enclosure.size.height() - mappedBounds(r, QStringLiteral("nbar-mount")).top(),
                 BarsHeight);
    }
}

void TestCatalogArt::busbarPictureMatchesCatalog()
{
    const Catalog &catalog = embeddedCatalog();
    QVERIFY(!catalog.busbars.isEmpty());
    for (const BusbarType &busbar : catalog.busbars) {
        const QSvgRenderer r(picturePath(busbar.picture));
        QVERIFY2(r.isValid(), qPrintable(busbar.picture));
        // one module's cell, 90 tall like a device, its tooth centred and reaching the terminals
        QCOMPARE(r.viewBoxF().width(), 18.0);
        QCOMPARE(r.viewBoxF().height(), 90.0);
        QVERIFY2(r.elementExists(QStringLiteral("tooth")), qPrintable(busbar.picture));
        const QRectF tooth = mappedBounds(r, QStringLiteral("tooth"));
        QVERIFY2(std::abs(tooth.center().x() - 9) < 0.5, qPrintable(busbar.picture));
        QVERIFY2(tooth.top() <= 8 && tooth.bottom() >= 8, qPrintable(busbar.picture));
    }
}

// One module's back, repeated over a device's width, has its openings where every device has its
// terminals.
void TestCatalogArt::deviceBackFitsEveryDevice()
{
    QTest::failOnWarning(QRegularExpression(QStringLiteral(".*")));
    const QString path = picturePath(QStringLiteral("device-back.svg"));
    QVERIFY(QFile::exists(path));
    QSvgRenderer &back = svgRenderer(path);
    QVERIFY(back.isValid());
    QCOMPARE(back.viewBoxF(), QRectF(0, 0, 18, 90));
    for (const DeviceType &type : embeddedCatalog().deviceTypes) {
        for (const DeviceVariant &variant : type.variants) {
            QCOMPARE(svgRenderer(picturePath(variant.picture)).viewBoxF().size(),
                     QSizeF(18 * variant.modules, 90));
            for (const TerminalSpec &terminal : variant.terminals) {
                QCOMPARE(std::fmod(terminal.position.x(), 18), 9.0);
                QVERIFY(terminal.position.y() == 8 || terminal.position.y() == 82);
            }
        }
    }
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray svg = file.readAll();
    for (const char *forbidden : { "<text", "<style", "style=", "<image", "<filter", "<script" })
        QVERIFY2(!svg.contains(forbidden), forbidden);

    const QPixmap small = svgPixmap(path, 32);
    const QPixmap large = svgPixmap(path, 180);
    QVERIFY(hasOpaquePixel(small));
    for (const auto &[mode, palette] :
         { std::pair("dark", Theme::darkPalette()), std::pair("light", Theme::lightPalette()) }) {
        const QColor background = palette.color(QPalette::Window);
        QVERIFY(saveScreenshot(row({ small, large }, background, 180), QStringLiteral("f21"),
                               QStringLiteral("device-back-") + QLatin1String(mode)));
    }
}

void TestCatalogArt::rendersAtDevicePixelRatio()
{
    const QPixmap pixmap = svgPixmap(picturePath(QStringLiteral("breaker-1p.svg")), 48, 2.0);
    QCOMPARE(pixmap.devicePixelRatio(), 2.0);
    QCOMPARE(pixmap.height(), 96);
    QCOMPARE(pixmap.deviceIndependentSize().width(), qRound(48 * 18 / 90.0));
    QVERIFY(svgPixmap(QStringLiteral("nope.svg"), 48).isNull());
}

void TestCatalogArt::rendersEveryPictureAt32px()
{
    for (const QString &picture : pictures()) {
        const QPixmap pixmap = svgPixmap(picturePath(picture), 32);
        QVERIFY2(pixmap.height() == 32, qPrintable(picture));
        QVERIFY2(hasOpaquePixel(pixmap), qPrintable(picture));
    }
    const QString test = QStringLiteral("f04");
    QVERIFY(saveScreenshot(sheet(Theme::darkPalette().color(QPalette::Window), 32), test,
                           QStringLiteral("svg-32px-dark")));
    QVERIFY(saveScreenshot(sheet(Theme::lightPalette().color(QPalette::Window), 32), test,
                           QStringLiteral("svg-32px-light")));
    QVERIFY(saveScreenshot(sheet(Theme::darkPalette().color(QPalette::Window), 180), test,
                           QStringLiteral("svg-large-dark")));
}

void TestCatalogArt::loadPicturesFollowArtRulesAndMatchCatalog()
{
    QTest::failOnWarning(QRegularExpression(QStringLiteral(".*")));
    const std::array forbidden
            = { "<text", "<style", "style=", "<image", "<filter", "<script", "<foreignObject" };
    QStringList checked;
    for (const LoadType &type : embeddedCatalog().loads) {
        checked << type.id;
        const QString path = loadPicturePath(type.picture);
        QVERIFY2(QFile::exists(path), qPrintable(path));
        const QSvgRenderer r(path);
        QVERIFY2(r.isValid(), qPrintable(path));

        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray text = file.readAll();
        QVERIFY2(text.contains("SPDX-License-Identifier: GPL-3.0-or-later"), qPrintable(path));
        for (const char *word : forbidden)
            QVERIFY2(!text.contains(word), qPrintable(path + QStringLiteral(": ") + word));

        QVERIFY2(r.viewBoxF() == QRectF(QPointF(0, 0), type.size), qPrintable(path));
        for (const TerminalSpec &terminal : type.terminals) {
            const QString id = QStringLiteral("terminal-") + terminal.name;
            QVERIFY2(r.elementExists(id), qPrintable(path + u' ' + id));
            QVERIFY2(mappedBounds(r, id).contains(terminal.position), qPrintable(path + u' ' + id));
        }
    }
    for (const char *id : { "single-socket", "heater", "iron", "hair-dryer", "vacuum-cleaner",
                            "oven", "dishwasher", "computer", "floor-heating" })
        QVERIFY2(checked.contains(QLatin1String(id)), id);
}

void TestCatalogArt::enclosurePicturesMatchCatalogSize()
{
    for (const EnclosureType &enclosure : embeddedCatalog().enclosures) {
        const QSvgRenderer r(picturePath(enclosure.picture));
        QVERIFY2(r.viewBoxF() == QRectF(QPointF(0, 0), enclosure.size),
                 qPrintable(enclosure.picture));
    }
}

void TestCatalogArt::rendersLoadPicturesAt32px()
{
    for (const LoadType &type : embeddedCatalog().loads) {
        const QPixmap pixmap = svgPixmap(loadPicturePath(type.picture), 32);
        QVERIFY2(pixmap.height() == 32, qPrintable(type.picture));
        QVERIFY2(hasOpaquePixel(pixmap), qPrintable(type.picture));
    }
    const QString test = QStringLiteral("f07");
    QVERIFY(saveScreenshot(loadSheet(Theme::darkPalette().color(QPalette::Window), 32), test,
                           QStringLiteral("loads-32px-dark")));
    QVERIFY(saveScreenshot(loadSheet(Theme::lightPalette().color(QPalette::Window), 32), test,
                           QStringLiteral("loads-32px-light")));
    QVERIFY(saveScreenshot(loadSheet(Theme::darkPalette().color(QPalette::Window), 180), test,
                           QStringLiteral("loads-large-dark")));
}

void TestCatalogArt::switchedOffPicturesMoveOnlyTheHandle()
{
    const QString handle = QStringLiteral("handle");
    const QString body = QStringLiteral("body");
    QList<QPixmap> items;
    for (const DeviceType &type : embeddedCatalog().deviceTypes) {
        for (const DeviceVariant &variant : type.variants) {
            const QString path = picturePath(variant.picture);
            QSvgRenderer &on = svgRenderer(path);
            QSvgRenderer &off = switchedOffRenderer(path);
            QVERIFY2(off.isValid(), qPrintable(path));
            if (type.voltageRelay) {
                // No handle: off looks the same as on.
                QCOMPARE(rendered(off, 180).toImage(), rendered(on, 180).toImage());
            } else {
                QCOMPARE(mappedBounds(off, handle), mappedBounds(on, handle).translated(0, 12.5));
                QCOMPARE(mappedBounds(off, body), mappedBounds(on, body));
            }
            items << rendered(on, 180) << rendered(off, 180);
        }
    }
    QVERIFY(saveScreenshot(row(items, Theme::darkPalette().color(QPalette::Window), 180),
                           QStringLiteral("f08"), QStringLiteral("handles-on-off")));
}

void TestCatalogArt::residualLabelOnRcdPictures()
{
    for (const char *name : { "rcd-2p.svg", "rcbo-1pn.svg" }) {
        const QString path = QStringLiteral(":/svg/devices/") + QLatin1StringView(name);
        const QSvgRenderer renderer(path);
        QVERIFY2(renderer.elementExists(QStringLiteral("residual-label")), name);
        const QRectF residual = mappedBounds(renderer, QStringLiteral("residual-label"));
        QVERIFY2(mappedBounds(renderer, QStringLiteral("body")).contains(residual), name);
        QVERIFY2(!residual.intersects(mappedBounds(renderer, QStringLiteral("label"))), name);
    }
}

void TestCatalogArt::trippedLookOnBothThemes()
{
    const Catalog &catalog = embeddedCatalog();
    QList<QPixmap> sheets;
    for (const Theme::Mode mode : { Theme::Mode::Dark, Theme::Mode::Light }) {
        Theme::apply(mode);
        QGraphicsScene scene;
        qreal x = 0;
        for (const DeviceType &type : catalog.deviceTypes) {
            for (const DeviceVariant &variant : type.variants) {
                auto *item = new DeviceItem(catalog, QStringLiteral("d"));
                item->setDevice(PlacedDevice{ {}, type.id, variant.poles, {}, 0, 0 },
                                type.designation);
                item->setTripped(true);
                QVERIFY(!item->tripMarkRect().isEmpty());
                item->setPos(x, 0);
                scene.addItem(item);
                x += item->boundingRect().width() + 8;
            }
        }
        const QRectF area = scene.itemsBoundingRect().adjusted(-8, -8, 8, 8);
        QPixmap pixmap(area.size().toSize() * 4);
        pixmap.fill(QApplication::palette().color(QPalette::Window));
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        scene.render(&painter, QRectF(pixmap.rect()), area);
        painter.end();
        sheets << pixmap;
    }
    Theme::apply(Theme::Mode::Dark);
    QPixmap both(std::max(sheets[0].width(), sheets[1].width()),
                 sheets[0].height() + sheets[1].height());
    both.fill(Qt::transparent);
    QPainter painter(&both);
    painter.drawPixmap(0, 0, sheets[0]);
    painter.drawPixmap(0, sheets[0].height(), sheets[1]);
    painter.end();
    QVERIFY(saveScreenshot(both, QStringLiteral("f09"), QStringLiteral("tripped-sheet")));
}

QTEST_MAIN(TestCatalogArt)
#include "tst_catalogart.moc"
