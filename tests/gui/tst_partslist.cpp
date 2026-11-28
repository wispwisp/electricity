// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/language.h"
#include "app/partslisttext.h"
#include "app/settings.h"
#include "core/catalog.h"
#include "core/partslist.h"
#include "core/project.h"
#include "editorhelpers.h"
#include "testsettings.h"

#include <QDate>
#include <QFile>
#include <QImage>
#include <QLocale>
#include <QPainter>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextTable>

#include <map>
#include <memory>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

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
    void longListContinuesOnNextPages();
    void documentIsBlackOnWhiteInDarkTheme();

private:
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
    QTemporaryDir folder;
};

void TestPartsList::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestPartsList::cleanup()
{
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

void TestPartsList::tableTexts()
{
    const auto p = panel();
    const PartsTable table = partsTable(*p, partsList(*p, u"EKF"_s), true);
    QCOMPARE(table.header, (QStringList{ u"Item"_s, u"Designation"_s, u"Modules"_s,
                                         u"Quantity"_s, u"Unit"_s, u"Model"_s, u"Article"_s }));
    QList<QStringList> expected{
        { u"Enclosure, 12 modules, with N and PE bars"_s, u""_s, u"12"_s, u"1"_s, u"pcs"_s, u""_s,
          u""_s },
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
        { u"Double socket"_s, u""_s, u""_s, u"4"_s, u"pcs"_s, u""_s, u""_s },
        { u"Cable 3×1.5 mm²"_s, u""_s, u""_s, u"30.0"_s, u"m"_s, u""_s, u""_s },
        { u"Cable 3×2.5 mm²"_s, u""_s, u""_s, u"60.0"_s, u"m"_s, u""_s, u""_s },
    };
    expected += wireRows(*p, QLocale(QLocale::English),
                         { u"brown"_s, u"blue"_s, u"yellow-green"_s });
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
    QVERIFY(std::ranges::any_of(items, [](const QString &i) {
        return i.startsWith(u"Провод 6 mm², коричневый"_s);
    }));
}

void TestPartsList::documentHasTitleAndRows()
{
    const auto p = panel();
    const PartsTable table = partsTable(*p, partsList(*p, u"EKF"_s), true);
    const QString text = partsListDocument(u"Flat 12"_s, u"EKF"_s, table)->toPlainText();
    QVERIFY(text.contains(u"Parts list"_s));
    QVERIFY(text.contains(u"Project: Flat 12"_s));
    QVERIFY(text.contains(u"Brand: EKF"_s));
    QVERIFY(text.contains(u"Date: "_s
                          + QLocale(QLocale::English)
                                    .toString(QDate::currentDate(), QLocale::ShortFormat)));
    QVERIFY(text.contains(u"ВА 47-63N 2P C40"_s));
    const QString noBrand = partsListDocument(u"Flat 12"_s, u""_s, table)->toPlainText();
    QVERIFY(!noBrand.contains(u"Brand:"_s));
}

void TestPartsList::pdfIsA4()
{
    const auto p = panel();
    const auto doc = partsListDocument(
            u"Flat 12"_s, u"EKF"_s, partsTable(*p, partsList(*p, u"EKF"_s), true));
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
        if ((table = qobject_cast<QTextTable *>(frame)))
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
    const auto doc = partsListDocument(
            u"Flat 12"_s, u"EKF"_s, partsTable(*p, partsList(*p, u"EKF"_s), true));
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

QTEST_MAIN(TestPartsList)
#include "tst_partslist.moc"
