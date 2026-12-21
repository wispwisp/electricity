// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/diagramtext.h"

#include "app/currenttext.h"
#include "app/eventtext.h"
#include "app/language.h"
#include "core/project.h"

#include <QCoreApplication>
#include <QLocale>

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace Qt::StringLiterals;

namespace {

class DiagramText
{
    Q_DECLARE_TR_FUNCTIONS(DiagramText)
};

QString catalogText(const QString &source)
{
    return QCoreApplication::translate("Catalog", source.toUtf8().constData());
}

QLocale currentLocale()
{
    return QLocale(languageCode(currentLanguage()));
}

QString powerText(double power)
{
    QLocale locale = currentLocale();
    locale.setNumberOptions(QLocale::OmitGroupSeparator);
    return QCoreApplication::translate("PaletteWidget", "%1 W")
            .arg(locale.toString(qRound64(power)));
}

QString kilowattText(double power)
{
    return DiagramText::tr("%1 kW").arg(currentLocale().toString(power / 1000, 'f', 1));
}

QString feedText(const QString &sections, Material material)
{
    return DiagramText::tr("Feed %1 mm²").arg(sections)
            + (material == Material::Aluminium ? u" Al"_s : QString());
}

// V between two phases, as it is named: 230 -> 400, 220 -> 380
double phaseToPhaseVoltage(const Project &project)
{
    return std::round(project.supplySettings().voltage * std::numbers::sqrt3 / 10) * 10;
}

// "L1 L2 L3"
QString phasesText(const QList<Conductor> &phases)
{
    QStringList names;
    for (const Conductor phase : phases)
        names << phaseName(phase);
    return names.join(u' ');
}

QString numbersText(QList<int> numbers)
{
    std::ranges::sort(numbers);
    QStringList parts;
    for (qsizetype i = 0; i < numbers.size();) {
        qsizetype end = i;
        while (end + 1 < numbers.size() && numbers[end + 1] == numbers[end] + 1)
            ++end;
        parts << (end > i ? QString::number(numbers[i]) + u'–' + QString::number(numbers[end])
                          : QString::number(numbers[i]));
        i = end + 1;
    }
    return parts.join(u", "_s);
}

QString namesText(const Project &project, const QStringList &devices)
{
    QStringList names;
    for (const QString &id : devices)
        names << project.designation(id);
    return names.join(u", "_s);
}

// "KV1–KV3"; "KV1, KV3" if one between them isn't in the symbol
QString symbolText(const Project &project, const QStringList &devices)
{
    const auto number = [&project](const QString &id) {
        const QString type = project.device(id)->type;
        const QString prefix = project.catalog().deviceType(type)->designation;
        return project.designation(id).sliced(prefix.size()).toInt();
    };
    if (devices.size() > 1
        && number(devices.last()) - number(devices.first()) == devices.size() - 1)
        return project.designation(devices.first()) + u'–' + project.designation(devices.last());
    return namesText(project, devices);
}

// The texts of the devices, in their order: one if they are equal, else each after its designation.
QStringList symbolTexts(const Project &project, const QStringList &devices,
                        const QStringList &texts)
{
    if (texts.count(texts.first()) == texts.size())
        return { texts.first() };
    QStringList named;
    for (qsizetype i = 0; i < devices.size(); ++i)
        named << project.designation(devices[i]) + u' ' + texts[i];
    return named;
}

QString leakageText(const PlacedDevice &device)
{
    QStringList leakage;
    if (device.parameters.contains(u"residualCurrent"_s))
        leakage << QCoreApplication::translate("EventText", "%1 mA")
                           .arg(device.parameters.value(u"residualCurrent"_s).toInt());
    if (device.parameters.contains(u"rcdType"_s))
        leakage << QCoreApplication::translate("PartsListText", "type %1")
                           .arg(device.parameters.value(u"rcdType"_s).toString());
    return leakage.join(u", "_s);
}

// The device's designation; the supply's name for ""
QString feederName(const Project &project, const QString &device)
{
    return device.isEmpty() ? objectName(project, u"supply"_s) : project.designation(device);
}

QString objectsText(const Project &project, const DiagramWarning &warning)
{
    if (warning.objects.isEmpty())
        return objectName(project, u"supply"_s);
    return namesText(project, warning.objects);
}

} // namespace

