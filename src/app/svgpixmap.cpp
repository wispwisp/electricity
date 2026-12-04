// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/svgpixmap.h"

#include <QFile>
#include <QPainter>
#include <QSvgRenderer>

#include <map>
#include <memory>

QString picturePath(const QString &picture)
{
    return QStringLiteral(":/svg/devices/") + picture;
}

QString loadPicturePath(const QString &picture)
{
    return QStringLiteral(":/svg/loads/") + picture;
}

QPixmap svgPixmap(const QString &path, int height, qreal devicePixelRatio)
{
    // QSvgRenderer warns about a missing file; callers only need the null result.
    if (!QFile::exists(path))
        return {};
    QSvgRenderer renderer(path);
    if (!renderer.isValid())
        return {};

    const QRectF box = renderer.viewBoxF();
    const QSize size(qRound(height * box.width() / box.height()), height);
    QPixmap pixmap(size * devicePixelRatio);
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter, QRectF(QPointF(0, 0), size));
    return pixmap;
}

QIcon svgIcon(const QString &path, int size)
{
    QIcon icon;
    icon.addPixmap(svgPixmap(path, size));
    icon.addPixmap(svgPixmap(path, size, 2.0));
    return icon;
}

QIcon appIcon()
{
    QIcon icon;
    for (const int size : { 16, 24, 32, 48, 64, 128, 256 })
        icon.addPixmap(svgPixmap(QStringLiteral(":/svg/ui/app-icon.svg"), size));
    return icon;
}

QSvgRenderer &svgRenderer(const QString &path)
{
    static std::map<QString, std::unique_ptr<QSvgRenderer>> renderers;
    std::unique_ptr<QSvgRenderer> &renderer = renderers[path];
    if (!renderer)
        renderer = std::make_unique<QSvgRenderer>(path);
    return *renderer;
}

QRectF busbarBand(const QString &path)
{
    QSvgRenderer &renderer = svgRenderer(path);
    QRectF band;
    for (const QString &id : { QStringLiteral("rail"), QStringLiteral("tooth") }) {
        if (renderer.elementExists(id))
            band |= renderer.transformForElement(id).mapRect(renderer.boundsOnElement(id));
    }
    band.setLeft(0);
    band.setRight(renderer.viewBoxF().width());
    return band;
}

QSvgRenderer &switchedOffRenderer(const QString &path)
{
    static std::map<QString, std::unique_ptr<QSvgRenderer>> renderers;
    std::unique_ptr<QSvgRenderer> &renderer = renderers[path];
    if (!renderer) {
        QByteArray svg;
        if (QFile file(path); file.open(QIODevice::ReadOnly))
            svg = file.readAll();
        svg.replace(R"(<g id="handle")",
                    QStringLiteral(R"svg(<g id="handle" transform="translate(0 %1)")svg")
                            .arg(HandleTravel)
                            .toUtf8());
        renderer = std::make_unique<QSvgRenderer>(svg);
    }
    return *renderer;
}

QSvgRenderer &printedRenderer(const QString &path)
{
    static std::map<QString, std::unique_ptr<QSvgRenderer>> renderers;
    std::unique_ptr<QSvgRenderer> &renderer = renderers[path];
    if (!renderer) {
        QByteArray svg;
        if (QFile file(path); file.open(QIODevice::ReadOnly))
            svg = file.readAll();
        svg.replace(R"(fill="#34373c")", R"(fill="#f0f1f3")");
        renderer = std::make_unique<QSvgRenderer>(svg);
    }
    return *renderer;
}
