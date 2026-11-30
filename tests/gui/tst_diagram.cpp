// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/diagramdrawing.h"
#include "app/diagramprint.h"
#include "app/diagramtext.h"
#include "app/language.h"
#include "app/panelprint.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/diagram.h"
#include "core/project.h"
#include "editorhelpers.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QDate>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include <cstdlib>

using namespace Qt::StringLiterals;

namespace {
using Kind = DiagramWarning::Kind;

void panel(Project &project)
{
    addRelayTutorialPanel(project);
    addTutorialLoads(project);
}

DiagramWarning W(DiagramWarning::Kind kind, const QStringList &objects, int line = -1)
{
    DiagramWarning w;
    w.kind = kind;
    w.objects = objects;
    w.line = line;
    return w;
}

DiagramWarning N(int line, const QStringList &bypassed, const QStringList &through)
{
    DiagramWarning w;
    w.kind = DiagramWarning::Kind::NeutralMismatch;
    w.line = line;
    w.bypassed = bypassed;
    w.through = through;
    return w;
}

// power 0 keeps the type's default
QString addLoad(Project &project, const char *type, QPointF position, int power = 0)
{
    const LoadType *t = embeddedCatalog().loadType(QString::fromLatin1(type));
    if (!t)
        qFatal("unknown load type %s", type);
    PlacedLoad load = loadFromType(*t, position);
    if (power > 0)
        load.power = power;
    const QString id = project.addLoad(load);
    if (id.isEmpty())
        qFatal("load refused: %s at %g, %g", type, position.x(), position.y());
    return id;
}

QString addWire(Project &project, const QString &from, const QString &to, double length,
                double section)
{
    const QString id = project.addWire(
            Wire{ {}, from, to, section, project.conductorFor(from, to), length });
    if (id.isEmpty())
        qFatal("wire refused: %s -> %s", qPrintable(from), qPrintable(to));
    return id;
}

// One cable of three wires from the L, N and PE terminals to the load's
void addCable(Project &project, const QString &l, const QString &n, const QString &pe,
              const QString &load, double length, double section)
{
    addWire(project, l, load + u":L"_s, length, section);
    addWire(project, n, load + u":N"_s, length, section);
    addWire(project, pe, load + u":PE"_s, length, section);
}

// The wire with these ends, in either direction
QString wireBetween(const Project &project, const QString &from, const QString &to)
{
    for (const Wire &w : project.wires()) {
        if ((w.from == from && w.to == to) || (w.from == to && w.to == from))
            return w.id;
    }
    qFatal("no wire %s -> %s", qPrintable(from), qPrintable(to));
}

QString addDevice(Project &project, const QString &presetId, int row, int module)
{
    const QString id = project.addDevice(deviceFromPreset(preset(presetId), row, module));
    if (id.isEmpty())
        qFatal("device refused: %s at %d, %d", qPrintable(presetId), row, module);
    return id;
}

// The tutorial panel with Socket 1's N moved from the N bar to QD1's N in: "Socket 1–2: N bypasses
// QD1" (the core test's neutralBypassesRcd).
void neutralBypassPanel(Project &project)
{
    panel(project);
    if (!project.removeWire(wireBetween(project, u"nbar:3"_s, u"l3:N"_s)))
        qFatal("no N wire to remove");
    addWire(project, u"d2:N1"_s, u"l3:N"_s, LoadWireLength, 2.5);
}

// A 36-module enclosure (12 modules a row, 16 holes a bar): QF1 2P at (0, 0) fed from the supply,
// QF1:4 to the N bar; 15 C10 breakers at (0, 2…11) and (1, 0…4), the first's 1 from QF1:2, each
// next one's 1 from the previous one's 1; lamp n 30 below the enclosure on breaker n: 15 lines.
void manyLinesPanel(Project &project)
{
    if (!project.setEnclosure(u"enclosure-36"_s))
        qFatal("enclosure-36 refused");
    const QString qf1 = addDevice(project, u"breaker-2p-c40"_s, 0, 0);
    addWire(project, u"supply:L"_s, qf1 + u":1"_s, 0.3, 10);
    addWire(project, u"supply:N"_s, qf1 + u":3"_s, 0.3, 10);
    addWire(project, qf1 + u":4"_s, u"nbar:1"_s, 0.3, 10);
    addWire(project, u"supply:PE"_s, u"pebar:1"_s, 0.3, 10);
    const qreal bottom = project.enclosure().size.height();
    QString feed = qf1 + u":2"_s;
    for (int n = 1; n <= 15; ++n) {
        const QString breaker = addDevice(project, u"breaker-1p-c10"_s, n <= 10 ? 0 : 1,
                                          n <= 10 ? n + 1 : n - 11);
        addWire(project, feed, breaker + u":1"_s, 0.3, 6);
        feed = breaker + u":1"_s;
        const QString lamp = addLoad(project, "ceiling-lamp", QPointF(45 * (n - 1), bottom + 30));
        addCable(project, breaker + u":2"_s, u"nbar:%1"_s.arg(n + 1), u"pebar:%1"_s.arg(n + 1),
                 lamp, LoadWireLength, 1.5);
    }
}

QStringList labelTexts(const DiagramDrawing &drawing)
{
    QStringList texts;
    for (const DiagramLabel &label : drawing.labels())
        texts << label.text;
    return texts;
}

// The first label with this text; a null rect if there is none
QRectF labelRect(const DiagramDrawing &drawing, const QString &text)
{
    for (const DiagramLabel &label : drawing.labels()) {
        if (label.text == text)
            return label.rect;
    }
    return {};
}

// The first two labels whose rects intersect, "" if none do
QString overlappingLabels(const DiagramDrawing &drawing)
{
    const QList<DiagramLabel> &labels = drawing.labels();
    for (qsizetype i = 0; i < labels.size(); ++i) {
        for (qsizetype j = i + 1; j < labels.size(); ++j) {
            if (labels[i].rect.intersects(labels[j].rect))
                return labels[i].text + u" / "_s + labels[j].text;
        }
    }
    return {};
}

// The first label outside the drawing's size, "" if all are inside
QString labelOutside(const DiagramDrawing &drawing)
{
    const QRectF bounds(QPointF(0, 0), drawing.size());
    for (const DiagramLabel &label : drawing.labels()) {
        if (!bounds.contains(label.rect))
            return label.text;
    }
    return {};
}

int darkPixels(const QImage &image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            count += qGray(image.pixel(x, y)) < 128;
    }
    return count;
}

