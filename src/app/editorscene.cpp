// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editorscene.h"

#include "app/actiongate.h"
#include "app/currenttext.h"
#include "app/editcommands.h"
#include "app/handpoints.h"
#include "app/palettewidget.h"
#include "app/sceneitems.h"
#include "app/sectiontext.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/wirerouter.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCoreApplication>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsSceneDragDropEvent>
#include <QGraphicsSceneMouseEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QPainterPath>
#include <QPen>
#include <QSvgRenderer>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {
constexpr qreal kModuleWidth = 18;
constexpr qreal kModuleHeight = 90;
constexpr qreal kSupplyGap = 12; // between the supply block and the enclosure
constexpr qreal kSupplyTextGap = 6;
constexpr int kSupplyTextPixelSize = 10;
// A supply letter starts this far right of its terminal, beside the wire leaving it straight down.
constexpr qreal kSupplyLetterOffset = 2.5;
constexpr qreal kSceneMargin = 1000; // room to pan around the panel
constexpr qreal kPreviewOpacity = 0.6;
constexpr qreal kHighlightRadius = 4.5;
constexpr qreal kHighlightWidth = 1.2;
constexpr qreal kWirePreviewWidth = 1.5;
constexpr qreal kWirePreviewEdgeWidth = 0.8; // of an L2 wire, 0.4 on each side of the core
constexpr qreal kWirePreviewDash = 6;        // an L2 wire's
constexpr qreal kWirePreviewGap = 3;
constexpr qreal kElementZ = 0.5; // the bars and the supply, over the wires behind them
constexpr qreal kWireToolZ = 3;  // the wire tool's overlays, above a device lifted for a move
constexpr qreal kLoadGrid = 4.5; // a load's picture top-left snaps to it

// Ctrl and Shift would add to the selection; one item is selected at a time.
void dropSelectionModifiers(QGraphicsSceneMouseEvent *event)
{
    event->setModifiers(event->modifiers() & ~(Qt::ControlModifier | Qt::ShiftModifier));
}

// The preset a palette drag carries, or nullptr.
const Preset *draggedPreset(const Catalog &catalog, const QMimeData *data)
{
    const QString format = QString::fromLatin1(PaletteWidget::PresetMimeType);
    if (!data || !data->hasFormat(format))
        return nullptr;
    const auto it = std::ranges::find(catalog.presets, QString::fromUtf8(data->data(format)),
                                      &Preset::id);
    return it == catalog.presets.end() ? nullptr : &*it;
}

// The load type a palette drag carries, or nullptr.
const LoadType *draggedLoad(const Catalog &catalog, const QMimeData *data)
{
    const QString format = QString::fromLatin1(PaletteWidget::LoadMimeType);
    if (!data || !data->hasFormat(format))
        return nullptr;
    return catalog.loadType(QString::fromUtf8(data->data(format)));
}

// nullptr if absent
const TerminalSpec *findTerminal(const QList<TerminalSpec> &terminals, const QString &name)
{
    const auto it = std::ranges::find(terminals, name, &TerminalSpec::name);
    return it == terminals.end() ? nullptr : &*it;
}

// The dashed line of a wire in progress, and the line on top of it, which only an L2 wire has.
struct PreviewPens
{
    QPen line;
    std::optional<QPen> core;
};

PreviewPens previewPens(Conductor conductor)
{
    if (conductor != Conductor::L2)
        return { QPen(Theme::conductorColor(conductor), kWirePreviewWidth, Qt::DashLine), {} };
    // Black as its wire is, with a light edge, as the enclosure is dark in both themes. Dash
    // lengths are in pen widths, and only flat caps add nothing to them.
    const auto pen = [](const QColor &color, qreal width) {
        QPen dashed(color, width, Qt::CustomDashLine, Qt::FlatCap);
        dashed.setDashPattern({ kWirePreviewDash / width, kWirePreviewGap / width });
        return dashed;
    };
    return { pen(Theme::wireEdgeColor(conductor), kWirePreviewWidth + kWirePreviewEdgeWidth),
             pen(Theme::conductorColor(conductor), kWirePreviewWidth) };
}

} // namespace

QString loadCaption(const Project &project, const PlacedLoad &load, const LoadType &type)
{
    if (type.caption.isEmpty())
        return {};
    return QCoreApplication::translate("Catalog", type.caption.toUtf8().constData())
            + QLatin1Char(' ') + QString::number(project.loadNumber(load.id));
}

EditorScene::EditorScene(Project &project, QUndoStack &undoStack, QObject *parent, SceneLook look)
    : QGraphicsScene(parent)
    , m_project(project)
    , m_undoStack(undoStack)
    , m_enclosure(new PictureItem(picturePath(project.enclosure().picture),
                                  QStringLiteral("enclosure")))
    , m_supply(new PictureItem(picturePath(project.supply().picture), QStringLiteral("supply")))
    , m_supplyText(new TextItem(kSupplyTextPixelSize))
    , m_terminalHighlight(new QGraphicsEllipseItem(-kHighlightRadius, -kHighlightRadius,
                                                   2 * kHighlightRadius, 2 * kHighlightRadius))
    , m_wirePreview(new QGraphicsLineItem)
    , m_wirePreviewCore(new QGraphicsLineItem)
    , m_handPreview(new QGraphicsPathItem)
    , m_handPreviewCore(new QGraphicsPathItem)
    , m_handPoints(new HandPoints(*this, project, undoStack))
{
    m_look = look;
    m_enclosure->setFlag(QGraphicsItem::ItemIsSelectable);
    addItem(m_enclosure);
    addItem(m_supply);
    addItem(m_supplyText);
    m_supply->setZValue(kElementZ);
    m_supplyText->setZValue(kElementZ);
    if (m_look == SceneLook::Print) {
        m_enclosure->setPrinted(true);
        m_supplyText->setColor(Qt::black);
    }
    const auto addOverlay = [this](QGraphicsItem *overlay, const QString &id) {
        overlay->setData(IdKey, id);
        overlay->setZValue(kWireToolZ);
        overlay->setAcceptedMouseButtons(Qt::NoButton);
        overlay->hide();
        addItem(overlay);
    };
    addOverlay(m_terminalHighlight, QStringLiteral("terminalHighlight"));
    addOverlay(m_wirePreview, QStringLiteral("wirePreview"));
    addOverlay(m_wirePreviewCore, QStringLiteral("wirePreviewCore")); // after it, so on top
    addOverlay(m_handPreview, QStringLiteral("handPreview"));
    addOverlay(m_handPreviewCore, QStringLiteral("handPreviewCore"));
    connect(&m_project, &Project::changed, this, &EditorScene::syncDevices);
    connect(&m_project, &Project::changed, this, &EditorScene::syncBusbars);
    connect(&m_project, &Project::changed, this, &EditorScene::syncLoads);
    connect(&m_project, &Project::changed, this, &EditorScene::syncWires);
    connect(&m_project, &Project::changed, this, &EditorScene::syncWireTool);
    connect(&m_project, &Project::enclosureChanged, this, &EditorScene::syncEnclosure);
    // After the syncs above, so that a solve after a change finds every item the change added.
    m_simulation = new Simulation(m_project, this);
    connect(m_simulation, &Simulation::solved, this, &EditorScene::syncLive);
    connect(m_simulation, &Simulation::heated, this, &EditorScene::syncHeat);
    auto *faults = new QActionGroup(this);
    faults->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    const auto faultAction = [this, faults](const char *name, Fault fault) {
        auto *action = new QAction(this);
        action->setObjectName(QLatin1String(name));
        action->setCheckable(true);
        faults->addAction(action);
        connect(action, &QAction::triggered, this, [this, fault] {
            if (allows({ .kind = UserAction::Kind::SetFault, .id = m_menuLoadId, .fault = fault }))
                m_simulation->setFault(m_menuLoadId, fault);
        });
        return action;
    };
    m_shortCircuitAction = faultAction("shortCircuitAction", Fault::ShortCircuit);
    m_leakageAction = faultAction("leakageAction", Fault::Leakage);
    m_earthFaultAction = faultAction("earthFaultAction", Fault::EarthFault);
    m_removeFaultAction = new QAction(this);
    m_removeFaultAction->setObjectName(QStringLiteral("removeFaultAction"));
    connect(m_removeFaultAction, &QAction::triggered, this, [this] {
        if (allows({ .kind = UserAction::Kind::SetFault,
                     .id = m_menuLoadId,
                     .fault = Fault::None }))
            m_simulation->setFault(m_menuLoadId, Fault::None);
    });
    m_replaceAction = new QAction(this);
    m_replaceAction->setObjectName(QStringLiteral("replaceAction"));
    connect(m_replaceAction, &QAction::triggered, this, [this] {
        if (allows({ .kind = UserAction::Kind::Replace, .id = m_menuLoadId }))
            m_simulation->replace(m_menuLoadId);
    });
    m_penAction = new QAction(this);
    m_penAction->setObjectName(QStringLiteral("penAction"));
    connect(m_penAction, &QAction::triggered, this, [this] {
        const bool broken = !m_simulation->isPenBroken();
        if (allows({ .kind = UserAction::Kind::SetPenBreak, .on = broken }))
            m_simulation->setPenBroken(broken);
    });
    syncEnclosure();
    syncDevices();
    syncBusbars();
    retranslate();
    syncLive();
}

