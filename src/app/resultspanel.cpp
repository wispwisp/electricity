// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/resultspanel.h"

#include "app/currenttext.h"
#include "app/language.h"
#include "app/sectiontext.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/results.h"
#include "core/simulation.h"

#include <QCoreApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLocale>
#include <QPushButton>
#include <QScrollBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <cmath>
#include <cstdint>
#include <ranges>

namespace {

enum CurrentsColumn : std::uint8_t { Object, Current, Limit, Load, Voltage, State, ColumnCount };

QTableWidget *newTable(int columns, QWidget *parent)
{
    auto *table = new QTableWidget(0, columns, parent);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(table->fontMetrics().height() + 6);
    table->setWordWrap(false);
    return table;
}

QTableWidgetItem *newItem(Qt::Alignment alignment = Qt::AlignLeft)
{
    auto *item = new QTableWidgetItem;
    item->setTextAlignment(alignment | Qt::AlignVCenter);
    return item;
}

QString amperes(double value)
{
    return QCoreApplication::translate("CurrentText", "%1 A").arg(std::lround(value));
}

QString faultName(Fault fault)
{
    switch (fault) {
    case Fault::ShortCircuit:
        return ResultsPanel::tr("short circuit");
    case Fault::Leakage:
        return ResultsPanel::tr("leakage");
    case Fault::EarthFault:
        return ResultsPanel::tr("earth fault");
    case Fault::None:
        break;
    }
    return {};
}

QString tripText(TripCause cause)
{
    switch (cause) {
    case TripCause::ShortCircuit:
        return ResultsPanel::tr("tripped: short circuit");
    case TripCause::Leakage:
        return ResultsPanel::tr("tripped: leakage");
    case TripCause::Test:
        return ResultsPanel::tr("tripped: test button");
    case TripCause::Overload:
    case TripCause::None:
        break;
    }
    return ResultsPanel::tr("tripped: overload");
}

// The header of the group a row starts, "" if it starts none.
QString groupKey(ResultRow::Group group)
{
    return group == ResultRow::Group::Supply ? QString()
                                             : QStringLiteral("#%1").arg(static_cast<int>(group));
}

} // namespace

ResultsPanel::ResultsPanel(const Project &project, Simulation &simulation, QWidget *parent)
    : QWidget(parent)
    , m_project(project)
    , m_simulation(simulation)
{
    setObjectName(QStringLiteral("resultsPanel"));
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("resultsTabs"));

    auto *logPage = new QWidget(m_tabs);
    m_log = newTable(2, logPage);
    m_log->setObjectName(QStringLiteral("logTable"));
    m_log->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_log->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_clear = new QPushButton(logPage);
    m_clear->setObjectName(QStringLiteral("clearLogButton"));
    auto *logLayout = new QVBoxLayout(logPage);
    logLayout->setContentsMargins(0, 0, 0, 0);
    logLayout->addWidget(m_log);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    buttons->addWidget(m_clear);
    logLayout->addLayout(buttons);
    m_tabs->addTab(logPage, QString());

    m_currents = newTable(ColumnCount, m_tabs);
    m_currents->setObjectName(QStringLiteral("currentsTable"));
    m_currents->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_currents->horizontalHeader()->setSectionResizeMode(Object, QHeaderView::Stretch);
    m_tabs->addTab(m_currents, QString());

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_tabs);

    connect(&simulation, &Simulation::logged, this, &ResultsPanel::appendLog);
    connect(&simulation, &Simulation::solved, this, &ResultsPanel::refreshCurrents);
    connect(&simulation, &Simulation::heated, this, &ResultsPanel::refreshCurrents);
    connect(&project, &Project::changed, this, &ResultsPanel::renderLog);
    connect(m_clear, &QPushButton::clicked, this, &ResultsPanel::clearLog);
    for (QTableWidget *table : { m_log, m_currents }) {
        connect(table, &QTableWidget::cellClicked, this, [this, table](int row) {
            const QString id = table->item(row, 0)->data(Qt::UserRole).toString();
            if (!id.isEmpty())
                emit objectClicked(terminalObject(id)); // a three-phase supply's row: the supply
        });
    }
    retranslateUi();
}

