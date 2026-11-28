// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

class QLabel;
class QPushButton;

// The Tutorial dock's contents: the step, its title and text, what to do next, and the buttons.
class TutorialPanel : public QWidget
{
    Q_OBJECT
public:
    explicit TutorialPanel(QWidget *parent = nullptr);
    // step is 0-based; last shows Save and makes Next read Finish
    void setStep(int step, int count, const QString &title, const QString &text,
                 const QString &instruction, bool last);
    [[nodiscard]] QPushButton *nextButton() const;
    [[nodiscard]] QPushButton *saveButton() const;
    void showPartsListButton(bool shown);
    [[nodiscard]] QPushButton *partsListButton() const; // tutorialPartsListButton, "Parts list"

signals:
    void backClicked();
    void nextClicked();
    void skipClicked();
    void saveClicked();
    void partsListClicked();

private:
    QLabel *m_step;
    QLabel *m_title;
    QLabel *m_text;
    QLabel *m_instruction;
    QPushButton *m_back;
    QPushButton *m_next;
    QPushButton *m_save;
    QPushButton *m_partsList;
    QPushButton *m_skip;
};
