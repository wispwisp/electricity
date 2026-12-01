// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/partslistpanel.h"
#include "app/partslisttext.h"
#include "app/settings.h"
#include "core/catalog.h"
#include "core/partslist.h"
#include "core/project.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDate>
#include <QDeadlineTimer>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QHeaderView>
#include <QImage>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPageLayout>
#include <QPainter>
#include <QPdfWriter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSettings>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextTable>
#include <QTimer>

#include <algorithm>
#include <climits>
#include <functional>
#include <map>
#include <memory>
#include <tuple>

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

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void setWireMaterial(Project &project, const QString &from, const QString &to, double section,
                     Material material)
{
    for (const Wire &w : project.wires()) {
        if (w.from == from && w.to == to) {
            Wire wire = w;
            wire.section = section;
            wire.material = material;
            QVERIFY(project.updateWire(wire));
            return;
        }
    }
    QFAIL("no such wire");
}

QByteArray pdfBytes(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("no pdf");
    return file.readAll();
}

PartsTable longTable()
{
    PartsTable table;
    table.header = { u"Item"_s, u"Designation"_s, u"Modules"_s, u"Quantity"_s,
                     u"Unit"_s, u"Model"_s,       u"Article"_s };
    for (int n = 1; n <= 150; ++n)
        table.rows.append({ u"Row %1"_s.arg(n), u""_s, u""_s, u"1"_s, u"pcs"_s, u""_s, u""_s });
    return table;
}

} // namespace

class TestPartsList : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();
    void tableTexts();
    void anyBrandDropsProductColumns();
    void aluminiumTexts();
    void russianTexts();
    void documentHasTitleAndRows();
    void pdfIsA4();
    void pdfScalesEvenly();
    void longListContinuesOnNextPages();
    void documentIsBlackOnWhiteInDarkTheme();
    void dockOpensFromViewMenu();
    void sharesBottomWithResults();
    void followsTheDesign();
    void brandChoiceShowsProducts();
    void brandIsRemembered();
    void itemColumnShowsWholeTexts();
    void brandColumnsVisibleWithoutScrolling();
    void enclosureModulesAgree();
    void saveCsvByDialog();
    void savePdfByDialog();
    void anyBrandCsvHasNoProductColumns();
    void russianCsvUsesDecimalComma();
    void exportNameKeepsDottedProjectName();
    void failedWriteShowsMessage();
    void dockTranslates();
    void scenarioTutorialPanel();
    void showsBusbarAndNewProductRows();

private:
    void createWindow();
    void turnDetailsOn();
    void openPartsList();
    void relayPanelInWindow();
    // the table row whose Designation is this; -1 if none
    [[nodiscard]] int rowWith(const QString &designation) const;
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }
    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    static std::unique_ptr<Project> panel()
    {
        auto project = std::make_unique<Project>(embeddedCatalog());
        addRelayTutorialPanel(*project);
        addTutorialLoads(*project);
        return project;
    }
    // The wire rows from the project's wires with no load end, as the table shows them.
    static QList<QStringList> wireRows(const Project &p, const QLocale &locale,
                                       const QStringList &colours);
    // The EKF table's rows for the project panel(), as the table shows them in English.
    static QList<QStringList> ekfRows(const Project &p);
    QTemporaryDir folder;
    QTemporaryDir qtSettings;
};

