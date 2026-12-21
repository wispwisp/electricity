// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/diagramdrawing.h"
#include "app/diagrampanel.h"
#include "app/diagramprint.h"
#include "app/diagramtext.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/panelprint.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/diagram.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "editorhelpers.h"
#include "housepanel.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDate>
#include <QDeadlineTimer>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QGraphicsItem>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPaintDevice>
#include <QPaintEngine>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <functional>
#include <memory>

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

// Runs trigger, and clicks the button of that object name on the "Save changes?" question that
// shows meanwhile. Returns whether it showed.
bool answerQuestion(const char *button, const std::function<void()> &trigger)
{
    return onModal<QMessageBox>(
            [&](QMessageBox &box) {
                if (auto *b = box.findChild<QAbstractButton *>(QString::fromLatin1(button)))
                    QTest::mouseClick(b, Qt::LeftButton);
            },
            trigger, "saveChangesBox");
}

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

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

// The first two labels whose rects intersect by more than the slack in mm, "" if none do
QString overlappingLabels(const DiagramDrawing &drawing, qreal slack = 0)
{
    const QList<DiagramLabel> &labels = drawing.labels();
    for (qsizetype i = 0; i < labels.size(); ++i) {
        for (qsizetype j = i + 1; j < labels.size(); ++j) {
            if (labels[i].rect.adjusted(slack, slack, -slack, -slack).intersects(labels[j].rect))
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

// A paint device of that size and dpi that draws nothing and records each run of text painted on
// it: its text and where its baseline starts, in device pixels.
class TextRecorder : public QPaintDevice
{
public:
    struct Run
    {
        QString text;
        QPointF at;
    };

    TextRecorder(QSize size, int dpi)
        : m_size(size)
        , m_dpi(dpi)
    {
    }
    [[nodiscard]] QPaintEngine *paintEngine() const override { return &m_engine; }
    [[nodiscard]] const QList<Run> &runs() const { return m_engine.runs; }

protected:
    [[nodiscard]] int metric(PaintDeviceMetric metric) const override
    {
        switch (metric) {
        case PdmWidth:
            return m_size.width();
        case PdmHeight:
            return m_size.height();
        case PdmWidthMM:
            return qRound(m_size.width() * 25.4 / m_dpi);
        case PdmHeightMM:
            return qRound(m_size.height() * 25.4 / m_dpi);
        case PdmDpiX:
        case PdmDpiY:
        case PdmPhysicalDpiX:
        case PdmPhysicalDpiY:
            return m_dpi;
        case PdmDepth:
            return 32;
        case PdmNumColors:
            return INT_MAX;
        default:
            return QPaintDevice::metric(metric);
        }
    }

private:
    // With every feature, the painter hands it the text untransformed, with its transform.
    class Engine : public QPaintEngine
    {
    public:
        Engine()
            : QPaintEngine(AllFeatures)
        {
        }
        bool begin(QPaintDevice *) override { return true; }
        bool end() override { return true; }
        void updateState(const QPaintEngineState &) override { }
        void drawPixmap(const QRectF &, const QPixmap &, const QRectF &) override { }
        void drawPath(const QPainterPath &) override { }
        void drawPolygon(const QPointF *, int, PolygonDrawMode) override { }
        void drawTextItem(const QPointF &p, const QTextItem &item) override
        {
            runs << Run{ item.text(), painter()->combinedTransform().map(p) };
        }
        [[nodiscard]] Type type() const override { return User; }
        QList<Run> runs;
    };

    QSize m_size;
    int m_dpi;
    mutable Engine m_engine;
};

// Each label's lines as paint() draws them at pixelsPerMm on a device of that dpi: its runs' texts,
// joined baseline by baseline. Empty, and error set, if a label isn't drawn whole inside its rect.
QList<QStringList> paintedLines(const DiagramDrawing &drawing, qreal pixelsPerMm, int dpi,
                                QString &error)
{
    const QSizeF size = drawing.size() * pixelsPerMm;
    TextRecorder device(size.toSize() + QSize(1, 1), dpi);
    QPainter painter(&device);
    drawing.paint(painter, QRectF(QPointF(0, 0), size), { Qt::black, Theme::overloadedColor() });
    painter.end();
    const auto squeezed = [](QString text) { return text.remove(QRegularExpression(uR"(\s)"_s)); };
    const QList<TextRecorder::Run> &runs = device.runs();
    QList<QStringList> lines;
    qsizetype next = 0;
    for (const DiagramLabel &label : drawing.labels()) {
        const QRectF rect(label.rect.topLeft() * pixelsPerMm, label.rect.size() * pixelsPerMm);
        const QString whole = squeezed(label.text);
        QString drawn;
        QStringList labelLines;
        qreal baseline = -1;
        // A label's runs are the next ones that spell its text.
        while (drawn != whole && next < runs.size()
               && whole.startsWith(drawn + squeezed(runs[next].text))) {
            const TextRecorder::Run &run = runs[next++];
            if (squeezed(run.text).isEmpty())
                continue;
            if (!rect.adjusted(-0.5, -0.5, 0.5, 0.5).contains(run.at)) {
                error = u"'%1' drawn outside its rect"_s.arg(run.text);
                return {};
            }
            drawn += squeezed(run.text);
            if (labelLines.isEmpty() || qAbs(run.at.y() - baseline) > 0.01) {
                baseline = run.at.y();
                labelLines << QString();
            }
            labelLines.last() += run.text;
        }
        if (drawn != whole) {
            error = u"'%1' drawn as '%2'"_s.arg(label.text, drawn);
            return {};
        }
        for (QString &line : labelLines)
            line = line.trimmed();
        lines << labelLines;
    }
    return lines;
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
    void lineToEarthTexts();
    void phaseOnNeutralTexts();
    void noNeutralNamesItsLoads();
    void twoFeedsNamesTheSupply();
    void russianTexts();
    void aluminiumFeed();
    void tutorialTexts();
    void textsDontOverlapAndFit();
    void seriesThenColumns();
    void warningsOnTop();
    void manyLinesDontOverlap();
    void labelsKeepTheirLinesAtAnyScale();
    void paintsInk();
    void switchDisconnectorSymbol();
    void pngIsA4AndBlackOnWhite();
    void pdfIsA4();
    void smallDiagramIsNotEnlarged();
    void manyLinesFitOnePage();
    void writeFailureReturnsError();
    void dockOpensFromViewMenu();
    void showsTheTrace();
    void followsEdits();
    void followsDeletedDevice();
    void tabTranslates();
    void exportPdfByDialog();
    void exportPngByDialog();
    void failedExportShowsMessage();
    void worksDuringTutorial();
    void scenarioTutorialPanel();
    void threePhaseSupplyAndCells();
    void threePhaseWarningTexts();
    void warningsWithoutALine();
    void everyWireHasItsTexts_data();
    void everyWireHasItsTexts();
    void symbolLabels();
    void symbolFeedsALine();
    void wideLabelsClearTheNextColumn();
    void threePhaseDiagram();
    void threePhaseLoadFedTwice();
    void cleanup();

private:
    void createWindow();
    void openDiagram();
    void relayPanelInWindow();
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }
    [[nodiscard]] EditorScene *scene() const
    {
        return qobject_cast<EditorScene *>(canvas->scene());
    }
    // The dialog flow of one export button: the dialog's suggested file, then typing path.
    void exportByButton(const char *button, const char *dialogName, const QString &path,
                        QString *suggested = nullptr);
    void clickFileAction(const char *name);
    void clickTerminal(const QString &id);
    void clickWire(const QString &id);
    void wireMode(bool on);
    [[nodiscard]] QStringList shownWarnings() const;
    [[nodiscard]] const DiagramPanel &diagramPanel() const
    {
        return *named<DiagramPanel>("diagramPanel");
    }
    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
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

void TestDiagramGui::lineToEarthTexts()
{
    Project p(embeddedCatalog());
    panel(p);
    const Diagram d = traceDiagram(p);
    QCOMPARE(warningText(p, d, W(Kind::LineToEarth, { u"d3"_s })), u"QF2: L joined to PE"_s);
    QCOMPARE(warningText(p, d, W(Kind::LineToEarth, {})), u"Supply: L joined to PE"_s);
}

void TestDiagramGui::phaseOnNeutralTexts()
{
    Project p(embeddedCatalog());
    panel(p);
    const Diagram d = traceDiagram(p);
    QCOMPARE(warningText(p, d, W(Kind::PhaseOnNeutral, { u"d1"_s, u"d6"_s })),
             u"QF1: L on the N terminal of KV1"_s);
    QCOMPARE(warningText(p, d, W(Kind::PhaseOnNeutral, { u""_s, u"d6"_s })),
             u"Supply: L on the N terminal of KV1"_s);
}

void TestDiagramGui::noNeutralNamesItsLoads()
{
    Project p(embeddedCatalog());
    panel(p);
    QVERIFY(p.removeWire(wireBetween(p, u"l3:N"_s, u"l4:N"_s)));
    const Diagram d = traceDiagram(p);
    QCOMPARE(d.warnings.size(), 1);
    QCOMPARE(d.warnings[0], W(Kind::NoNeutral, { u"l4"_s }, 1));
    QCOMPARE(warningText(p, d, d.warnings[0]), u"Socket 2: no N"_s);
}

// Socket 1's N moved from the N bar onto the supply's L
void TestDiagramGui::twoFeedsNamesTheSupply()
{
    Project p(embeddedCatalog());
    panel(p);
    QVERIFY(p.removeWire(wireBetween(p, u"nbar:3"_s, u"l3:N"_s)));
    addWire(p, u"supply:L"_s, u"l3:N"_s, LoadWireLength, 2.5);
    const Diagram d = traceDiagram(p);
    QStringList twoFeeds;
    for (const DiagramWarning &w : d.warnings) {
        if (w.kind == Kind::TwoFeeds)
            twoFeeds << warningText(p, d, w);
    }
    QCOMPARE(twoFeeds, QStringList({ u"Socket 1–2: fed from both QF3 and Supply"_s }));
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

// At the tab's scales, as on the page, every label is drawn whole on the lines it was laid out
// with.
void TestDiagramGui::labelsKeepTheirLinesAtAnyScale()
{
    for (const Language language : { Language::English, Language::Russian }) {
        installLanguage(language);
        Project p(embeddedCatalog());
        panel(p);
        const DiagramDrawing drawing(p, traceDiagram(p));
        QString error;
        // the PDF page at true size: the device the layout measures on
        const QList<QStringList> page = paintedLines(drawing, 300 / 25.4, 300, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(page.size(), drawing.labels().size());
        for (const auto &[pixelsPerMm, dpi] :
             { std::pair{ 1.0, 96 }, std::pair{ 1.2, 96 }, std::pair{ 1.5, 96 },
               std::pair{ 2.0, 96 }, std::pair{ 3.0, 96 }, std::pair{ 4.0, 96 },
               std::pair{ 200 / 25.4, 200 } }) {
            const QString scale = u"%1 px/mm: "_s.arg(pixelsPerMm);
            const QList<QStringList> lines = paintedLines(drawing, pixelsPerMm, dpi, error);
            QVERIFY2(error.isEmpty(), qPrintable(scale + error));
            for (qsizetype i = 0; i < page.size(); ++i)
                QVERIFY2(lines[i] == page[i],
                         qPrintable(scale + lines[i].join(u" / "_s) + u" instead of "_s
                                    + page[i].join(u" / "_s)));
        }
    }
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

void TestDiagramGui::switchDisconnectorSymbol()
{
    // supply → QS1 → QF1 → a lamp
    Project p(embeddedCatalog());
    const QString qs = addDevice(p, u"switch-disconnector-2p-63"_s, 0, 0);
    const QString qf = addDevice(p, u"breaker-1p-c10"_s, 0, 2);
    addWire(p, u"supply:L"_s, qs + u":1"_s, 0.3, 10);
    addWire(p, qs + u":2"_s, qf + u":1"_s, 0.3, 6);
    const QString lamp = addLoad(p, "ceiling-lamp", QPointF(0, p.enclosure().size.height() + 30));
    addCable(p, qf + u":2"_s, u"nbar:1"_s, u"pebar:1"_s, lamp, LoadWireLength, 1.5);
    const DiagramDrawing drawing(p, traceDiagram(p));
    QVERIFY(labelTexts(drawing).contains(u"QS1"_s));
    QVERIFY(labelTexts(drawing).contains(u"QF1"_s));

    QList<DiagramDrawing::Symbol> symbols = drawing.symbols();
    QCOMPARE(symbols.size(), 2);
    std::ranges::sort(symbols, {}, [](const auto &s) { return s.top.y(); });
    QVERIFY(symbols[0].disconnector);
    QVERIFY(!symbols[0].trips);
    QVERIFY(!symbols[1].disconnector);
    QVERIFY(symbols[1].trips);

    const QPalette dark = Theme::darkPalette();
    QVERIFY(saveScreenshot(QPixmap::fromImage(paintedDrawing(p, dark.color(QPalette::Window),
                                                             dark.color(QPalette::WindowText))),
                           "tst_diagramgui", "qs"));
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

void TestDiagramGui::cleanup()
{
    window.reset();
    installLanguage(Language::English);
}

void TestDiagramGui::createWindow()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = named<CanvasView>("canvasView");
    QVERIFY(canvas);
}

void TestDiagramGui::relayPanelInWindow()
{
    createWindow();
    addRelayTutorialPanel(window->project());
    addTutorialLoads(window->project());
}

void TestDiagramGui::openDiagram()
{
    auto *viewMenu = named<QMenu>("viewMenu");
    clickMenuBarItem(*window, viewMenu);
    // By keyboard, like the parts list tests: a click on the item the last test clicked is ignored.
    auto *action = named<QAction>("diagramAction");
    for (int i = 0; i < 6 && viewMenu->activeAction() != action; ++i)
        QTest::keyClick(viewMenu, Qt::Key_Down);
    QCOMPARE(viewMenu->activeAction(), action);
    QTest::keyClick(viewMenu, Qt::Key_Return);
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

void TestDiagramGui::exportByButton(const char *button, const char *dialogName, const QString &path,
                                    QString *suggested)
{
    auto *b = named<QPushButton>(button);
    QVERIFY(b);
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) {
                if (suggested)
                    *suggested = dialog.selectedFiles().value(0);
                typeInFileDialog(dialog, path);
            },
            [&] { QTest::mouseClick(b, Qt::LeftButton); }, dialogName));
}

void TestDiagramGui::dockOpensFromViewMenu()
{
    createWindow();
    auto *dock = named<QDockWidget>("diagramDock");
    auto *action = named<QAction>("diagramAction");
    QVERIFY(dock && action);
    QVERIFY(!dock->isVisible());
    auto *viewMenu = named<QMenu>("viewMenu");
    const QList<QAction *> items = viewMenu->actions();
    const qsizetype parts = items.indexOf(named<QAction>("partsListAction"));
    QVERIFY(parts >= 0);
    QCOMPARE(items.value(parts + 1), action);

    named<QAction>("partsListAction")->trigger();
    openDiagram();
    QVERIFY(dock->isVisible());
    QVERIFY(action->isChecked());
    QCOMPARE(dock->windowTitle(), u"Single-line diagram"_s);
    QVERIFY(window->tabifiedDockWidgets(dock).contains(named<QDockWidget>("partsListDock")));
    QVERIFY(dock->features().testFlag(QDockWidget::DockWidgetFloatable));
    QVERIFY(saveScreenshot(*window, "f15-tab", "dock"));

    auto *close = dock->findChild<QAbstractButton *>(u"qt_dockwidget_closebutton"_s);
    QVERIFY(close && close->isVisible());
    QTest::mouseClick(close, Qt::LeftButton);
    QVERIFY(!dock->isVisible());
    QVERIFY(!action->isChecked());
}

void TestDiagramGui::showsTheTrace()
{
    relayPanelInWindow();
    openDiagram();
    const Diagram expected = traceDiagram(window->project());
    const Diagram &shown = diagramPanel().drawing().diagram();
    QVERIFY(!expected.lines.isEmpty());
    QCOMPARE(shown.lines.size(), expected.lines.size());
    for (qsizetype i = 0; i < expected.lines.size(); ++i) {
        QCOMPARE(shown.lines[i].device, expected.lines[i].device);
        QCOMPARE(shown.lines[i].loads, expected.lines[i].loads);
    }
    QCOMPARE(shown.warnings, expected.warnings);
    auto *view = named<QWidget>("diagramView");
    QVERIFY(view && !view->size().isEmpty());
    QVERIFY(saveScreenshot(*window, "f15-tab", "trace"));
}

void TestDiagramGui::followsEdits()
{
    relayPanelInWindow();
    openDiagram();
    QVERIFY(diagramPanel().drawing().diagram().warnings.isEmpty());
    scene()->select(wireBetween(window->project(), u"d5:2"_s, u"l5:L"_s));
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(diagramPanel().drawing().diagram().warnings.contains(
            W(Kind::NoFeed, { u"l5"_s, u"l6"_s })));
    QTest::keyClick(canvas, Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(diagramPanel().drawing().diagram().warnings.isEmpty());
}

void TestDiagramGui::followsDeletedDevice()
{
    relayPanelInWindow();
    openDiagram();
    scene()->select(u"d2"_s);
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!window->project().device(u"d2"_s));
    const Diagram &shown = diagramPanel().drawing().diagram();
    for (const char *id : { "d3", "d4", "d5" })
        QVERIFY2(shown.warnings.contains(W(Kind::NoFeed, { QString::fromLatin1(id) })), id);
    for (const DiagramNode &node : shown.nodes) {
        if (!node.device.isEmpty())
            QVERIFY(window->project().device(node.device));
    }
    for (const DiagramLine &line : shown.lines) {
        if (!line.device.isEmpty())
            QVERIFY(window->project().device(line.device));
        for (const QString &id : line.loads)
            QVERIFY(window->project().load(id));
    }
    QVERIFY(saveScreenshot(*window, "f15-tab", "deleted"));
}

void TestDiagramGui::tabTranslates()
{
    relayPanelInWindow();
    openDiagram();
    installLanguage(Language::Russian);
    QCoreApplication::sendPostedEvents();
    const QStringList texts = labelTexts(diagramPanel().drawing());
    QVERIFY(texts.contains(u"Розетка 1–2 (Телевизор, Кондиционер)"_s));
    QVERIFY(texts.contains(u"Всего 4340 Вт, 18,9 А"_s));
    QCOMPARE(named<QDockWidget>("diagramDock")->windowTitle(), u"Однолинейная схема"_s);
    QCOMPARE(named<QPushButton>("diagramPdfButton")->text(), u"Экспорт в PDF…"_s);
    QCOMPARE(named<QPushButton>("diagramPngButton")->text(), u"Экспорт в PNG…"_s);
    QCoreApplication::sendPostedEvents(); // the buttons' new layout
    QVERIFY(saveScreenshot(*window, "f15-tab", "russian"));
}

void TestDiagramGui::exportPdfByDialog()
{
    relayPanelInWindow();
    openDiagram();
    QTemporaryDir folder;
    const QString path = folder.filePath(u"d.pdf"_s);
    QString suggested;
    const bool modified = window->isWindowModified();
    exportByButton("diagramPdfButton", "exportDiagramPdfDialog", path, &suggested);
    QVERIFY2(suggested.endsWith(u"Untitled - diagram.pdf"_s), qPrintable(suggested));
    QVERIFY(readAll(path).startsWith("%PDF"));
    QCOMPARE(window->isWindowModified(), modified);
}

void TestDiagramGui::exportPngByDialog()
{
    relayPanelInWindow();
    openDiagram();
    QTemporaryDir folder;
    QString suggested;
    exportByButton("diagramPngButton", "exportDiagramPngDialog", folder.filePath(u"d"_s),
                   &suggested);
    QVERIFY2(suggested.endsWith(u"Untitled - diagram.png"_s), qPrintable(suggested));
    const QString path = folder.filePath(u"d.png"_s);
    QVERIFY(QFile::exists(path));
    const DiagramPrint print(window->project(), u"Untitled"_s, QDate::currentDate());
    const bool portrait = print.orientation() == QPageLayout::Portrait;
    QCOMPARE(QImage(path).size(), portrait ? QSize(1654, 2339) : QSize(2339, 1654));
}

void TestDiagramGui::failedExportShowsMessage()
{
    relayPanelInWindow();
    openDiagram();
    bool saved = true;
    QString text;
    QVERIFY(onModal<QMessageBox>([&](QMessageBox &box) { text = box.text(); },
                                 [&] {
                                     saved = const_cast<DiagramPanel &>(diagramPanel())
                                                     .savePdf(u"/nonexistent-dir/x.pdf"_s);
                                 },
                                 "exportErrorBox"));
    QVERIFY(!saved);
    QVERIFY2(text.startsWith(u"Can't save x.pdf:"_s), qPrintable(text));
}

void TestDiagramGui::worksDuringTutorial()
{
    createWindow();
    window->startTutorial(5);
    auto *label = named<QLabel>("tutorialStepLabel");
    QVERIFY(label);
    const QString step = label->text();
    QVERIFY(!step.isEmpty());
    openDiagram();
    QTemporaryDir folder;
    const QString png = folder.filePath(u"tutorial.png"_s);
    exportByButton("diagramPngButton", "exportDiagramPngDialog", png);
    QVERIFY(QFile::exists(png));
    QCOMPARE(label->text(), step);
}

void TestDiagramGui::clickFileAction(const char *name)
{
    auto *menu = named<QMenu>("fileMenu");
    auto *action = named<QAction>(name);
    QVERIFY2(menu && action, name);
    QMenuBar *bar = window->menuBar();
    QTest::mouseMove(bar, bar->actionGeometry(menu->menuAction()).center());
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, action);
}

void TestDiagramGui::clickTerminal(const QString &id)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene()->terminalPos(id)));
}

