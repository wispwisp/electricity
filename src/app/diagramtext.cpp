// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/diagramtext.h"

#include "app/currenttext.h"
#include "app/eventtext.h"
#include "app/language.h"
#include "core/project.h"

#include <QCoreApplication>
#include <QLocale>

#include <algorithm>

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

QStringList deviceLabel(const Project &project, const QString &deviceId)
{
    const PlacedDevice &device = *project.device(deviceId);
    QStringList label{ project.designation(deviceId), ratingText(device) + u' ' + device.poles };
    QStringList leakage;
    if (device.parameters.contains(u"residualCurrent"_s))
        leakage << QCoreApplication::translate("EventText", "%1 mA")
                           .arg(device.parameters.value(u"residualCurrent"_s).toInt());
    if (device.parameters.contains(u"rcdType"_s))
        leakage << QCoreApplication::translate("PartsListText", "type %1")
                           .arg(device.parameters.value(u"rcdType"_s).toString());
    if (!leakage.isEmpty())
        label << leakage.join(u", "_s);
    return label;
}

QStringList supplyLines(const Project &project, const Diagram &diagram)
{
    const QLocale locale = currentLocale();
    QStringList lines{
        DiagramText::tr("Supply %1 V").arg(locale.toString(project.supplySettings().voltage))
    };
    if (diagram.feedSection > 0)
        lines << DiagramText::tr("Feed %1 mm²").arg(locale.toString(diagram.feedSection))
                        + (diagram.feedMaterial == Material::Aluminium ? u" Al"_s : QString());
    lines << DiagramText::tr("Total %1, %2")
                     .arg(powerText(diagram.power), currentText(diagram.current));
    return lines;
}

QStringList rowHeaders()
{
    return { DiagramText::tr("Line"),   DiagramText::tr("Purpose"), DiagramText::tr("Cable"),
             DiagramText::tr("Length"), DiagramText::tr("Power"),   DiagramText::tr("Current") };
}

QStringList lineCells(const Project &project, const DiagramLine &line)
{
    QString name;
    if (line.ownBreaker && !line.device.isEmpty())
        name = project.designation(line.device) + u' ' + ratingText(*project.device(line.device));
    if (line.loads.isEmpty())
        return { name, DiagramText::tr("Spare"), {}, {}, {}, {} };
    QStringList cables;
    for (const DiagramCable &cable : line.cables)
        cables << cableText(cable);
    return { name,
             loadsText(project, line.loads, line.appliances),
             cables.join(u", "_s),
             DiagramText::tr("%1 m").arg(currentLocale().toString(line.length)),
             powerText(line.power),
             currentText(line.current) };
}

QString warningText(const Project &project, const Diagram &diagram, const DiagramWarning &warning)
{
    using Kind = DiagramWarning::Kind;
    const auto lineName = [&] {
        const DiagramLine &line = diagram.lines[warning.line];
        return loadsText(project, line.loads);
    };
    switch (warning.kind) {
    case Kind::Bypassed:
        return objectsText(project, warning) + u": "_s
                + DiagramText::tr("bypassed: a wire joins its input and output");
    case Kind::Loop:
        return objectsText(project, warning) + u": "_s + DiagramText::tr("loop in the wiring");
    case Kind::TwoFeeds:
        return lineName() + u": "_s
                + DiagramText::tr("fed from both %1 and %2")
                          .arg(feederName(project, warning.objects.value(0)),
                               feederName(project, warning.objects.value(1)));
    case Kind::NoFeed:
        return (project.load(warning.objects.value(0)) ? loadsText(project, warning.objects)
                                                       : objectsText(project, warning))
                + u": "_s + DiagramText::tr("no feed");
    case Kind::NoNeutral:
        return loadsText(project, warning.objects) + u": "_s + DiagramText::tr("no N");
    case Kind::NeutralMismatch: {
        QStringList parts;
        if (!warning.bypassed.isEmpty())
            parts << DiagramText::tr("N bypasses %1").arg(namesText(project, warning.bypassed));
        if (!warning.through.isEmpty())
            parts << DiagramText::tr("N goes through %1").arg(namesText(project, warning.through));
        return lineName() + u": "_s + parts.join(u"; "_s);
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
    case Kind::PhasesJoined:
    case Kind::BetweenPhases:
    case Kind::RelaySkipped:
    case Kind::MissingPhase:
    case Kind::CannotMerge:
        break;
    }
    return {};
}