void TestPartsList::initTestCase()
{
    useTemporarySettings();
    // Qt's file dialog keeps its own state in the native settings, which stay out of the user's.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, qtSettings.path());
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestPartsList::cleanup()
{
    window.reset();
    Settings::saveEngineeringDetails(false);
    Settings::savePartsListBrand(QString());
    installLanguage(Language::English);
}

QList<QStringList> TestPartsList::wireRows(const Project &p, const QLocale &locale,
                                           const QStringList &colours)
{
    std::map<std::tuple<double, int>, double> lengths;
    for (const Wire &w : p.wires()) {
        if (p.load(terminalObject(w.from)) || p.load(terminalObject(w.to)))
            continue;
        lengths[{ w.section, static_cast<int>(w.conductor) }] += w.length;
    }
    QList<QStringList> rows;
    for (const auto &[key, length] : lengths) {
        const auto &[section, conductor] = key;
        rows.append({ u"Wire %1 mm², %2"_s.arg(locale.toString(section), colours.at(conductor)),
                      u""_s, u""_s, locale.toString(length, 'f', 1), u"m"_s, u""_s, u""_s });
    }
    return rows;
}

QList<QStringList> TestPartsList::ekfRows(const Project &p)
{
    QList<QStringList> rows{
        { u"Enclosure, 12 modules, with N and PE bars"_s, u""_s, u"12"_s, u"1"_s, u"pcs"_s,
          u"ЩРН-П-12 IP41 PROXIMA EKF"_s, u"pb40-n-12"_s },
        { u"Circuit breaker 2P C40"_s, u"QF1"_s, u"2"_s, u"1"_s, u"pcs"_s, u"ВА 47-63N 2P C40"_s,
          u"M634240C"_s },
        { u"Voltage relay 1P+N 63 A"_s, u"KV1"_s, u"2"_s, u"1"_s, u"pcs"_s, u"MRVA 63A"_s,
          u"MRVA-63A-v2"_s },
        { u"Residual current device (RCD) 2P 40 A, 30 mA, type A"_s, u"QD1"_s, u"2"_s, u"1"_s,
          u"pcs"_s, u"ВД-100N 2P 40A 30mA тип A"_s, u"E1026MA4030"_s },
        { u"Circuit breaker 1P C10"_s, u"QF2"_s, u"1"_s, u"1"_s, u"pcs"_s, u"ВА 47-63N 1P C10"_s,
          u"M634110C"_s },
        { u"Circuit breaker 1P C16"_s, u"QF3, QF4"_s, u"1"_s, u"2"_s, u"pcs"_s,
          u"ВА 47-63N 1P C16"_s, u"M634116C"_s },
        { u"Ceiling lamp, 10 W"_s, u""_s, u""_s, u"2"_s, u"pcs"_s, u""_s, u""_s },
        { u"Double socket"_s, u""_s, u""_s, u"4"_s, u"pcs"_s,
          u"Минск Розетка 2-местная СП с заземлением 16А белая с защ. штор. EKF"_s,
          u"ERR16-128-100"_s },
        { u"Cable 3×1.5 mm²"_s, u""_s, u""_s, u"30.0"_s, u"m"_s, u""_s, u""_s },
        { u"Cable 3×2.5 mm²"_s, u""_s, u""_s, u"60.0"_s, u"m"_s, u""_s, u""_s },
    };
    rows += wireRows(p, QLocale(QLocale::English), { u"brown"_s, u"blue"_s, u"yellow-green"_s });
    return rows;
}

void TestPartsList::tableTexts()
{
    const auto p = panel();
    const PartsTable table = partsTable(*p, partsList(*p, u"EKF"_s), true);
    QCOMPARE(table.header,
             (QStringList{ u"Item"_s, u"Designation"_s, u"Modules"_s, u"Quantity"_s, u"Unit"_s,
                           u"Model"_s, u"Article"_s }));
    const QList<QStringList> expected = ekfRows(*p);
    QCOMPARE(table.rows, expected);
    QCOMPARE(table.rows.at(10).first(), u"Wire 6 mm², brown"_s);
}

void TestPartsList::anyBrandDropsProductColumns()
{
    const auto p = panel();
    const PartsTable table = partsTable(*p, partsList(*p, u""_s), false);
    QCOMPARE(table.header.size(), 5);
    for (const QStringList &row : table.rows)
        QCOMPARE(row.size(), 5);
}

void TestPartsList::aluminiumTexts()
{
    const auto p = panel();
    setWireMaterial(*p, u"l1:L"_s, u"l2:L"_s, 2.5, Material::Aluminium);
    setWireMaterial(*p, u"l1:N"_s, u"l2:N"_s, 2.5, Material::Aluminium);
    setWireMaterial(*p, u"l1:PE"_s, u"l2:PE"_s, 2.5, Material::Aluminium);
    setWireMaterial(*p, u"supply:L"_s, u"d1:1"_s, 10, Material::Aluminium);
    const PartsTable table = partsTable(*p, partsList(*p, u""_s), false);
    QStringList items;
    for (const QStringList &row : table.rows)
        items << row.first();
    QVERIFY(items.contains(u"Cable 3×2.5 mm², aluminium"_s));
    QVERIFY(items.contains(u"Wire 10 mm², brown, aluminium"_s));
}

void TestPartsList::russianTexts()
{
    installLanguage(Language::Russian);
    const auto p = panel();
    const PartsTable table = partsTable(*p, partsList(*p, u"EKF"_s), true);
    QVERIFY(table.header.first().startsWith(u"Наименование"_s));
    QStringList items;
    for (const QStringList &row : table.rows)
        items << row.first();
    QVERIFY(items.contains(u"Корпус щита на 12 модулей с шинами N и PE"_s));
    QVERIFY(items.contains(u"Потолочный светильник, 10 Вт"_s));
    QVERIFY(table.rows.contains(
            QStringList{ u"Кабель 3×1,5 mm²"_s, u""_s, u""_s, u"30,0"_s, u"м"_s, u""_s, u""_s }));
    QVERIFY(std::ranges::any_of(
            items, [](const QString &i) { return i.startsWith(u"Провод 6 mm², коричневый"_s); }));
}

void TestPartsList::documentHasTitleAndRows()
{
    const auto p = panel();
    const PartsTable table = partsTable(*p, partsList(*p, u"EKF"_s), true);
    const QString text = partsListDocument(u"Flat 12"_s, u"EKF"_s, table)->toPlainText();
    QVERIFY(text.contains(u"Parts list"_s));
    QVERIFY(text.contains(u"Project: Flat 12"_s));
    QVERIFY(text.contains(u"Brand: EKF"_s));
    QVERIFY(text.contains(
            u"Date: "_s
            + QLocale(QLocale::English).toString(QDate::currentDate(), QLocale::ShortFormat)));
    QVERIFY(text.contains(u"ВА 47-63N 2P C40"_s));
    const QString noBrand = partsListDocument(u"Flat 12"_s, u""_s, table)->toPlainText();
    QVERIFY(!noBrand.contains(u"Brand:"_s));
}

void TestPartsList::pdfIsA4()
{
    const auto p = panel();
    const auto doc = partsListDocument(u"Flat 12"_s, u"EKF"_s,
                                       partsTable(*p, partsList(*p, u"EKF"_s), true));
    const QString path = folder.filePath(u"list.pdf"_s);
    QCOMPARE(writePartsListPdf(path, *doc), QString());
    const QByteArray bytes = pdfBytes(path);
    QVERIFY(bytes.startsWith("%PDF"));
    const QRegularExpression box(uR"(/MediaBox \[0 0 ([\d.]+) ([\d.]+)\])"_s);
    const auto match = box.match(QString::fromLatin1(bytes));
    QVERIFY(match.hasMatch());
    QVERIFY(qAbs(match.captured(1).toDouble() - 595.28) < 1);
    QVERIFY(qAbs(match.captured(2).toDouble() - 841.89) < 1);
}

void TestPartsList::pdfScalesEvenly()
{
    const auto p = panel();
    const auto doc = partsListDocument(u"Flat 12"_s, u"EKF"_s,
                                       partsTable(*p, partsList(*p, u"EKF"_s), true));
    QCOMPARE(writePartsListPdf(folder.filePath(u"even.pdf"_s), *doc), QString());
    QPdfWriter writer(nullptr);
    writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait,
                                     QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter));
    const QSizeF area = writer.pageLayout().paintRectPoints().size();
    QVERIFY(qAbs(doc->pageSize().width() - area.width()) < 0.5);
    QVERIFY(qAbs(doc->pageSize().height() - area.height()) < 0.5);
}