QRectF EditorScene::enclosureElement(const QString &id) const
{
    QSvgRenderer &renderer = svgRenderer(picturePath(m_project.enclosure().picture));
    return renderer.transformForElement(id).mapRect(renderer.boundsOnElement(id));
}

QPointF EditorScene::railCentre(int row) const
{
    return enclosureElement(QStringLiteral("rail-%1").arg(row + 1)).center();
}

QRectF EditorScene::slotRect(int row, int module, int modules) const
{
    const QPointF rail = railCentre(row);
    const qreal originX = rail.x() - m_project.modulesPerRow() * kModuleWidth / 2;
    return { originX + kModuleWidth * module, rail.y() - kModuleHeight / 2, kModuleWidth * modules,
             kModuleHeight };
}

std::optional<RailSlot> EditorScene::slotAt(QPointF scenePos, int modules) const
{
    if (!enclosureElement(QStringLiteral("interior")).contains(scenePos))
        return std::nullopt;
    RailSlot slot;
    qreal nearest = std::numeric_limits<qreal>::max();
    for (int row = 0; row < m_project.enclosure().rows; ++row) {
        const qreal distance = qAbs(railCentre(row).y() - scenePos.y());
        if (distance < nearest) {
            nearest = distance;
            slot.row = row;
        }
    }
    // The device keeps to the rail: near an end it snaps onto the end modules.
    const qreal originX = slotRect(slot.row, 0, 0).left();
    slot.module = std::clamp(qFloor((scenePos.x() - originX) / kModuleWidth - modules / 2.0 + 0.5),
                             0, m_project.modulesPerRow() - modules);
    return slot;
}

QRectF EditorScene::panelRect() const
{
    QRectF rect = m_supply->sceneBoundingRect() | m_supplyText->sceneBoundingRect()
            | m_enclosure->sceneBoundingRect();
    for (const PlacedLoad &load : m_project.loads())
        rect |= m_project.loadOutline(load);
    for (const WireItem *wire : m_wires)
        rect |= wire->sceneBoundingRect();
    return rect;
}

QPointF EditorScene::terminalPos(const QString &terminalId) const
{
    return routeEnd(terminalId).point;
}

QRectF EditorScene::switchSceneRect(const QString &id) const
{
    const QGraphicsItem *item = nullptr;
    QRectF rect;
    if (const DeviceItem *device = m_devices.value(id)) {
        item = device;
        rect = device->switchRect();
    } else if (const LoadItem *load = m_loads.value(id)) {
        item = load;
        rect = load->buttonRect();
    }
    return rect.isEmpty() ? QRectF() : item->mapRectToScene(rect);
}

QRectF EditorScene::itemSceneRect(const QString &id) const
{
    const QGraphicsItem *item = m_devices.value(id);
    if (!item)
        item = m_busbars.value(id);
    if (!item)
        item = m_loads.value(id);
    if (!item)
        item = m_wires.value(id);
    return item ? item->mapRectToScene(item->shape().boundingRect()) : QRectF();
}

QString EditorScene::selectedDeviceId() const
{
    for (const QGraphicsItem *item : selectedItems()) {
        if (dynamic_cast<const DeviceItem *>(item))
            return item->data(IdKey).toString();
    }
    return {};
}

QString EditorScene::selectedBusbarId() const
{
    for (const QGraphicsItem *item : selectedItems()) {
        if (dynamic_cast<const BusbarItem *>(item))
            return item->data(IdKey).toString();
    }
    return {};
}

QString EditorScene::selectedWireId() const
{
    for (const QGraphicsItem *item : selectedItems()) {
        if (dynamic_cast<const WireItem *>(item))
            return item->data(IdKey).toString();
    }
    return {};
}

QString EditorScene::selectedLoadId() const
{
    for (const QGraphicsItem *item : selectedItems()) {
        if (dynamic_cast<const LoadItem *>(item))
            return item->data(IdKey).toString();
    }
    return {};
}

bool EditorScene::isEnclosureSelected() const
{
    return m_enclosure->isSelected();
}

bool EditorScene::isSupplySelected() const
{
    return m_supply->isSelected();
}

void EditorScene::setSupplySelectable(bool selectable)
{
    m_supply->setFlag(QGraphicsItem::ItemIsSelectable, selectable);
}

void EditorScene::select(const QString &id)
{
    for (QGraphicsItem *item : items()) {
        if (item->data(IdKey).toString() == id
            && item->flags().testFlag(QGraphicsItem::ItemIsSelectable)) {
            clearSelection();
            item->setSelected(true);
            return;
        }
    }
}

QString EditorScene::terminalAt(QPointF scenePos) const
{
    QString nearest;
    qreal nearestDistance = std::numeric_limits<qreal>::max();
    for (const QString &id : m_project.terminalIds()) {
        const qreal distance = QLineF(terminalPos(id), scenePos).length();
        if (distance < nearestDistance) {
            nearest = id;
            nearestDistance = distance;
        }
    }
    return nearestDistance <= PressReach ? nearest : QString();
}

void EditorScene::setBack(bool back)
{
    if (back == m_back)
        return;
    m_back = back;
    cancelMove();
    if (back && isWireMode()) {
        const QString start = m_wireStart;
        setTool(Tool::Hand);
        if (!start.isEmpty()) {
            m_wireStart = start;
            emit hint(progressHint());
        }
    }
    if (selectedWireId().isEmpty())
        clearSelection();
    for (DeviceItem *item : std::as_const(m_devices))
        item->setBack(back);
    for (LoadItem *item : std::as_const(m_loads))
        item->setBack(back);
    for (BusbarItem *item : std::as_const(m_busbars))
        item->setVisible(!back); // they sit on the front of the devices
    syncSides();
    placeCurrentLabels();
    m_handPoints->sync();
    emit backChanged(back); // turns the view, which then moves the cursor in the scene
}

bool EditorScene::isBack() const
{
    return m_back;
}

QString EditorScene::wireAt(QPointF scenePos) const
{
    for (const QGraphicsItem *item : items(scenePos)) {
        if (dynamic_cast<const WireItem *>(item))
            return item->data(IdKey).toString();
        if (const auto *ends = dynamic_cast<const WireEndsItem *>(item))
            return ends->wireId();
        if (dynamic_cast<const BusbarItem *>(item) || dynamic_cast<const RailItem *>(item)
            || bodyRect(item->data(IdKey).toString()).contains(scenePos))
            break;
    }
    return {};
}

QString EditorScene::behindWireAt(QPointF scenePos) const
{
    const QString id = wireAt(scenePos);
    const WireItem *item = m_wires.value(id);
    return item && item->isBehind() ? id : QString();
}

void EditorScene::setWireMode(bool on)
{
    if (on)
        setTool(Tool::Wire);
    else if (isWireMode())
        setTool(Tool::None);
}

bool EditorScene::isWireMode() const
{
    return m_tool == Tool::Wire;
}

void EditorScene::setHandMode(bool on)
{
    if (on)
        setTool(Tool::Hand);
    else if (isHandMode())
        setTool(Tool::None);
}

bool EditorScene::isHandMode() const
{
    return m_tool == Tool::Hand;
}

// Moves never start under a tool, and one whose release never arrived must not go on under it.
void EditorScene::setTool(Tool tool)
{
    if (tool == m_tool)
        return;
    const Tool previous = std::exchange(m_tool, tool);
    m_wireStart.clear();
    m_clicks.clear();
    m_wireCursorOnCanvas = false;
    cancelMove();
    m_handPoints->setShown(tool == Tool::Hand);
    updateWireOverlays();
    // The old tool's end comes first, as the window then drops the hint.
    if (previous == Tool::Wire)
        emit wireModeChanged(false);
    else if (previous == Tool::Hand)
        emit handModeChanged(false);
    if (tool == Tool::None)
        return;
    emit hint(startHint());
    if (tool == Tool::Wire)
        emit wireModeChanged(true);
    else
        emit handModeChanged(true);
}

QString EditorScene::startHint() const
{
    return m_tool == Tool::Hand ? tr("Click a terminal to start a wire, or drag a point.")
                                : tr("Click a terminal to start a wire.");
}

QString EditorScene::progressHint() const
{
    return m_tool == Tool::Hand
            ? tr("Click to add points, then a terminal. Right-click takes back the last point.")
            : tr("Click the second terminal. Esc cancels.");
}

void EditorScene::setWireSection(double section)
{
    m_wireSection = section;
}

double EditorScene::wireSection() const
{
    return m_wireSection;
}

QString EditorScene::wireStart() const
{
    return m_wireStart;
}

void EditorScene::retranslate()
{
    m_supplyText->setText(tr("Supply"));
    m_shortCircuitAction->setText(tr("Short circuit"));
    m_leakageAction->setText(tr("Leakage"));
    m_earthFaultAction->setText(tr("Earth fault"));
    m_removeFaultAction->setText(tr("Remove fault"));
    m_replaceAction->setText(tr("Replace"));
    m_handPoints->retranslate();
    syncLoads(); // also updates the scene rect for the text's width
    syncLive();
}

Simulation &EditorScene::simulation()
{
    return *m_simulation;
}

void EditorScene::setCurrentsShown(bool shown)
{
    m_currentsShown = shown;
    syncLive();
}

bool EditorScene::currentsShown() const
{
    return m_currentsShown;
}

void EditorScene::setActionGate(ActionGate *gate)
{
    m_gate = gate;
}

