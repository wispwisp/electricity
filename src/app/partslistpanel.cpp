// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/partslistpanel.h"

#include "app/filesuffix.h"
#include "app/partslisttext.h"
#include "app/settings.h"
#include "core/partslist.h"
#include "core/project.h"

#include <QComboBox>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QTableWidget>
#include <QTextDocument>
#include <QVBoxLayout>

PartsListPanel::PartsListPanel(const Project &project, QWidget *parent)
    : QWidget(parent)
    , m_project(project)
{
    m_brandLabel = new QLabel(this);
    m_brand = new QComboBox(this);
    m_brand->setObjectName(QStringLiteral("brandCombo"));
    m_brand->addItem(QString(), QString());
    for (const QString &name : productBrands(project.catalog()))
        m_brand->addItem(name, name);
    const int saved = m_brand->findData(Settings::savedPartsListBrand());
    m_brand->setCurrentIndex(qMax(saved, 0));
    m_savePdf = new QPushButton(this);
    m_savePdf->setObjectName(QStringLiteral("savePdfButton"));
    m_saveCsv = new QPushButton(this);
    m_saveCsv->setObjectName(QStringLiteral("saveCsvButton"));

    m_table = new QTableWidget(0, 0, this);
    m_table->setObjectName(QStringLiteral("partsTable"));
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSortingEnabled(false);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(m_table->fontMetrics().height() + 6);
    m_table->setWordWrap(true);
    m_table->viewport()->installEventFilter(this);

    auto *top = new QHBoxLayout;
    top->addWidget(m_brandLabel);
    top->addWidget(m_brand);
    top->addStretch();
    top->addWidget(m_savePdf);
    top->addWidget(m_saveCsv);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(m_table);

    connect(m_brand, &QComboBox::currentIndexChanged, this, [this] {
        Settings::savePartsListBrand(brand());
        rebuild();
    });
    connect(&project, &Project::changed, this, &PartsListPanel::rebuild);
    connect(m_savePdf, &QPushButton::clicked, this, [this] { chooseAndSave(true); });
    connect(m_saveCsv, &QPushButton::clicked, this, [this] { chooseAndSave(false); });
    retranslateUi();
}

void PartsListPanel::setProjectName(const QString &name)
{
    m_name = name;
}

QString PartsListPanel::brand() const
{
    return m_brand->currentData().toString();
}

void PartsListPanel::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    QWidget::changeEvent(event);
}

void PartsListPanel::retranslateUi()
{
    m_brandLabel->setText(tr("Brand:"));
    m_brand->setItemText(0, tr("Any brand"));
    m_savePdf->setText(tr("Save as PDF…"));
    m_saveCsv->setText(tr("Save as CSV…"));
    rebuild();
}

void PartsListPanel::rebuild()
{
    const PartsTable table = partsTable(m_project, partsList(m_project, brand()), true);
    m_table->clear();
    m_table->setColumnCount(static_cast<int>(table.header.size()));
    m_table->setHorizontalHeaderLabels(table.header);
    m_table->setRowCount(static_cast<int>(table.rows.size()));
    for (int row = 0; row < table.rows.size(); ++row) {
        for (int column = 0; column < table.header.size(); ++column)
            m_table->setItem(row, column, new QTableWidgetItem(table.rows[row][column]));
    }
    fitColumns();
}

// The columns after Item fit their contents (Model up to a limit) and Item takes the width left,
// wrapping its text, so that all columns show without scrolling while the dock is wide enough. Item
// stays resizable.
void PartsListPanel::fitColumns()
{
    const int columns = m_table->columnCount();
    if (columns == 0)
        return;
    constexpr int modelColumn = 5;
    int others = 0;
    for (int column = 1; column < columns; ++column) {
        m_table->resizeColumnToContents(column);
        // a long product name wraps rather than push Article out of view
        if (column == modelColumn)
            m_table->setColumnWidth(column,
                                    qMin(m_table->columnWidth(column),
                                         m_table->fontMetrics().averageCharWidth() * 32));
        others += m_table->columnWidth(column);
    }
    const int minimum = m_table->fontMetrics().averageCharWidth() * 20;
    m_table->setColumnWidth(0, qMax(m_table->viewport()->width() - others, minimum));
    m_table->resizeRowsToContents();
}

bool PartsListPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_table->viewport() && event->type() == QEvent::Resize && !m_fitting) {
        m_fitting = true;
        fitColumns();
        m_fitting = false;
    }
    return QWidget::eventFilter(watched, event);
}

void PartsListPanel::chooseAndSave(bool pdf)
{
    const QString suffix = pdf ? QStringLiteral("pdf") : QStringLiteral("csv");
    const QString name = m_name.isEmpty() ? tr("Untitled") : m_name;
    QFileDialog dialog(this, pdf ? tr("Save as PDF") : tr("Save as CSV"),
                       Settings::savedFileFolder() + QLatin1Char('/')
                               + tr("%1 - parts list").arg(name) + QLatin1Char('.') + suffix,
                       pdf ? tr("PDF files (*.pdf)") : tr("CSV files (*.csv)"));
    dialog.setObjectName(pdf ? QStringLiteral("exportPdfDialog")
                             : QStringLiteral("exportCsvDialog"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(suffix);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString path = withSuffix(this, dialog.selectedFiles().value(0), suffix);
    if (path.isEmpty())
        return;
    if (pdf ? savePdf(path) : saveCsv(path))
        Settings::saveFileFolder(QFileInfo(path).absolutePath());
}

bool PartsListPanel::savePdf(const QString &path)
{
    const PartsTable table
            = partsTable(m_project, partsList(m_project, brand()), !brand().isEmpty());
    const auto document
            = partsListDocument(m_name.isEmpty() ? tr("Untitled") : m_name, brand(), table);
    const QString error = writePartsListPdf(path, *document);
    if (!error.isEmpty())
        showError(path, error);
    return error.isEmpty();
}

bool PartsListPanel::saveCsv(const QString &path)
{
    const PartsTable table
            = partsTable(m_project, partsList(m_project, brand()), !brand().isEmpty());
    QList<QStringList> lines = table.rows;
    lines.prepend(table.header);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(csvText(lines)) < 0 || !file.commit()) {
        showError(path, file.errorString());
        return false;
    }
    return true;
}

void PartsListPanel::showError(const QString &path, const QString &error)
{
    QMessageBox box(QMessageBox::Warning, QStringLiteral("Electricity"),
                    tr("Can't save %1: %2").arg(QFileInfo(path).fileName(), error), QMessageBox::Ok,
                    this);
    box.setObjectName(QStringLiteral("exportErrorBox"));
    box.exec();
}
