// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/project.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QDrag>
#include <QFontMetrics>
#include <QHelpEvent>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QTest>
#include <QToolTip>
#include <QTreeWidget>

#include <memory>

namespace {
void hover(QTreeWidget *tree, QTreeWidgetItem *item)
{
    const QPoint center = tree->visualItemRect(item).center();
    QTest::mouseMove(tree->viewport(), center);
    QHelpEvent event(QEvent::ToolTip, center, tree->viewport()->mapToGlobal(center));
    QApplication::sendEvent(tree->viewport(), &event);
}

QWidget *tooltipLabel()
{
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (widget->objectName() == QLatin1String("qtooltip_label") && widget->isVisible())
            return widget;
    }
    return nullptr;
}

void chooseLanguage(MainWindow &window, const QString &code)
{
    auto *menu = window.findChild<QMenu *>("languageMenu");
    clickMenuBarItem(window, menu);
    clickMenuItem(menu, window.findChild<QAction *>("languageAction_" + code));
}

// A shown window, as after a restart; null if it never appeared.
std::unique_ptr<MainWindow> openWindow()
{
    auto window = std::make_unique<MainWindow>();
    window->show();
    if (!QTest::qWaitForWindowExposed(window.get()))
        return nullptr;
    return window;
}

// By the catalog name, which stays the same in every language.
QTreeWidgetItem *groupItem(const MainWindow &window, const QString &name)
{
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        if (tree->topLevelItem(i)->data(0, Qt::UserRole + 1).toString() == name)
            return tree->topLevelItem(i);
    }
    return nullptr;
}

void clickHeading(const MainWindow &window, const QString &name)
{
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QTreeWidgetItem *group = groupItem(window, name);
    tree->scrollToItem(group);
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(group).center());
}
} // namespace

class TestPalette : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanup();
    void showsProtectionPresetsWithTooltips();
    void switchesLanguageAndTheme();
    void textFitsInEveryLanguage();
    void headingClickFoldsAndOpens();
    void doubleClickCountsAsOne();
    void arrowKeysFold();
    void arrowShowsTheState();
    void onlyALeftClickOnTheHeadingFolds();
    void dragsFromBelowAFoldedGroup();
    void foldingSurvivesARestart();
    void foldingSurvivesALanguageChange();
    void hiddenGroupsKeepTheirFolding();
    void unknownFoldedGroupIsIgnored();
    void showsLoadsGroup();
    void providesLoadDragData();
    void loadTextsFitInEveryLanguage();
    void moreGroupOnlyWithEngineeringDetails();
    void placedMorePresetStaysWhenDetailsTurnOff();
    void threePhaseGroupOnlyWhenAsked();
    void threePhaseLoadsJoinTheThreePhaseGroup();
};

void TestPalette::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestPalette::cleanup()
{
    Settings::saveEngineeringDetails(false); // a failed test must not leak the setting
    Settings::saveFoldedGroups({});
}