// ~QGraphicsScene deletes the selected items and would emit selectionChanged to listeners that
// call back into this already destroyed EditorScene. Device and wire items go first: each deletes
// its designation or current label, which ~QGraphicsScene would otherwise delete in any order.
EditorScene::~EditorScene()
{
    blockSignals(true);
    qDeleteAll(m_devices);
    qDeleteAll(m_wires);
    removePreview();
}

void EditorScene::setDeviceContextActions(const QList<QAction *> &actions)
{
    m_contextActions = actions;
}

bool EditorScene::event(QEvent *event)
{
    if (event->type() == QEvent::GraphicsSceneLeave) {
        m_wireCursorOnCanvas = false;
        updateWireOverlays();
    }
    return QGraphicsScene::event(event);
}

void EditorScene::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_tool != Tool::None && pressWireTool(event))
        return;
    if (m_back) {
        pressOnBack(event);
        return;
    }
    // The menu takes the mouse, so with the left button held a move would never see its release.
    if (event->button() == Qt::RightButton && !(event->buttons() & Qt::LeftButton)) {
        QList<QGraphicsItem *> hits = items(event->scenePos());
        if (const QString behind = behindWireAt(event->scenePos()); !behind.isEmpty())
            hits = { m_wires.value(behind) };
        for (QGraphicsItem *hit : hits) {
            const QString id = hit->data(IdKey).toString();
            const bool pen = hit == m_supply && m_project.threePhase()
                    && (m_supply->flags().testFlag(QGraphicsItem::ItemIsSelectable)
                        || m_simulation->isPenBroken());
            if (!pen && !m_devices.contains(id) && !m_busbars.contains(id) && !m_loads.contains(id)
                && !m_wires.contains(id))
                continue;
            clearSelection();
            hit->setSelected(true);
            emptyContextMenu(event->widget());
            m_menuLoadId.clear();
            if (m_loads.contains(id)) {
                m_menuLoadId = id;
                if (m_simulation->isBurned(id)) {
                    m_contextMenu->addAction(m_replaceAction);
                    m_contextMenu->addSeparator();
                }
                const Fault fault = m_simulation->fault(id);
                m_shortCircuitAction->setChecked(fault == Fault::ShortCircuit);
                m_leakageAction->setChecked(fault == Fault::Leakage);
                m_earthFaultAction->setChecked(fault == Fault::EarthFault);
                m_removeFaultAction->setEnabled(fault != Fault::None);
                m_contextMenu->addActions({ m_shortCircuitAction, m_leakageAction,
                                            m_earthFaultAction, m_removeFaultAction });
                m_contextMenu->addSeparator();
            }
            if (pen) {
                m_penAction->setText(m_simulation->isPenBroken() ? tr("Restore PEN")
                                                                 : tr("PEN break"));
                m_contextMenu->addAction(m_penAction);
            } else {
                m_contextMenu->addActions(m_contextActions);
            }
            m_contextMenu->popup(event->screenPos());
            event->accept();
            return;
        }
    }
    dropSelectionModifiers(event);
    if (event->button() == Qt::LeftButton)
        cancelMove(); // one still marked lost its release (to a popup, say)
    if (event->button() == Qt::LeftButton && pressSupply(event->scenePos())) {
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && pressBehind(event))
        return;
    QGraphicsScene::mousePressEvent(event);
    pressItem(event);
}

void EditorScene::pressOnBack(QGraphicsSceneMouseEvent *event)
{
    event->accept();
    if (event->button() != Qt::LeftButton && event->button() != Qt::RightButton)
        return;
    if (const QString id = wireAt(event->scenePos()); !id.isEmpty()) {
        select(id);
        if (event->button() == Qt::RightButton)
            openWireMenu(event);
        return;
    }
    const QList<QGraphicsItem *> hits = items(event->scenePos());
    const bool element = std::ranges::any_of(hits, [this](const QGraphicsItem *hit) {
        return hit == m_enclosure || !bodyRect(hit->data(IdKey).toString()).isEmpty();
    });
    if (element)
        emit hint(frontOnlyHint());
    else
        clearSelection();
}

void EditorScene::openWireMenu(const QGraphicsSceneMouseEvent *event)
{
    QMenu *menu = emptyContextMenu(event->widget());
    menu->addActions(m_contextActions);
    menu->popup(event->screenPos());
}

QString EditorScene::frontOnlyHint()
{
    return tr("Devices are handled on the front. Tab turns the panel.");
}

bool EditorScene::pressBehind(QGraphicsSceneMouseEvent *event)
{
    const QString id = behindWireAt(event->scenePos());
    if (id.isEmpty())
        return false;
    select(id);
    event->accept();
    return true;
}

QMenu *EditorScene::emptyContextMenu(QWidget *widget)
{
    if (!m_contextMenu)
        m_contextMenu = new QMenu(widget);
    m_contextMenu->setObjectName(QStringLiteral("deviceContextMenu"));
    m_contextMenu->clear();
    return m_contextMenu;
}

// A press on the supply resets its tripped breaker, and then the editor gets nothing from it.
bool EditorScene::pressSupply(QPointF scenePos)
{
    const QList<QGraphicsItem *> hits = items(scenePos);
    const auto top = std::ranges::find_if(hits, [](const QGraphicsItem *hit) {
        return hit->acceptedMouseButtons() != Qt::NoButton;
    });
    if (top == hits.end() || (*top)->data(IdKey).toString() != QStringLiteral("supply"))
        return false;
    return m_simulation->resetSupplyBreaker();
}

void EditorScene::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    QGraphicsScene::mouseMoveEvent(event);
    if (m_tool != Tool::None) {
        m_wireCursor = event->scenePos();
        m_wireCursorOnCanvas = true;
        m_handPoints->move(event);
        updateWireOverlays();
    }
    if (m_movingId.isEmpty() || !(event->buttons() & Qt::LeftButton))
        return;
    if (!m_moving
        && (event->screenPos() - m_pressScreenPos).manhattanLength()
                < QApplication::startDragDistance())
        return;
    const QPointF centre = event->scenePos() - m_grabOffset;
    if (const PlacedLoad *load = m_project.load(m_movingId)) {
        m_moving = true;
        moveLoadItem(*load, centre);
        return;
    }
    if (const Busbar *busbar = m_project.busbar(m_movingId)) {
        m_moving = true;
        moveBusbarItem(*busbar, event->scenePos());
        return;
    }
    const PlacedDevice *device = m_project.device(m_movingId);
    DeviceItem *item = m_devices.value(m_movingId);
    if (!device || !item)
        return;
    m_moving = true;
    item->setZValue(DeviceItem::LiftedZ);
    const int modules = m_project.moduleWidth(*device);
    if (const std::optional<RailSlot> slot = slotAt(centre, modules)) {
        snapItem(item, *device, *slot);
    } else {
        item->setPos(centre - QPointF(kModuleWidth * modules, kModuleHeight) / 2);
        item->setRefused(true);
    }
}

void EditorScene::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    dropSelectionModifiers(event);
    QGraphicsScene::mouseReleaseEvent(event);
    m_handPoints->release(event);
    if (event->button() != Qt::LeftButton || m_movingId.isEmpty())
        return;
    if (std::exchange(m_moving, false)) {
        finishMove(event->scenePos() - m_grabOffset);
    } else if (!m_switchId.isEmpty()) {
        const bool on = !m_simulation->isOn(m_switchId);
        if (allows({ .kind = UserAction::Kind::Switch, .id = m_switchId, .on = on }))
            m_simulation->setOn(m_switchId, on);
    } else if (!m_testId.isEmpty()
               && allows({ .kind = UserAction::Kind::PressTest, .id = m_testId })
               && !m_simulation->pressTest(m_testId)) {
        emit hint(tr("The test button works only when the RCD is on and has power"));
    }
    m_movingId.clear();
    m_switchId.clear();
    m_testId.clear();
}

void EditorScene::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_tool != Tool::None && event->button() == Qt::LeftButton) {
        // The press of the first click has already acted, but that of a quick second drag of a
        // point arrives here too.
        if (m_tool == Tool::Hand && m_wireStart.isEmpty())
            m_handPoints->press(event);
        event->accept();
        return;
    }
    if (m_tool != Tool::None && pressWireTool(event))
        return;
    if (m_back) {
        pressOnBack(event);
        return;
    }
    dropSelectionModifiers(event);
    if (event->button() == Qt::LeftButton)
        cancelMove();
    if (event->button() == Qt::LeftButton && pressSupply(event->scenePos())) {
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && pressBehind(event))
        return;
    QGraphicsScene::mouseDoubleClickEvent(event);
    // The press of a quick second drag arrives as a double click.
    pressItem(event);
}

void EditorScene::escapeWireTool()
{
    if (m_handPoints->cancelDrag())
        return;
    if (m_wireStart.isEmpty())
        setTool(Tool::None);
    else
        cancelWire();
}

// Esc cancels a move. With a wire tool on, the window's Esc shortcut takes Esc instead.
void EditorScene::keyPressEvent(QKeyEvent *event)
{
    if (event->key() != Qt::Key_Escape || m_movingId.isEmpty()) {
        QGraphicsScene::keyPressEvent(event);
        return;
    }
    cancelMove();
    event->accept();
}