void TestPartsList::longListContinuesOnNextPages()
{
    const auto doc = partsListDocument(u"Long"_s, u"EKF"_s, longTable());
    const QString path = folder.filePath(u"long.pdf"_s);
    QCOMPARE(writePartsListPdf(path, *doc), QString());
    const QRegularExpression page(uR"(/Type\s*/Page[^s])"_s);
    const QString text = QString::fromLatin1(pdfBytes(path));
    qsizetype pages = 0;
    for (auto it = page.globalMatch(text); it.hasNext(); it.next())
        ++pages;
    QVERIFY2(pages >= 3, qPrintable(QString::number(pages)));

    QTextTable *table = nullptr;
    for (QTextFrame *frame : doc->rootFrame()->childFrames()) {
        table = qobject_cast<QTextTable *>(frame);
        if (table)
            break;
    }
    QVERIFY(table);
    QCOMPARE(table->format().headerRowCount(), 1);
}

void TestPartsList::documentIsBlackOnWhiteInDarkTheme()
{
    clearSettings();
    setupApplication(*qApp);
    const auto p = panel();
    const auto doc = partsListDocument(u"Flat 12"_s, u"EKF"_s,
                                       partsTable(*p, partsList(*p, u"EKF"_s), true));
    QImage image(doc->size().toSize(), QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    doc->drawContents(&painter);
    painter.end();
    qint64 sum = 0;
    qint64 count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb px = image.pixel(x, y);
            if (px != qRgb(255, 255, 255)) {
                sum += qGray(px);
                ++count;
            }
        }
    }
    QVERIFY(count >= 100);
    QVERIFY2(sum / count <= 64, qPrintable(QString::number(sum / count)));
}

