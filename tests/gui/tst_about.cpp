// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/settings.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QApplication>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QTest>

namespace {

bool hasOpaquePixel(const QImage &image)
{
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) == 255)
                return true;
        }
    }
    return false;
}

} // namespace

class TestAbout : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void appIconHasEverySize();
};

void TestAbout::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestAbout::appIconHasEverySize()
{
    const QIcon icon = QApplication::windowIcon();
    for (const int size : { 16, 24, 32, 48, 64, 128, 256 }) {
        QVERIFY2(icon.availableSizes().contains(QSize(size, size)),
                 qPrintable(QString::number(size)));
        const QImage image = icon.pixmap(QSize(size, size)).toImage();
        QVERIFY(hasOpaquePixel(image));
    }

    const QList<int> shown{ 16, 24, 32, 48, 256 };
    QPixmap sheet(16 + 256 + 4 * 16 + 24 + 32 + 48 + 16 + 16, 256 + 32);
    sheet.fill(QApplication::palette().color(QPalette::Window));
    QPainter painter(&sheet);
    int x = 16;
    for (const int size : shown) {
        painter.drawPixmap(x, 16, icon.pixmap(QSize(size, size)));
        x += size + 16;
    }
    painter.end();
    QVERIFY(saveScreenshot(sheet, QStringLiteral("about"), QStringLiteral("icon-sizes")));
}

QTEST_MAIN(TestAbout)
#include "tst_about.moc"