// Other buttons pressed during a move leave it running.
void EditorScene::pressItem(QGraphicsSceneMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const QGraphicsItem *item = mouseGrabberItem();
    const QString id = item ? item->data(IdKey).toString() : QString();
    const PlacedDevice *device
            = dynamic_cast<const DeviceItem *>(item) ? m_project.device(id) : nullptr;
    const PlacedLoad *load = dynamic_cast<const LoadItem *>(item) ? m_project.load(id) : nullptr;
    const auto *busbarItem = dynamic_cast<const BusbarItem *>(item);
    const Busbar *busbar = busbarItem ? m_project.busbar(id) : nullptr;
    if (device) {
        m_grabOffset = event->scenePos()
                - slotRect(device->row, device->module, m_project.moduleWidth(*device)).center();
        if (static_cast<const DeviceItem *>(item)->switchRect().contains(
                    item->mapFromScene(event->scenePos())))
            m_switchId = id;
        else if (static_cast<const DeviceItem *>(item)->testButtonRect().contains(
                         item->mapFromScene(event->scenePos())))
            m_testId = id;
    } else if (load) {
        const LoadType *type = m_project.catalog().loadType(load->type);
        Q_ASSERT(type); // the project only holds valid loads
        m_grabOffset
                = event->scenePos() - QRectF(m_project.loadPosition(*load), type->size).center();
        if (static_cast<const LoadItem *>(item)->buttonRect().contains(
                    item->mapFromScene(event->scenePos())))
            m_switchId = id;
    } else if (busbar) {
        m_grabOffset = event->scenePos()
                - slotRect(busbar->row, busbar->module, busbar->modules).center();
        const QPointF pos = item->mapFromScene(event->scenePos());
        if (busbarItem->endRect(false).contains(pos))
            m_busbarGrab = BusbarGrab::LeftEnd;
        else if (busbarItem->endRect(true).contains(pos))
            m_busbarGrab = BusbarGrab::RightEnd;
        else
            m_busbarGrab = BusbarGrab::Body;
    } else {
        return;
    }
    m_movingId = id;
    m_pressScreenPos = event->screenPos();
}

void EditorScene::moveLoadItem(const PlacedLoad &load, QPointF centre)
{
    PlacedLoad moved = load;
    const bool fits = loadTarget(moved, centre) == LoadPlacement::Fits;
    const QPointF shift = m_project.loadPosition(moved) - m_project.loadPosition(load);
    for (const PlacedLoad &l : m_project.loads()) {
        LoadItem *item = m_loads.value(l.id);
        if ((l.id != load.id && l.socket != load.id) || !item)
            continue;
        item->setZValue(LoadItem::LiftedZ);
        item->setPos(m_project.loadPosition(l) + shift);
        item->setRefused(!fits);
    }
}

void EditorScene::moveBusbarItem(const Busbar &busbar, QPointF cursor)
{
    BusbarItem *item = m_busbars.value(busbar.id);
    if (!item)
        return;
    item->setZValue(BusbarItem::LiftedZ);
    Busbar moved = busbar;
    if (m_busbarGrab != BusbarGrab::Body) {
        moved = stretched(busbar, cursor);
        item->setBusbar(moved);
    } else if (const std::optional<RailSlot> slot = slotAt(cursor - m_grabOffset, busbar.modules)) {
        moved.row = slot->row;
        moved.module = slot->module;
    } else {
        item->setPos(cursor - m_grabOffset
                     - QPointF(kModuleWidth * busbar.modules, kModuleHeight) / 2);
        item->setRefused(true);
        return;
    }
    item->setPos(slotRect(moved.row, moved.module, moved.modules).topLeft());
    item->setRefused(m_project.busbarPlacement(moved) != BusbarPlacement::Fits);
}

void EditorScene::finishMove(QPointF centre)
{
    const PlacedDevice *device = m_project.device(m_movingId);
    const PlacedLoad *load = m_project.load(m_movingId);
    const Busbar *busbar = m_project.busbar(m_movingId);
    // Back where the model has it; a move that fits then syncs it to the new place.
    cancelMove();
    if (device) {
        PlacedDevice moved = *device;
        if (placeAt(moved, centre) && moved != *device
            && allows({ .kind = UserAction::Kind::MoveDevice,
                        .id = moved.id,
                        .row = moved.row,
                        .module = moved.module }))
            m_undoStack.push(new UpdateDeviceCommand(m_project, moved));
    } else if (load) {
        PlacedLoad moved = *load;
        if (placeLoadAt(moved, centre) && moved != *load
            && allows({ .kind = UserAction::Kind::MoveLoad,
                        .id = moved.id,
                        .socket = moved.socket,
                        .place = moved.place,
                        .position = moved.position }))
            m_undoStack.push(new UpdateLoadCommand(m_project, moved));
    } else if (busbar && m_busbarGrab == BusbarGrab::Body) {
        Busbar moved = *busbar;
        if (placeBusbar(moved, slotAt(centre, moved.modules)) && moved != *busbar
            && allows({ .kind = UserAction::Kind::MoveBusbar,
                        .id = moved.id,
                        .row = moved.row,
                        .module = moved.module }))
            m_undoStack.push(new UpdateBusbarCommand(m_project, moved));
    } else if (busbar) {
        const Busbar moved = stretched(*busbar, centre + m_grabOffset);
        if (busbarFits(m_project.busbarPlacement(moved)) && moved != *busbar
            && allows({ .kind = UserAction::Kind::EditBusbar, .id = moved.id }))
            m_undoStack.push(new UpdateBusbarCommand(m_project, moved));
    }
}

void EditorScene::cancelMove()
{
    const QString id = std::exchange(m_movingId, {});
    m_moving = false;
    m_switchId.clear();
    m_testId.clear();
    if (id.isEmpty())
        return;
    const PlacedDevice *device = m_project.device(id);
    if (DeviceItem *item = m_devices.value(id); device && item) {
        item->setZValue(DeviceItem::PlacedZ);
        item->setRefused(false);
        item->setPos(
                slotRect(device->row, device->module, m_project.moduleWidth(*device)).topLeft());
    }
    const Busbar *busbar = m_project.busbar(id);
    if (BusbarItem *item = m_busbars.value(id); busbar && item) {
        item->setZValue(BusbarItem::PlacedZ);
        item->setRefused(false);
        item->setBusbar(*busbar);
        item->setPos(slotRect(busbar->row, busbar->module, busbar->modules).topLeft());
    }
    // Every load, not only the moved one: a socket's appliances move with it, and an undo during
    // the move may have unplugged one.
    for (const PlacedLoad &load : m_project.loads()) {
        LoadItem *item = m_loads.value(load.id);
        if (!item)
            continue;
        item->setZValue(LoadItem::PlacedZ);
        item->setRefused(false);
        item->setPos(m_project.loadPosition(load));
    }
    QGraphicsItem *grabber = mouseGrabberItem();
    if (grabber
        && (grabber == m_devices.value(id) || grabber == m_busbars.value(id)
            || grabber == m_loads.value(id)))
        grabber->ungrabMouse();
}

bool EditorScene::pressWireTool(QGraphicsSceneMouseEvent *event)
{
    if (m_tool == Tool::Hand && m_wireStart.isEmpty() && m_handPoints->press(event)) {
        event->accept();
        return true;
    }
    if (event->button() == Qt::LeftButton) {
        m_wireCursor = event->scenePos();
        m_wireCursorOnCanvas = true;
        const QString terminal = terminalAt(m_wireCursor);
        if (terminal.isEmpty())
            clickPlace(m_wireCursor);
        else
            clickTerminal(terminal);
        updateWireOverlays();
    } else if (event->button() == Qt::RightButton && !m_clicks.isEmpty()) {
        m_clicks.removeLast();
        updateWireOverlays();
    } else if (event->button() == Qt::RightButton && !m_wireStart.isEmpty()) {
        cancelWire();
    } else {
        return false;
    }
    event->accept();
    return true;
}

void EditorScene::clickTerminal(const QString &terminalId)
{
    if (m_wireStart.isEmpty()) {
        if (!allows({ .kind = UserAction::Kind::StartWire,
                      .from = terminalId,
                      .section = m_wireSection }))
            return;
        if (refusesWire(terminalId)) {
            emit hint(fullTerminalHint(terminalId));
        } else {
            m_wireStart = terminalId;
            emit hint(progressHint());
        }
    } else if (terminalId == m_wireStart) {
        if (m_clicks.isEmpty())
            cancelWire();
        else
            emit hint(progressHint());
    } else if (wireDrawnOver(terminalId) // an edit, which asks for itself
               || allows({ .kind = UserAction::Kind::AddWire,
                           .from = m_wireStart,
                           .to = terminalId,
                           .section = m_wireSection })) {
        finishWire(terminalId);
    }
}

void EditorScene::clickPlace(QPointF scenePos)
{
    if (m_tool != Tool::Hand)
        return;
    if (m_wireStart.isEmpty()) {
        emit hint(startHint());
        return;
    }
    const QPointF point = handPoint(scenePos);
    if (point != (m_clicks.isEmpty() ? terminalPos(m_wireStart) : m_clicks.last()))
        m_clicks << point;
}

const Wire *EditorScene::wireDrawnOver(const QString &end) const
{
    if (m_tool != Tool::Hand)
        return nullptr;
    const QList<Wire> &wires = m_project.wires();
    const auto it = std::ranges::find_if(wires, [&](const Wire &wire) {
        return (wire.from == m_wireStart && wire.to == end)
                || (wire.from == end && wire.to == m_wireStart);
    });
    return it == wires.end() ? nullptr : &*it;
}