void TestPalette::showsProtectionPresetsWithTooltips()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 2);
    QTreeWidgetItem *group = tree->topLevelItem(0);
    QCOMPARE(group->text(0), QStringLiteral("Protection"));
    QVERIFY(group->isExpanded());
    const QList<std::pair<QString, QString>> expected{
        { "breaker-2p-c40", "Breaker 2P C40\napartment main" },
        { "switch-disconnector-2p-63",
          "Switch-disconnector 2P 63 A\nmain switch, breaker in floor panel" },
        { "voltage-relay-63", "Voltage relay 63 A\nprotects appliances from surges" },
        { "rcd-2p-40-30", "RCD 40 A 30 mA\nleakage protection" },
        { "breaker-1p-c10", "Breaker 1P C10\nlighting" },
        { "breaker-1p-c16", "Breaker 1P C16\nsockets" },
        { "breaker-1p-c32", "Breaker 1P C32\ncooktop" },
        { "rcbo-c16-30", "RCBO C16 30 mA\nsockets, breaker and RCD in one" },
        { "comb-busbar-1p", "Comb busbar\njoins breaker tops" }
    };
    QCOMPARE(group->childCount(), int(expected.size()));
    for (int i = 0; i < expected.size(); ++i) {
        QTreeWidgetItem *item = group->child(i);
        QCOMPARE(item->data(0, PaletteWidget::PresetIdRole).toString(), expected[i].first);
        QCOMPARE(item->text(0), expected[i].second);
        QVERIFY(!item->icon(0).isNull());
        QCOMPARE(item->icon(0).actualSize(tree->iconSize()), tree->iconSize());
        QVERIFY(tree->viewport()->rect().contains(tree->visualItemRect(item))); // no scrolling
    }
    QTreeWidgetItem *c10 = presetItem(tree, "breaker-1p-c10");
    QVERIFY(c10->toolTip(0).contains("Circuit breaker"));
    QVERIFY(c10->toolTip(0).contains("Turns it off by itself on overload or short circuit."));
    QVERIFY(c10->toolTip(0).contains("Usual wire: 1.5 mm²"));
    QVERIFY(presetItem(tree, "rcd-2p-40-30")->toolTip(0).contains("Residual current device (RCD)"));
    QVERIFY(!presetItem(tree, "rcd-2p-40-30")->toolTip(0).contains("Usual wire"));
    QVERIFY(presetItem(tree, "rcbo-c16-30")->toolTip(0).contains("Usual wire: 2.5 mm²"));
    const QString busbarTip = presetItem(tree, "comb-busbar-1p")->toolTip(0);
    QVERIFY(busbarTip.contains("Comb busbar"));
    QVERIFY(busbarTip.contains("Joins the top terminal of every module it covers."));
    hover(tree, c10);
    QTRY_VERIFY(QToolTip::isVisible());
    QCOMPARE(QToolTip::text(), c10->toolTip(0));
    QWidget *tipLabel = tooltipLabel();
    QVERIFY(tipLabel);
    QVERIFY(saveScreenshot(*tipLabel, "f04", "tooltip"));
    QToolTip::hideText();
    QVERIFY(saveScreenshot(window, "f04", "palette-dark"));
}

void TestPalette::switchesLanguageAndTheme()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);

    chooseLanguage(window, "ru");
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Защита"));
    QTreeWidgetItem *c10 = presetItem(tree, "breaker-1p-c10");
    QCOMPARE(c10->text(0), QStringLiteral("Автомат 1P C10\nосвещение"));
    QVERIFY(c10->toolTip(0).contains("Автоматический выключатель"));
    QVERIFY(c10->toolTip(0).contains("Обычный провод: 1,5 mm²"));
    QVERIFY(saveScreenshot(window, "f04", "palette-ru"));

    chooseLanguage(window, "kk");
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Қорғаныс"));
    QCOMPARE(c10->text(0), QStringLiteral("Автомат 1P C10\nжарықтандыру"));
    QCOMPARE(presetItem(tree, "rcbo-c16-30")->text(0),
             QStringLiteral("Дифавтомат C16 30 mA\nрозеткалар, автомат пен УЗО бірге"));
    QVERIFY(c10->toolTip(0).contains("Әдеттегі сым: 1,5 mm²"));
    QVERIFY(saveScreenshot(window, "f04", "palette-kk"));

    chooseLanguage(window, "en");
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Protection"));

    auto *settingsMenu = window.findChild<QMenu *>("settingsMenu");
    auto *themeMenu = window.findChild<QMenu *>("themeMenu");
    clickMenuBarItem(window, settingsMenu);
    openSubmenu(settingsMenu, themeMenu);
    clickMenuItem(themeMenu, window.findChild<QAction *>("themeAction_light"));
    QCOMPARE(Theme::currentMode(), Theme::Mode::Light);
    QVERIFY(saveScreenshot(window, "f04", "palette-light"));

    clickMenuBarItem(window, settingsMenu);
    openSubmenu(settingsMenu, themeMenu);
    clickMenuItem(themeMenu, window.findChild<QAction *>("themeAction_dark"));
    QCOMPARE(Theme::currentMode(), Theme::Mode::Dark);
}

