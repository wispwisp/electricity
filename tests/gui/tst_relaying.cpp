// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/project.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QLabel>
#include <QMenu>
#include <QPalette>
#include <QStatusBar>
#include <QTest>
#include <QToolBar>
#include <QUndoStack>

#include <memory>

class TestRelaying : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void simulationToolBarHoldsTimeAndSurge();
    void surgeButtonRaisesSupplyForTenSeconds();
    void newDuringSurgeResetsTheToolbar();
    void readoutFollowsLanguageDuringSurge();

private:
    // Clicks the toolbar button of the action.
    void clickToolButton(const char *name);
    [[nodiscard]] QString supplyText() const;
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
};

void TestRelaying::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestRelaying::init()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

void TestRelaying::cleanup()
{
    window.reset();
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestRelaying::clickToolButton(const char *name)
{
    auto *action = named<QAction>(name);
    QVERIFY2(action, name);
    QWidget *button = named<QToolBar>("simulationToolBar")->widgetForAction(action);
    QVERIFY2(button, name);
    QTest::mouseClick(button, Qt::LeftButton);
}

QString TestRelaying::supplyText() const
{
    return named<QLabel>("supplyVoltageLabel")->text();
}

void TestRelaying::simulationToolBarHoldsTimeAndSurge()
{
    auto *simulationBar = named<QToolBar>("simulationToolBar");
    auto *editBar = named<QToolBar>("editToolBar");
    QVERIFY(simulationBar);
    QVERIFY(editBar);
    for (const char *name :
         { "pauseAction", "speed1Action", "speed10Action", "speed60Action", "surgeAction" }) {
        auto *action = named<QAction>(name);
        QVERIFY2(action, name);
        QVERIFY2(simulationBar->widgetForAction(action), name);
        QVERIFY2(!editBar->widgetForAction(action), name);
    }
    QCOMPARE(supplyText(), QStringLiteral("Supply 230 V"));
    auto *surge = named<QAction>("surgeAction");
    QVERIFY(!surge->isChecked());
    QCOMPARE(surge->text(), QStringLiteral("Voltage surge"));
    QVERIFY(saveScreenshot(*window, "f10a", "toolbar"));
}

void TestRelaying::surgeButtonRaisesSupplyForTenSeconds()
{
    clickToolButton("pauseAction");
    clickToolButton("surgeAction");
    Simulation &simulation = window->simulation();
    auto *surge = named<QAction>("surgeAction");
    QVERIFY(simulation.isSurging());
    QCOMPARE(supplyText(), QStringLiteral("Supply 350 V"));
    QVERIFY(surge->isChecked());
    QCOMPARE(named<QLabel>("supplyVoltageLabel")->palette().color(QPalette::WindowText),
             QColor(Qt::red));
    QCOMPARE(window->statusBar()->currentMessage(), QStringLiteral("Voltage surge: 350 V"));
    QVERIFY(saveScreenshot(*window, "f10a", "surge"));

    const double elapsed = simulation.elapsed();
    clickToolButton("surgeAction");
    QVERIFY(surge->isChecked());
    QCOMPARE(simulation.elapsed(), elapsed);
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(!window->isWindowModified());

    simulation.step(10);
    QCOMPARE(supplyText(), QStringLiteral("Supply 230 V"));
    QVERIFY(!surge->isChecked());
    QCOMPARE(window->statusBar()->currentMessage(),
             QStringLiteral("Voltage back to normal: 230 V"));
}

void TestRelaying::newDuringSurgeResetsTheToolbar()
{
    clickToolButton("pauseAction");
    clickToolButton("surgeAction");
    QCOMPARE(supplyText(), QStringLiteral("Supply 350 V"));
    auto *fileMenu = named<QMenu>("fileMenu");
    clickMenuBarItem(*window, fileMenu);
    clickMenuItem(fileMenu, named<QAction>("newAction"));
    QCOMPARE(supplyText(), QStringLiteral("Supply 230 V"));
    QVERIFY(!named<QAction>("surgeAction")->isChecked());
}

void TestRelaying::readoutFollowsLanguageDuringSurge()
{
    clickToolButton("pauseAction");
    clickToolButton("surgeAction");
    auto *languageMenu = named<QMenu>("languageMenu");
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu, named<QAction>("languageAction_ru"));
    QCOMPARE(supplyText(), QStringLiteral("Ввод 350 В"));
    QCOMPARE(named<QAction>("surgeAction")->text(), QStringLiteral("Скачок напряжения"));
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu, named<QAction>("languageAction_en"));
    QCOMPARE(supplyText(), QStringLiteral("Supply 350 V"));
}

QTEST_MAIN(TestRelaying)
#include "tst_relaying.moc"