Wire EditorScene::wireTo(const QString &end) const
{
    const Conductor conductor = m_project.conductorFor(m_wireStart, end);
    const double length = m_project.newWireLength(m_wireStart, end);
    Wire wire{ {}, m_wireStart, end, m_wireSection, conductor, length };
    if (const Wire *old = wireDrawnOver(end))
        wire = *old;
    if (m_tool == Tool::Hand) {
        wire.back = m_back;
        const auto [from, to] = handEnds(m_wireStart, end);
        wire.points = joinedPoints(from, m_clicks, to);
        if (wire.from != m_wireStart)
            std::ranges::reverse(*wire.points);
    }
    return wire;
}

// A refused wire keeps the wire in progress, so another end can be picked.
void EditorScene::finishWire(const QString &end)
{
    const Wire wire = wireTo(end);
    const WireCheck check = m_project.wireCheck(wire);
    if (check == WireCheck::Ok) {
        QString id = wire.id;
        if (!id.isEmpty() && wire.points && !m_handPoints->edit(id, *wire.points))
            return;
        m_wireStart.clear();
        m_clicks.clear();
        if (id.isEmpty()) {
            auto *command = new AddWireCommand(m_project, wire);
            m_undoStack.push(command);
            id = command->wireId();
        }
        clearSelection();
        m_wires.value(id)->setSelected(true);
        if (m_tool != Tool::None) // the push may have turned the tool off
            emit hint(startHint());
    } else if (check == WireCheck::TerminalFull) {
        // The start may be the full one: by hand a wire may start at one, and an undo or a redo may
        // have filled it since it was clicked.
        emit hint(fullTerminalHint(isTerminalFull(end) ? end : m_wireStart));
    } else if (check == WireCheck::Duplicate) {
        emit hint(tr("These terminals are already joined by a wire."));
    }
}

void EditorScene::cancelWire()
{
    m_wireStart.clear();
    m_clicks.clear();
    updateWireOverlays();
    emit hint(startHint());
}

void EditorScene::syncWireTool()
{
    if (!m_wireStart.isEmpty() && !m_project.hasTerminal(m_wireStart))
        cancelWire();
    else
        updateWireOverlays();
}

QPointF EditorScene::handPoint(QPointF scenePos) const
{
    return snappedPoint(scenePos, QList<QPointF>{ terminalPos(m_wireStart) } + m_clicks, laneX());
}

QPainterPath EditorScene::handPath(const QString &terminalUnderCursor) const
{
    QPolygonF route;
    if (!terminalUnderCursor.isEmpty()) {
        const Wire wire = wireTo(terminalUnderCursor);
        if (wire.points && m_project.wireCheck(wire) == WireCheck::Ok) {
            const auto [from, to] = handEnds(wire.from, wire.to);
            route = handRoute(from, *wire.points, to);
        }
    }
    if (route.isEmpty()) {
        const HandEnd from = handEnd(routeEnd(m_wireStart), routeObstacles());
        const QList<QPointF> clicks = m_clicks + QList<QPointF>{ handPoint(m_wireCursor) };
        route = QList<QPointF>{ from.point } + joinedPoints(from, clicks);
    }
    QPainterPath path;
    path.addPolygon(route);
    return path;
}

void EditorScene::updateWireOverlays()
{
    const bool onPoint = m_handPoints->light(); // then a press isn't for the terminal
    const QString terminal = !onPoint && m_tool != Tool::None && m_wireCursorOnCanvas
            ? terminalAt(m_wireCursor)
            : QString();
    m_terminalHighlight->setVisible(!terminal.isEmpty());
    if (!terminal.isEmpty()) {
        m_terminalHighlight->setPos(terminalPos(terminal));
        const QColor color
                = refusesWire(terminal) ? Theme::refusedColor() : Theme::selectionColor();
        m_terminalHighlight->setPen(QPen(color, kHighlightWidth));
    }
    m_wirePreview->hide();
    m_wirePreviewCore->hide();
    m_handPreview->hide();
    m_handPreviewCore->hide();
    if (m_wireStart.isEmpty())
        return;
    const auto role = m_project.terminalRole(m_wireStart);
    const Conductor conductor = m_project.threePhase()
            ? m_project.endConductor(m_wireStart).value_or(role.value_or(Conductor::L))
            : role.value_or(Conductor::L);
    const auto show = [pens = previewPens(conductor)](auto *preview, auto *core) {
        preview->setPen(pens.line);
        preview->show();
        if (pens.core) {
            core->setPen(*pens.core);
            core->show();
        }
    };
    if (m_tool == Tool::Hand) {
        const QPainterPath path = handPath(terminal);
        m_handPreview->setPath(path);
        m_handPreviewCore->setPath(path);
        show(m_handPreview, m_handPreviewCore);
    } else {
        const QLineF line(terminalPos(m_wireStart), m_wireCursor);
        m_wirePreview->setLine(line);
        m_wirePreviewCore->setLine(line);
        show(m_wirePreview, m_wirePreviewCore);
    }
}

bool EditorScene::isTerminalFull(const QString &terminalId) const
{
    return m_project.placesUsed(terminalId) >= m_project.wireCapacity(terminalId);
}

bool EditorScene::refusesWire(const QString &terminalId) const
{
    if (m_tool != Tool::Hand)
        return isTerminalFull(terminalId);
    // One of the wires at a full terminal may be drawn over.
    return !m_wireStart.isEmpty() && terminalId != m_wireStart && !wireDrawnOver(terminalId)
            && (isTerminalFull(terminalId) || isTerminalFull(m_wireStart));
}

QString EditorScene::fullTerminalHint(const QString &terminalId) const
{
    if (m_project.wireCapacity(terminalId) == 1)
        return tr("This bar hole already has a wire.");
    return m_project.busbarAt(terminalId)
            ? tr("This terminal already holds the comb busbar and a wire.")
            : tr("This terminal already has two wires.");
}

QString EditorScene::refusal(UserAction &action) const
{
    return m_gate ? m_gate->refusal(action) : QString();
}

bool EditorScene::allows(UserAction action)
{
    const QString why = refusal(action);
    if (!why.isEmpty())
        emit hint(why);
    return why.isEmpty();
}

bool EditorScene::placeAt(PlacedDevice &device, QPointF centre)
{
    const std::optional<RailSlot> slot = slotAt(centre, m_project.moduleWidth(device));
    if (!slot) {
        emit hint(tr("Devices go on a DIN rail inside the enclosure."));
        return false;
    }
    device.row = slot->row;
    device.module = slot->module;
    const Placement placement = m_project.placement(device);
    if (placement == Placement::UnderBusbar) {
        emit hint(tr("A terminal with two wires would be under a comb busbar."));
        return false;
    }
    if (placement != Placement::Fits) {
        emit hint(tr("No room here: another device is in the way."));
        return false;
    }
    return true;
}

void EditorScene::snapItem(DeviceItem *item, PlacedDevice device, RailSlot slot)
{
    device.row = slot.row;
    device.module = slot.module;
    item->setPos(slotRect(slot.row, slot.module, m_project.moduleWidth(device)).topLeft());
    item->setRefused(m_project.placement(device) != Placement::Fits);
}

std::optional<RailSlot> EditorScene::busbarSlot(QPointF cursor) const
{
    std::optional<RailSlot> slot = slotAt(cursor, 1);
    if (slot)
        slot->module = std::min(slot->module, m_project.modulesPerRow() - MinBusbarModules);
    return slot;
}

bool EditorScene::placeBusbar(Busbar &busbar, std::optional<RailSlot> slot)
{
    if (!slot)
        return busbarFits(BusbarPlacement::NoRail);
    busbar.row = slot->row;
    busbar.module = slot->module;
    return busbarFits(m_project.busbarPlacement(busbar));
}

bool EditorScene::busbarFits(BusbarPlacement placement)
{
    switch (placement) {
    case BusbarPlacement::Fits:
        return true;
    case BusbarPlacement::NoRail:
    case BusbarPlacement::PastRailEnd:
        emit hint(tr("The comb busbar goes on a DIN rail inside the enclosure."));
        break;
    case BusbarPlacement::Overlaps:
        emit hint(tr("Another comb busbar is already there."));
        break;
    case BusbarPlacement::TerminalFull:
        emit hint(tr("A terminal under the busbar already holds two wires. Remove the jumpers "
                     "first."));
        break;
    case BusbarPlacement::Invalid:
        break;
    }
    return false;
}

Busbar EditorScene::stretched(const Busbar &busbar, QPointF cursor) const
{
    const int boundary = qRound((cursor.x() - slotRect(busbar.row, 0, 0).left()) / kModuleWidth);
    const int end = busbar.module + busbar.modules;
    // The boundaries it may reach: the rail's ends, or a neighbour's on its row.
    int low = 0;
    int high = m_project.modulesPerRow();
    for (const Busbar &other : m_project.busbars()) {
        if (other.id == busbar.id || other.row != busbar.row)
            continue;
        if (other.module >= end)
            high = std::min(high, other.module);
        else if (other.module + other.modules <= busbar.module)
            low = std::max(low, other.module + other.modules);
    }
    Busbar result = busbar;
    if (m_busbarGrab == BusbarGrab::RightEnd) {
        result.modules
                = std::clamp(boundary, busbar.module + MinBusbarModules, high) - busbar.module;
    } else {
        result.module = std::clamp(boundary, low, end - MinBusbarModules);
        result.modules = end - result.module;
    }
    return result;
}