QString loadsText(const Project &project, const QStringList &loads, const QStringList &appliances)
{
    QStringList types; // load types in order of first appearance
    QList<QList<int>> numbers;
    for (const QString &id : loads) {
        const QString type = project.load(id)->type;
        qsizetype at = types.indexOf(type);
        if (at < 0) {
            types << type;
            numbers.emplace_back();
            at = types.size() - 1;
        }
        numbers[at] << project.loadNumber(id);
    }
    QStringList parts;
    for (qsizetype i = 0; i < types.size(); ++i)
        parts << catalogText(project.catalog().loadType(types[i])->caption) + u' '
                        + numbersText(numbers[i]);
    QString text = parts.join(u"; "_s);
    if (!appliances.isEmpty()) {
        QStringList names;
        for (const QString &id : appliances)
            names << catalogText(project.catalog().loadType(project.load(id)->type)->name);
        text += u" ("_s + names.join(u", "_s) + u')';
    }
    return text;
}

QString cableText(const DiagramCable &cable)
{
    QStringList parts;
    for (qsizetype i = 0; i < cable.sections.size();) {
        const double section = cable.sections[i];
        qsizetype count = 0;
        while (i < cable.sections.size() && cable.sections[i] == section) {
            ++count;
            ++i;
        }
        parts << QString::number(count) + u'×' + currentLocale().toString(section);
    }
    return parts.join(u'+') + (cable.material == Material::Aluminium ? u" Al"_s : QString());
}

QStringList deviceLabel(const Project &project, const QString &deviceId, const QStringList &others)
{
    const QStringList devices = QStringList{ deviceId } + others;
    QStringList ratings;
    QStringList leakages;
    for (const QString &id : devices) {
        const PlacedDevice &device = *project.device(id);
        ratings << ratingText(device) + u' ' + device.poles;
        leakages << leakageText(device);
    }
    QStringList label{ symbolText(project, devices) };
    // of one type, so all of them have a leakage text or none
    if (!leakages.first().isEmpty() && symbolTexts(project, devices, ratings).size() > 1
        && symbolTexts(project, devices, leakages).size() > 1) {
        for (qsizetype i = 0; i < devices.size(); ++i)
            ratings[i] += u", "_s + leakages[i];
        leakages.fill({});
    }
    label << symbolTexts(project, devices, ratings);
    if (!leakages.first().isEmpty())
        label << symbolTexts(project, devices, leakages);
    return label;
}

QStringList supplyLines(const Project &project, const Diagram &diagram)
{
    const QLocale locale = currentLocale();
    if (diagram.threePhase) {
        QStringList lines{
            DiagramText::tr("Supply %1 V").arg(locale.toString(phaseToPhaseVoltage(project)))
        };
        if (!diagram.feed.sections.isEmpty())
            lines << feedText(cableText({ diagram.feed.sections, Material::Copper }),
                              diagram.feed.material);
        for (qsizetype i = 0; i < diagram.phasePower.size(); ++i)
            lines << phaseName(Phases.at(i)) + u' ' + kilowattText(diagram.phasePower[i]) + u", "_s
                            + currentText(diagram.phaseCurrent[i]);
        lines << DiagramText::tr("Total %1").arg(kilowattText(diagram.power));
        return lines;
    }
    QStringList lines{
        DiagramText::tr("Supply %1 V").arg(locale.toString(project.supplySettings().voltage))
    };
    if (diagram.feedSection > 0)
        lines << feedText(locale.toString(diagram.feedSection), diagram.feedMaterial);
    lines << DiagramText::tr("Total %1, %2")
                     .arg(powerText(diagram.power), currentText(diagram.current));
    return lines;
}

QStringList rowHeaders(bool threePhase)
{
    QStringList headers{ DiagramText::tr("Line"),  DiagramText::tr("Purpose"),
                         DiagramText::tr("Cable"), DiagramText::tr("Length"),
                         DiagramText::tr("Power"), DiagramText::tr("Current") };
    if (threePhase)
        headers.insert(1, DiagramText::tr("Phase"));
    return headers;
}

