// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/aboutdialog.h"
#include "app/appsetup.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/settings.h"
#include "core/project.h"
#include "core/version.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QDeadlineTimer>
#include <QDialogButtonBox>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTest>
#include <QTimer>

#include <functional>
#include <memory>

namespace {

constexpr int kModalTimeout = 5000; // ms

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

// Runs trigger(), which opens a modal dialog; callback(dialog) runs once it is up. After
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

template<typename T>
T *named(QWidget &parent, const char *name)
{
    return parent.findChild<T *>(QString::fromLatin1(name));
}

} // namespace

class TestAbout : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void appIconHasEverySize();
    void aboutShowsVersionAndLinks();
    void aboutShowsQtCopyright();
    void licensesShowEveryText();
    void aboutOpensDuringTheTutorial();
    void aboutInKazakh();

private:
    bool openAbout(const std::function<void(AboutDialog &)> &callback);
    std::unique_ptr<MainWindow> window;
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

void TestAbout::init()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    // The offscreen platform drops a move to the cursor's previous global position, so the
    // menu would not highlight the About item the second time the same spot is clicked.
    QTest::mouseMove(window.get(), QPoint(1, 1));
}

void TestAbout::cleanup()
{
    window.reset();
    installLanguage(Language::English);
}

bool TestAbout::openAbout(const std::function<void(AboutDialog &)> &callback)
{
    auto *helpMenu = named<QMenu>(*window, "helpMenu");
    auto *aboutAction = named<QAction>(*window, "aboutAction");
    if (!helpMenu || !aboutAction)
        return false;
    return onModal<AboutDialog>(
            callback,
            [&] {
                clickMenuBarItem(*window, helpMenu);
                clickMenuItem(helpMenu, aboutAction);
            },
            "aboutDialog");
}

void TestAbout::aboutShowsVersionAndLinks()
{
    QVERIFY(openAbout([&](AboutDialog &dialog) {
        QCOMPARE(named<QLabel>(dialog, "aboutVersion")->text(), "Electricity " + appVersion());
        QVERIFY(!named<QLabel>(dialog, "aboutIcon")->pixmap().isNull());
        auto *text = named<QLabel>(dialog, "aboutText");
        QVERIFY(text->openExternalLinks());
        const QString body = text->text();
        QVERIFY(body.contains(QStringLiteral("© 2026 the Electricity contributors")));
        QVERIFY(body.contains(QStringLiteral("GNU GPL v3 or later")));
        QVERIFY(body.contains("https://github.com/wispwisp/electricity/tree/v" + appVersion()));
        const QString qt = QString::fromLatin1(qVersion());
        QVERIFY(body.contains("Uses Qt " + qt + " under the GNU LGPL v3."));
        const QString majorMinor = qt.section(u'.', 0, 1);
        QVERIFY(body.contains("https://download.qt.io/archive/qt/" + majorMinor + "/" + qt
                              + "/submodules/"));
        QVERIFY(body.contains(QStringLiteral("DejaVu Fonts License")));
        QVERIFY(saveScreenshot(dialog, QStringLiteral("about"), QStringLiteral("tab")));
    }));
}

void TestAbout::aboutShowsQtCopyright()
{
    QVERIFY(openAbout([&](AboutDialog &dialog) {
        QVERIFY(named<QLabel>(dialog, "aboutText")
                        ->text()
                        .contains(QStringLiteral(
                                "Qt: Copyright (C) The Qt Company Ltd. and other contributors.")));
    }));
}

void TestAbout::licensesShowEveryText()
{
    QVERIFY(openAbout([&](AboutDialog &dialog) {
        auto *tabs = named<QTabWidget>(dialog, "aboutTabs");
        QTest::mouseClick(tabs->tabBar(), Qt::LeftButton, {}, tabs->tabBar()->tabRect(1).center());
        QCOMPARE(tabs->currentIndex(), 1);
        auto *list = named<QListWidget>(dialog, "licenseList");
        auto *text = named<QPlainTextEdit>(dialog, "licenseText");
        QCOMPARE(list->count(), 5);
        QCOMPARE(list->currentRow(), 0);
        QVERIFY(text->toPlainText().contains(QStringLiteral("GNU GENERAL PUBLIC LICENSE")));
        const QList<QStringList> expected{
            { "GNU GENERAL PUBLIC LICENSE" },
            { "GNU LESSER GENERAL PUBLIC LICENSE" },
            { "Bitstream Vera" },
            { "(BundledHarfbuzz)", "(Gui_Attribution_md4c)" },
            { "libxcb-cursor", "GCC RUNTIME LIBRARY EXCEPTION" },
        };
        for (int row = 0; row < expected.size(); ++row) {
            QTest::mouseClick(list->viewport(), Qt::LeftButton, {},
                              list->visualItemRect(list->item(row)).center());
            QCOMPARE(list->currentRow(), row);
            for (const QString &needle : expected[row])
                QVERIFY2(text->toPlainText().contains(needle), qPrintable(needle));
        }
        QCOMPARE(list->currentRow(), 4);
        QTest::mouseClick(list->viewport(), Qt::LeftButton, {},
                          list->visualItemRect(list->item(3)).center());
        QVERIFY(saveScreenshot(dialog, QStringLiteral("licenses"), QStringLiteral("tab")));
        auto *buttons = named<QDialogButtonBox>(dialog, "aboutButtons");
        QTest::mouseClick(buttons->button(QDialogButtonBox::Close), Qt::LeftButton);
        QVERIFY(dialog.isHidden());
    }));
}

void TestAbout::aboutOpensDuringTheTutorial()
{
    window->startTutorial(0);
    QVERIFY(window->isTutorialRunning());
    const auto step = Settings::savedTutorialStep();
    const auto devices = window->project().devices().size();
    const bool modified = window->isWindowModified();
    QVERIFY(openAbout([](AboutDialog &) {}));
    QVERIFY(window->isTutorialRunning());
    QCOMPARE(Settings::savedTutorialStep(), step);
    QCOMPARE(window->project().devices().size(), devices);
    QCOMPARE(window->isWindowModified(), modified);
    QVERIFY(!QApplication::activeModalWidget());
}

void TestAbout::aboutInKazakh()
{
    installLanguage(Language::Kazakh);
    QVERIFY(openAbout([&](AboutDialog &dialog) {
        QCOMPARE(dialog.windowTitle(), QStringLiteral("Electricity туралы"));
        for (const char *name : { "aboutText", "aboutVersion" }) {
            auto *label = named<QLabel>(dialog, name);
            QVERIFY2(label->sizeHint().width() <= label->width(), name);
        }
        QVERIFY(saveScreenshot(dialog, QStringLiteral("about"), QStringLiteral("kk")));
    }));
}

QTEST_MAIN(TestAbout)
#include "tst_about.moc"