// Clicks the midpoint of the wire's longest segment that no other wire covers.
void TestDiagramGui::clickWire(const QString &id)
{
    auto *item = dynamic_cast<WireItem *>(sceneItem(scene(), id));
    QVERIFY(item);
    const QPolygonF route = item->route();
    QList<QLineF> segments;
    for (qsizetype i = 1; i < route.size(); ++i)
        segments << QLineF(route[i - 1], route[i]);
    std::ranges::stable_sort(segments, std::ranges::greater{}, &QLineF::length);
    for (const QLineF &segment : segments) {
        const QPoint pos = viewportPoint(canvas, segment.center());
        if (!canvas->viewport()->rect().contains(pos))
            continue;
        const QRectF pixel = canvas->mapToScene(QRect(pos, QSize(1, 1))).boundingRect();
        QStringList wires;
        for (QGraphicsItem *hit : scene()->items(pixel)) {
            if (dynamic_cast<WireItem *>(hit))
                wires << hit->data(0).toString();
        }
        if (wires == QStringList{ id }) {
            QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, pos);
            return;
        }
    }
    QFAIL(qPrintable(id + " has no segment midpoint free of other wires"));
}

// Clicks the wire tool's button if the tool isn't in the wanted state.
void TestDiagramGui::wireMode(bool on)
{
    if (scene()->isWireMode() == on)
        return;
    QTest::mouseClick(named<QToolBar>("editToolBar")->widgetForAction(named<QAction>("wireAction")),
                      Qt::LeftButton);
    QCOMPARE(scene()->isWireMode(), on);
}

