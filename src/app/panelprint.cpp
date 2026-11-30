// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/panelprint.h"

#include "app/language.h"
#include "core/project.h"

#include <QFontMetricsF>
#include <QGraphicsItem>
#include <QGuiApplication>
#include <QImage>
#include <QLocale>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPrinter>
#include <QSaveFile>

using namespace Qt::StringLiterals;

namespace {
constexpr qreal kMarginMm = 15;
constexpr qreal kGapMm = 5;
constexpr qreal kBlockWidthMm = 80;
constexpr qreal kLineHeightMm = 6;
constexpr qreal kBlockPaddingMm = 4;
constexpr qreal kInnerPaddingMm = 3;
constexpr qreal kFrameMm = 0.3;
constexpr qreal kPictureMarginUnits = 4;
constexpr int kPdfDpi = 300;
constexpr int kPngDpi = 200;

qreal pictureScale(QSizeF printable, QSizeF picture, QSizeF titleBlock, qreal gap)
{
    const QRectF area(QPointF(0, 0),
                      QSizeF(printable.width(), printable.height() - titleBlock.height() - gap));
    return qMin(area.width() / picture.width(), area.height() / picture.height());
}

QSizeF printableMm(QPageLayout::Orientation orientation)
{
    const QSizeF page = QPageSize(QPageSize::A4).size(QPageSize::Millimeter);
    const QSizeF size = orientation == QPageLayout::Portrait ? page : page.transposed();
    return size - QSizeF(2 * kMarginMm, 2 * kMarginMm);
}
} // namespace

PageLayout layoutPage(QSizeF printable, QSizeF picture, QSizeF titleBlock, qreal gap)
{
    const qreal scale = pictureScale(printable, picture, titleBlock, gap);
    const QSizeF size = picture * scale;
    PageLayout layout;
    layout.picture = QRectF(QPointF((printable.width() - size.width()) / 2, 0), size);
    layout.titleBlock = QRectF(QPointF(printable.width() - titleBlock.width(),
                                       printable.height() - titleBlock.height()),
                               titleBlock);
    return layout;
}

QPageLayout::Orientation bestOrientation(QSizeF picture, QSizeF titleBlock)
{
    const qreal portrait
            = pictureScale(printableMm(QPageLayout::Portrait), picture, titleBlock, kGapMm);
    const qreal landscape
            = pictureScale(printableMm(QPageLayout::Landscape), picture, titleBlock, kGapMm);
    return landscape > portrait ? QPageLayout::Landscape : QPageLayout::Portrait;
}

QStringList titleBlockLines(const Project &project, const QString &projectName, QDate date)
{
    QStringList lines{
        projectName, QLocale(languageCode(currentLanguage())).toString(date, QLocale::ShortFormat),
        PanelPrint::tr("Wire sections in mm²")
    };
    for (const Wire &wire : project.wires())
        if (wire.material == Material::Aluminium) {
            lines << PanelPrint::tr("Al: aluminium");
            break;
        }
    return lines;
}

QSizeF titleBlockSize(const QStringList &lines)
{
    return { kBlockWidthMm, static_cast<qreal>(lines.size()) * kLineHeightMm + kBlockPaddingMm };
}

void paintTitleBlock(QPainter &painter, const QRectF &frame, const QStringList &lines, qreal unit)
{
    painter.setPen(QPen(Qt::black, kFrameMm * unit));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(frame);

    QFont font = QGuiApplication::font();
    const qreal inner = kInnerPaddingMm * unit;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        font.setBold(i == 0);
        font.setPointSizeF(i == 0 ? 11 : 9);
        painter.setFont(font);
        const QRectF row(
                frame.left() + inner,
                frame.top() + (kBlockPaddingMm / 2 + static_cast<qreal>(i) * kLineHeightMm) * unit,
                frame.width() - 2 * inner, kLineHeightMm * unit);
        // The device's own dpi sets the font size, so the metrics are the painter's.
        const QString text = QFontMetricsF(font, painter.device())
                                     .elidedText(lines.at(i), Qt::ElideRight, row.width());
        painter.drawText(row, Qt::AlignLeft | Qt::AlignVCenter, text);
    }
}