void TestPalette::textFitsInEveryLanguage()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    for (const QString &code : QStringList{ "ru", "kk", "en" }) {
        chooseLanguage(window, code);
        const QFontMetrics metrics(tree->font());
        QTreeWidgetItem *group = tree->topLevelItem(0);
        for (int i = 0; i < group->childCount(); ++i) {
            QTreeWidgetItem *item = group->child(i);
            const int available = tree->visualItemRect(item).width() - tree->iconSize().width() - 8;
            for (const QString &line : item->text(0).split('\n')) {
                QVERIFY2(metrics.horizontalAdvance(line) <= available,
                         qPrintable(code + ": " + line));
            }
        }
    }
    window.findChild<QAction *>("engineeringDetailsAction")->trigger();
    for (const QString &code : QStringList{ "ru", "kk", "en" }) {
        chooseLanguage(window, code);
        const QFontMetrics metrics(tree->font());
        QTreeWidgetItem *more = tree->topLevelItem(1);
        QCOMPARE(more->childCount(), 4);
        for (int i = 0; i < more->childCount(); ++i) {
            QTreeWidgetItem *item = more->child(i);
            const int available = tree->visualItemRect(item).width() - tree->iconSize().width() - 8;
            for (const QString &line : item->text(0).split('\n')) {
                QVERIFY2(metrics.horizontalAdvance(line) <= available,
                         qPrintable(code + ": " + line));
            }
        }
    }
}

void TestPalette::headingClickFoldsAndOpens()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    QTreeWidgetItem *protection = tree->topLevelItem(0);
    QTreeWidgetItem *loads = tree->topLevelItem(1);
    const auto click = [tree](const QPoint &pos) {
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, pos);
    };

    click(tree->visualItemRect(protection).center());
    QVERIFY(!protection->isExpanded());
    QVERIFY(loads->isExpanded());
    QVERIFY(tree->visualItemRect(protection->child(0)).isEmpty());
    QCOMPARE(tree->visualItemRect(loads).top(), tree->visualItemRect(protection).bottom() + 1);
    QVERIFY(saveScreenshot(window, "tst_palette", "folded"));

    QRect heading = tree->visualItemRect(protection);
    click(QPoint(heading.left() + 5, heading.center().y()));
    QVERIFY(protection->isExpanded());
    heading = tree->visualItemRect(protection);
    click(QPoint(heading.right() - 5, heading.center().y()));
    QVERIFY(!protection->isExpanded());

    click(tree->visualItemRect(loads).center());
    QVERIFY(!loads->isExpanded());
    QVERIFY(tree->viewport()->rect().contains(tree->visualItemRect(protection)));
    QVERIFY(tree->viewport()->rect().contains(tree->visualItemRect(loads)));
    QVERIFY(saveScreenshot(window, "tst_palette", "all-folded"));
}

void TestPalette::doubleClickCountsAsOne()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    QTreeWidgetItem *group = tree->topLevelItem(0);
    const auto doubleClick = [tree, group] {
        const QPoint pos = tree->visualItemRect(group).center();
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, pos);
        QTest::mouseDClick(tree->viewport(), Qt::LeftButton, {}, pos);
        QTest::mouseRelease(tree->viewport(), Qt::LeftButton, {}, pos);
    };

    doubleClick();
    QVERIFY(!group->isExpanded());
    doubleClick();
    QVERIFY(group->isExpanded());
}

void TestPalette::arrowKeysFold()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    QTreeWidgetItem *group = tree->topLevelItem(0);
    tree->setCurrentItem(group);
    QTest::keyClick(tree, Qt::Key_Left);
    QVERIFY(!group->isExpanded());
    QTest::keyClick(tree, Qt::Key_Right);
    QVERIFY(group->isExpanded());
}