QStringList TestDiagramGui::shownWarnings() const
{
    const Diagram &diagram = diagramPanel().drawing().diagram();
    QStringList texts;
    for (const DiagramWarning &w : diagram.warnings)
        texts << ::warningText(window->project(), diagram, w);
    return texts;
}

// The spec's scenario: the tutorial panel's diagram, edited by the user's own clicks.
void TestDiagramGui::scenarioTutorialPanel()
{
    relayPanelInWindow();
    openDiagram();
    const Project &project = window->project();
    const auto diagram = [this]() -> const Diagram & { return diagramPanel().drawing().diagram(); };
    const auto ctrlZ = [this] { QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier); };

    // 1. the tree, the cells, the totals
    {
        const Diagram &d = diagram();
        QCOMPARE(d.nodes.size(), 7); // the supply and six devices
        const auto deviceAt = [&](int node) { return d.nodes[node].device; };
        QCOMPARE(deviceAt(0), QString());
        const int qf1 = nodeOf(d, u"d1"_s);
        const int kv1 = nodeOf(d, u"d6"_s);
        const int qd1 = nodeOf(d, u"d2"_s);
        QCOMPARE(d.nodes[0].children, QList<int>({ qf1 }));
        QCOMPARE(d.nodes[qf1].children, QList<int>({ kv1 }));
        QCOMPARE(d.nodes[kv1].children, QList<int>({ qd1 }));
        QCOMPARE(d.nodes[qd1].children,
                 QList<int>({ nodeOf(d, u"d3"_s), nodeOf(d, u"d4"_s), nodeOf(d, u"d5"_s) }));
        QCOMPARE(supplyLines(project, d)[2], u"Total 4340 W, 18.9 A"_s);
        QCOMPARE(lineCells(project, d.lines[0]),
                 QStringList({ u"QF2 C10"_s, u"Lamp 1–2"_s, u"3×1.5"_s, u"30 m"_s, u"20 W"_s,
                               u"0.09 A"_s }));
        QCOMPARE(lineCells(project, d.lines[1]),
                 QStringList({ u"QF3 C16"_s, u"Socket 1–2 (TV, Air conditioner)"_s, u"3×2.5"_s,
                               u"30 m"_s, u"1120 W"_s, u"4.87 A"_s }));
        QCOMPARE(lineCells(project, d.lines[2])[5], u"13.9 A"_s);
        QVERIFY(d.warnings.isEmpty());
        QVERIFY(saveScreenshot(*window, "f15", "1-tutorial"));
    }

    // 2. Socket 1's N moved from the N bar to QD1's N: N bypasses QD1
    wireMode(false);
    clickWire(wireBetween(project, u"nbar:3"_s, u"l3:N"_s));
    QCOMPARE(scene()->selectedWireId(), wireBetween(project, u"nbar:3"_s, u"l3:N"_s));
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    wireMode(true);
    clickTerminal(u"d2:N1"_s);
    clickTerminal(u"l3:N"_s);
    QCOMPARE(shownWarnings(), QStringList({ u"Socket 1–2: N bypasses QD1"_s }));
    QVERIFY(diagram().lines[1].marked);
    QVERIFY(saveScreenshot(*window, "f15", "2-n-bypass"));

    // 3. a wire around KV1
    ctrlZ();
    ctrlZ();
    QVERIFY(diagram().warnings.isEmpty());
    clickTerminal(u"d1:2"_s);
    clickTerminal(u"d2:1"_s);
    QCOMPARE(shownWarnings(),
             QStringList({ u"KV1: bypassed: a wire joins its input and output"_s }));
    QVERIFY(saveScreenshot(*window, "f15", "3-bypass"));
    ctrlZ();
    QVERIFY(diagram().warnings.isEmpty());

    // 4. QF4's line loses its feed
    wireMode(false);
    clickWire(wireBetween(project, u"d5:2"_s, u"l5:L"_s));
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QCOMPARE(shownWarnings(), QStringList({ u"Socket 3–4: no feed"_s }));
    QVERIFY(diagram().lines[2].loads.isEmpty());
    QCOMPARE(lineCells(project, diagram().lines[2]).value(1), u"Spare"_s);
    QVERIFY(saveScreenshot(*window, "f15", "4-no-feed"));
    ctrlZ();
    QVERIFY(diagram().warnings.isEmpty());

    // 5. the export buttons
    scene()->select(u"d3"_s);
    const QString selected = scene()->selectedDeviceId();
    QCOMPARE(selected, u"d3"_s);
    QTemporaryDir folder;
    const QString pdf = folder.filePath(u"scenario.pdf"_s);
    const QString png = folder.filePath(u"scenario.png"_s);
    exportByButton("diagramPdfButton", "exportDiagramPdfDialog", pdf);
    exportByButton("diagramPngButton", "exportDiagramPngDialog", png);
    const DiagramPrint print(project, u"Untitled"_s, QDate::currentDate());
    const bool portrait = print.orientation() == QPageLayout::Portrait;
    const QByteArray pdfBytes = readAll(pdf);
    QVERIFY(pdfBytes.startsWith("%PDF"));
    const QRegularExpression box(uR"(/MediaBox \[0 0 ([\d.]+) ([\d.]+)\])"_s);
    const auto match = box.match(QString::fromLatin1(pdfBytes));
    QVERIFY(match.hasMatch());
    QVERIFY(qAbs(match.captured(1).toDouble() - (portrait ? 595.28 : 841.89)) < 1);
    QVERIFY(qAbs(match.captured(2).toDouble() - (portrait ? 841.89 : 595.28)) < 1);
    const QImage page(png);
    QCOMPARE(page.size(), portrait ? QSize(1654, 2339) : QSize(2339, 1654));
    QCOMPARE(page.pixel(0, 0), qRgb(255, 255, 255));
    QCOMPARE(scene()->selectedDeviceId(), selected);
    QVERIFY(saveScreenshot(QPixmap::fromImage(page), "f15", "5-page-en"));

    // 6. Russian and Kazakh
    for (const auto &[language, tag] :
         { std::pair{ Language::Russian, "ru" }, std::pair{ Language::Kazakh, "kk" } }) {
        installLanguage(language);
        QCoreApplication::sendPostedEvents();
        QCoreApplication::sendPostedEvents(); // the buttons' new layout
        const QString step = QString::fromLatin1(language == Language::Russian ? "6" : "7");
        QVERIFY(saveScreenshot(*window, "f15", step + u"-tab-"_s + QLatin1String(tag)));
        const QString path = folder.filePath(QLatin1String(tag) + u".png"_s);
        exportByButton("diagramPngButton", "exportDiagramPngDialog", path);
        QVERIFY(QFile::exists(path));
        QVERIFY(saveScreenshot(QPixmap::fromImage(QImage(path)), "f15",
                               step + u"-page-"_s + QLatin1String(tag)));
    }
    installLanguage(Language::English);
    QCoreApplication::sendPostedEvents();

    // 7. during the tutorial
    window->startTutorial(5);
    auto *label = named<QLabel>("tutorialStepLabel");
    QVERIFY(label);
    const QString stepText = label->text();
    const QString tutorialPng = folder.filePath(u"tutorial.png"_s);
    exportByButton("diagramPngButton", "exportDiagramPngDialog", tutorialPng);
    QVERIFY(QFile::exists(tutorialPng));
    QCOMPARE(label->text(), stepText);

    // 8. File -> New empties the diagram; the tutorial locks New, so it is skipped first
    QVERIFY(onModal<QMessageBox>(
            [](QMessageBox &question) {
                QTest::mouseClick(question.button(QMessageBox::Yes), Qt::LeftButton);
            },
            [&] { QTest::mouseClick(named<QPushButton>("tutorialSkipButton"), Qt::LeftButton); },
            "skipTutorialBox"));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!window->isTutorialRunning());
    QVERIFY(answerQuestion("saveChangesDiscard", [&] { clickFileAction("newAction"); }));
    QCOMPARE(diagram().nodes.size(), 1);
    QVERIFY(diagram().lines.isEmpty());
    QVERIFY2(diagram().warnings.isEmpty(), qPrintable(shownWarnings().join(u" | "_s)));
}