void ResultsPanel::clearLog()
{
    m_entries.clear();
    m_log->setRowCount(0);
}

QSize ResultsPanel::sizeHint() const
{
    return { 600, 180 };
}

void ResultsPanel::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    QWidget::changeEvent(event);
}

void ResultsPanel::retranslateUi()
{
    m_tabs->setTabText(0, tr("Log"));
    m_tabs->setTabText(1, tr("Currents"));
    m_clear->setText(tr("Clear"));
    m_log->setHorizontalHeaderLabels({ tr("Time"), tr("Event") });
    m_currents->setHorizontalHeaderLabels(
            { tr("Object"), tr("Current"), tr("Limit"), tr("Load"), tr("Voltage"), tr("State") });
    renderLog();
    // the group headers' texts are set when the table is rebuilt
    m_rowKeys.clear();
    refreshCurrents();
}

void ResultsPanel::appendLog(const SimulationEvent &event)
{
    LogEntry entry = logEntry(m_project, event);
    // An object removed by the change that ended its condition: the name an earlier line knew.
    if (entry.name.isEmpty() && !event.id.isEmpty()) {
        for (const LogEntry &earlier : std::views::reverse(std::as_const(m_entries))) {
            if (earlier.event.id == event.id && !earlier.name.isEmpty()) {
                entry.name = earlier.name;
                break;
            }
        }
        if (entry.name.isEmpty())
            return;
    }
    m_entries.append(entry);
    const int row = m_log->rowCount();
    m_log->insertRow(row);
    QTableWidgetItem *time = newItem(Qt::AlignRight);
    time->setData(Qt::UserRole, event.id);
    m_log->setItem(row, 0, time);
    m_log->setItem(row, 1, newItem());
    renderLogLine(row);
    m_log->scrollToBottom();
}

void ResultsPanel::renderLog()
{
    for (int row = 0; row < m_entries.size(); ++row)
        renderLogLine(row);
}

void ResultsPanel::renderLogLine(int row)
{
    const QLocale locale(languageCode(currentLanguage()));
    LogEntry &entry = m_entries[row];
    m_log->item(row, 0)->setText(tr("%1 s").arg(locale.toString(entry.event.time, 'f', 1)));
    m_log->item(row, 1)->setText(logText(m_project, entry));
}

void ResultsPanel::refreshCurrents()
{
    const QList<ResultRow> results = resultRows(m_project, m_simulation);
    QStringList keys;
    for (const ResultRow &result : results) {
        const QString group = groupKey(result.group);
        if (!group.isEmpty() && !keys.contains(group))
            keys << group;
        keys << result.id;
    }
    if (keys != m_rowKeys) {
        const QTableWidgetItem *current = m_currents->currentItem();
        const QString selected = current
                ? m_currents->item(current->row(), 0)->data(Qt::UserRole).toString()
                : QString();
        const int scroll = m_currents->verticalScrollBar()->value();
        m_currents->clearSpans();
        m_currents->setRowCount(0);
        m_currents->setRowCount(static_cast<int>(keys.size()));
        for (int row = 0; row < keys.size(); ++row) {
            if (keys[row].startsWith(u'#')) {
                auto *header = newItem();
                header->setText(
                        QStringList{ QString(), tr("Devices"), tr("Wires"), tr("Loads") }.at(
                                keys[row].mid(1).toInt()));
                QFont bold = header->font();
                bold.setBold(true);
                header->setFont(bold);
                header->setFlags(Qt::ItemIsEnabled);
                m_currents->setItem(row, Object, header);
                m_currents->setSpan(row, Object, 1, ColumnCount);
                continue;
            }
            for (int column = Object; column < ColumnCount; ++column)
                m_currents->setItem(row, column,
                                    newItem(column == Object || column == State ? Qt::AlignLeft
                                                                                : Qt::AlignRight));
            m_currents->item(row, Object)->setData(Qt::UserRole, keys[row]);
            if (keys[row] == selected)
                m_currents->setCurrentCell(row, Object);
        }
        m_currents->verticalScrollBar()->setValue(scroll);
        m_rowKeys = keys;
    }
    for (const ResultRow &result : results)
        setRow(static_cast<int>(m_rowKeys.indexOf(result.id)), result);
}