void TestPalette::arrowShowsTheState()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    QTreeWidgetItem *group = tree->topLevelItem(0);
    // The left end of the heading; false if it is plain background.
    const auto arrow = [tree, group](QImage &picture) {
        const QImage row = tree->viewport()->grab(tree->visualItemRect(group)).toImage();
        picture = row.copy(0, 0, 14, row.height());
        const QRgb background = row.pixel(row.width() - 1, row.height() / 2);
        for (int y = 0; y < picture.height(); ++y) {
            for (int x = 0; x < picture.width(); ++x) {
                if (picture.pixel(x, y) != background)
                    return true;
            }
        }
        return false;
    };

    for (const Theme::Mode mode : { Theme::Mode::Light, Theme::Mode::Dark }) {
        Theme::apply(mode);
        QCoreApplication::processEvents(); // the widgets take the new palette
        QImage open;
        QImage folded;
        group->setExpanded(true);
        QVERIFY(arrow(open));
        group->setExpanded(false);
        QVERIFY(arrow(folded));
        QVERIFY(open != folded);
        if (mode == Theme::Mode::Light)
            QVERIFY(saveScreenshot(window, "tst_palette", "folded-light"));
    }
    QCOMPARE(group->text(0), QStringLiteral("Protection"));
}

void TestPalette::onlyALeftClickOnTheHeadingFolds()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<PaletteWidget *>("paletteTree");
    QVERIFY(tree);
    QTreeWidgetItem *group = tree->topLevelItem(0);
    QWidget *viewport = tree->viewport();
    const QPoint heading = tree->visualItemRect(group).center();

    QTest::mouseClick(viewport, Qt::RightButton, {}, heading);
    QVERIFY(group->isExpanded());

    const QPoint component = tree->visualItemRect(group->child(0)).center();
    QTest::mousePress(viewport, Qt::LeftButton, {}, heading);
    QTest::mouseMove(viewport, component);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, component);
    QVERIFY(group->isExpanded());
    QVERIFY(!tree->findChild<QDrag *>());
}

void TestPalette::dragsFromBelowAFoldedGroup()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *palette = window.findChild<PaletteWidget *>("paletteTree");
    QVERIFY(palette);
    QWidget *viewport = palette->viewport();
    QTreeWidgetItem *group = palette->topLevelItem(0);
    QTest::mouseClick(viewport, Qt::LeftButton, {}, palette->visualItemRect(group).center());
    QVERIFY(!group->isExpanded());

    const QPoint start = palette->visualItemRect(loadItem(palette, "kettle")).center();
    QTest::mousePress(viewport, Qt::LeftButton, {}, start);
    QTest::mouseMove(viewport, start + QPoint(QApplication::startDragDistance() + 10, 0));
    auto *drag = palette->findChild<QDrag *>();
    QVERIFY(drag);
    QCOMPARE(drag->mimeData()->data(PaletteWidget::LoadMimeType), QByteArray("kettle"));
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, start + QPoint(30, 0));
}

void TestPalette::foldingSurvivesARestart()
{
    std::unique_ptr<MainWindow> window = openWindow();
    QVERIFY(window);
    clickHeading(*window, "Loads");

    window.reset();
    window = openWindow();
    QVERIFY(window);
    QVERIFY(!groupItem(*window, "Loads")->isExpanded());
    QVERIFY(groupItem(*window, "Protection")->isExpanded());
    QCOMPARE(Settings::savedFoldedGroups(), QStringList{ "Loads" });
    clickHeading(*window, "Loads");

    window.reset();
    window = openWindow();
    QVERIFY(window);
    QVERIFY(groupItem(*window, "Loads")->isExpanded());
    QVERIFY(groupItem(*window, "Protection")->isExpanded());
    QCOMPARE(Settings::savedFoldedGroups(), QStringList{});
}

