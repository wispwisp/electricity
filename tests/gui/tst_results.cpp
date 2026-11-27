// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/eventtext.h"
#include "app/language.h"
#include "app/settings.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "testsettings.h"

#include <QApplication>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

namespace {

QString addWire(Project &project, const QString &from, const QString &to, double length,
                double section)
{
    Wire wire{ {}, from, to, section };
    wire.conductor = project.conductorFor(from, to);
    wire.length = length;
    const QString id = project.addWire(wire);
    if (id.isEmpty())
        qFatal("wire refused: %s -> %s", qPrintable(from), qPrintable(to));
    return id;
}

// As tst_protecting's: d6, a 1P C32 at (0, 7) fed from d5:1 by 0.3 m of 6 mm², and l11, a 9 kW
// cooktop wired to d6 and the bars by 15 m of 1.5 mm². Returns the id of its L wire.
QString addCooktopCircuit(Project &project)
{
    const Preset *c32 = nullptr;
    for (const Preset &p : project.catalog().presets) {
        if (p.id == u"breaker-1p-c32"_s)
            c32 = &p;
    }
    if (!c32 || project.addDevice(deviceFromPreset(*c32, 0, 7)) != u"d6"_s)
        qFatal("no d6");
    PlacedLoad cooktop = loadFromType(*project.catalog().loadType(u"cooktop"_s), QPointF(432, 270));
    cooktop.power = 9000;
    if (project.addLoad(cooktop) != u"l11"_s)
        qFatal("no l11");
    addWire(project, u"d5:1"_s, u"d6:1"_s, 0.3, 6);
    const QString line = addWire(project, u"d6:2"_s, u"l11:L"_s, 15, 1.5);
    addWire(project, u"nbar:5"_s, u"l11:N"_s, 15, 1.5);
    addWire(project, u"pebar:5"_s, u"l11:PE"_s, 15, 1.5);
    return line;
}

// The log entries of a simulation, each taken from the project at the moment it was logged.
class Log
{
public:
    Log(const Project &project, Simulation &simulation)
        : m_project(project)
    {
        QObject::connect(
                &simulation, &Simulation::logged, &m_context,
                [this](const SimulationEvent &event) { m_entries << logEntry(m_project, event); });
    }
    [[nodiscard]] qsizetype size() const { return m_entries.size(); }
    LogEntry &entry(qsizetype i) { return m_entries[i]; }
    QString text(qsizetype i) { return logText(m_project, m_entries[i]); }
    QString last() { return text(size() - 1); }
    QStringList texts()
    {
        QStringList list;
        for (qsizetype i = 0; i < size(); ++i)
            list << text(i);
        return list;
    }
    // the index of the first entry of this kind and object; -1 if none
    [[nodiscard]] qsizetype find(SimulationEvent::Kind kind, const QString &id,
                                 SimulationEvent::Kind ends = SimulationEvent::Kind::Tripped) const
    {
        for (qsizetype i = 0; i < size(); ++i) {
            const SimulationEvent &e = m_entries[i].event;
            if (e.kind == kind && e.id == id
                && (kind != SimulationEvent::Kind::Cleared || e.ends == ends))
                return i;
        }
        return -1;
    }

private:
    const Project &m_project;
    QObject m_context;
    QList<LogEntry> m_entries;
};

} // namespace

class TestResults : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void actionTexts();
    void surgeAndReplaceTexts();
    void stairwellResetText();
    void relayTexts();
    void wireTextsNameTheConductor();
    void linesKeepTheMomentsNumbers();
    void linesNameObjectsAsNow();
    void deletedObjectKeepsItsLastName();
    void russianTexts();

private:
    // the tutorial panel with or without the relay, and its loads
    void addPanel(bool relay = false);

    std::unique_ptr<Project> project;
    std::unique_ptr<Simulation> simulation;
};

void TestResults::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestResults::init()
{
    project = std::make_unique<Project>(embeddedCatalog());
    simulation = std::make_unique<Simulation>(*project);
}

void TestResults::cleanup()
{
    simulation.reset();
    project.reset();
    installLanguage(Language::English);
}

