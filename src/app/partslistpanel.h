// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QWidget>

class Project;
class QComboBox;
class QLabel;
class QPushButton;
class QTableWidget;

// The Parts list dock's contents (ADR 0036): the brand, the table and the exports. Follows every
// project change and the language.
class PartsListPanel : public QWidget
{
    Q_OBJECT
public:
    explicit PartsListPanel(const Project &project, QWidget *parent = nullptr);
    void setProjectName(const QString &name); // "" while untitled
    // Write the file in the current brand and language. On failure, show "Can't save %1: %2" in
    // exportErrorBox and return false.
    bool savePdf(const QString &path);
    bool saveCsv(const QString &path);

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void retranslateUi();
    void rebuild();
    void fitColumns();
    void chooseAndSave(bool pdf);
    [[nodiscard]] QString brand() const;
    void showError(const QString &path, const QString &error);

    const Project &m_project;
    QString m_name;
    bool m_fitting = false;
    QLabel *m_brandLabel = nullptr;
    QComboBox *m_brand = nullptr;
    QPushButton *m_savePdf = nullptr;
    QPushButton *m_saveCsv = nullptr;
    QTableWidget *m_table = nullptr;
};
