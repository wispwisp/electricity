// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/eventtext.h"

#include <QList>
#include <QStringList>
#include <QWidget>

class Project;
class QPushButton;
class QTabWidget;
class QTableWidget;
class Simulation;
struct ResultRow;
struct SimulationEvent;

// The Log and Currents tabs of the Results dock (ADR 0035). The log records every logged() entry,
// also while hidden; the table follows every solve and step.
class ResultsPanel : public QWidget
{
    Q_OBJECT
public:
    ResultsPanel(const Project &project, Simulation &simulation, QWidget *parent = nullptr);
    void clearLog();
    // low, so that the dock leaves the canvas most of the window's height
    [[nodiscard]] QSize sizeHint() const override;

signals:
    void objectClicked(const QString &id); // a row or line with an object

protected:
    void changeEvent(QEvent *event) override;

private:
    void retranslateUi();
    void appendLog(const SimulationEvent &event);
    // every line's time and text again, with the objects' names as they are now
    void renderLog();
    void renderLogLine(int row);
    // In place while the rows are the same objects, so the selection and the scroll stay.
    void refreshCurrents();
    void setRow(int row, const ResultRow &result);
    [[nodiscard]] QString objectText(const ResultRow &result) const;
    [[nodiscard]] static QString stateText(const ResultRow &result);

    const Project &m_project;
    const Simulation &m_simulation;
    QTabWidget *m_tabs = nullptr;
    QTableWidget *m_log = nullptr;
    QPushButton *m_clear = nullptr;
    QTableWidget *m_currents = nullptr;
    QList<LogEntry> m_entries;
    QStringList m_rowKeys; // the currents table's rows: an object id, or "#" and a group number
};