void TestPalette::foldingSurvivesALanguageChange()
{
    std::unique_ptr<MainWindow> window = openWindow();
    QVERIFY(window);
    clickHeading(*window, "Protection");
    chooseLanguage(*window, "ru");
    QVERIFY(!groupItem(*window, "Protection")->isExpanded());
    QCOMPARE(groupItem(*window, "Protection")->text(0), QStringLiteral("Защита"));

    window.reset();
    window = openWindow();
    QVERIFY(window);
    QCOMPARE(groupItem(*window, "Protection")->text(0), QStringLiteral("Защита"));
    QVERIFY(!groupItem(*window, "Protection")->isExpanded());
    QVERIFY(saveScreenshot(*window, "tst_palette", "folded-ru"));
    chooseLanguage(*window, "en");
}

void TestPalette::hiddenGroupsKeepTheirFolding()
{
    const auto verifyFolding = [](const MainWindow &window) {
        QVERIFY(!groupItem(window, "Three-phase")->isExpanded());
        QVERIFY(!groupItem(window, "More")->isExpanded());
        QVERIFY(groupItem(window, "Protection")->isExpanded());
        QVERIFY(groupItem(window, "Loads")->isExpanded());
    };
    std::unique_ptr<MainWindow> window = openWindow();
    QVERIFY(window);
    auto *action = window->findChild<QAction *>("engineeringDetailsAction");
    auto *palette = window->findChild<PaletteWidget *>("paletteTree");
    action->trigger();
    palette->setThreePhase(true);
    clickHeading(*window, "Three-phase");
    clickHeading(*window, "More");

    action->trigger();
    palette->setThreePhase(false);
    QCOMPARE(Settings::savedFoldedGroups(), (QStringList{ "Three-phase", "More" }));
    action->trigger();
    palette->setThreePhase(true);
    verifyFolding(*window);

    window.reset();
    window = openWindow();
    QVERIFY(window);
    window->findChild<PaletteWidget *>("paletteTree")->setThreePhase(true);
    verifyFolding(*window);
}

void TestPalette::unknownFoldedGroupIsIgnored()
{
    Settings::saveFoldedGroups({ "NoSuchGroup" });
    const std::unique_ptr<MainWindow> window = openWindow();
    QVERIFY(window);
    auto *tree = window->findChild<QTreeWidget *>("paletteTree");
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        QVERIFY(tree->topLevelItem(i)->isExpanded());
}

void TestPalette::showsLoadsGroup()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 2);
    QTreeWidgetItem *group = tree->topLevelItem(1);
    QCOMPARE(group->text(0), QStringLiteral("Loads"));
    QVERIFY(group->isExpanded());
    const QList<std::pair<QString, QString>> expected{
        { "ceiling-lamp", "Ceiling lamp\n10 W" },
        { "socket", "Double socket" },
        { "single-socket", "Single socket" },
        { "kettle", "Kettle\n2000 W" },
        { "washing-machine", "Washing machine\n2200 W" },
        { "refrigerator", "Refrigerator\n150 W" },
        { "tv", "TV\n120 W" },
        { "microwave", "Microwave\n1200 W" },
        { "air-conditioner", "Air conditioner\n1000 W" },
        { "water-heater", "Water heater\n2000 W" },
        { "heater", "Electric heater\n2000 W" },
        { "iron", "Iron\n2000 W" },
        { "hair-dryer", "Hair dryer\n1800 W" },
        { "vacuum-cleaner", "Vacuum cleaner\n1400 W" },
        { "oven", "Oven\n3500 W" },
        { "dishwasher", "Dishwasher\n2000 W" },
        { "computer", "Computer\n300 W" },
        { "cooktop", "Electric cooktop\n7000 W" },
        { "floor-heating", "Underfloor heating\n1500 W" }
    };
    QCOMPARE(group->childCount(), int(expected.size()));
    for (int i = 0; i < expected.size(); ++i) {
        QTreeWidgetItem *item = group->child(i);
        QCOMPARE(item->data(0, PaletteWidget::LoadTypeRole).toString(), expected[i].first);
        QCOMPARE(item->data(0, PaletteWidget::PresetIdRole).toString(), QString());
        QCOMPARE(item->text(0), expected[i].second);
        QVERIFY(!item->icon(0).isNull());
    }
    QTreeWidgetItem *kettle = loadItem(tree, "kettle");
    QVERIFY(kettle);
    QVERIFY(kettle->toolTip(0).contains("Kettle"));
    QVERIFY(kettle->toolTip(0).contains("Drop it onto a socket"));
    QVERIFY(!loadItem(tree, "breaker-1p-c10"));
    tree->scrollToItem(group->child(group->childCount() - 1));
    QVERIFY(saveScreenshot(window, "f07", "palette-loads"));
}