void TestResults::addPanel(bool relay)
{
    if (relay) {
        addRelayTutorialPanel(*project);
    } else {
        addTutorialDevices(*project);
        addTutorialWires(*project);
    }
    addTutorialLoads(*project);
}

void TestResults::actionTexts()
{
    addPanel();
    Log log(*project, *simulation);

    simulation->setOn(u"d1"_s, true);
    QCOMPARE(log.last(), u"QF1 switched on"_s);
    simulation->setOn(u"l1"_s, true);
    QCOMPARE(log.last(), u"Lamp 1 switched on"_s);
    simulation->setOn(u"l1"_s, false);
    QCOMPARE(log.last(), u"Lamp 1 switched off"_s);

    simulation->setOn(u"d2"_s, true);
    simulation->setOn(u"d4"_s, true);
    const qsizetype mark = log.size();
    simulation->setFault(u"l3"_s, Fault::ShortCircuit);
    QCOMPARE(log.text(mark), u"Socket 1: short circuit"_s);
    QCOMPARE(log.entry(mark + 1).event.kind, SimulationEvent::Kind::Tripped);
    QCOMPARE(log.text(mark + 1), eventText(*project, log.entry(mark + 1).event));
    simulation->setFault(u"l3"_s, Fault::None);
    QCOMPARE(log.last(), u"Socket 1: fault removed"_s);
    simulation->setOn(u"d4"_s, true);
    QCOMPARE(log.last(), u"QF3 reset"_s);

    simulation->setFault(u"l1"_s, Fault::Leakage);
    QCOMPARE(log.last(), u"Lamp 1: leakage"_s);
    simulation->setFault(u"l1"_s, Fault::EarthFault);
    QCOMPARE(log.last(), u"Lamp 1: earth fault"_s);
    simulation->setFaultResistance(u"l1"_s, 5);
    QCOMPARE(log.last(), u"Lamp 1: fault resistance 5 Ω"_s);
}

void TestResults::surgeAndReplaceTexts()
{
    addPanel();
    for (const char *id : { "d1", "d2", "d3", "d4", "d5", "l1", "l2", "l7", "l8", "l9", "l10" })
        QVERIFY(simulation->setOn(QString::fromLatin1(id), true));
    Log log(*project, *simulation);

    QVERIFY(simulation->startSurge());
    QVERIFY(log.texts().contains(u"Voltage surge: 350 V"_s));
    QVERIFY(log.texts().indexOf(QRegularExpression(u"^TV burned out at \\d+ V$"_s)) >= 0);
    simulation->step(10);
    QVERIFY(log.texts().contains(u"Voltage back to normal: 230 V"_s));
    QVERIFY(simulation->replace(u"l7"_s));
    QCOMPARE(log.last(), u"TV replaced"_s);
}

void TestResults::stairwellResetText()
{
    const QString bare = addWire(*project, u"supply:L"_s, u"supply:N"_s, 0.3, 2.5);
    QCOMPARE(simulation->tripCause(SupplyBreakerId), TripCause::ShortCircuit);
    QVERIFY(project->removeWire(bare));
    Log log(*project, *simulation);

    QVERIFY(simulation->resetSupplyBreaker());
    QCOMPARE(log.last(), u"Stairwell breaker reset"_s);
}

void TestResults::relayTexts()
{
    addPanel(true);
    Log log(*project, *simulation);

    simulation->setOn(u"d1"_s, true);
    QCOMPARE(log.last(), u"QF1 switched on"_s);
    simulation->step(5);
    QCOMPARE(log.last(), u"KV1 switched on: 230 V"_s);
    simulation->setOn(u"d1"_s, false);
    const QStringList texts = log.texts();
    QCOMPARE(texts.mid(texts.size() - 2),
             (QStringList{ u"QF1 switched off"_s, u"KV1 lost power"_s }));
}