int pixelsNear(const QImage &image, const QColor &colour)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = image.pixel(x, y);
            count += std::abs(qRed(pixel) - colour.red()) <= 40
                    && std::abs(qGreen(pixel) - colour.green()) <= 40
                    && std::abs(qBlue(pixel) - colour.blue()) <= 40;
        }
    }
    return count;
}

QImage paintedDrawing(const Project &project, const QColor &background, const QColor &ink)
{
    const DiagramDrawing drawing(project, traceDiagram(project));
    QImage image(1600, 1200, QImage::Format_RGB32);
    image.fill(background);
    QPainter painter(&image);
    drawing.paint(painter, image.rect(), { ink, Theme::overloadedColor() });
    painter.end();
    return image;
}

// The A4 page's printable area in mm for the orientation
QSizeF printableMm(QPageLayout::Orientation orientation)
{
    const QSizeF page = orientation == QPageLayout::Portrait ? QSizeF(210, 297) : QSizeF(297, 210);
    return page - QSizeF(30, 30);
}
} // namespace

class TestDiagramGui : public QObject
{
    Q_OBJECT
    QTemporaryDir qtSettings;

private slots:
    void initTestCase();
    void loadsTexts();
    void cableTexts();
    void deviceLabels();
    void supplyAndCells();
    void emptySocketLineCells();
    void spareCells();
    void warningTexts();
    void russianTexts();
    void aluminiumFeed();
    void tutorialTexts();
    void textsDontOverlapAndFit();
    void seriesThenColumns();
    void warningsOnTop();
    void manyLinesDontOverlap();
    void paintsInk();
    void pngIsA4AndBlackOnWhite();
    void pdfIsA4();
    void smallDiagramIsNotEnlarged();
    void manyLinesFitOnePage();
    void writeFailureReturnsError();
};