void TestPartsList::createWindow()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = named<CanvasView>("canvasView");
    QVERIFY(canvas);
}

void TestPartsList::turnDetailsOn()
{
    auto *settingsMenu = named<QMenu>("settingsMenu");
    clickMenuBarItem(*window, settingsMenu);
    // By keyboard: the offscreen mouse leaves a menu ignoring clicks that come where the last
    // test's was.
    QTest::keyClick(settingsMenu, Qt::Key_Down);
    QTest::keyClick(settingsMenu, Qt::Key_Down);
    QCOMPARE(settingsMenu->activeAction(), named<QAction>("engineeringDetailsAction"));
    QTest::keyClick(settingsMenu, Qt::Key_Return);
    // The closed menu stays the active window offscreen, and then no field can take the focus.
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

void TestPartsList::openPartsList()
{
    auto *viewMenu = named<QMenu>("viewMenu");
    clickMenuBarItem(*window, viewMenu);
    // By keyboard, like turnDetailsOn: a click on the item the last test clicked is ignored.
    auto *action = named<QAction>("partsListAction");
    for (int i = 0; i < 5 && viewMenu->activeAction() != action; ++i)
        QTest::keyClick(viewMenu, Qt::Key_Down);
    QCOMPARE(viewMenu->activeAction(), action);
    QTest::keyClick(viewMenu, Qt::Key_Return);
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

void TestPartsList::relayPanelInWindow()
{
    createWindow();
    addRelayTutorialPanel(window->project());
    addTutorialLoads(window->project());
}

int TestPartsList::rowWith(const QString &designation) const
{
    auto *table = named<QTableWidget>("partsTable");
    for (int row = 0; row < table->rowCount(); ++row) {
        if (table->item(row, 1)->text() == designation)
            return row;
    }
    return -1;
}

void TestPartsList::dockOpensFromViewMenu()
{
    createWindow();
    auto *dock = named<QDockWidget>("partsListDock");
    auto *action = named<QAction>("partsListAction");
    QVERIFY(dock && action);
    QVERIFY(!dock->isVisible());
    QVERIFY(action->isVisible());

    openPartsList();
    QVERIFY(dock->isVisible());
    QVERIFY(action->isChecked());
    QCOMPARE(dock->windowTitle(), u"Parts list"_s);
    QVERIFY(saveScreenshot(*window, "f13-dock", "1"));

    auto *close = dock->findChild<QAbstractButton *>(u"qt_dockwidget_closebutton"_s);
    QVERIFY(close && close->isVisible());
    QTest::mouseClick(close, Qt::LeftButton);
    QVERIFY(!dock->isVisible());
    QVERIFY(!action->isChecked());
}

void TestPartsList::sharesBottomWithResults()
{
    createWindow();
    turnDetailsOn();
    openPartsList();
    auto *parts = named<QDockWidget>("partsListDock");
    auto *results = named<QDockWidget>("resultsDock");
    QVERIFY(window->tabifiedDockWidgets(parts).contains(results));
    QVERIFY(!parts->visibleRegion().isEmpty());
    QVERIFY(results->visibleRegion().isEmpty());
}

void TestPartsList::followsTheDesign()
{
    relayPanelInWindow();
    openPartsList();
    QVERIFY(named<QDockWidget>("partsListDock")->isVisible());
    auto *table = named<QTableWidget>("partsTable");
    int row = rowWith(u"QF3, QF4"_s);
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, 0)->text(), u"Circuit breaker 1P C16"_s);

    const QString id
            = window->project().addDevice(deviceFromPreset(preset(u"breaker-1p-c16"_s), 0, 9));
    QVERIFY(!id.isEmpty());
    row = rowWith(u"QF3, QF4, QF5"_s);
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, 3)->text(), u"3"_s);

    QVERIFY(window->project().removeDevice(id));
    row = rowWith(u"QF3, QF4"_s);
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, 3)->text(), u"2"_s);
}

void TestPartsList::brandChoiceShowsProducts()
{
    relayPanelInWindow();
    openPartsList();
    QVERIFY(named<QDockWidget>("partsListDock")->isVisible());
    auto *table = named<QTableWidget>("partsTable");
    chooseComboItem(named<QComboBox>("brandCombo"), u"EKF"_s);
    int row = rowWith(u"QF1"_s);
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, 5)->text(), u"ВА 47-63N 2P C40"_s);
    QCOMPARE(table->item(row, 6)->text(), u"M634240C"_s);
    QVERIFY(saveScreenshot(*window, "f13-ekf", "1"));

    chooseComboItem(named<QComboBox>("brandCombo"), u"IEK"_s);
    row = rowWith(u"KV1"_s);
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, 5)->text(), u""_s);
}

