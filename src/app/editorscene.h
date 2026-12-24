// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/handroute.h"
#include "core/wirerouter.h"

#include <QGraphicsScene>
#include <QHash>
#include <QList>

#include <cstdint>
#include <optional>
#include <utility>

class ActionGate;
class BusbarItem;
class DeviceItem;
class HandPoints;
class LoadItem;
class PictureItem;
class QAction;
class QActionGroup;
class QGraphicsEllipseItem;
class QGraphicsLineItem;
class QGraphicsPathItem;
class QMenu;
class QPainterPath;
class Project;
class QUndoStack;
class RailItem;
class Simulation;
class TextItem;
class TripMarkItem;
class WireItem;
enum class BusbarPlacement : std::uint8_t;
enum class LoadPlacement : std::uint8_t;
struct Busbar;
struct LoadType;
struct PlacedDevice;
struct PlacedLoad;
struct Preset;
struct UserAction;
struct Wire;

struct RailSlot
{
    int row = 0;
    int module = 0;
    friend bool operator==(const RailSlot &, const RailSlot &) = default;
};

// The translated catalog caption and the load's number, "Lamp 1"; "" for a plug-in appliance.
[[nodiscard]] QString loadCaption(const Project &project, const PlacedLoad &load,
                                  const LoadType &type);

// The print look (ADR 0037): every item drawn for paper, the enclosure with its light inside,
// the supply caption and letters black, and each wire's label its sectionLabel() whatever
// currentsShown(); devices carry no current text. Nothing in the scene is edited or selected.
enum class SceneLook : std::uint8_t { Screen, Print };

// The panel: the supply block, the enclosure with its N and PE bars, one item per placed device,
// one per comb busbar, one per load and one per wire, kept in sync with the project. Scene units
// are enclosure picture units; the enclosure sits at (0, 0). One item is selected at a time: a
// device, a busbar, a load, a wire or the enclosure.
// Presets and loads dropped from the palette are placed, devices, busbars and loads are moved with
// the mouse, busbars are stretched by their ends, and wires are drawn with the Wire tool or by
// hand, through the undo stack.
class EditorScene : public QGraphicsScene
{
    Q_OBJECT
public:
    static constexpr int IdKey = 0;
    static constexpr qreal PressReach = 4; // a press this close to a terminal or a point is on it