void TestDiagramGui::initTestCase()
{
    useTemporarySettings();
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, qtSettings.path());
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestDiagramGui::loadsTexts()
{
    Project p(embeddedCatalog());
    panel(p);
    QCOMPARE(loadsText(p, { u"l1"_s, u"l2"_s }), u"Lamp 1–2"_s);
    QCOMPARE(loadsText(p, { u"l3"_s, u"l4"_s }, { u"l7"_s, u"l8"_s }),
             u"Socket 1–2 (TV, Air conditioner)"_s);
    QCOMPARE(loadsText(p, { u"l1"_s, u"l3"_s, u"l5"_s }), u"Lamp 1; Socket 1, 3"_s);
    QCOMPARE(loadsText(p, { u"l3"_s, u"l4"_s, u"l5"_s }), u"Socket 1–3"_s);
    QCOMPARE(loadsText(p, { u"l4"_s }), u"Socket 2"_s);
}

void TestDiagramGui::cableTexts()
{
    QCOMPARE(cableText({ { 2.5, 2.5, 2.5 }, Material::Copper }), u"3×2.5"_s);
    QCOMPARE(cableText({ { 1.5, 1.5 }, Material::Copper }), u"2×1.5"_s);
    QCOMPARE(cableText({ { 2.5, 2.5, 1.5 }, Material::Copper }), u"2×2.5+1×1.5"_s);
    QCOMPARE(cableText({ { 2.5, 2.5, 2.5 }, Material::Aluminium }), u"3×2.5 Al"_s);
    installLanguage(Language::Russian);
    QCOMPARE(cableText({ { 2.5, 2.5, 2.5 }, Material::Copper }), u"3×2,5"_s);
    installLanguage(Language::English);
}

void TestDiagramGui::deviceLabels()
{
    Project p(embeddedCatalog());
    panel(p);
    QCOMPARE(deviceLabel(p, u"d1"_s), QStringList({ u"QF1"_s, u"C40 2P"_s }));
    QCOMPARE(deviceLabel(p, u"d6"_s), QStringList({ u"KV1"_s, u"63 A 1P+N"_s }));
    QCOMPARE(deviceLabel(p, u"d2"_s), QStringList({ u"QD1"_s, u"40 A 2P"_s, u"30 mA, type A"_s }));
    QCOMPARE(deviceLabel(p, u"d3"_s), QStringList({ u"QF2"_s, u"C10 1P"_s }));
}

void TestDiagramGui::supplyAndCells()
{
    Project p(embeddedCatalog());
    panel(p);
    const Diagram d = traceDiagram(p);
    QCOMPARE(supplyLines(p, d),
             QStringList({ u"Supply 230 V"_s, u"Feed 10 mm²"_s, u"Total 4340 W, 18.9 A"_s }));
    QCOMPARE(lineCells(p, d.lines[0]),
             QStringList({ u"QF2 C10"_s, u"Lamp 1–2"_s, u"3×1.5"_s, u"30 m"_s, u"20 W"_s,
                           u"0.09 A"_s }));
    QCOMPARE(lineCells(p, d.lines[1]),
             QStringList({ u"QF3 C16"_s, u"Socket 1–2 (TV, Air conditioner)"_s, u"3×2.5"_s,
                           u"30 m"_s, u"1120 W"_s, u"4.87 A"_s }));
    QCOMPARE(lineCells(p, d.lines[2])[5], u"13.9 A"_s);

    Project empty(embeddedCatalog());
    QCOMPARE(supplyLines(empty, traceDiagram(empty)),
             QStringList({ u"Supply 230 V"_s, u"Total 0 W, 0.00 A"_s }));
}

void TestDiagramGui::emptySocketLineCells()
{
    Project p(embeddedCatalog());
    panel(p);
    QVERIFY(p.removeLoad(u"l7"_s));
    QVERIFY(p.removeLoad(u"l8"_s));
    const Diagram d = traceDiagram(p);
    const int node = nodeOf(d, u"d4"_s);
    QVERIFY(node >= 0);
    QCOMPARE(lineCells(p, d.lines[d.nodes[node].line]),
             QStringList({ u"QF3 C16"_s, u"Socket 1–2"_s, u"3×2.5"_s, u"30 m"_s, u"0 W"_s,
                           u"0.00 A"_s }));
}