void TestPartsList::itemColumnShowsWholeTexts()
{
    relayPanelInWindow();
    openPartsList();
    chooseComboItem(named<QComboBox>("brandCombo"), u"EKF"_s);
    auto *table = named<QTableWidget>("partsTable");
    const int row = rowWith(u"QD1"_s);
    QVERIFY(row >= 0);
    const QString text = table->item(row, 0)->text();
    QVERIFY(text.startsWith(u"Residual current device"_s));
    const int width = table->columnWidth(0) - 8;
    const int needed = table->fontMetrics()
                               .boundingRect(QRect(0, 0, width, INT_MAX), Qt::TextWordWrap, text)
                               .height();
    QVERIFY2(needed <= table->rowHeight(row),
             qPrintable(u"%1 > %2"_s.arg(needed).arg(table->rowHeight(row))));
    QVERIFY(table->horizontalHeader()->sectionResizeMode(0) != QHeaderView::Stretch);
}

void TestPartsList::brandColumnsVisibleWithoutScrolling()
{
    createWindow();
    window->resize(1280, 800);
    addRelayTutorialPanel(window->project());
    addTutorialLoads(window->project());
    openPartsList();
    chooseComboItem(named<QComboBox>("brandCombo"), u"EKF"_s);
    auto *table = named<QTableWidget>("partsTable");
    QCOMPARE(table->horizontalScrollBar()->maximum(), 0);
    QVERIFY(table->columnViewportPosition(6) + table->columnWidth(6) <= table->viewport()->width());
}

void TestPartsList::enclosureModulesAgree()
{
    auto enclosureItem = [] {
        Project p(embeddedCatalog());
        p.setEnclosure(u"enclosure-24"_s);
        return partsTable(p, partsList(p, QString()), false).rows.first().first();
    };
    QCOMPARE(enclosureItem(), u"Enclosure, 24 modules, with N and PE bars"_s);
    installLanguage(Language::Russian);
    QCOMPARE(enclosureItem(), u"Корпус щита на 24 модуля с шинами N и PE"_s);
}

void TestPartsList::brandIsRemembered()
{
    createWindow();
    openPartsList();
    chooseComboItem(named<QComboBox>("brandCombo"), u"Chint"_s);
    window.reset();
    createWindow();
    QCOMPARE(named<QComboBox>("brandCombo")->currentText(), u"Chint"_s);

    window.reset();
    Settings::savePartsListBrand(u"Nobody"_s);
    createWindow();
    QCOMPARE(named<QComboBox>("brandCombo")->currentText(), u"Any brand"_s);
}

void TestPartsList::saveCsvByDialog()
{
    relayPanelInWindow();
    openPartsList();
    chooseComboItem(named<QComboBox>("brandCombo"), u"EKF"_s);
    const bool modified = window->isWindowModified();
    const QString path = folder.filePath(u"list.csv"_s);
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) { typeInFileDialog(dialog, path); },
            [&] { QTest::mouseClick(named<QPushButton>("saveCsvButton"), Qt::LeftButton); },
            "exportCsvDialog"));
    const QByteArray bytes = readAll(path);
    QVERIFY(bytes.startsWith("\xEF\xBB\xBF"));
    const QStringList lines = QString::fromUtf8(bytes.mid(3)).split(u"\r\n"_s);
    QCOMPARE(lines.value(0), u"Item;Designation;Modules;Quantity;Unit;Model;Article"_s);
    QVERIFY(lines.contains(u"Circuit breaker 2P C40;QF1;2;1;pcs;ВА 47-63N 2P C40;M634240C"_s));
    QVERIFY(lines.contains(u"Cable 3×1.5 mm²;;;30.0;m;;"_s));
    QCOMPARE(window->isWindowModified(), modified);
}

void TestPartsList::savePdfByDialog()
{
    relayPanelInWindow();
    openPartsList();
    chooseComboItem(named<QComboBox>("brandCombo"), u"EKF"_s);
    const bool modified = window->isWindowModified();
    const QString path = folder.filePath(u"dialog.pdf"_s);
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) { typeInFileDialog(dialog, path); },
            [&] { QTest::mouseClick(named<QPushButton>("savePdfButton"), Qt::LeftButton); },
            "exportPdfDialog"));
    QVERIFY(readAll(path).startsWith("%PDF"));
    QCOMPARE(window->isWindowModified(), modified);
}

