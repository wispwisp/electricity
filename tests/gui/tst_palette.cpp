// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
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

#include <QApplication>
#include <QDrag>
#include <QFontMetrics>
#include <QHelpEvent>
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
} // namespace

class TestPalette : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void showsProtectionPresetsWithTooltips();
    void switchesLanguageAndTheme();
    void textFitsInEveryLanguage();
    void groupStaysExpandedOnDoubleClick();
    void showsLoadsGroup();
    void providesLoadDragData();
    void loadTextsFitInEveryLanguage();
};

void TestPalette::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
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
        { "voltage-relay-63", "Voltage relay 63 A\nprotects appliances from surges" },
        { "rcd-2p-40-30", "RCD 40 A 30 mA\nleakage protection" },
        { "breaker-1p-c10", "Breaker 1P C10\nlighting" },
        { "breaker-1p-c16", "Breaker 1P C16\nsockets" },
        { "breaker-1p-c32", "Breaker 1P C32\ncooktop" },
        { "rcbo-c16-30", "RCBO C16 30 mA\nsockets, breaker and RCD in one" }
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
}

void TestPalette::groupStaysExpandedOnDoubleClick()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    QTreeWidgetItem *group = tree->topLevelItem(0);
    QVERIFY(group);
    QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier,
                       tree->visualItemRect(group).center());
    tree->setCurrentItem(group);
    QTest::keyClick(tree, Qt::Key_Left);
    QVERIFY(group->isExpanded());
    QVERIFY(group->childCount() > 0);
    for (int i = 0; i < group->childCount(); ++i) {
        const QRect rect = tree->visualItemRect(group->child(i));
        QVERIFY(!rect.isEmpty());
        QVERIFY(tree->viewport()->rect().contains(rect));
    }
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
#include "tst_palette.moc"