void TestDiagramGui::spareCells()
{
    Project p(embeddedCatalog());
    addRelayTutorialPanel(p);
    const Diagram d = traceDiagram(p);
    QVERIFY(!d.lines.isEmpty());
    QCOMPARE(lineCells(p, d.lines[0]),
             QStringList({ u"QF2 C10"_s, u"Spare"_s, u""_s, u""_s, u""_s, u""_s }));
}

void TestDiagramGui::warningTexts()
{
    Project p(embeddedCatalog());
    panel(p);
    const Diagram d = traceDiagram(p);
    const auto text = [&](const DiagramWarning &w) { return warningText(p, d, w); };
    QCOMPARE(text(W(Kind::Bypassed, { u"d6"_s })),
             u"KV1: bypassed: a wire joins its input and output"_s);
    QCOMPARE(text(W(Kind::Loop, { u"d5"_s })), u"QF4: loop in the wiring"_s);
    QCOMPARE(text(W(Kind::TwoFeeds, { u"d4"_s, u"d5"_s }, 1)),
             u"Socket 1–2: fed from both QF3 and QF4"_s);
    QCOMPARE(text(W(Kind::NoFeed, { u"l5"_s, u"l6"_s })), u"Socket 3–4: no feed"_s);
    QCOMPARE(text(W(Kind::NoFeed, { u"d3"_s })), u"QF2: no feed"_s);
    QCOMPARE(text(W(Kind::NoNeutral, { u"l1"_s, u"l2"_s }, 0)), u"Lamp 1–2: no N"_s);
    QCOMPARE(text(N(1, { u"d2"_s }, {})), u"Socket 1–2: N bypasses QD1"_s);
    QCOMPARE(text(N(0, { u"d1"_s, u"d2"_s }, { u"d6"_s })),
             u"Lamp 1–2: N bypasses QF1, QD1; N goes through KV1"_s);
    QCOMPARE(text(W(Kind::LineToNeutral, { u"d3"_s })), u"QF2: L joined to N"_s);
    QCOMPARE(text(W(Kind::LineToNeutral, {})), u"Supply: L joined to N"_s);
    QCOMPARE(text(W(Kind::Swapped, { u"l1"_s }, 0)), u"Lamp 1: L and N swapped"_s);
}

void TestDiagramGui::russianTexts()
{
    Project p(embeddedCatalog());
    panel(p);
    const Diagram d = traceDiagram(p);
    installLanguage(Language::Russian);
    QCOMPARE(loadsText(p, { u"l3"_s, u"l4"_s }, { u"l7"_s, u"l8"_s }),
             u"Розетка 1–2 (Телевизор, Кондиционер)"_s);
    const QStringList supply = supplyLines(p, d);
    QCOMPARE(
            supply.mid(0, 3),
            QStringList({ u"Ввод 230 В"_s, u"Провод ввода 10 мм²"_s, u"Всего 4340 Вт, 18,9 А"_s }));
    QCOMPARE(warningText(p, d, N(1, { u"d2"_s }, {})), u"Розетка 1–2: N в обход QD1"_s);
    installLanguage(Language::English);
}

void TestDiagramGui::aluminiumFeed()
{
    Project p(embeddedCatalog());
    panel(p);
    Wire feed = *p.wire(wireBetween(p, u"supply:L"_s, u"d1:1"_s));
    feed.material = Material::Aluminium;
    QVERIFY(p.updateWire(feed));
    QCOMPARE(supplyLines(p, traceDiagram(p))[1], u"Feed 10 mm² Al"_s);
}

void TestDiagramGui::tutorialTexts()
{
    Project p(embeddedCatalog());
    panel(p);
    const Diagram d = traceDiagram(p);
    const DiagramDrawing drawing(p, d);
    const QStringList texts = labelTexts(drawing);
    const QStringList designations{ u"QF1"_s, u"QF2"_s, u"QF3"_s, u"QF4"_s, u"KV1"_s, u"QD1"_s };
    QStringList expected = designations;
    expected << u"C40 2P"_s << u"30 mA, type A"_s << rowHeaders() << supplyLines(p, d);
    for (const DiagramLine &line : d.lines) {
        for (const QString &cell : lineCells(p, line)) {
            if (!cell.isEmpty())
                expected << cell;
        }
    }
    for (const QString &text : expected)
        QVERIFY2(texts.contains(text), qPrintable(text));
    for (const DiagramLabel &label : drawing.labels()) {
        if (designations.contains(label.text))
            QVERIFY2(label.bold, qPrintable(label.text));
        QVERIFY2(!label.warning, qPrintable(label.text));
    }
    QVERIFY(drawing.marks().isEmpty());
}