void EditorScene::previewBusbar(const Preset &preset, QPointF cursor)
{
    Busbar busbar{ {}, preset.busbar };
    if (!m_busbarPreview) {
        m_busbarPreview = new BusbarItem(m_project.catalog(), QStringLiteral("busbarPreview"));
        m_busbarPreview->setFlag(QGraphicsItem::ItemIsSelectable, false);
        m_busbarPreview->setOpacity(kPreviewOpacity);
        m_busbarPreview->setZValue(BusbarItem::LiftedZ);
        m_busbarPreview->setBusbar(busbar);
        addItem(m_busbarPreview);
    }
    const std::optional<RailSlot> slot = busbarSlot(cursor);
    m_busbarPreview->setVisible(slot.has_value());
    if (!slot)
        return;
    busbar.row = slot->row;
    busbar.module = slot->module;
    m_busbarPreview->setPos(slotRect(busbar.row, busbar.module, busbar.modules).topLeft());
    UserAction action{ .kind = UserAction::Kind::PlaceBusbar,
                       .preset = preset.id,
                       .row = busbar.row,
                       .module = busbar.module };
    m_busbarPreview->setRefused(m_project.busbarPlacement(busbar) != BusbarPlacement::Fits
                                || !refusal(action).isEmpty());
}

LoadPlacement EditorScene::loadTarget(PlacedLoad &load, QPointF cursor) const
{
    const LoadType *type = m_project.catalog().loadType(load.type);
    if (!type)
        return LoadPlacement::Invalid;
    if (const PlacedLoad *own = m_project.load(load.socket);
        own && m_project.loadOutline(*own).contains(cursor))
        return LoadPlacement::Fits;
    PlacedLoad plugged = load; // keeps its position, which is unused while plugged in
    const QPointF topLeft = cursor - QPointF(type->size.width(), type->size.height()) / 2;
    load.position = QPointF(std::round(topLeft.x() / kLoadGrid) * kLoadGrid,
                            std::round(topLeft.y() / kLoadGrid) * kLoadGrid);
    load.socket.clear();
    load.place = 0;
    for (const PlacedLoad &socket : m_project.loads()) {
        const LoadType *socketType = m_project.catalog().loadType(socket.type);
        if (socket.id == load.id || !socketType || socketType->places.isEmpty()
            || !m_project.loadOutline(socket).contains(cursor))
            continue;
        if (!type->plugsIn)
            return LoadPlacement::Overlaps;
        plugged.socket = socket.id;
        int nearest = 0;
        qreal nearestDistance = std::numeric_limits<qreal>::max();
        for (int place = 1; place <= socketType->places.size(); ++place) {
            plugged.place = place;
            const qreal distance
                    = QLineF(m_project.plugPlaceRect(socket, place).center(), cursor).length();
            if (distance < nearestDistance
                && m_project.loadPlacement(plugged) == LoadPlacement::Fits) {
                nearest = place;
                nearestDistance = distance;
            }
        }
        if (nearest == 0) {
            m_fullSocketPlaces = static_cast<int>(socketType->places.size());
            return LoadPlacement::PlaceTaken;
        }
        plugged.place = nearest;
        load = plugged;
        return LoadPlacement::Fits;
    }
    QRectF supply = m_supply->sceneBoundingRect() | m_supplyText->sceneBoundingRect();
    for (const TextItem *letter : std::as_const(m_supplyLetters))
        supply |= letter->sceneBoundingRect();
    if (m_project.loadOutline(load).intersects(supply))
        return LoadPlacement::Overlaps;
    return m_project.loadPlacement(load);
}

bool EditorScene::placeLoadAt(PlacedLoad &load, QPointF cursor)
{
    return loadFits(loadTarget(load, cursor));
}

bool EditorScene::loadFits(LoadPlacement placement)
{
    switch (placement) {
    case LoadPlacement::Fits:
        return true;
    case LoadPlacement::OnEnclosure:
        emit hint(tr("Loads go outside the enclosure."));
        break;
    case LoadPlacement::Overlaps:
        emit hint(tr("No room here: something is in the way."));
        break;
    case LoadPlacement::PlaceTaken:
        emit hint(m_fullSocketPlaces == 1 ? tr("This socket already has an appliance.")
                                          : tr("This socket already has two appliances."));
        break;
    case LoadPlacement::Invalid:
        break;
    }
    return false;
}

std::optional<LoadPlacement> EditorScene::dropTarget(PlacedLoad &load, QPointF cursor,
                                                     bool silently)
{
    LoadPlacement placement = loadTarget(load, cursor);
    UserAction action{ .kind = UserAction::Kind::PlaceLoad,
                       .loadType = load.type,
                       .socket = load.socket,
                       .place = load.place,
                       .position = load.position };
    const QString why = refusal(action);
    if (!why.isEmpty()) {
        if (!silently)
            emit hint(why);
        return std::nullopt;
    }
    if (load.socket.isEmpty() && action.position != load.position) {
        load.position = action.position;
        placement = m_project.loadPlacement(load);
    }
    return placement;
}

void EditorScene::previewLoad(const LoadType &type, QPointF cursor)
{
    PlacedLoad load = loadFromType(type, QPointF());
    const std::optional<LoadPlacement> placement = dropTarget(load, cursor, true);
    if (!m_loadPreview) {
        m_loadPreview = new LoadItem(m_project.catalog(), QStringLiteral("loadPreview"));
        m_loadPreview->setFlag(QGraphicsItem::ItemIsSelectable, false);
        m_loadPreview->setOpacity(kPreviewOpacity);
        m_loadPreview->setZValue(LoadItem::LiftedZ);
        // A socket shows the places it keeps free for appliances.
        const PlacedLoad atOrigin = loadFromType(type, QPointF());
        QList<QRectF> places;
        for (int place = 1; place <= type.places.size(); ++place)
            places << m_project.plugPlaceRect(atOrigin, place);
        m_loadPreview->setLoad(atOrigin, QString(), places, {});
        addItem(m_loadPreview);
    }
    m_loadPreview->setPos(m_project.loadPosition(load));
    m_loadPreview->setRefused(placement != LoadPlacement::Fits);
}

void EditorScene::dragEnterEvent(QGraphicsSceneDragDropEvent *event)
{
    removePreview();
    dragMoveEvent(event);
}