void TestDiagramGui::threePhaseSupplyAndCells()
{
    Project p(embeddedCatalog());
    addHousePanel(p);
    const Diagram d = traceDiagram(p);
    QCOMPARE(supplyLines(p, d),
             QStringList({ u"Supply 400 V"_s, u"Feed 5×6 mm²"_s, u"L1 4.4 kW, 18.9 A"_s,
                           u"L2 2.5 kW, 10.7 A"_s, u"L3 6.3 kW, 27.5 A"_s, u"Total 13.1 kW"_s }));
    QCOMPARE(rowHeaders(true),
             QStringList({ u"Line"_s, u"Phase"_s, u"Purpose"_s, u"Cable"_s, u"Length"_s, u"Power"_s,
                           u"Current"_s }));
    const auto cells = [&](const QString &device) {
        return lineCells(p, d.lines[d.nodes[nodeOf(d, device)].line]);
    };
    QCOMPARE(cells(u"d6"_s).mid(0, 4),
             QStringList({ u"QF2 C16"_s, u"L1 L2 L3"_s, u"Cooktop 1"_s, u"5×2.5"_s }));
    QCOMPARE(cells(u"d6"_s).mid(5), QStringList({ u"7000 W"_s, u"10.1 A"_s }));
    QCOMPARE(cells(u"d10"_s).mid(0, 3),
             QStringList({ u"QF6 C16"_s, u"L3"_s, u"Socket 3 (Kettle, Electric heater)"_s }));

    installLanguage(Language::Russian);
    QCOMPARE(supplyLines(p, d)[1], u"Провод ввода 5×6 мм²"_s);
    installLanguage(Language::Kazakh);
    QCOMPARE(supplyLines(p, d)[1], u"Кіріс сымы 5×6 мм²"_s);
    installLanguage(Language::English);
    Wire feed = *p.wire(wireBetween(p, u"supply:L1"_s, u"d1:1"_s));
    feed.material = Material::Aluminium;
    QVERIFY(p.updateWire(feed));
    QCOMPARE(supplyLines(p, traceDiagram(p))[1], u"Feed 5×6 mm² Al"_s);

    SupplySettings supply = p.supplySettings();
    supply.voltage = 220;
    QVERIFY(p.setSupplySettings(supply));
    QCOMPARE(supplyLines(p, d)[0], u"Supply 380 V"_s);

    QVERIFY(p.removeWire(wireBetween(p, u"d10:2"_s, u"l7:L"_s)));
    const Diagram spare = traceDiagram(p);
    QCOMPARE(lineCells(p, spare.lines[spare.nodes[nodeOf(spare, u"d10"_s)].line]),
             QStringList({ u"QF6 C16"_s, u"L3"_s, u"Spare"_s, u""_s, u""_s, u""_s, u""_s }));

    Project empty(embeddedCatalog());
    QVERIFY(empty.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    QCOMPARE(supplyLines(empty, traceDiagram(empty)),
             QStringList({ u"Supply 400 V"_s, u"L1 0.0 kW, 0.00 A"_s, u"L2 0.0 kW, 0.00 A"_s,
                           u"L3 0.0 kW, 0.00 A"_s, u"Total 0.0 kW"_s }));
}

void TestDiagramGui::threePhaseWarningTexts()
{
    Project p(embeddedCatalog());
    addHousePanel(p);
    const Diagram d = traceDiagram(p);
    constexpr Conductor L1 = Conductor::L1, L2 = Conductor::L2, L3 = Conductor::L3;
    const auto text = [&](DiagramWarning w, const QList<Conductor> &phases) {
        w.phases = phases;
        return warningText(p, d, w);
    };
    QCOMPARE(text(W(Kind::PhasesJoined, { u"d8"_s, u"d9"_s }), { L1, L2 }),
             u"QF4, QF5: phases L1 L2 joined"_s);
    QCOMPARE(text(W(Kind::PhasesJoined, { u""_s, u"d7"_s }), { L1, L2 }),
             u"Supply, QF3: phases L1 L2 joined"_s);
    QCOMPARE(text(W(Kind::PhasesJoined, {}), { L1, L2 }), u"phases L1 L2 joined"_s);
    QCOMPARE(text(W(Kind::BetweenPhases, { u"l2"_s }), { L1, L2 }),
             u"Lamp 2: between phases L1 and L2, 400 V"_s);
    QCOMPARE(text(W(Kind::RelaySkipped, { u"d2"_s, u"d3"_s }), { L3 }),
             u"L3 without a voltage relay, the other phases go through KV1, KV2"_s);
    QCOMPARE(text(W(Kind::RelaySkipped, { u"d2"_s }), { L2, L3 }),
             u"L2 L3 without a voltage relay, the other phases go through KV1"_s);
    QCOMPARE(text(W(Kind::MissingPhase, { u"d1"_s }), { L1, L3 }), u"QF1: gets only L1 L3"_s);
    QCOMPARE(text(W(Kind::MissingPhase, { u"l11"_s }), { L1 }), u"Cooktop 1: gets only L1"_s);
    QCOMPARE(text(W(Kind::CannotMerge, { u"d5"_s }), {}),
             u"QD1: the phases come together in a way the diagram can't show"_s);
    QCOMPARE(text(W(Kind::CannotMerge, { u"l11"_s }), {}),
             u"Cooktop 1: the phases come together in a way the diagram can't show"_s);
    QCOMPARE(text(W(Kind::LineToNeutral, {}), {}), u"Supply: L joined to N"_s);
    installLanguage(Language::Kazakh);
    QCOMPARE(text(W(Kind::RelaySkipped, { u"d2"_s, u"d3"_s }), { L3 }),
             u"L3 кернеу релесін айналып өтеді, басқа фазалар KV1, KV2 арқылы өтеді"_s);
    installLanguage(Language::Russian);
    QCOMPARE(text(W(Kind::RelaySkipped, { u"d2"_s, u"d3"_s }), { L3 }),
             u"L3 в обход реле напряжения, другие фазы идут через KV1, KV2"_s);
    installLanguage(Language::English);
}

// The trace gives these kinds a line; without one the text still says what is wrong.
void TestDiagramGui::warningsWithoutALine()
{
    Project p(embeddedCatalog());
    panel(p);
    const Diagram d = traceDiagram(p);
    QCOMPARE(warningText(p, d, W(Kind::TwoFeeds, { u"d4"_s, u"d5"_s })),
             u"fed from both QF3 and QF4"_s);
    QCOMPARE(warningText(p, d, N(-1, { u"d2"_s }, {})), u"N bypasses QD1"_s);
}

void TestDiagramGui::everyWireHasItsTexts_data()
{
    QTest::addColumn<bool>("house");
    QTest::newRow("tutorial panel") << false;
    QTest::newRow("house panel") << true;
}

// Every wire the panel can take, one at a time.
void TestDiagramGui::everyWireHasItsTexts()
{
    QFETCH(bool, house);
    Project p(embeddedCatalog());
    if (house) {
        addHousePanel(p);
    } else {
        addTutorialDevices(p);
        addTutorialWires(p);
        addTutorialLoads(p);
    }
    // The holes of a bar are one conductor, so its first free one stands for the others.
    QStringList terminals;
    QString lastBar;
    for (const QString &terminal : p.terminalIds()) {
        const QString object = terminalObject(terminal);
        if (object == u"nbar"_s || object == u"pebar"_s) {
            if (object == lastBar || p.wireCount(terminal) > 0)
                continue;
            lastBar = object;
        }
        terminals << terminal;
    }
    int wires = 0;
    for (const QString &from : std::as_const(terminals)) {
        for (const QString &to : std::as_const(terminals)) {
            const Wire wire{ {}, from, to, 2.5, p.conductorFor(from, to), 1 };
            if (from >= to || p.wireCheck(wire) != WireCheck::Ok)
                continue;
            const QString id = p.addWire(wire);
            const QString ends = from + u" - "_s + to;
            const Diagram d = traceDiagram(p);
            for (const DiagramWarning &w : d.warnings) {
                QVERIFY2(!::warningText(p, d, w).isEmpty(), qPrintable(ends));
                if (w.kind == Kind::TwoFeeds || w.kind == Kind::NeutralMismatch)
                    QVERIFY2(w.line >= 0 && !d.lines[w.line].loads.isEmpty(), qPrintable(ends));
            }
            QVERIFY(p.removeWire(id));
            ++wires;
        }
    }
    QVERIFY2(wires > 300, qPrintable(QString::number(wires)));
}

void TestDiagramGui::symbolLabels()
{
    Project p(embeddedCatalog());
    addHousePanel(p);
    QCOMPARE(deviceLabel(p, u"d2"_s, { u"d3"_s, u"d4"_s }),
             QStringList({ u"KV1–KV3"_s, u"63 A 1P+N"_s }));
    QCOMPARE(deviceLabel(p, u"d2"_s, { u"d4"_s }), QStringList({ u"KV1, KV3"_s, u"63 A 1P+N"_s }));
    PlacedDevice relay = *p.device(u"d3");
    relay.parameters[u"ratedCurrent"_s] = 40;
    QVERIFY(p.updateDevice(relay));
    QCOMPARE(deviceLabel(p, u"d2"_s, { u"d3"_s, u"d4"_s }),
             QStringList(
                     { u"KV1–KV3"_s, u"KV1 63 A 1P+N"_s, u"KV2 40 A 1P+N"_s, u"KV3 63 A 1P+N"_s }));
    // the rating lines differ, the leakage lines don't
    Project rcds(embeddedCatalog());
    const QString a = addDevice(rcds, u"rcd-2p-40-30"_s, 0, 0);
    const QString b = addDevice(rcds, u"rcd-2p-40-30"_s, 0, 2);
    PlacedDevice rcd = *rcds.device(b);
    rcd.parameters[u"ratedCurrent"_s] = 63;
    QVERIFY(rcds.updateDevice(rcd));
    QCOMPARE(deviceLabel(rcds, a, { b }),
             QStringList({ u"QD1–QD2"_s, u"QD1 40 A 2P"_s, u"QD2 63 A 2P"_s, u"30 mA, type A"_s }));
    // both differ: one line for each device still
    rcd.parameters[u"residualCurrent"_s] = 100;
    QVERIFY(rcds.updateDevice(rcd));
    QCOMPARE(deviceLabel(rcds, a, { b }),
             QStringList({ u"QD1–QD2"_s, u"QD1 40 A 2P, 30 mA, type A"_s,
                           u"QD2 63 A 2P, 100 mA, type A"_s }));
}

// A pump on three 1P breakers: one symbol, and one line with all three in its Line cell.
void TestDiagramGui::symbolFeedsALine()
{
    Project p(embeddedCatalog());
    QVERIFY(p.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    const QString pump = addLoad(p, "pump", QPointF(0, 500));
    for (int i = 0; i < 3; ++i) {
        const QString breaker = addDevice(p, u"breaker-1p-c16"_s, 0, i);
        const QString phase = u":L%1"_s.arg(i + 1);
        addWire(p, u"supply"_s + phase, breaker + u":1"_s, 0.3, 6);
        addWire(p, breaker + u":2"_s, pump + phase, LoadWireLength, 2.5);
    }
    Diagram d = traceDiagram(p);
    QCOMPARE(d.lines.size(), 1);
    QCOMPARE(lineCells(p, d.lines[0]).mid(0, 2), QStringList({ u"QF1–QF3 C16"_s, u"L1 L2 L3"_s }));
    PlacedDevice breaker = *p.device(u"d2");
    breaker.parameters[u"ratedCurrent"_s] = 10;
    QVERIFY(p.updateDevice(breaker));
    d = traceDiagram(p);
    QCOMPARE(lineCells(p, d.lines[0])[0], u"QF1 C16, QF2 C10, QF3 C16"_s);
}

// A symbol of three devices that differ, one column wide, beside a marked breaker.
void TestDiagramGui::wideLabelsClearTheNextColumn()
{
    for (const QString &presetId : { u"voltage-relay-63"_s, u"rcd-2p-40-30"_s }) {
        Project p(embeddedCatalog());
        QVERIFY(p.setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
        QVERIFY(p.setEnclosure(QString::fromLatin1(Project::ThreePhaseEnclosureId)));
        const QString main = addDevice(p, u"breaker-3p-c25"_s, 0, 0);
        const QString last = addDevice(p, u"breaker-3p-c16"_s, 1, 0);
        const QString marked = addDevice(p, u"breaker-1p-c16"_s, 0, 9);
        const QString pump = addLoad(p, "pump", QPointF(0, 500));
        for (int i = 0; i < 3; ++i) {
            const QString in = u":%1"_s.arg(2 * i + 1);
            const QString out = u":%1"_s.arg(2 * i + 2);
            const QString phase = u":L%1"_s.arg(i + 1);
            const QString id = addDevice(p, presetId, 0, 3 + 2 * i);
            addWire(p, u"supply"_s + phase, main + in, 0.3, 6);
            addWire(p, main + out, id + u":1"_s, 0.3, 6);
            addWire(p, id + u":2"_s, last + in, 0.3, 6);
            addWire(p, last + out, pump + phase, LoadWireLength, 2.5);
            PlacedDevice device = *p.device(id);
            device.parameters[u"ratedCurrent"_s] = i == 1 ? 63 : 40;
            if (presetId == u"rcd-2p-40-30"_s)
                device.parameters[u"residualCurrent"_s] = i == 1 ? 100 : 30;
            QVERIFY(p.updateDevice(device));
        }
        addWire(p, main + u":6"_s, marked + u":1"_s, 0.3, 6);
        addWire(p, marked + u":1"_s, marked + u":2"_s, 0.3, 6);
        for (const Language language : { Language::English, Language::Russian, Language::Kazakh }) {
            installLanguage(language);
            const DiagramDrawing drawing(p, traceDiagram(p));
            QCOMPARE(drawing.symbols().size(), 4);
            QCOMPARE(overlappingLabels(drawing, 0.001), QString());
            QCOMPARE(labelOutside(drawing), QString());
            for (const DiagramLabel &label : drawing.labels()) {
                const QRectF rect = label.rect.adjusted(0.001, 0.001, -0.001, -0.001);
                for (const QRectF &mark : drawing.marks())
                    QVERIFY2(!rect.intersects(mark), qPrintable(label.text));
                for (const DiagramDrawing::Symbol &symbol : drawing.symbols()) {
                    const QRectF box(symbol.top - QPointF(4, 0), QSizeF(8, 14));
                    QVERIFY2(!rect.intersects(box), qPrintable(label.text));
                    // Its own label stays between the bus above it and the bus below it.
                    if (qAbs(label.rect.left() - symbol.top.x() - 5) < 0.001
                        && qAbs(rect.center().y() - box.center().y()) < 10)
                        QVERIFY2(rect.top() > box.top() - 3 && rect.bottom() < box.bottom() + 3,
                                 qPrintable(label.text));
                }
            }
        }
        installLanguage(Language::English);
    }
}

void TestDiagramGui::threePhaseDiagram()
{
    QTemporaryDir folder;
    const QString file = folder.filePath(u"house.panel"_s);
    {
        Project p(embeddedCatalog());
        addHousePanel(p);
        QString error;
        QVERIFY2(saveProject(file, p, {}, error), qPrintable(error));
    }
    createWindow();
    QVERIFY(onModal<QFileDialog>([&](QFileDialog &dialog) { typeInFileDialog(dialog, file); },
                                 [&] { clickFileAction("openAction"); }));
    QVERIFY(window->project().threePhase());
    openDiagram();
    QVERIFY2(shownWarnings().isEmpty(), qPrintable(shownWarnings().join(u" | "_s)));
    const DiagramDrawing &drawing = diagramPanel().drawing();
    const QStringList texts = labelTexts(drawing);
    for (const QString &text : { u"KV1–KV3"_s, u"63 A 1P+N"_s, u"Supply 400 V"_s, u"Feed 5×6 mm²"_s,
                                 u"Phase"_s, u"L1 L2 L3"_s })
        QVERIFY2(texts.contains(text), qPrintable(text));
    // the lines of one label touch, and their rects can overlap by a rounding error
    constexpr qreal slack = 0.001;
    QCOMPARE(overlappingLabels(drawing, slack), QString());
    QCOMPARE(labelOutside(drawing), QString());

    const QString pdf = folder.filePath(u"house.pdf"_s);
    exportByButton("diagramPdfButton", "exportDiagramPdfDialog", pdf);
    QVERIFY(readAll(pdf).startsWith("%PDF"));
    const DiagramPrint print(window->project(), u"house"_s, QDate::currentDate());
    const bool portrait = print.orientation() == QPageLayout::Portrait;
    auto *dock = named<QDockWidget>("diagramDock");
    for (const auto &[language, tag] :
         { std::pair{ Language::English, "en" }, std::pair{ Language::Russian, "ru" },
           std::pair{ Language::Kazakh, "kk" } }) {
        installLanguage(language);
        QCoreApplication::sendPostedEvents();
        QCoreApplication::sendPostedEvents(); // the buttons' new layout
        QCOMPARE(overlappingLabels(drawing, slack), QString());
        QCOMPARE(labelOutside(drawing), QString());
        const QString step = QLatin1String(tag);
        QVERIFY(saveScreenshot(*window, "f17-diagram", u"tab-"_s + step));
        const QString png = folder.filePath(step + u".png"_s);
        exportByButton("diagramPngButton", "exportDiagramPngDialog", png);
        const QImage page(png);
        QCOMPARE(page.size(), portrait ? QSize(1654, 2339) : QSize(2339, 1654));
        QVERIFY(saveScreenshot(QPixmap::fromImage(page), "f17-diagram", u"page-"_s + step));
    }
    installLanguage(Language::English);
    // Docked, a diagram this tall is too small to read, so the user floats it.
    auto *floatButton = dock->findChild<QAbstractButton *>(u"qt_dockwidget_floatbutton"_s);
    QVERIFY(floatButton);
    QTest::mouseClick(floatButton, Qt::LeftButton);
    QVERIFY(dock->isFloating());
    dock->resize(1300, 1000);
    for (const auto &[language, tag] :
         { std::pair{ Language::English, "en" }, std::pair{ Language::Russian, "ru" },
           std::pair{ Language::Kazakh, "kk" } }) {
        installLanguage(language);
        QCoreApplication::sendPostedEvents();
        QCoreApplication::sendPostedEvents();
        QVERIFY(saveScreenshot(*dock, "f17-diagram", u"floating-"_s + QLatin1String(tag)));
    }
}

// The cooktop's L2 wired to QD1's L2 input as well: KV2, which has no line, feeds it beside QF2.
void TestDiagramGui::threePhaseLoadFedTwice()
{
    createWindow();
    addHousePanel(window->project());
    openDiagram();
    canvas->fitToPanel();
    QVERIFY(shownWarnings().isEmpty());
    wireMode(true);
    clickTerminal(u"l11:L2"_s);
    clickTerminal(u"d5:3"_s);
    QVERIFY(!wireBetween(window->project(), u"l11:L2"_s, u"d5:3"_s).isEmpty());
    QCOMPARE(shownWarnings(),
             QStringList(
                     { u"Cooktop 1: fed from both KV2 and QF2"_s,
                       u"Cooktop 1: the phases come together in a way the diagram can't show"_s }));
    QVERIFY(saveScreenshot(*window, "f17-diagram", "fed-twice"));
    QTemporaryDir folder;
    const QString png = folder.filePath(u"d.png"_s);
    exportByButton("diagramPngButton", "exportDiagramPngDialog", png);
    QVERIFY(saveScreenshot(QPixmap(png), "f17-diagram", "fed-twice-page"));
}

QTEST_MAIN(TestDiagramGui)
#include "tst_diagram.moc"
