// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QIcon>
#include <QPixmap>
#include <QRectF>
#include <QString>

class QSvgRenderer;

// Resource path of a catalog picture file, e.g. "breaker-1p.svg".
QString picturePath(const QString &picture);
// Resource path of a load picture file, e.g. "kettle.svg".
QString loadPicturePath(const QString &picture);
// Renders the SVG at `height` logical pixels, keeping the view box aspect ratio, on a transparent
// background. Returns a null pixmap if the file is missing or not a valid SVG.
QPixmap svgPixmap(const QString &path, int height, qreal devicePixelRatio = 1.0);
// Square icon of `size` logical pixels with pixmaps at 1x and 2x.
QIcon svgIcon(const QString &path, int size);
// The application icon: pixmaps of :/svg/ui/app-icon.svg from 16 to 256 px (no icon-engine plugin
// is linked, so the SVG cannot be loaded by QIcon itself).
QIcon appIcon();
// One renderer per path, created on first use and kept for the process.
QSvgRenderer &svgRenderer(const QString &path);
// The drawn part of a comb busbar's cell picture: as wide as the cell, from the top of its "rail"
// to the tip of its "tooth".
QRectF busbarBand(const QString &path);

// The picture with its fill="#34373c" (an enclosure's interior) replaced by #f0f1f3, for paper;
// one renderer per path.
QSvgRenderer &printedRenderer(const QString &path);

inline constexpr qreal HandleTravel = 12.5; // picture units a handle moves down when off
// The picture with its "handle" element moved down by HandleTravel; one renderer per path.
QSvgRenderer &switchedOffRenderer(const QString &path);