void ResultsPanel::setRow(int row, const ResultRow &result)
{
    using StateKind = ResultRow::State;
    m_currents->item(row, Object)->setText(objectText(result));
    m_currents->item(row, Current)->setText(currentText(result.current));
    QString limit;
    if (result.group == ResultRow::Group::Supply && result.limit > 0)
        limit = m_project.supplySettings().upstreamCurve + QString::number(result.limit);
    else if (result.limit > 0)
        limit = amperes(result.limit);
    m_currents->item(row, Limit)->setText(limit);
    const std::optional<double> load = result.load();
    QTableWidgetItem *loadItem = m_currents->item(row, Load);
    loadItem->setText(load ? QStringLiteral("%1 %").arg(std::lround(*load * 100)) : QString());
    loadItem->setForeground(load && *load > 1 ? QBrush(Theme::overloadedColor()) : QBrush());
    m_currents->item(row, Voltage)
            ->setText(result.voltage ? tr("%1 V").arg(std::lround(*result.voltage)) : QString());
    QTableWidgetItem *state = m_currents->item(row, State);
    state->setText(stateText(result));
    QBrush colour;
    if (result.state == StateKind::Overloaded)
        colour = Theme::overloadedColor();
    else if (result.state == StateKind::Tripped || result.state == StateKind::Overheating
             || result.state == StateKind::Dangerous)
        colour = Theme::trippedColor();
    state->setForeground(colour);
}

QString ResultsPanel::objectText(const ResultRow &result) const
{
    switch (result.group) {
    case ResultRow::Group::Supply:
        return result.id == SupplyBreakerId ? tr("Supply")
                                            : tr("Supply %1").arg(terminalName(result.id));
    case ResultRow::Group::Device:
        return m_project.designation(result.id) + u' ' + ratingText(*m_project.device(result.id));
    case ResultRow::Group::Wire: {
        const Wire &wire = *m_project.wire(result.id);
        return QStringList{ wireName(m_project, wire), conductorLetter(wire.conductor),
                            sectionText(wire.section),
                            wire.material == Material::Copper ? QStringLiteral("Cu")
                                                              : QStringLiteral("Al") }
                .join(u' ');
    }
    case ResultRow::Group::Load: {
        const PlacedLoad &load = *m_project.load(result.id);
        const QString name = ::objectName(m_project, load.id);
        return load.socket.isEmpty()
                ? name
                : QStringLiteral("%1 (%2)").arg(name, ::objectName(m_project, load.socket));
    }
    }
    return {};
}

QString ResultsPanel::stateText(const ResultRow &result)
{
    using StateKind = ResultRow::State;
    switch (result.state) {
    case StateKind::On:
        return tr("on");
    case StateKind::Off:
        return tr("off");
    case StateKind::Tripped:
        return tripText(result.cause);
    case StateKind::Overloaded:
        return tr("overloaded");
    case StateKind::Overheating:
        return tr("overheating");
    case StateKind::Normal:
        return tr("normal");
    case StateKind::Waiting:
        return tr("waiting");
    case StateKind::CutOff:
        return tr("cut off");
    case StateKind::NoPower:
        return tr("no power");
    case StateKind::Surge:
        return tr("surge");
    case StateKind::BurnedOut:
        return tr("burned out");
    case StateKind::Faulted:
        return faultName(result.fault);
    case StateKind::Dangerous:
        return tr("dangerous: %1").arg(faultName(result.fault));
    case StateKind::None:
        break;
    }
    return {};
}
