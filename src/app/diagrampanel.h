// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/diagramdrawing.h"

#include <QString>
#include <QWidget>

class Project;
class QPushButton;

// The Diagram dock's contents (ADR 0038): the drawing fitted to the view and the two exports.
// Re-traces on every project change and on a language change.
class DiagramPanel : public QWidget
{
    Q_OBJECT
public:
    explicit DiagramPanel(const Project &project, QWidget *parent = nullptr);
    void setProjectName(const QString &name);            // "" while untitled
    [[nodiscard]] const DiagramDrawing &drawing() const; // what the view shows now
    // On failure, show "Can't save %1: %2" in exportErrorBox and return false.
    bool savePdf(const QString &path);
    bool savePng(const QString &path);

protected:
    void changeEvent(QEvent *event) override;

private:
    class View;
    void retranslateUi();
    void retrace();
    [[nodiscard]] QString displayName() const;
    void chooseAndSave(bool pdf);
    void showError(const QString &path, const QString &error);

    const Project &m_project;
    QString m_name;
    DiagramDrawing m_drawing;
    View *m_view = nullptr;
    QPushButton *m_savePdf = nullptr;
    QPushButton *m_savePng = nullptr;
};