void TestPalette::providesLoadDragData()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *palette = window.findChild<PaletteWidget *>("paletteTree");
    QVERIFY(palette);
    QVERIFY(palette->mimeTypes().contains(PaletteWidget::PresetMimeType));
    QVERIFY(palette->mimeTypes().contains(PaletteWidget::LoadMimeType));
    QTreeWidgetItem *item = loadItem(palette, "kettle");
    QVERIFY(item);
    const std::unique_ptr<QMimeData> data(palette->mimeData({ item }));
    QVERIFY(data);
    QCOMPARE(data->data(PaletteWidget::LoadMimeType), QByteArray("kettle"));
    QVERIFY(!data->hasFormat(PaletteWidget::PresetMimeType));

    // As with presets, moving beyond the start distance starts the drag, which the offscreen
    // platform ends at once.
    palette->scrollToItem(item);
    QWidget *viewport = palette->viewport();
    const QPoint start = palette->visualItemRect(item).center();
    QTest::mousePress(viewport, Qt::LeftButton, {}, start);
    QTest::mouseMove(viewport, start + QPoint(QApplication::startDragDistance() + 10, 0));
    auto *drag = palette->findChild<QDrag *>();
    QVERIFY(drag);
    QCOMPARE(drag->mimeData()->data(PaletteWidget::LoadMimeType), QByteArray("kettle"));
    QCOMPARE(drag->supportedActions(), Qt::CopyAction);
    QVERIFY(!drag->pixmap().isNull());
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, start + QPoint(30, 0));
    QVERIFY(window.project().loads().isEmpty());
}

void TestPalette::loadTextsFitInEveryLanguage()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 2);
    const QList<std::pair<QString, QString>> kettleTexts{ { "ru", "Чайник\n2000 Вт" },
                                                          { "kk", "Шәйнек\n2000 Вт" },
                                                          { "en", "Kettle\n2000 W" } };
    for (const auto &[code, kettleText] : kettleTexts) {
        chooseLanguage(window, code);
        QCOMPARE(loadItem(tree, "kettle")->text(0), kettleText);
        const QFontMetrics metrics(tree->font());
        QTreeWidgetItem *group = tree->topLevelItem(1);
        QVERIFY(group->childCount() > 0);
        for (int i = 0; i < group->childCount(); ++i) {
            QTreeWidgetItem *item = group->child(i);
            const int available = tree->visualItemRect(item).width() - tree->iconSize().width() - 8;
            for (const QString &line : item->text(0).split('\n')) {
                QVERIFY2(metrics.horizontalAdvance(line) <= available,
                         qPrintable(code + ": " + line));
            }
        }
    }
}

