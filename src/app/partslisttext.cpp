// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/partslisttext.h"

#include "app/language.h"
#include "app/sectiontext.h"
#include "core/project.h"

#include <QCoreApplication>
#include <QDate>
#include <QFile>
#include <QLocale>
#include <QMarginsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextDocument>

using namespace Qt::StringLiterals;

namespace {

class PartsListText
{
    Q_DECLARE_TR_FUNCTIONS(PartsListText)
};

QString catalogText(const QString &source)
{
    return QCoreApplication::translate("Catalog", source.toUtf8().constData());
}

QLocale currentLocale()
{
    return QLocale(languageCode(currentLanguage()));
}

QString lengthText(double length)
{
    return currentLocale().toString(length, 'f', 1);
}

QString materialSuffix(Material material)
{
    return material == Material::Aluminium ? u", "_s + PartsListText::tr("aluminium") : QString();
}

QString colourText(Conductor conductor)
{
    switch (conductor) {
    case Conductor::L:
    case Conductor::L1:
        return PartsListText::tr("brown");
    case Conductor::L2:
        return PartsListText::tr("black");
    case Conductor::L3:
        return PartsListText::tr("grey");
    case Conductor::N:
        return PartsListText::tr("blue");
    case Conductor::PE:
        break;
    }
    return PartsListText::tr("yellow-green");
}

QString deviceItem(const Project &project, const PartsRow &row)
{
    PlacedDevice device;
    device.type = row.type;
    device.poles = row.poles;
    device.parameters = row.parameters;
    QString text = catalogText(project.catalog().deviceType(row.type)->name) + u' ' + row.poles
            + u' ' + ratingText(device);
    if (row.parameters.contains(u"residualCurrent"_s))
        text += u", "_s
                + QCoreApplication::translate("EventText", "%1 mA")
                          .arg(row.parameters.value(u"residualCurrent"_s).toInt());
    if (row.parameters.contains(u"rcdType"_s))
        text += u", "_s
                + PartsListText::tr("type %1").arg(row.parameters.value(u"rcdType"_s).toString());
    return text;
}

QStringList cells(const Project &project, const PartsRow &row)
{
    const QString pieces = PartsListText::tr("pcs");
    const QString metres = PartsListText::tr("m");
    switch (row.kind) {
    case PartsRow::Kind::Enclosure:
        return { PartsListText::tr("Enclosure, %n modules, with N and PE bars", nullptr,
                                   row.modules),
                 {},
                 QString::number(row.modules),
                 QString::number(row.quantity),
                 pieces,
                 row.product ? row.product->model : QString(),
                 row.product ? row.product->article : QString() };
    case PartsRow::Kind::Device: {
        return { deviceItem(project, row),
                 row.designations.join(u", "_s),
                 QString::number(row.modules),
                 QString::number(row.quantity),
                 pieces,
                 row.product ? row.product->model : QString(),
                 row.product ? row.product->article : QString() };
    }
    case PartsRow::Kind::Busbar:
        return { PartsListText::tr("%1, %n modules", nullptr, row.modules)
                         .arg(catalogText(project.catalog().busbar(row.type)->name)),
                 {},
                 {},
                 QString::number(row.quantity),
                 pieces,
                 row.product ? row.product->model : QString(),
                 row.product ? row.product->article : QString() };
    case PartsRow::Kind::Load: {
        QString item = catalogText(project.catalog().loadType(row.type)->name);
        if (row.power > 0)
            item += u", "_s + QCoreApplication::translate("PaletteWidget", "%1 W").arg(row.power);
        return { item,
                 {},
                 {},
                 QString::number(row.quantity),
                 pieces,
                 row.product ? row.product->model : QString(),
                 row.product ? row.product->article : QString() };
    }
    case PartsRow::Kind::Cable:
        return { PartsListText::tr("Cable %1×%2").arg(row.cores).arg(sectionText(row.section))
                         + materialSuffix(row.material),
                 {},
                 {},
                 lengthText(row.length),
                 metres,
                 {},
                 {} };
    case PartsRow::Kind::Wire:
        break;
    }
    return {
        PartsListText::tr("Wire %1, %2").arg(sectionText(row.section), colourText(row.conductor))
                + materialSuffix(row.material),
        {},
        {},
        lengthText(row.length),
        metres,
        {},
        {}
    };
}

} // namespace

PartsTable partsTable(const Project &project, const QList<PartsRow> &rows, bool withProducts)
{
    PartsTable table;
    table.header = { PartsListText::tr("Item"),    PartsListText::tr("Designation"),
                     PartsListText::tr("Modules"), PartsListText::tr("Quantity"),
                     PartsListText::tr("Unit"),    PartsListText::tr("Model"),
                     PartsListText::tr("Article") };
    for (const PartsRow &row : rows) {
        table.rows.append(cells(project, row));
    }
    if (!withProducts) {
        table.header.resize(5);
        for (QStringList &line : table.rows)
            line.resize(5);
    }
    return table;
}

std::unique_ptr<QTextDocument> partsListDocument(const QString &projectName, const QString &brand,
                                                 const PartsTable &table)
{
    const QString date = currentLocale().toString(QDate::currentDate(), QLocale::ShortFormat);
    QString html = u"<body style=\"color:#000000; background:#ffffff\">"
                   u"<h2>%1</h2><p>%2<br>%3"_s.arg(
                           PartsListText::tr("Parts list").toHtmlEscaped(),
                           PartsListText::tr("Project: %1").arg(projectName).toHtmlEscaped(),
                           PartsListText::tr("Date: %1").arg(date).toHtmlEscaped());
    if (!brand.isEmpty())
        html += u"<br>"_s + PartsListText::tr("Brand: %1").arg(brand).toHtmlEscaped();
    html += u"</p><table width=\"100%\" border=\"1\" cellspacing=\"0\" cellpadding=\"3\" "
            u"style=\"border-color:#000000\"><thead><tr>"_s;
    for (const QString &cell : table.header)
        html += u"<th>"_s + cell.toHtmlEscaped() + u"</th>"_s;
    html += u"</tr></thead>"_s;
    for (const QStringList &row : table.rows) {
        html += u"<tr>"_s;
        for (const QString &cell : row)
            html += u"<td>"_s + cell.toHtmlEscaped() + u"</td>"_s;
        html += u"</tr>"_s;
    }
    html += u"</table></body>"_s;

    auto document = std::make_unique<QTextDocument>();
    document->setDefaultStyleSheet(u"body, td, th { color:#000000; }"_s);
    document->setHtml(html);
    document->setPageSize(QPageSize(QPageSize::A4).size(QPageSize::Point));
    return document;
}

QString writePartsListPdf(const QString &path, QTextDocument &document)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    QPdfWriter writer(&file);
    writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait,
                                     QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter));
    writer.setResolution(300);
    // The page the text is laid out on is the printable area, or print() scales x and y apart.
    document.setPageSize(writer.pageLayout().paintRectPoints().size());
    document.print(&writer);
    if (!file.commit())
        return file.errorString();
    return {};
}