    EditorScene(Project &project, QUndoStack &undoStack, QObject *parent = nullptr,
                SceneLook look = SceneLook::Screen);
    ~EditorScene() override;
    // scene rect the device body would occupy
    [[nodiscard]] QRectF slotRect(int row, int module, int modules) const;
    // device centred on scenePos; nullopt outside the enclosure interior
    [[nodiscard]] std::optional<RailSlot> slotAt(QPointF scenePos, int modules) const;
    // supply, its text, the enclosure, the loads' outlines and the wires
    [[nodiscard]] QRectF panelRect() const;
    // scene position of a terminal of the project, for a device at its slot in the model
    [[nodiscard]] QPointF terminalPos(const QString &terminalId) const;
    // A hand-drawn wire's points where the terminals are now, an automatic wire's turns.
    [[nodiscard]] QList<QPointF> wirePoints(const QString &wireId) const;
    // The x of a lane, for snappedPoint() and withPoint().
    [[nodiscard]] double laneX() const;
    // The two ends of a wire between these terminals, for the shape rules.
    [[nodiscard]] std::pair<HandEnd, HandEnd> handEnds(const QString &from,
                                                       const QString &to) const;
    // A device's handle, both positions, or a load's on/off button; empty if none.
    [[nodiscard]] QRectF switchSceneRect(const QString &id) const;
    // A device with its designation band, a busbar's rail and teeth, a load's picture with its
    // caption band, or a wire's route; empty if none.
    [[nodiscard]] QRectF itemSceneRect(const QString &id) const;
    // "" if none
    [[nodiscard]] QString selectedDeviceId() const;
    // "" if none
    [[nodiscard]] QString selectedBusbarId() const;
    // "" if none
    [[nodiscard]] QString selectedWireId() const;
    // "" if none
    [[nodiscard]] QString selectedLoadId() const;
    [[nodiscard]] bool isEnclosureSelected() const;
    [[nodiscard]] bool isSupplySelected() const;
    // Off also deselects the supply. On, a right-click on a three-phase one shows a menu that
    // breaks or restores the PEN. While it is broken, that menu shows when off too.
    void setSupplySelectable(bool selectable);
    // Selects the device, busbar, wire, load or (while selectable) the supply with this id, alone;
    // any other id leaves the selection as it is.
    void select(const QString &id);
    // The side of the panel that is shown, from the start the front. Turning it moves nothing and
    // drops a selection that isn't a wire. The back is for wires drawn by hand only: there the Wire
    // tool hands over to drawing by hand, with a wire it started.
    void setBack(bool back);
    [[nodiscard]] bool isBack() const;
    // nearest terminal within 4 units, "" if none
    [[nodiscard]] QString terminalAt(QPointF scenePos) const;
    // The wire seen at this place, "" if none. A wire behind the elements isn't seen where one
    // covers it, and no wire is seen under a busbar.
    [[nodiscard]] QString wireAt(QPointF scenePos) const;
    // The Wire tool. Off cancels a wire in progress and hides the overlays; on turns drawing by
    // hand off.
    void setWireMode(bool on);
    [[nodiscard]] bool isWireMode() const;
    // Drawing by hand: the clicks between the two terminals become the wire's points, and every
    // wire shows its points, to be moved, removed and added. Off cancels a wire in progress too; on
    // turns the Wire tool off.
    void setHandMode(bool on);
    [[nodiscard]] bool isHandMode() const;
    void setWireSection(double section);
    [[nodiscard]] double wireSection() const;
    // terminal id of the wire in progress, "" if none
    [[nodiscard]] QString wireStart() const;
    // Esc with a tool on: puts a point being dragged back, or cancels the wire in progress, or with
    // neither turns the tool off.
    void escapeWireTool();
    // Actions of the menu shown by a right-click on a device, a busbar, a load or a wire.
    void setDeviceContextActions(const QList<QAction *> &actions);
    // the "Supply" text, the load captions and the current labels
    void retranslate();
    [[nodiscard]] Simulation &simulation(); // created and owned by the scene
    // the current labels on devices and wires; shown by default
    void setCurrentsShown(bool shown);
    [[nodiscard]] bool currentsShown() const;
    // Asked before every change the user tries here; nullptr lets everything through.
    void setActionGate(ActionGate *gate);

signals:
    void hint(const QString &text);
    void wireModeChanged(bool on); // also when Esc turns the tool off
    void handModeChanged(bool on); // the same
    void backChanged(bool back);   // the panel was turned

protected:
    bool event(QEvent *event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void dragEnterEvent(QGraphicsSceneDragDropEvent *event) override;
    void dragMoveEvent(QGraphicsSceneDragDropEvent *event) override;
    void dragLeaveEvent(QGraphicsSceneDragDropEvent *event) override;
    void dropEvent(QGraphicsSceneDragDropEvent *event) override;

private:
    friend class HandPoints;

    // bounds of an element of the current enclosure picture
    [[nodiscard]] QRectF enclosureElement(const QString &id) const;
    [[nodiscard]] QPointF railCentre(int row) const;
    void syncEnclosure();
    // The supply's picture, letters and trip mark, for the project's supply type.
    void buildSupply();
    void syncDevices();
    void syncBusbars();
    // Captions are translated here, so retranslate() re-syncs too.
    void syncLoads();
    // Re-routes every automatic wire when a wire's end or an obstacle has changed, with a device
    // being moved still at its slot in the model; hand-drawn wires follow their points, and the
    // automatic ones lying on them move. Their labels are placed by syncLive(), after the solve
    // that follows every change.
    void syncWires();
    // Shows the simulation's switch settings and results: each device's handle up or down, each
    // load's button and glow, and the current labels where current flows.
    void syncLive();
    // A voltage relay's display: the voltage it measures, coloured by its state.
    void syncRelayDisplay(const QString &id, DeviceItem *item);
    // Shows the heat: each device's glow and each wire's halo. Lays out no labels, as it runs
    // after every step of simulated time.
    void syncHeat();
    // Each shown wire label, in wire order, on or beside its route, never over a label before it,
    // and where the route allows neither centred on nor beside it over another wire, and clear of
    // what wires go around.
    void placeCurrentLabels();
    // The terminal's position and the side its wires leave from.
    [[nodiscard]] RouteEnd routeEnd(const QString &terminalId) const;
    // What wires go around: device bodies with their designations, the supply with its letters,
    // the two bars as one block, and the outlines of loads that aren't plugged in.
    [[nodiscard]] QList<QRectF> routeObstacles() const;
    void addBar(const QString &barId, const QString &mountId, int terminals);
    // The picture of a device, a load, a bar or the supply, in scene coordinates; empty for
    // anything else.
    [[nodiscard]] QRectF bodyRect(const QString &id) const;
    // Puts each wire in front of the elements or behind them, by its side and the one shown, and
    // shows the rails where they cover something.
    void syncSides();
    // The wire of the other side seen at this place, "" if none.
    [[nodiscard]] QString behindWireAt(QPointF scenePos) const;
    void updateSceneRect();
    // Puts the device on the slot for a body centred on centre; false, with a hint, if it can't
    // go there.
    bool placeAt(PlacedDevice &device, QPointF centre);
    // Shows the item on the slot, tinted if the device doesn't fit there.
    void snapItem(DeviceItem *item, PlacedDevice device, RailSlot slot);
    // Where a dropped busbar starts: the module under the cursor, kept to the rail with room for
    // its two modules; nullopt outside the enclosure interior.
    [[nodiscard]] std::optional<RailSlot> busbarSlot(QPointF cursor) const;
    // Puts the busbar on the slot; false, with a hint, if there is none or it doesn't fit there.
    bool placeBusbar(Busbar &busbar, std::optional<RailSlot> slot);
    // True if it fits; false, with a hint saying why not, otherwise.
    bool busbarFits(BusbarPlacement placement);
    // The busbar with the grabbed end at the module boundary nearest the cursor, kept to two
    // modules or more, to the rail and short of its neighbours on the row.
    [[nodiscard]] Busbar stretched(const Busbar &busbar, QPointF cursor) const;
    // Shows the busbar where a drop at cursor would put it, tinted if it can't go there.
    void previewBusbar(const Preset &preset, QPointF cursor);
    // Shows the busbar being moved or stretched where a release at cursor would put it, tinted if
    // it can't go there.
    void moveBusbarItem(const Busbar &busbar, QPointF cursor);
    // Where the load goes for a drop with the cursor at cursor: an appliance over a socket into its
    // free place nearest the cursor (socket and place), any other load with its picture centred on
    // the cursor and snapped to the grid (position). A plugged appliance over its own socket stays
    // in its place. Returns why it can't go there, or Fits.
    [[nodiscard]] LoadPlacement loadTarget(PlacedLoad &load, QPointF cursor) const;
    // The same; false, with a hint, if the load can't go there.
    bool placeLoadAt(PlacedLoad &load, QPointF cursor);
    // True if it fits; false, with a hint saying why not, otherwise.
    bool loadFits(LoadPlacement placement);
    // loadTarget() for a drop, then the gate, asked with a hint or silently, which may move a load
    // that isn't plugged in; the moved load is checked again. nullopt if the gate refuses.
    std::optional<LoadPlacement> dropTarget(PlacedLoad &load, QPointF cursor, bool silently);
    // Shows the load where a drop at cursor would put it, tinted if it can't go there.
    void previewLoad(const LoadType &type, QPointF cursor);
    // A left press on a device, a busbar or a load may become a move, or on a busbar's end a
    // stretch; on a device's handle, if it doesn't, the release switches the device.
    void pressItem(QGraphicsSceneMouseEvent *event);
    // Selects a wire or, on an element, says that the back is for wires only.
    void pressOnBack(QGraphicsSceneMouseEvent *event);
    // The menu of a wire without its points.
    void openWireMenu(const QGraphicsSceneMouseEvent *event);
    [[nodiscard]] static QString frontOnlyHint();
    // A left press on a wire of the other side selects it; true if there is one.
    bool pressBehind(QGraphicsSceneMouseEvent *event);
    // A left press on the supply picture resets the stairwell breaker if it is tripped; true if it
    // did, and the press is taken.
    bool pressSupply(QPointF scenePos);
    // Shows the load being moved where a release with its picture centred on centre would put it,
    // tinted if it can't go there; a socket carries its appliances.
    void moveLoadItem(const PlacedLoad &load, QPointF centre);
    // The menu of a right-click, with nothing in it yet.
    QMenu *emptyContextMenu(QWidget *widget);
    // Ends a move with the device body, the load picture or the busbar's slot centred on centre.
    void finishMove(QPointF centre);
    // Ends a move without changing the model: the item goes back to where the model has it, and
    // the mouse grab of a move whose release never arrived is dropped. A switch press is forgotten.
    void cancelMove();
    void removePreview();
    // What draws wires. The functions below serve both tools.
    enum class Tool : std::uint8_t { None, Wire, Hand };
    void setTool(Tool tool);
    // What a tool that is on says while no wire is in progress.
    [[nodiscard]] QString startHint() const;
    // What it says while one is.
    [[nodiscard]] QString progressHint() const;
    // The tool takes every left press, and a right press that takes back a point or cancels a wire
    // in progress; false for a press it leaves to the editor.
    bool pressWireTool(QGraphicsSceneMouseEvent *event);
    // Starts, cancels or finishes the wire in progress.
    void clickTerminal(const QString &terminalId);
    // A click away from terminals.
    void clickPlace(QPointF scenePos);
    // The wire that already joins the start to this terminal, which drawing by hand gives a new
    // way; nullptr if none does, or with the Wire tool.
    [[nodiscard]] const Wire *wireDrawnOver(const QString &end) const;
    // The wire in progress, ended at this terminal: the one drawn over, or a new one.
    [[nodiscard]] Wire wireTo(const QString &end) const;
    void finishWire(const QString &end);
    void cancelWire();
    // Where a click at scenePos puts a point of the wire in progress.
    [[nodiscard]] QPointF handPoint(QPointF scenePos) const;
    // The wire drawn by hand so far, on to the terminal under the cursor if it can end there, else
    // to the point a click would add.
    [[nodiscard]] QPainterPath handPath(const QString &terminalUnderCursor) const;
    // An undo may remove the terminal a wire in progress starts at.
    void syncWireTool();
    // The highlight on the terminal under the cursor, the preview from the start to the cursor.
    void updateWireOverlays();
    [[nodiscard]] bool isTerminalFull(const QString &terminalId) const;
    // Whether a full terminal keeps the tool from starting a wire here, or from ending the one in
    // progress here.
    [[nodiscard]] bool refusesWire(const QString &terminalId) const;
    [[nodiscard]] QString fullTerminalHint(const QString &terminalId) const;
    // The gate's answer; "" without a gate.
    [[nodiscard]] QString refusal(UserAction &action) const;
    // Whether the gate lets the action through; a refusal shows as a hint.
    bool allows(UserAction action);

    Project &m_project;
    QUndoStack &m_undoStack;
    PictureItem *m_enclosure;
    PictureItem *m_supply;
    QString m_supplyType; // the catalog id buildSupply() last built, "" before the first
    TripMarkItem *m_supplyMark = nullptr;
    TextItem *m_supplyText;
    QList<TextItem *> m_supplyLetters; // in the order of the supply's terminals
    QList<PictureItem *> m_barCells;
    QList<RailItem *> m_rails;
    QHash<QString, DeviceItem *> m_devices;
    QHash<QString, BusbarItem *> m_busbars;
    QHash<QString, LoadItem *> m_loads;
    QHash<QString, WireItem *> m_wires;
    // What the wires were last routed from, and their routes, in request order: first as the
    // router gave them, then with the way made for the hand-drawn ones.
    QList<QRectF> m_routedObstacles;
    QList<RouteRequest> m_routedRequests;
    QList<QList<QPointF>> m_baseRoutes;
    QList<FixedRoute> m_routedFixed;
    QList<QList<QPointF>> m_routes;
    Simulation *m_simulation = nullptr;
    SceneLook m_look = SceneLook::Screen;
    bool m_currentsShown = true;
    bool m_back = false;
    ActionGate *m_gate = nullptr;
    DeviceItem *m_preview = nullptr;       // while a preset is dragged over the scene
    LoadItem *m_loadPreview = nullptr;     // while a load is dragged over the scene
    BusbarItem *m_busbarPreview = nullptr; // while a busbar preset is dragged over the scene
    QString m_movingId; // the device, busbar or load under a left press, "" if none
    QString m_switchId; // m_movingId when the press is on its handle, else ""
    QString m_testId;   // m_movingId when the press is on its test button, else ""
    // What of the busbar under the press is dragged: the body moves it, an end stretches it.
    enum class BusbarGrab : std::uint8_t { Body, LeftEnd, RightEnd };
    BusbarGrab m_busbarGrab = BusbarGrab::Body;
    // press point minus the device body centre, the load picture centre or the busbar's slot centre
    QPointF m_grabOffset;
    QList<QAction *> m_contextActions;
    QAction *m_shortCircuitAction;
    QAction *m_leakageAction;
    QAction *m_earthFaultAction;
    QAction *m_removeFaultAction;
    QAction *m_replaceAction;
    QAction *m_penAction; // breaks the PEN, or restores it while broken
    QString m_menuLoadId; // the load whose menu is open, the fault actions' target
    QMenu *m_contextMenu = nullptr;
    QPoint m_pressScreenPos;
    bool m_moving = false; // the press has moved beyond the start drag distance
    QGraphicsEllipseItem *m_terminalHighlight;
    QGraphicsLineItem *m_wirePreview;
    QGraphicsLineItem *m_wirePreviewCore; // the black on an L2 wire's, whose own line is the edge
    QGraphicsPathItem *m_handPreview;     // the same two for a wire drawn by hand
    QGraphicsPathItem *m_handPreviewCore;
    HandPoints *m_handPoints;
    Tool m_tool = Tool::None;
    double m_wireSection = 2.5; // mm², the toolbar default
    QString m_wireStart;
    QList<QPointF> m_clicks; // the points of the wire in progress clicked so far, by hand only
    mutable int m_fullSocketPlaces
            = 2;          // places of the socket loadTarget() found full, for its hint
    QPointF m_wireCursor; // the last cursor position the wire tool saw
    // The cursor has been on the canvas since the tool turned on or the cursor last left.
    bool m_wireCursorOnCanvas = false;
};
