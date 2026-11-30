// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/diagramtext.h"
#include "app/language.h"
#include "app/settings.h"
#include "core/catalog.h"
#include "core/diagram.h"
#include "core/project.h"
#include "editorhelpers.h"
#include "testsettings.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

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

// The wire with these ends, in either direction
QString wireBetween(const Project &project, const QString &from, const QString &to)
{
    for (const Wire &w : project.wires()) {
        if ((w.from == from && w.to == to) || (w.from == to && w.to == from))
            return w.id;
    }
    qFatal("no wire %s -> %s", qPrintable(from), qPrintable(to));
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

QTEST_MAIN(TestDiagramGui)
#include "tst_diagram.moc"