QString writeA4Pdf(const QString &path, QPageLayout::Orientation orientation,
                   const PagePainter &paint)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    QPdfWriter writer(&file);
    writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), orientation,
                                     QMarginsF(kMarginMm, kMarginMm, kMarginMm, kMarginMm),
                                     QPageLayout::Millimeter));
    writer.setResolution(kPdfDpi);
    QPainter painter;
    if (!painter.begin(&writer))
        return file.error() != QFileDevice::NoError ? file.errorString()
                                                    : PanelPrint::tr("the page couldn't be drawn");
    paint(painter, QRectF(QPointF(0, 0), writer.pageLayout().paintRectPixels(kPdfDpi).size()));
    painter.end();
    if (!file.commit())
        return file.errorString();
    return {};
}

QString writeA4Png(const QString &path, QPageLayout::Orientation orientation,
                   const PagePainter &paint)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    const QSize portrait(qRound(210 / 25.4 * kPngDpi), qRound(297 / 25.4 * kPngDpi));
    QImage image(orientation == QPageLayout::Portrait ? portrait : portrait.transposed(),
                 QImage::Format_RGB32);
    image.fill(Qt::white);
    const int dotsPerMeter = qRound(kPngDpi / 0.0254);
    image.setDotsPerMeterX(dotsPerMeter);
    image.setDotsPerMeterY(dotsPerMeter);
    const int margin = qRound(kMarginMm / 25.4 * kPngDpi);
    QPainter painter(&image);
    paint(painter, QRectF(image.rect()).adjusted(margin, margin, -margin, -margin));
    painter.end();
    if (!image.save(&file, "PNG"))
        return file.error() != QFileDevice::NoError
                ? file.errorString()
                : PanelPrint::tr("the image couldn't be written");
    if (!file.commit())
        return file.errorString();
    return {};
}

PanelPrint::PanelPrint(Project &project, QString projectName, QDate date)
    : m_project(project)
    , m_scene(project, m_undoStack, nullptr, SceneLook::Print)
    , m_projectName(std::move(projectName))
    , m_date(date)
{
}

QRectF PanelPrint::pictureRect() const
{
    QRectF bounds;
    for (const QGraphicsItem *item : m_scene.items())
        if (!item->parentItem() && item->isVisible())
            bounds = bounds.united(item->sceneBoundingRect());
    return bounds.adjusted(-kPictureMarginUnits, -kPictureMarginUnits, kPictureMarginUnits,
                           kPictureMarginUnits);
}

QSizeF PanelPrint::titleBlockSize() const
{
    return ::titleBlockSize(titleBlockLines(m_project, m_projectName, m_date));
}

QPageLayout::Orientation PanelPrint::orientation() const
{
    return bestOrientation(pictureRect().size(), titleBlockSize());
}

void PanelPrint::paint(QPainter &painter, const QRectF &printable)
{
    const qreal unit = painter.device()->logicalDpiX() / 25.4; // device units per mm
    const QSizeF block = titleBlockSize() * unit;
    const PageLayout layout
            = layoutPage(printable.size(), pictureRect().size(), block, kGapMm * unit);
    painter.save();
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                           | QPainter::SmoothPixmapTransform);
    m_scene.render(&painter, layout.picture.translated(printable.topLeft()), pictureRect(),
                   Qt::KeepAspectRatio);

    paintTitleBlock(painter, layout.titleBlock.translated(printable.topLeft()),
                    titleBlockLines(m_project, m_projectName, m_date), unit);
    painter.restore();
}

QString PanelPrint::writePdf(const QString &path)
{
    return writeA4Pdf(path, orientation(), [this](QPainter &painter, const QRectF &printable) {
        paint(painter, printable);
    });
}

QString PanelPrint::writePng(const QString &path)
{
    return writeA4Png(path, orientation(), [this](QPainter &painter, const QRectF &printable) {
        paint(painter, printable);
    });
}

bool PanelPrint::print(QPrinter &printer)
{
    QPainter painter;
    if (!painter.begin(&printer))
        return false;
    paint(painter,
          QRectF(QPointF(0, 0), printer.pageLayout().paintRectPixels(printer.resolution()).size()));
    return painter.end();
}