QStringList lineCells(const Project &project, const DiagramLine &line)
{
    QString name;
    if (line.ownBreaker && !line.device.isEmpty()) {
        const QStringList devices = QStringList{ line.device } + line.others;
        QStringList ratings;
        for (const QString &id : devices)
            ratings << ratingText(*project.device(id));
        const QStringList texts = symbolTexts(project, devices, ratings);
        name = texts.size() == 1 ? symbolText(project, devices) + u' ' + texts.first()
                                 : texts.join(u", "_s);
    }
    QStringList cells{ name, DiagramText::tr("Spare"), {}, {}, {}, {} };
    if (!line.loads.isEmpty()) {
        QStringList cables;
        for (const DiagramCable &cable : line.cables)
            cables << cableText(cable);
        cells = { name,
                  loadsText(project, line.loads, line.appliances),
                  cables.join(u", "_s),
                  DiagramText::tr("%1 m").arg(currentLocale().toString(line.length)),
                  powerText(line.power),
                  currentText(line.current) };
    }
    if (project.threePhase())
        cells.insert(1, phasesText(line.phases));
    return cells;
}

QString warningText(const Project &project, const Diagram &diagram, const DiagramWarning &warning)
{
    using Kind = DiagramWarning::Kind;
    // its line's loads and a colon; nothing if it has no line
    const auto lineName = [&] {
        const DiagramLine line = diagram.lines.value(warning.line);
        return line.loads.isEmpty() ? QString() : loadsText(project, line.loads) + u": "_s;
    };
    // its loads, or its device or the supply
    const auto subject = [&] {
        return project.load(warning.objects.value(0)) ? loadsText(project, warning.objects)
                                                      : objectsText(project, warning);
    };
    switch (warning.kind) {
    case Kind::Bypassed:
        return objectsText(project, warning) + u": "_s
                + DiagramText::tr("bypassed: a wire joins its input and output");
    case Kind::Loop:
        return objectsText(project, warning) + u": "_s + DiagramText::tr("loop in the wiring");
    case Kind::TwoFeeds:
        return lineName()
                + DiagramText::tr("fed from both %1 and %2")
                          .arg(feederName(project, warning.objects.value(0)),
                               feederName(project, warning.objects.value(1)));
    case Kind::NoFeed:
        return subject() + u": "_s + DiagramText::tr("no feed");
    case Kind::NoNeutral:
        return loadsText(project, warning.objects) + u": "_s + DiagramText::tr("no N");
    case Kind::NeutralMismatch: {
        QStringList parts;
        if (!warning.bypassed.isEmpty())
            parts << DiagramText::tr("N bypasses %1").arg(namesText(project, warning.bypassed));
        if (!warning.through.isEmpty())
            parts << DiagramText::tr("N goes through %1").arg(namesText(project, warning.through));
        return lineName() + parts.join(u"; "_s);
    }
    case Kind::LineToNeutral:
        return objectsText(project, warning) + u": "_s + DiagramText::tr("L joined to N");
    case Kind::Swapped:
        return loadsText(project, warning.objects) + u": "_s + DiagramText::tr("L and N swapped");
    case Kind::LineToEarth:
        return objectsText(project, warning) + u": "_s + DiagramText::tr("L joined to PE");
    case Kind::PhaseOnNeutral:
        return feederName(project, warning.objects.value(0)) + u": "_s
                + DiagramText::tr("L on the N terminal of %1")
                          .arg(project.designation(warning.objects.value(1)));
    case Kind::PhasesJoined: {
        QString joined = DiagramText::tr("phases %1 joined").arg(phasesText(warning.phases));
        if (warning.objects.isEmpty())
            return joined;
        QStringList feeders;
        for (const QString &device : warning.objects)
            feeders << feederName(project, device);
        return feeders.join(u", "_s) + u": "_s + joined;
    }
    case Kind::BetweenPhases:
        return subject() + u": "_s
                + DiagramText::tr("between phases %1 and %2, %3 V")
                          .arg(phaseName(warning.phases.value(0)),
                               phaseName(warning.phases.value(1)),
                               currentLocale().toString(phaseToPhaseVoltage(project)));
    case Kind::RelaySkipped:
        return DiagramText::tr("%1 without a voltage relay, the other phases go through %2")
                .arg(phasesText(warning.phases), namesText(project, warning.objects));
    case Kind::MissingPhase:
        return subject() + u": "_s
                + DiagramText::tr("gets only %1").arg(phasesText(warning.phases));
    case Kind::CannotMerge:
        return subject() + u": "_s
                + DiagramText::tr("the phases come together in a way the diagram can't show");
    }
    return {};
}