void TestPartsList::anyBrandCsvHasNoProductColumns()
{
    relayPanelInWindow();
    const QString path = folder.filePath(u"any.csv"_s);
    QVERIFY(named<PartsListPanel>("partsListPanel")->saveCsv(path));
    const QStringList lines = QString::fromUtf8(readAll(path).mid(3)).split(u"\r\n"_s);
    QCOMPARE(lines.value(0), u"Item;Designation;Modules;Quantity;Unit"_s);
}

void TestPartsList::russianCsvUsesDecimalComma()
{
    relayPanelInWindow();
    installLanguage(Language::Russian);
    const QString path = folder.filePath(u"ru.csv"_s);
    QVERIFY(named<PartsListPanel>("partsListPanel")->saveCsv(path));
    const QString text = QString::fromUtf8(readAll(path));
    QVERIFY2(text.contains(u"Кабель 3×1,5 mm²;;;30,0;м"_s), qPrintable(text));
}

void TestPartsList::exportNameKeepsDottedProjectName()
{
    relayPanelInWindow();
    const QString project = folder.filePath(u"ул. Абая 10.panel"_s);
    auto *fileMenu = named<QMenu>("fileMenu");
    QVERIFY(onModal<QFileDialog>([&](QFileDialog &dialog) { typeInFileDialog(dialog, project); },
                                 [&] {
                                     clickMenuBarItem(*window, fileMenu);
                                     clickMenuItem(fileMenu, named<QAction>("saveAsAction"));
                                 }));
    QVERIFY(QFile::exists(project));

    openPartsList();
    QString suggested;
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) { suggested = dialog.selectedFiles().value(0); },
            [&] { QTest::mouseClick(named<QPushButton>("saveCsvButton"), Qt::LeftButton); },
            "exportCsvDialog"));
    QVERIFY2(suggested.endsWith(u"ул. Абая 10 - parts list.csv"_s), qPrintable(suggested));

    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) {
                typeInFileDialog(dialog, folder.filePath(u"ул. Абая 10"_s));
            },
            [&] { QTest::mouseClick(named<QPushButton>("saveCsvButton"), Qt::LeftButton); },
            "exportCsvDialog"));
    QVERIFY(QFile::exists(folder.filePath(u"ул. Абая 10.csv"_s)));
}

void TestPartsList::failedWriteShowsMessage()
{
    relayPanelInWindow();
    QString text;
    bool saved = true;
    QVERIFY(onModal<QMessageBox>(
            [&](QMessageBox &box) {
                text = box.text();
                if (auto *ok = box.button(QMessageBox::Ok))
                    QTest::mouseClick(ok, Qt::LeftButton);
            },
            [&] {
                saved = named<PartsListPanel>("partsListPanel")
                                ->saveCsv(u"/nonexistent-dir/x.csv"_s);
            },
            "exportErrorBox"));
    QVERIFY(!saved);
    QVERIFY2(text.startsWith(u"Can't save x.csv:"_s), qPrintable(text));
}

void TestPartsList::dockTranslates()
{
    createWindow();
    openPartsList();
    auto *languageMenu = named<QMenu>("languageMenu");
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu, named<QAction>("languageAction_ru"));
    QCOMPARE(named<QDockWidget>("partsListDock")->windowTitle(), u"Список материалов"_s);
    QCOMPARE(named<QComboBox>("brandCombo")->itemText(0), u"Любой производитель"_s);
    QCOMPARE(named<QTableWidget>("partsTable")->horizontalHeaderItem(0)->text(), u"Наименование"_s);
}

