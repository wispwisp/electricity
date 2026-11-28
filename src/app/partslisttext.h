// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/partslist.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <memory>

class Project;
class QTextDocument;

// The parts list in the current language, as the table, the CSV and the PDF show it.
struct PartsTable
{
    QStringList header;
    QList<QStringList> rows;
};

// the seven columns of Global Constraints; withProducts false leaves out Model and Article
[[nodiscard]] PartsTable partsTable(const Project &project, const QList<PartsRow> &rows,
                                    bool withProducts);
// brand "" leaves out the Brand line (see Global Constraints, PDF)
[[nodiscard]] std::unique_ptr<QTextDocument> partsListDocument(const QString &projectName,
                                                               const QString &brand,
                                                               const PartsTable &table);
// A4 portrait; "" on success, else the file's errorString()
[[nodiscard]] QString writePartsListPdf(const QString &path, QTextDocument &document);