// Every preset or load drag is accepted, even where it can't go, so that the drop arrives and can
// say why.
void EditorScene::dragMoveEvent(QGraphicsSceneDragDropEvent *event)
{
    const Preset *preset = draggedPreset(m_project.catalog(), event->mimeData());
    const LoadType *loadType = draggedLoad(m_project.catalog(), event->mimeData());
    if (!preset && !loadType) {
        event->ignore();
        return;
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    if (m_back)
        return;
    if (loadType) {
        previewLoad(*loadType, event->scenePos());
        return;
    }
    if (!preset->busbar.isEmpty()) {
        previewBusbar(*preset, event->scenePos());
        return;
    }
    const PlacedDevice device = deviceFromPreset(*preset, 0, 0);
    if (!m_preview) {
        m_preview = new DeviceItem(m_project.catalog(), QStringLiteral("preview"));
        m_preview->setFlag(QGraphicsItem::ItemIsSelectable, false);
        m_preview->setOpacity(kPreviewOpacity);
        m_preview->setZValue(DeviceItem::LiftedZ);
        m_preview->setDevice(device, QString());
        addItem(m_preview);
    }
    const std::optional<RailSlot> slot = slotAt(event->scenePos(), m_project.moduleWidth(device));
    m_preview->setVisible(slot.has_value());
    if (!slot)
        return;
    snapItem(m_preview, device, *slot);
    UserAction action{ .kind = UserAction::Kind::PlaceDevice,
                       .preset = preset->id,
                       .row = slot->row,
                       .module = slot->module };
    if (!refusal(action).isEmpty())
        m_preview->setRefused(true);
}

void EditorScene::dragLeaveEvent(QGraphicsSceneDragDropEvent *)
{
    removePreview();
}

void EditorScene::dropEvent(QGraphicsSceneDragDropEvent *event)
{
    removePreview();
    if (m_back) {
        emit hint(frontOnlyHint());
        event->ignore();
        return;
    }
    if (const LoadType *loadType = draggedLoad(m_project.catalog(), event->mimeData())) {
        PlacedLoad load = loadFromType(*loadType, QPointF());
        const std::optional<LoadPlacement> placement = dropTarget(load, event->scenePos(), false);
        if (!placement || !loadFits(*placement)) {
            event->ignore();
            return;
        }
        event->setDropAction(Qt::CopyAction);
        event->accept();
        auto *command = new AddLoadCommand(m_project, load);
        m_undoStack.push(command);
        clearSelection();
        m_loads.value(command->loadId())->setSelected(true);
        return;
    }
    const Preset *preset = draggedPreset(m_project.catalog(), event->mimeData());
    if (!preset) {
        event->ignore();
        return;
    }
    if (!preset->busbar.isEmpty()) {
        Busbar busbar{ {}, preset->busbar };
        // The gate is asked before the placement is judged, as for a load.
        const std::optional<RailSlot> slot = busbarSlot(event->scenePos());
        if (slot
            && !allows({ .kind = UserAction::Kind::PlaceBusbar,
                         .preset = preset->id,
                         .row = slot->row,
                         .module = slot->module })) {
            event->ignore();
            return;
        }
        if (!placeBusbar(busbar, slot)) {
            event->ignore();
            return;
        }
        event->setDropAction(Qt::CopyAction);
        event->accept();
        auto *command = new AddBusbarCommand(m_project, busbar);
        m_undoStack.push(command);
        clearSelection();
        m_busbars.value(command->busbarId())->setSelected(true);
        return;
    }
    PlacedDevice device = deviceFromPreset(*preset, 0, 0);
    if (!placeAt(device, event->scenePos())
        || !allows({ .kind = UserAction::Kind::PlaceDevice,
                     .preset = preset->id,
                     .row = device.row,
                     .module = device.module })) {
        event->ignore();
        return;
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    auto *command = new AddDeviceCommand(m_project, device);
    m_undoStack.push(command);
    clearSelection();
    m_devices.value(command->deviceId())->setSelected(true);
}

void EditorScene::removePreview()
{
    delete std::exchange(m_preview, nullptr);
    delete std::exchange(m_loadPreview, nullptr);
    delete std::exchange(m_busbarPreview, nullptr);
}

// Swaps the picture and bars of the existing enclosure item, so a selected enclosure stays
// selected.
void EditorScene::syncEnclosure()
{
    const EnclosureType &enclosure = m_project.enclosure();
    m_enclosure->setPath(picturePath(enclosure.picture));
    qDeleteAll(m_barCells);
    m_barCells.clear();
    addBar(QStringLiteral("nbar"), QStringLiteral("nbar-mount"), enclosure.nBarTerminals);
    addBar(QStringLiteral("pebar"), QStringLiteral("pebar-mount"), enclosure.peBarTerminals);
    qDeleteAll(m_rails);
    m_rails.clear();
    for (int row = 0; row < enclosure.rows; ++row) {
        auto *rail = new RailItem(picturePath(enclosure.picture),
                                  enclosureElement(QStringLiteral("rail-%1").arg(row + 1)));
        rail->setPrinted(m_look == SceneLook::Print);
        addItem(rail);
        m_rails << rail;
    }

    if (m_supplyType != m_project.supply().id)
        buildSupply();
    const qreal supplyHeight = m_supply->boundingRect().height();
    m_supply->setPos(slotRect(0, 0, 1).left(), m_enclosure->y() - kSupplyGap - supplyHeight);
    const QRectF supply = m_supply->sceneBoundingRect();
    m_supplyText->setPos(supply.right() + kSupplyTextGap,
                         supply.center().y() - m_supplyText->boundingRect().height() / 2);
    const QList<TerminalSpec> &terminals = m_project.supply().terminals;
    for (qsizetype i = 0; i < m_supplyLetters.size(); ++i) {
        m_supplyLetters[i]->setPos(supply.left() + terminals[i].position.x() + kSupplyLetterOffset,
                                   supply.bottom());
    }
    updateSceneRect();
    syncWires();
    placeCurrentLabels(); // the routes moved after the solve that placed the labels
}

// The picture's item stays, and with it whether the supply is selected and selectable. The mark is
// new, as it is as large as the picture. A file's supply may trip before its picture is here, so
// the mark is shown as the simulation has it.
void EditorScene::buildSupply()
{
    const SupplyType &supply = m_project.supply();
    m_supplyType = supply.id;
    delete m_supplyMark;
    m_supply->setPath(picturePath(supply.picture));
    m_supplyMark = new TripMarkItem(m_supply);
    m_supplyMark->setVisible(m_simulation->tripCause(SupplyBreakerId) != TripCause::None);
    qDeleteAll(m_supplyLetters);
    m_supplyLetters.clear();
    for (const TerminalSpec &terminal : supply.terminals) {
        auto *letter = new TextItem(DeviceItem::DesignationPixelSize);
        letter->setData(IdKey, QStringLiteral("supplyLetter"));
        letter->setText(terminal.name); // a conductor code, not translated
        if (m_look == SceneLook::Print)
            letter->setColor(Qt::black);
        letter->setZValue(kElementZ);
        addItem(letter);
        m_supplyLetters << letter;
    }
}

void EditorScene::addBar(const QString &barId, const QString &mountId, int terminals)
{
    const QList<BarType> &bars = m_project.catalog().bars;
    const auto bar = std::ranges::find(bars, barId, &BarType::id);
    Q_ASSERT(bar != bars.end());
    const QRectF mount = enclosureElement(mountId);
    for (int i = 0; i < terminals; ++i) {
        auto *cell = new PictureItem(picturePath(bar->picture), barId);
        cell->setZValue(kElementZ);
        cell->setPos(mount.left() + bar->pitch * i, mount.top());
        addItem(cell);
        m_barCells << cell;
    }
}

void EditorScene::syncDevices()
{
    QHash<QString, DeviceItem *> previous = std::exchange(m_devices, {});
    for (const PlacedDevice &device : m_project.devices()) {
        DeviceItem *item = previous.take(device.id);
        if (!item) {
            item = new DeviceItem(m_project.catalog(), device.id);
            item->setPrinted(m_look == SceneLook::Print);
            item->setBack(m_back);
            addItem(item);
        }
        item->setDevice(device, m_project.designation(device.id));
        item->setPos(slotRect(device.row, device.module, m_project.moduleWidth(device)).topLeft());
        m_devices.insert(device.id, item);
    }
    qDeleteAll(previous);
}

void EditorScene::syncBusbars()
{
    QHash<QString, BusbarItem *> previous = std::exchange(m_busbars, {});
    for (const Busbar &busbar : m_project.busbars()) {
        BusbarItem *item = previous.take(busbar.id);
        if (!item) {
            item = new BusbarItem(m_project.catalog(), busbar.id);
            item->setVisible(!m_back);
            addItem(item);
        }
        item->setBusbar(busbar);
        item->setPos(slotRect(busbar.row, busbar.module, busbar.modules).topLeft());
        m_busbars.insert(busbar.id, item);
    }
    qDeleteAll(previous);
}

void EditorScene::syncLoads()
{
    QHash<QString, LoadItem *> previous = std::exchange(m_loads, {});
    for (const PlacedLoad &load : m_project.loads()) {
        LoadItem *item = previous.take(load.id);
        if (!item) {
            item = new LoadItem(m_project.catalog(), load.id);
            item->setPrinted(m_look == SceneLook::Print);
            item->setBack(m_back);
            addItem(item);
        }
        const LoadType *type = m_project.catalog().loadType(load.type);
        Q_ASSERT(type); // the project only holds valid loads
        const QPointF pos = m_project.loadPosition(load);
        QList<QRectF> emptyPlaces;
        QList<QLineF> cords;
        for (int place = 1; place <= type->places.size(); ++place) {
            const bool taken = std::ranges::any_of(m_project.loads(), [&](const PlacedLoad &l) {
                return l.socket == load.id && l.place == place;
            });
            const QPointF point = type->places[place - 1];
            if (taken)
                cords << QLineF(point.x(), type->size.height(), point.x(), point.y());
            else
                emptyPlaces << m_project.plugPlaceRect(load, place).translated(-pos);
        }
        item->setLoad(load, loadCaption(m_project, load, *type), emptyPlaces, cords);
        item->setPos(pos);
        m_loads.insert(load.id, item);
    }
    qDeleteAll(previous);
    updateSceneRect();
}

void EditorScene::syncWires()
{
    const QList<Wire> &wires = m_project.wires();
    const QList<QRectF> obstacles = routeObstacles();
    // A hand-drawn wire has a place among the requests only if it started as an automatic one.
    QList<RouteRequest> requests;
    QList<qsizetype> requestOf;
    QList<FixedRoute> fixed;
    for (const Wire &wire : wires) {
        qsizetype request = -1;
        if (!wire.points || wire.startedAutomatic) {
            request = requests.size();
            requests << RouteRequest{ routeEnd(wire.from), routeEnd(wire.to) };
        }
        requestOf << request;
        if (wire.points) {
            const HandEnd from = handEnd(routeEnd(wire.from), obstacles);
            const HandEnd to = handEnd(routeEnd(wire.to), obstacles);
            fixed << FixedRoute{ handRoute(from, followedPoints(from, *wire.points, to), to),
                                 request };
        }
    }
    // Edits that move nothing, such as a cable's length, keep the routes: routing takes time, and
    // the same input gives the same routes.
    const bool routed = obstacles != m_routedObstacles || requests != m_routedRequests;
    if (routed) {
        m_baseRoutes = routeWires(obstacles, requests);
        m_routedObstacles = obstacles;
        m_routedRequests = requests;
    }
    if (routed || fixed != m_routedFixed) {
        m_routes = fixed.isEmpty() ? m_baseRoutes
                                   : makeWay(obstacles, requests, m_baseRoutes, fixed);
        m_routedFixed = fixed;
    }
    QHash<QString, WireItem *> previous = std::exchange(m_wires, {});
    qsizetype next = 0; // the next hand-drawn wire's place in fixed
    for (qsizetype i = 0; i < wires.size(); ++i) {
        WireItem *item = previous.take(wires[i].id);
        if (!item) {
            item = new WireItem(wires[i].id);
            item->currentLabel()->setPrinted(m_look == SceneLook::Print);
            addItem(item);
        }
        item->setWire(
                QPolygonF(wires[i].points ? fixed.at(next++).route : m_routes.at(requestOf[i])),
                wires[i].conductor, wires[i].section);
        m_wires.insert(wires[i].id, item);
    }
    qDeleteAll(previous);
    syncSides();
    m_handPoints->sync();
    updateSceneRect();
}

void EditorScene::syncSides()
{
    bool anyBehind = false;
    for (const Wire &wire : m_project.wires()) {
        WireItem *item = m_wires.value(wire.id);
        const bool behind = wire.back != m_back;
        QList<QLineF> ends;
        if (behind) {
            const QPolygonF route = item->route();
            ends << endOnBody(routeEnd(wire.from), route.at(1), bodyRect(terminalObject(wire.from)))
                 << endOnBody(routeEnd(wire.to), route.at(route.size() - 2),
                              bodyRect(terminalObject(wire.to)));
        }
        item->setBehind(behind, ends);
        anyBehind = anyBehind || behind;
    }
    // Without a wire to cover, the enclosure's own picture of the rail is enough.
    for (RailItem *rail : std::as_const(m_rails)) {
        rail->setZValue(m_back ? RailItem::BackZ : RailItem::FrontZ);
        rail->setVisible(m_back || anyBehind);
    }
}

QRectF EditorScene::bodyRect(const QString &id) const
{
    if (const PlacedDevice *device = m_project.device(id))
        return slotRect(device->row, device->module, m_project.moduleWidth(*device));
    if (const PlacedLoad *load = m_project.load(id))
        return { m_project.loadPosition(*load), m_project.catalog().loadType(load->type)->size };
    if (id == QStringLiteral("supply"))
        return m_supply->sceneBoundingRect();
    QRectF bar;
    for (const PictureItem *cell : std::as_const(m_barCells)) {
        if (cell->data(IdKey).toString() == id)
            bar |= cell->sceneBoundingRect();
    }
    return bar;
}

void EditorScene::syncLive()
{
    const auto label = [this](double amperes) {
        return m_look == SceneLook::Screen && m_currentsShown && showsCurrent(amperes)
                ? currentText(amperes)
                : QString();
    };
    // Tripped first, so that the handle drops when it goes off.
    for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it) {
        it.value()->setTripped(m_simulation->tripCause(it.key()) != TripCause::None);
        it.value()->setOn(m_simulation->isOn(it.key()));
        it.value()->setCurrentText(label(m_simulation->deviceCurrent(it.key())));
        syncRelayDisplay(it.key(), it.value());
    }
    for (auto it = m_loads.cbegin(); it != m_loads.cend(); ++it) {
        it.value()->setOn(m_simulation->isOn(it.key()));
        it.value()->setRunning(m_simulation->isEnergized(it.key()));
        it.value()->setFault(m_simulation->fault(it.key()) != Fault::None,
                             m_simulation->isDangerous(it.key()));
        it.value()->setBurned(m_simulation->isBurned(it.key()));
    }
    for (auto it = m_wires.cbegin(); it != m_wires.cend(); ++it) {
        const Wire *wire = m_look == SceneLook::Print ? m_project.wire(it.key()) : nullptr;
        it.value()->setCurrentText(wire ? sectionLabel(wire->section, wire->material)
                                        : label(m_simulation->wireCurrent(it.key())));
    }
    m_supplyMark->setVisible(m_simulation->tripCause(SupplyBreakerId) != TripCause::None);
    syncHeat();
    placeCurrentLabels();
}

void EditorScene::syncRelayDisplay(const QString &id, DeviceItem *item)
{
    const PlacedDevice *device = m_project.device(id);
    const DeviceType *type = device ? m_project.catalog().deviceType(device->type) : nullptr;
    if (!type || !type->voltageRelay)
        return;
    using Look = DeviceItem::DisplayLook;
    Look look = Look::Dark;
    if (m_look == SceneLook::Print) {
        item->setDisplay(QString(), look);
        return;
    }
    switch (m_simulation->relayState(id)) {
    case RelayState::NoPower:
        break;
    case RelayState::Waiting:
        look = Look::Waiting;
        break;
    case RelayState::Closed:
        look = Look::Passing;
        break;
    case RelayState::CutOff:
        look = m_simulation->relayWaits(id) ? Look::Waiting : Look::CutOff;
        break;
    }
    item->setDisplay(look == Look::Dark
                             ? QString()
                             : QString::number(std::lround(m_simulation->relayVoltage(id))),
                     look);
}

void EditorScene::syncHeat()
{
    for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it)
        it.value()->setHeatLevel(m_simulation->heatLevel(it.key()));
    for (auto it = m_wires.cbegin(); it != m_wires.cend(); ++it)
        it.value()->setHeat(m_simulation->wireHeat(it.key()));
}