void TestPartsList::scenarioTutorialPanel()
{
    const auto expectedProject = panel();
    relayPanelInWindow();
    openPartsList();
    auto *table = named<QTableWidget>("partsTable");
    auto *brand = named<QComboBox>("brandCombo");
    auto tableRows = [&] {
        QList<QStringList> rows;
        for (int r = 0; r < table->rowCount(); ++r) {
            QStringList row;
            for (int c = 0; c < table->columnCount(); ++c)
                row << table->item(r, c)->text();
            rows.append(row);
        }
        return rows;
    };
    auto deviceRowsHaveProducts = [&](bool all) {
        for (int r = 0; r < table->rowCount(); ++r) {
            if (table->item(r, 1)->text().isEmpty())
                continue;
            const bool has
                    = !table->item(r, 5)->text().isEmpty() && !table->item(r, 6)->text().isEmpty();
            if (all ? !has : (has == (table->item(r, 1)->text() == u"KV1"_s)))
                return false;
        }
        return true;
    };

    // 1. Any brand
    QCOMPARE(brand->currentText(), u"Any brand"_s);
    QList<QStringList> expected = ekfRows(*expectedProject);
    for (QStringList &row : expected)
        row[5] = row[6] = u""_s;
    QCOMPARE(tableRows(), expected);
    QVERIFY(saveScreenshot(*window, "f13-scenario", "1-any"));

    // 2. EKF
    chooseComboItem(brand, u"EKF"_s);
    QVERIFY(deviceRowsHaveProducts(true));
    QVERIFY(saveScreenshot(*window, "f13-scenario", "2-ekf"));

    // 3. IEK: only KV1 has no product
    chooseComboItem(brand, u"IEK"_s);
    QVERIFY(deviceRowsHaveProducts(false));
    QCOMPARE(table->item(rowWith(u"KV1"_s), 5)->text(), u""_s);
    QCOMPARE(table->item(rowWith(u"QF3, QF4"_s), 6)->text(), u"MVA20-1-016-C"_s);

    // 4. Delete Socket 4 with the Delete key
    auto *scene = qobject_cast<EditorScene *>(canvas->scene());
    const PlacedLoad *socket = window->project().load(u"l6"_s);
    QVERIFY(socket);
    const LoadType *type = window->project().catalog().loadType(socket->type);
    const QPointF centre = QRectF(window->project().loadPosition(*socket), type->size).center();
    canvas->centerOn(centre);
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, viewportPoint(canvas, centre));
    QCOMPARE(scene->selectedLoadId(), u"l6"_s);
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!window->project().load(u"l6"_s));
    auto itemRow = [&](const QString &item) {
        for (int r = 0; r < table->rowCount(); ++r) {
            if (table->item(r, 0)->text() == item)
                return r;
        }
        return -1;
    };
    int row = itemRow(u"Cable 3×2.5 mm²"_s);
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, 3)->text(), u"45.0"_s);
    row = itemRow(u"Double socket"_s);
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, 3)->text(), u"3"_s);
    QVERIFY(saveScreenshot(*window, "f13-scenario", "4-deleted"));

    // 5. Save both
    const QString csv = folder.filePath(u"scenario.csv"_s);
    const QString pdf = folder.filePath(u"scenario.pdf"_s);
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) { typeInFileDialog(dialog, csv); },
            [&] { QTest::mouseClick(named<QPushButton>("saveCsvButton"), Qt::LeftButton); },
            "exportCsvDialog"));
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) { typeInFileDialog(dialog, pdf); },
            [&] { QTest::mouseClick(named<QPushButton>("savePdfButton"), Qt::LeftButton); },
            "exportPdfDialog"));
    const QByteArray csvBytes = readAll(csv);
    QVERIFY(csvBytes.startsWith("\xEF\xBB\xBF"));
    const QStringList lines = QString::fromUtf8(csvBytes.mid(3)).split(u"\r\n"_s);
    QCOMPARE(lines.value(0), u"Item;Designation;Modules;Quantity;Unit;Model;Article"_s);
    QVERIFY(std::ranges::any_of(lines, [](const QString &l) {
        return l.startsWith(u"Circuit breaker 2P C40;QF1;2;1;pcs;"_s) && !l.endsWith(u";;"_s);
    }));
    QVERIFY(std::ranges::any_of(lines, [](const QString &l) {
        return l.startsWith(u"Circuit breaker 1P C16;QF3, QF4;"_s)
                && l.endsWith(u";MVA20-1-016-C"_s);
    }));
    const auto iekSocket
            = std::ranges::find_if(window->project().catalog().products, [](const Product &p) {
                  return p.brand == u"IEK"_s && p.type == u"socket"_s;
              });
    QVERIFY(iekSocket != window->project().catalog().products.end());
    QVERIFY(lines.contains(u"Double socket;;;3;pcs;"_s + iekSocket->model + u';'
                           + iekSocket->article));
    QVERIFY(lines.contains(u"Cable 3×2.5 mm²;;;45.0;m;;"_s));
    const QByteArray pdfData = readAll(pdf);
    QVERIFY(pdfData.startsWith("%PDF"));
    const QRegularExpression box(uR"(/MediaBox \[0 0 ([\d.]+) ([\d.]+)\])"_s);
    const auto match = box.match(QString::fromLatin1(pdfData));
    QVERIFY(match.hasMatch());
    QVERIFY(qAbs(match.captured(1).toDouble() - 595.28) < 1);
    QVERIFY(qAbs(match.captured(2).toDouble() - 841.89) < 1);

    // 6. The brand survives a restart
    window.reset();
    createWindow();
    QCOMPARE(named<QComboBox>("brandCombo")->currentText(), u"IEK"_s);

    // 7. Russian and Kazakh, with the panel
    addRelayTutorialPanel(window->project());
    addTutorialLoads(window->project());
    openPartsList();
    auto *languageMenu = named<QMenu>("languageMenu");
    auto *dock = named<QDockWidget>("partsListDock");
    QVERIFY(dock->isVisible());
    table = named<QTableWidget>("partsTable");
    auto qd1Item = [&] { return table->item(rowWith(u"QD1"_s), 0)->text(); };
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu, named<QAction>("languageAction_ru"));
    QTRY_COMPARE(dock->windowTitle(), u"Список материалов"_s);
    QCOMPARE(qd1Item(), u"Устройство защитного отключения (УЗО) 2P 40 A, 30 мА, тип A"_s);
    QTest::qWait(50); // the layout follows the new texts on the next event loop turn
    QVERIFY(saveScreenshot(*window, "f13-scenario", "7-ru"));
    clickMenuBarItem(*window, languageMenu);
    clickMenuItem(languageMenu, named<QAction>("languageAction_kk"));
    QTRY_COMPARE(dock->windowTitle(), u"Материалдар тізімі"_s);
    const QString kazakh = QCoreApplication::translate("Catalog", "Residual current device (RCD)")
            + u" 2P 40 A, "_s + QCoreApplication::translate("EventText", "%1 mA").arg(30) + u", "_s
            + QCoreApplication::translate("PartsListText", "type %1").arg(u"A"_s);
    QVERIFY(!kazakh.startsWith(u"Residual"_s));
    QCOMPARE(qd1Item(), kazakh);
    QTest::qWait(50);
    QVERIFY(saveScreenshot(*window, "f13-scenario", "7-kk"));
}