void TestDiagramGui::textsDontOverlapAndFit()
{
    Project p(embeddedCatalog());
    panel(p);
    const DiagramDrawing drawing(p, traceDiagram(p));
    QVERIFY(!drawing.labels().isEmpty());
    QCOMPARE(overlappingLabels(drawing), QString());
    QCOMPARE(labelOutside(drawing), QString());
}

void TestDiagramGui::seriesThenColumns()
{
    Project p(embeddedCatalog());
    panel(p);
    const DiagramDrawing drawing(p, traceDiagram(p));
    const QRectF qf1 = labelRect(drawing, u"QF1"_s);
    const QRectF kv1 = labelRect(drawing, u"KV1"_s);
    const QRectF qd1 = labelRect(drawing, u"QD1"_s);
    const QRectF qf2 = labelRect(drawing, u"QF2"_s);
    const QRectF qf3 = labelRect(drawing, u"QF3"_s);
    const QRectF qf4 = labelRect(drawing, u"QF4"_s);
    for (const QRectF &rect : { qf1, kv1, qd1, qf2, qf3, qf4 })
        QVERIFY(!rect.isNull());
    QVERIFY(qf1.bottom() <= kv1.top());
    QVERIFY(kv1.bottom() <= qd1.top());
    QVERIFY(qd1.bottom() <= qf2.top());
    QCOMPARE(qf3.top(), qf2.top());
    QCOMPARE(qf4.top(), qf2.top());
    QVERIFY(qf2.left() < qf3.left());
    QVERIFY(qf3.left() < qf4.left());
}

void TestDiagramGui::warningsOnTop()
{
    Project p(embeddedCatalog());
    neutralBypassPanel(p);
    const DiagramDrawing drawing(p, traceDiagram(p));
    QList<DiagramLabel> warnings;
    for (const DiagramLabel &label : drawing.labels()) {
        if (label.warning)
            warnings << label;
    }
    QCOMPARE(warnings.size(), 1);
    QCOMPARE(warnings[0].text, u"Socket 1–2: N bypasses QD1"_s);
    for (const DiagramLabel &label : drawing.labels()) {
        if (!label.warning)
            QVERIFY2(warnings[0].rect.bottom() <= label.rect.top(), qPrintable(label.text));
    }
    QCOMPARE(drawing.marks().size(), 2);
}

void TestDiagramGui::manyLinesDontOverlap()
{
    Project p(embeddedCatalog());
    manyLinesPanel(p);
    const Diagram d = traceDiagram(p);
    QCOMPARE(d.lines.size(), 15);
    const DiagramDrawing drawing(p, d);
    QVERIFY(!drawing.labels().isEmpty());
    QCOMPARE(overlappingLabels(drawing), QString());
    QCOMPARE(labelOutside(drawing), QString());
}

void TestDiagramGui::paintsInk()
{
    Project p(embeddedCatalog());
    panel(p);
    const QImage paper = paintedDrawing(p, Qt::white, Qt::black);
    QVERIFY(saveScreenshot(QPixmap::fromImage(paper), "f15-drawing", "paper"));
    QVERIFY(darkPixels(paper) >= 2000);
    const QPalette dark = Theme::darkPalette();
    const QImage screen
            = paintedDrawing(p, dark.color(QPalette::Window), dark.color(QPalette::WindowText));
    QVERIFY(saveScreenshot(QPixmap::fromImage(screen), "f15-drawing", "screen"));

    Project bypass(embeddedCatalog());
    neutralBypassPanel(bypass);
    const QImage warning = paintedDrawing(bypass, Qt::white, Qt::black);
    QVERIFY(saveScreenshot(QPixmap::fromImage(warning), "f15-drawing", "warning"));
    QVERIFY(pixelsNear(warning, Theme::overloadedColor()) >= 20);
    QVERIFY(saveScreenshot(QPixmap::fromImage(paintedDrawing(bypass, dark.color(QPalette::Window),
                                                             dark.color(QPalette::WindowText))),
                           "f15-drawing", "warning-screen"));
}