QTEST_MAIN(TestPalette)
void TestPalette::moreGroupOnlyWithEngineeringDetails()
{
    const QStringList moreIds{ "breaker-1p-b16", "breaker-1p-d16", "rcd-2p-63-100-ac",
                               "rcd-2p-40-30-ac" };
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    auto *action = window.findChild<QAction *>("engineeringDetailsAction");
    QVERIFY(action);
    QVERIFY(!action->isChecked());
    QCOMPARE(tree->topLevelItemCount(), 2);
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Protection"));
    QCOMPARE(tree->topLevelItem(1)->text(0), QStringLiteral("Loads"));
    for (const QString &id : moreIds)
        QVERIFY(!presetItem(tree, id));

    action->trigger();
    QCOMPARE(tree->topLevelItemCount(), 3);
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Protection"));
    QTreeWidgetItem *more = tree->topLevelItem(1);
    QCOMPARE(more->text(0), QStringLiteral("More"));
    QCOMPARE(tree->topLevelItem(2)->text(0), QStringLiteral("Loads"));
    QVERIFY(more->isExpanded());
    QCOMPARE(more->childCount(), int(moreIds.size()));
    for (int i = 0; i < moreIds.size(); ++i) {
        QTreeWidgetItem *item = more->child(i);
        QCOMPARE(item->data(0, PaletteWidget::PresetIdRole).toString(), moreIds[i]);
        QVERIFY(!item->icon(0).isNull());
        QCOMPARE(item->icon(0).actualSize(tree->iconSize()), tree->iconSize());
        QVERIFY(item->text(0).contains(QLatin1Char('\n')));
        QVERIFY(item->toolTip(0).startsWith(QStringLiteral("<b>")));
        QVERIFY(item->toolTip(0).contains(QStringLiteral("</b><br>")));
    }
    QVERIFY(presetItem(tree, "breaker-1p-b16")->toolTip(0).contains("Usual wire"));
    QVERIFY(saveScreenshot(window, "tst_palette", "more"));

    action->trigger();
    QCOMPARE(tree->topLevelItemCount(), 2);
    QCOMPARE(tree->topLevelItem(1)->text(0), QStringLiteral("Loads"));
    for (const QString &id : moreIds)
        QVERIFY(!presetItem(tree, id));
}

void TestPalette::placedMorePresetStaysWhenDetailsTurnOff()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<PaletteWidget *>("paletteTree");
    auto *canvas = window.findChild<CanvasView *>("canvasView");
    QVERIFY(tree);
    QVERIFY(canvas);
    auto *scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
    auto *action = window.findChild<QAction *>("engineeringDetailsAction");
    action->trigger();
    const QPoint slot = viewportPoint(canvas, scene->slotRect(0, 4, 1).center());
    dropPreset(canvas, tree, "breaker-1p-b16", slot);
    QVERIFY(window.project().device(QStringLiteral("d1")));

    action->trigger();
    const PlacedDevice *device = window.project().device(QStringLiteral("d1"));
    QVERIFY(device);
    QCOMPARE(device->parameters["curve"].toString(), QStringLiteral("B"));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, slot);
    auto *curve = window.findChild<QLabel *>("curveValueLabel");
    QVERIFY(curve);
    QVERIFY(curve->isVisible());
    QCOMPARE(curve->text(), QStringLiteral("B"));
}