void TestPartsList::showsBusbarAndNewProductRows()
{
    relayPanelInWindow();
    Project &project = window->project();
    // The two jumpers on QF2 to QF4 give way to a 3-module busbar over them.
    for (const Wire &w : QList<Wire>(project.wires())) {
        if (w.from == u"d3:1"_s || w.from == u"d4:1"_s)
            QVERIFY(project.removeWire(w.id));
    }
    QVERIFY(!project.addBusbar(Busbar{ {}, u"comb-1p"_s, 0, 6, 3 }).isEmpty());
    openPartsList();
    chooseComboItem(named<QComboBox>("brandCombo"), u"EKF"_s);
    auto *table = named<QTableWidget>("partsTable");
    auto rowOf = [&](const QString &item) {
        for (int r = 0; r < table->rowCount(); ++r) {
            if (table->item(r, 0)->text() == item)
                return r;
        }
        return -1;
    };

    // What EKF sells, from the catalog
    const Product *enclosure = nullptr;
    const Product *comb = nullptr;
    for (const Product &p : project.catalog().products) {
        if (p.brand != u"EKF"_s)
            continue;
        if (!enclosure && p.type == u"enclosure-12"_s)
            enclosure = &p;
        if (p.type == u"comb-1p"_s && p.parameters.value("modules").toInt() >= 3
            && (!comb
                || p.parameters.value("modules").toInt()
                        < comb->parameters.value("modules").toInt()))
            comb = &p;
    }
    QVERIFY(enclosure && comb);

    int row = rowOf(u"Comb busbar, 3 modules"_s);
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, 3)->text(), u"1"_s);
    QCOMPARE(table->item(row, 5)->text(), comb->model);
    QCOMPARE(table->item(row, 6)->text(), comb->article);
    const int enclosureRow = rowOf(u"Enclosure, 12 modules, with N and PE bars"_s);
    QVERIFY(enclosureRow >= 0);
    QVERIFY(enclosureRow < row);
    QCOMPARE(table->item(enclosureRow, 5)->text(), enclosure->model);
    QCOMPARE(table->item(enclosureRow, 6)->text(), enclosure->article);
    QVERIFY(row < rowOf(u"Ceiling lamp, 10 W"_s)); // the busbars come before the loads
    QVERIFY(saveScreenshot(*window, "f16-parts-list", "1-en"));

    installLanguage(Language::Russian);
    QTRY_VERIFY(rowOf(u"Гребенчатая шина, 3 модуля"_s) >= 0);
    QTest::qWait(50);
    QVERIFY(saveScreenshot(*window, "f16-parts-list", "2-ru"));
    installLanguage(Language::Kazakh);
    QTRY_VERIFY(rowOf(u"Тарақ шина, 3 модуль"_s) >= 0);
    QTest::qWait(50);
    QVERIFY(saveScreenshot(*window, "f16-parts-list", "3-kk"));
}

QTEST_MAIN(TestPartsList)
#include "tst_partslist.moc"