void EditorScene::placeCurrentLabels()
{
    const QList<QRectF> obstacles = routeObstacles();
    QList<QRectF> covers = obstacles; // what hides a wire behind it
    for (const RailItem *rail : std::as_const(m_rails))
        covers << rail->boundingRect();
    QHash<const WireItem *, QList<QRectF>> cores;
    for (const WireItem *item : std::as_const(m_wires))
        cores.insert(item, item->cores());
    QList<QRectF> labels;
    for (const Wire &wire : m_project.wires()) {
        WireItem *item = m_wires.value(wire.id);
        if (!item || item->currentText().isEmpty())
            continue;
        QList<QRectF> otherWires;
        for (auto it = cores.cbegin(); it != cores.cend(); ++it) {
            if (it.key() != item)
                otherWires << it.value();
        }
        labels << item->placeCurrentLabel(labels, item->isBehind() ? covers : obstacles,
                                          otherWires);
    }
}

QList<QPointF> EditorScene::wirePoints(const QString &wireId) const
{
    const Wire *wire = m_project.wire(wireId);
    if (!wire)
        return {};
    if (!wire->points) {
        const QPolygonF route = m_wires.value(wireId)->route();
        return route.mid(1, route.size() - 2);
    }
    const auto [from, to] = handEnds(wire->from, wire->to);
    return followedPoints(from, *wire->points, to);
}

double EditorScene::laneX() const
{
    const QString first = m_project.supply().terminals.first().name;
    const double x
            = std::fmod(terminalPos(terminalId(QStringLiteral("supply"), first)).x(), LaneWidth);
    return x < 0 ? x + LaneWidth : x;
}

std::pair<HandEnd, HandEnd> EditorScene::handEnds(const QString &from, const QString &to) const
{
    const QList<QRectF> obstacles = routeObstacles();
    return { handEnd(routeEnd(from), obstacles), handEnd(routeEnd(to), obstacles) };
}

RouteEnd EditorScene::routeEnd(const QString &terminalId) const
{
    const QString object = terminalObject(terminalId);
    const QString name = terminalName(terminalId);
    const QList<BarType> &bars = m_project.catalog().bars;
    if (object == QStringLiteral("supply")) {
        const TerminalSpec *terminal = findTerminal(m_project.supply().terminals, name);
        Q_ASSERT(terminal); // the project only holds valid terminals
        return { m_supply->pos() + terminal->position, Exit::Down };
    }
    if (const auto bar = std::ranges::find(bars, object, &BarType::id); bar != bars.end()) {
        const QRectF mount = enclosureElement(object + QStringLiteral("-mount"));
        const QPointF hole(bar->pitch * (name.toInt() - 1) + bar->terminal.x(), bar->terminal.y());
        // The N bar sits above the PE bar, and each is wired from the side away from the other.
        return { mount.topLeft() + hole, object == QStringLiteral("nbar") ? Exit::Up : Exit::Down };
    }
    if (const PlacedLoad *load = m_project.load(object)) {
        const LoadType *type = m_project.catalog().loadType(load->type);
        const TerminalSpec *terminal = type ? findTerminal(type->terminals, name) : nullptr;
        Q_ASSERT(terminal); // the project only holds valid terminals
        return { m_project.loadPosition(*load) + terminal->position, Exit::Up };
    }
    const PlacedDevice *device = m_project.device(object);
    Q_ASSERT(device); // the project only holds valid terminals
    const DeviceType *type = m_project.catalog().deviceType(device->type);
    const DeviceVariant *variant = type ? type->variant(device->poles) : nullptr;
    Q_ASSERT(variant); // the project only holds valid devices
    const TerminalSpec *terminal = findTerminal(variant->terminals, name);
    Q_ASSERT(terminal); // the project only holds valid terminals
    return { slotRect(device->row, device->module, variant->modules).topLeft() + terminal->position,
             terminal->position.y() < kModuleHeight / 2 ? Exit::Up : Exit::Down };
}

QList<QRectF> EditorScene::routeObstacles() const
{
    QList<QRectF> obstacles;
    for (const PlacedDevice &device : m_project.devices()) {
        obstacles << slotRect(device.row, device.module, m_project.moduleWidth(device))
                             .adjusted(0, -DeviceItem::DesignationHeight, 0, 0);
    }
    QRectF supply = m_supply->sceneBoundingRect();
    for (const TextItem *letter : std::as_const(m_supplyLetters))
        supply |= letter->sceneBoundingRect();
    obstacles << supply;
    // One block, so that no wire runs between the bars.
    QRectF bars;
    for (const PictureItem *cell : std::as_const(m_barCells))
        bars |= cell->sceneBoundingRect();
    obstacles << bars;
    // A plugged appliance lies inside its socket's outline.
    for (const PlacedLoad &load : m_project.loads()) {
        if (load.socket.isEmpty())
            obstacles << m_project.loadOutline(load);
    }
    return obstacles;
}

void EditorScene::updateSceneRect()
{
    setSceneRect(panelRect().adjusted(-kSceneMargin, -kSceneMargin, kSceneMargin, kSceneMargin));
}
