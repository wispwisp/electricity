// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/diagrampanel.h"

#include "app/diagramprint.h"
#include "app/filesuffix.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/project.h"

#include <QCoreApplication>
#include <QDate>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

// Paints the drawing fitted to the widget, at most twice true size, in the palette's colours.
class DiagramPanel::View : public QWidget
{
public:
    View(const DiagramDrawing &drawing, QWidget *parent)
        : QWidget(parent)
        , m_drawing(drawing)
    {
        setAutoFillBackground(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    [[nodiscard]] QSize sizeHint() const override { return { 400, 200 }; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const QSizeF size = m_drawing.size();
        if (size.isEmpty())
            return;
        const double mmToPixels = logicalDpiX() / 25.4;
        const double scale
                = qMin(qMin(width() / size.width(), height() / size.height()), 2 * mmToPixels);
        const QSizeF drawn = size * scale;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        m_drawing.paint(painter, QRectF(QPointF((width() - drawn.width()) / 2, 0), drawn),
                        { palette().color(QPalette::WindowText), Theme::overloadedColor() });
    }

private:
    const DiagramDrawing &m_drawing;
};

DiagramPanel::DiagramPanel(const Project &project, QWidget *parent)
    : QWidget(parent)
    , m_project(project)
    , m_drawing(project, traceDiagram(project))
{
    m_view = new View(m_drawing, this);
    m_view->setObjectName(QStringLiteral("diagramView"));
    m_savePdf = new QPushButton(this);
    m_savePdf->setObjectName(QStringLiteral("diagramPdfButton"));
    m_savePng = new QPushButton(this);
    m_savePng->setObjectName(QStringLiteral("diagramPngButton"));

    auto *top = new QHBoxLayout;
    top->addStretch();
    top->addWidget(m_savePdf);
    top->addWidget(m_savePng);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(m_view, 1);

    connect(&project, &Project::changed, this, &DiagramPanel::retrace);
    connect(m_savePdf, &QPushButton::clicked, this, [this] { chooseAndSave(true); });
    connect(m_savePng, &QPushButton::clicked, this, [this] { chooseAndSave(false); });
    retranslateUi();
}

void DiagramPanel::setProjectName(const QString &name)
{
    m_name = name;
}

const DiagramDrawing &DiagramPanel::drawing() const
{
    return m_drawing;
}

QString DiagramPanel::displayName() const
{
    return m_name.isEmpty() ? QCoreApplication::translate("PartsListPanel", "Untitled") : m_name;
}

void DiagramPanel::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    QWidget::changeEvent(event);
}

void DiagramPanel::retranslateUi()
{
    m_savePdf->setText(tr("Export PDF…"));
    m_savePng->setText(tr("Export PNG…"));
    retrace();
}

void DiagramPanel::retrace()
{
    m_drawing = DiagramDrawing(m_project, traceDiagram(m_project));
    m_view->update();
}

void DiagramPanel::chooseAndSave(bool pdf)
{
    const QString suffix = pdf ? QStringLiteral("pdf") : QStringLiteral("png");
    const QString name = displayName();
    QFileDialog dialog(this, pdf ? tr("Export diagram as PDF") : tr("Export diagram as PNG"),
                       Settings::savedFileFolder() + QLatin1Char('/') + tr("%1 - diagram").arg(name)
                               + QLatin1Char('.') + suffix,
                       pdf ? QCoreApplication::translate("PartsListPanel", "PDF files (*.pdf)")
                           : QCoreApplication::translate("MainWindow", "PNG images (*.png)"));
    dialog.setObjectName(pdf ? QStringLiteral("exportDiagramPdfDialog")
                             : QStringLiteral("exportDiagramPngDialog"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(suffix);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString path = withSuffix(this, dialog.selectedFiles().value(0), suffix);
    if (path.isEmpty())
        return;
    if (pdf ? savePdf(path) : savePng(path))
        Settings::saveFileFolder(QFileInfo(path).absolutePath());
}

bool DiagramPanel::savePdf(const QString &path)
{
    DiagramPrint print(m_project, displayName(), QDate::currentDate());
    const QString error = print.writePdf(path);
    if (!error.isEmpty())
        showError(path, error);
    return error.isEmpty();
}

bool DiagramPanel::savePng(const QString &path)
{
    DiagramPrint print(m_project, displayName(), QDate::currentDate());
    const QString error = print.writePng(path);
    if (!error.isEmpty())
        showError(path, error);
    return error.isEmpty();
}

void DiagramPanel::showError(const QString &path, const QString &error)
{
    QMessageBox box(QMessageBox::Warning, QStringLiteral("Electricity"),
                    QCoreApplication::translate("PartsListPanel", "Can't save %1: %2")
                            .arg(QFileInfo(path).fileName(), error),
                    QMessageBox::Ok, this);
    box.setObjectName(QStringLiteral("exportErrorBox"));
    box.exec();
}