void TestPalette::threePhaseGroupOnlyWhenAsked()
{
    const QStringList ids{ "breaker-3p-c25",
                           "rcd-4p-40-30",
                           "breaker-3p-c16",
                           "breaker-4p-c25",
                           "switch-disconnector-3p-63",
                           "switch-disconnector-4p-63" };
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<PaletteWidget *>("paletteTree");
    QVERIFY(tree);
    const auto topLevel = [&] {
        QStringList names;
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            names << tree->topLevelItem(i)->text(0);
        return names;
    };
    QCOMPARE(topLevel(), (QStringList{ "Protection", "Loads" }));
    for (const QString &id : ids)
        QVERIFY(!presetItem(tree, id));

    window.findChild<QAction *>("engineeringDetailsAction")->trigger();
    tree->setThreePhase(true);
    QCOMPARE(topLevel(), (QStringList{ "Protection", "Three-phase", "More", "Loads" }));
    QTreeWidgetItem *group = tree->topLevelItem(1);
    QVERIFY(group->isExpanded());
    QCOMPARE(group->childCount(), int(ids.size()) + 2);
    for (int i = 0; i < ids.size(); ++i) {
        QCOMPARE(group->child(i)->data(0, PaletteWidget::PresetIdRole).toString(), ids[i]);
        QVERIFY(!group->child(i)->icon(0).isNull());
    }
    QVERIFY(saveScreenshot(window, "tst_palette", "three-phase"));

    QStringList tooWide;
    for (const QString &code : QStringList{ "ru", "kk", "en" }) {
        chooseLanguage(window, code);
        const QFontMetrics metrics(tree->font());
        for (int i = 0; i < group->childCount(); ++i) {
            QTreeWidgetItem *item = group->child(i);
            const int available = tree->visualItemRect(item).width() - tree->iconSize().width() - 8;
            for (const QString &line : item->text(0).split('\n')) {
                if (metrics.horizontalAdvance(line) > available)
                    tooWide << code + ": " + line;
            }
        }
    }
    QVERIFY2(tooWide.isEmpty(), qPrintable(tooWide.join(u'\n')));

    tree->setThreePhase(false);
    QCOMPARE(topLevel(), (QStringList{ "Protection", "More", "Loads" }));

    // the other call order, and without the engineering details
    window.findChild<QAction *>("engineeringDetailsAction")->trigger();
    QCOMPARE(topLevel(), (QStringList{ "Protection", "Loads" }));
    tree->setThreePhase(true);
    QCOMPARE(topLevel(), (QStringList{ "Protection", "Three-phase", "Loads" }));
    window.findChild<QAction *>("engineeringDetailsAction")->trigger();
    QCOMPARE(topLevel(), (QStringList{ "Protection", "Three-phase", "More", "Loads" }));
    window.findChild<QAction *>("engineeringDetailsAction")->trigger();
    QCOMPARE(topLevel(), (QStringList{ "Protection", "Three-phase", "Loads" }));
}

void TestPalette::threePhaseLoadsJoinTheThreePhaseGroup()
{
    const QStringList loads{ "cooktop-3p", "pump" };
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<PaletteWidget *>("paletteTree");
    QVERIFY(tree);
    for (const QString &id : loads)
        QVERIFY(!loadItem(tree, id));

    tree->setThreePhase(true);
    QTreeWidgetItem *group = tree->topLevelItem(1);
    QCOMPARE(group->text(0), QStringLiteral("Three-phase"));
    QVERIFY(group->childCount() > loads.size());
    const int first = group->childCount() - int(loads.size());
    for (int i = 0; i < loads.size(); ++i) {
        QTreeWidgetItem *item = group->child(first + i);
        QCOMPARE(item->data(0, PaletteWidget::LoadTypeRole).toString(), loads[i]);
        QVERIFY(item->data(0, PaletteWidget::PresetIdRole).toString().isEmpty());
        QVERIFY(!item->icon(0).isNull());
        const std::unique_ptr<QMimeData> data(tree->mimeData({ item }));
        QVERIFY(data);
        QCOMPARE(data->data(PaletteWidget::LoadMimeType), loads[i].toUtf8());
    }
    QCOMPARE(group->child(first)->text(0), QStringLiteral("Three-phase cooktop\n7000 W"));
    QCOMPARE(group->child(first + 1)->text(0), QStringLiteral("Pump motor\n3000 W"));
    tree->scrollToItem(group->child(group->childCount() - 1));
    QVERIFY(saveScreenshot(window, "tst_palette", "three-phase-loads"));

    QStringList tooWide;
    for (const QString &code : QStringList{ "ru", "kk", "en" }) {
        chooseLanguage(window, code);
        const QFontMetrics metrics(tree->font());
        for (int i = first; i < group->childCount(); ++i) {
            QTreeWidgetItem *item = group->child(i);
            const int available = tree->visualItemRect(item).width() - tree->iconSize().width() - 8;
            for (const QString &line : item->text(0).split('\n')) {
                if (metrics.horizontalAdvance(line) > available)
                    tooWide << code + ": " + line;
            }
        }
    }
    QVERIFY2(tooWide.isEmpty(), qPrintable(tooWide.join(u'\n')));

    tree->setThreePhase(false);
    for (const QString &id : loads)
        QVERIFY(!loadItem(tree, id));
}

#include "tst_palette.moc"