void TestDiagramGui::pngIsA4AndBlackOnWhite()
{
    Project p(embeddedCatalog());
    panel(p);
    DiagramPrint print(p, u"Flat 12"_s, QDate(2026, 11, 30));
    QTemporaryDir folder;
    const QString path = folder.filePath(u"d.png"_s);
    QCOMPARE(print.writePng(path), QString());
    QImage image(path);
    QVERIFY(saveScreenshot(QPixmap::fromImage(image), "f15-page", "tutorial"));
    const bool portrait = print.orientation() == QPageLayout::Portrait;
    QCOMPARE(image.size(), portrait ? QSize(1654, 2339) : QSize(2339, 1654));
    QCOMPARE(image.pixel(0, 0), qRgb(255, 255, 255));
    QCOMPARE(image.dotsPerMeterX(), 7874);
    qint64 dark = 0;
    qint64 sum = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const int gray = qGray(image.pixel(x, y));
            dark += gray < 128;
            sum += gray;
        }
    }
    QVERIFY(dark >= 2000);
    QVERIFY(sum / (static_cast<qint64>(image.width()) * image.height()) >= 200);
}

void TestDiagramGui::pdfIsA4()
{
    Project p(embeddedCatalog());
    panel(p);
    DiagramPrint print(p, u"Flat 12"_s, QDate(2026, 11, 30));
    QTemporaryDir folder;
    const QString path = folder.filePath(u"d.pdf"_s);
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

void TestDiagramGui::smallDiagramIsNotEnlarged()
{
    Project p(embeddedCatalog());
    DiagramPrint print(p, u"Flat 12"_s, QDate(2026, 11, 30));
    QTemporaryDir folder;
    const QString path = folder.filePath(u"d.png"_s);
    QCOMPARE(print.writePng(path), QString());
    const QImage image(path);
    const qreal px = 200 / 25.4;
    const PageLayout layout = layoutPage(printableMm(print.orientation()), print.drawing().size(),
                                         print.titleBlockSize(), 5);
    // the frame's stroke reaches 0.15 mm outside the rect
    const QRectF block = layout.titleBlock.translated(15, 15).adjusted(-0.5, -0.5, 0.5, 0.5);
    int left = image.width();
    int right = -1;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qGray(image.pixel(x, y)) < 128 && !block.contains(QPointF(x, y) / px)) {
                left = qMin(left, x);
                right = qMax(right, x);
            }
        }
    }
    QVERIFY(right >= left);
    QVERIFY2(right - left + 1 <= print.drawing().size().width() / 25.4 * 200 + 4,
             qPrintable(u"%1 px wide"_s.arg(right - left + 1)));
}

void TestDiagramGui::manyLinesFitOnePage()
{
    Project p(embeddedCatalog());
    manyLinesPanel(p);
    DiagramPrint print(p, u"Flat 12"_s, QDate(2026, 11, 30));
    const QSizeF printable = printableMm(print.orientation());
    const PageLayout layout
            = layoutPage(printable, print.drawing().size(), print.titleBlockSize(), 5);
    QVERIFY(QRectF(QPointF(0, 0), printable).contains(layout.picture));
    QVERIFY(!layout.picture.intersects(layout.titleBlock));
    QTemporaryDir folder;
    const QString path = folder.filePath(u"d.png"_s);
    QCOMPARE(print.writePng(path), QString());
    const bool portrait = print.orientation() == QPageLayout::Portrait;
    QCOMPARE(QImage(path).size(), portrait ? QSize(1654, 2339) : QSize(2339, 1654));
}

void TestDiagramGui::writeFailureReturnsError()
{
    Project p(embeddedCatalog());
    panel(p);
    DiagramPrint print(p, u"Flat 12"_s, QDate(2026, 11, 30));
    QVERIFY(!print.writePng(u"/nonexistent-dir/x.png"_s).isEmpty());
    QVERIFY(!print.writePdf(u"/nonexistent-dir/x.pdf"_s).isEmpty());
}

QTEST_MAIN(TestDiagramGui)
#include "tst_diagram.moc"