void TestResults::wireTextsNameTheConductor()
{
    addPanel();
    const QString line = addCooktopCircuit(*project);
    Log log(*project, *simulation);
    for (const char *id : { "d1", "d2", "d6", "l11" })
        QVERIFY(simulation->setOn(QString::fromLatin1(id), true));
    simulation->step(400);

    const qsizetype overheating = log.find(SimulationEvent::Kind::Overheating, line);
    QVERIFY(overheating >= 0);
    const Wire &wire = *project->wire(line);
    const QString name = wireName(*project, wire);
    QCOMPARE(log.text(overheating),
             eventText(*project, log.entry(overheating).event).replace(name, name + u" L"_s));

    simulation->setOn(u"l11"_s, false);
    simulation->step(2000);
    const qsizetype cooled
            = log.find(SimulationEvent::Kind::Cleared, line, SimulationEvent::Kind::Overloaded);
    QVERIFY(cooled >= 0);
    QCOMPARE(log.text(cooled), u"Wire %1 L back to normal"_s.arg(name));
}

void TestResults::linesKeepTheMomentsNumbers()
{
    addPanel();
    const QString line = addCooktopCircuit(*project);
    Log log(*project, *simulation);
    for (const char *id : { "d1", "d2", "d4", "d6", "l11" })
        QVERIFY(simulation->setOn(QString::fromLatin1(id), true));
    simulation->step(400);
    const qsizetype overheating = log.find(SimulationEvent::Kind::Overheating, line);
    QVERIFY(overheating >= 0);
    simulation->setFault(u"l3"_s, Fault::ShortCircuit);
    const qsizetype trip = log.find(SimulationEvent::Kind::Tripped, u"d4"_s);
    QVERIFY(trip >= 0);
    const QString overheatingText = log.text(overheating);
    const QString tripText = log.text(trip);
    QVERIFY2(overheatingText.contains(u"1.5 mm²"_s), qPrintable(overheatingText));
    QVERIFY2(tripText.contains(u"on C16"_s), qPrintable(tripText));

    Wire thicker = *project->wire(line);
    thicker.section = 2.5;
    QVERIFY(project->updateWire(thicker));
    PlacedDevice bigger = *project->device(u"d4"_s);
    bigger.parameters[u"ratedCurrent"_s] = 25;
    QVERIFY(project->updateDevice(bigger));
    QCOMPARE(log.text(overheating), overheatingText);
    QCOMPARE(log.text(trip), tripText);
}

void TestResults::linesNameObjectsAsNow()
{
    addPanel();
    Log log(*project, *simulation);
    for (const char *id : { "d1", "d2", "d4" })
        QVERIFY(simulation->setOn(QString::fromLatin1(id), true));
    simulation->setFault(u"l3"_s, Fault::ShortCircuit);
    const qsizetype trip = log.find(SimulationEvent::Kind::Tripped, u"d4"_s);
    QVERIFY(trip >= 0);
    QVERIFY(log.text(trip).startsWith(u"QF3 tripped: short circuit"_s));

    // QF2 goes, so d4 is the second breaker from the left
    QVERIFY(project->removeDevice(u"d3"));
    QVERIFY2(log.text(trip).startsWith(u"QF2 tripped: short circuit"_s),
             qPrintable(log.text(trip)));
}

void TestResults::deletedObjectKeepsItsLastName()
{
    addPanel();
    Log log(*project, *simulation);
    simulation->setOn(u"l1"_s, true);
    QCOMPARE(log.last(), u"Lamp 1 switched on"_s);

    QVERIFY(project->removeLoad(u"l1"));
    QCOMPARE(log.last(), u"Lamp 1 switched on"_s);
    installLanguage(Language::Russian);
    QCOMPARE(log.last(), u"Lamp 1: включение"_s);
}

void TestResults::russianTexts()
{
    installLanguage(Language::Russian);
    addPanel(true);
    Log log(*project, *simulation);
    simulation->setOn(u"d1"_s, true);
    QCOMPARE(log.last(), u"QF1: включение"_s);
    simulation->step(5);
    QCOMPARE(log.last(), u"KV1: включение, 230 В"_s);
}

QTEST_MAIN(TestResults)
#include "tst_results.moc"
