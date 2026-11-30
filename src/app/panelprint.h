// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/editorscene.h"

#include <QCoreApplication>
#include <QDate>
#include <QPageLayout>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QUndoStack>

#include <functional>

class Project;
class QPainter;
class QPrinter;

struct PageLayout
{
    QRectF picture;    // the picture's target, aspect ratio kept
    QRectF titleBlock; // the lower-right corner
};

// The page's printable area, all sizes in one unit (Global Constraints, Page).
[[nodiscard]] PageLayout layoutPage(QSizeF printable, QSizeF picture, QSizeF titleBlock, qreal gap);
// A4 with 15 mm margins: portrait or landscape, whichever gives the picture the larger scale in
// layoutPage with a 5 mm gap; portrait on a tie. titleBlock in mm.
[[nodiscard]] QPageLayout::Orientation bestOrientation(QSizeF picture, QSizeF titleBlock);
// The title block's lines, in the current language.
[[nodiscard]] QStringList titleBlockLines(const Project &project, const QString &projectName,
                                          QDate date);
// mm: 80 x (lines * 6 + 4)
[[nodiscard]] QSizeF titleBlockSize(const QStringList &lines);
// The frame and the lines as F14 draws them; unit = device units per mm.
void paintTitleBlock(QPainter &painter, const QRectF &frame, const QStringList &lines, qreal unit);
using PagePainter = std::function<void(QPainter &painter, const QRectF &printable)>;
// A4, 15 mm margins, 300 dpi, through QSaveFile; "" on success, else the reason
[[nodiscard]] QString writeA4Pdf(const QString &path, QPageLayout::Orientation orientation,
                                 const PagePainter &paint);
// 200 dpi, white, RGB32, 7874 dots per metre, printable = the image less 118 px a side
[[nodiscard]] QString writeA4Png(const QString &path, QPageLayout::Orientation orientation,
                                 const PagePainter &paint);

// The panel drawn for paper (ADR 0037): a print scene of the project, never the live one.
class PanelPrint
{
    Q_DECLARE_TR_FUNCTIONS(PanelPrint)
public:
    PanelPrint(Project &project, QString projectName, QDate date);
    // scene rect of the picture: the united sceneBoundingRect() of every visible top-level
    // item, plus 4 units on every side
    [[nodiscard]] QRectF pictureRect() const;
    [[nodiscard]] QSizeF titleBlockSize() const; // mm: 80 x (lines * 6 + 4)
    [[nodiscard]] QPageLayout::Orientation orientation() const;
    // Paints the picture and the title block into printable, in device coordinates; millimetres
    // become device units through the device's logicalDpiX().
    void paint(QPainter &painter, const QRectF &printable);
    // "" on success, else the reason (QSaveFile's or the painter's)
    [[nodiscard]] QString writePdf(const QString &path);
    [[nodiscard]] QString writePng(const QString &path);
    // Paints on the printer's page as it is set now; false if painting can't begin or end.
    bool print(QPrinter &printer);

private:
    Project &m_project;
    QUndoStack m_undoStack; // before m_scene
    EditorScene m_scene;
    QString m_projectName;
    QDate m_date;
};
