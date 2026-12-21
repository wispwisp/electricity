// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editcommands.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/panelprint.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/handroute.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "housepanel.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDate>
#include <QDir>
#include <QFileDialog>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QImage>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

#include <algorithm>
#include <memory>
#include <optional>

using namespace Qt::StringLiterals;

namespace {

bool orthogonal(const QPolygonF &route)
{
    for (qsizetype i = 1; i < route.size(); ++i) {
        if (route[i].x() != route[i - 1].x() && route[i].y() != route[i - 1].y())
            return false;
    }
    return route.size() >= 2;
}

// Whether a line of a runs along a line of b, parallel and nearer than distance.
bool runsAlong(const QPolygonF &a, const QPolygonF &b, double distance)
{
    for (qsizetype i = 1; i < a.size(); ++i) {
        const QRectF s = QRectF(a[i - 1], a[i]).normalized();
        for (qsizetype j = 1; j < b.size(); ++j) {
            const QRectF t = QRectF(b[j - 1], b[j]).normalized();
            if (s.height() == 0 && t.height() == 0 && std::abs(s.top() - t.top()) < distance
                && std::min(s.right(), t.right()) > std::max(s.left(), t.left()))
                return true;
            if (s.width() == 0 && t.width() == 0 && std::abs(s.left() - t.left()) < distance
                && std::min(s.bottom(), t.bottom()) > std::max(s.top(), t.top()))
                return true;
        }
    }
    return false;
}

// A wire's key in routesByEnds().
QString endsKey(const Wire &wire)
{
    return wire.from < wire.to ? wire.from + u'|' + wire.to : wire.to + u'|' + wire.from;
}

// The routes that differ between two layouts, other than the one under `except`.
int differing(const QMap<QString, QPolygonF> &a, const QMap<QString, QPolygonF> &b,
              const QString &except = {})
{
    int count = 0;
    for (auto it = a.cbegin(); it != a.cend(); ++it) {
        if (it.key() != except && b.value(it.key()) != it.value())
            ++count;
    }
    return count;
}

// 36 C10 breakers in enclosure-36, a lamp each: wires breaker to lamp L, between neighbouring
// breakers and between neighbouring lamps' N. Built with the signals held back, then shown at once.
void addFullPanel(Project &project)
{
    QVERIFY(project.setEnclosure(u"enclosure-36"_s));
    {
        const QSignalBlocker blocker(project);
        QStringList breakers;
        for (int row = 0; row < 3; ++row) {
            for (int module = 0; module < 12; ++module) {
                breakers << project.addDevice(
                        deviceFromPreset(preset(u"breaker-1p-c10"_s), row, module));
                QVERIFY(!breakers.last().isEmpty());
            }
        }
        const auto addWire = [&project](const QString &from, const QString &to, double section) {
            Wire wire{ {}, from, to, section, project.conductorFor(from, to) };
            wire.length = project.newWireLength(from, to);
            QVERIFY2(!project.addWire(wire).isEmpty(), qPrintable(from + u' ' + to));
        };
        const LoadType *lamp = project.catalog().loadType(u"ceiling-lamp"_s);
        QStringList lamps;
        for (int i = 0; i < breakers.size(); ++i) {
            const int lampRow = i / 12;
            const QPointF position(45.0 * (i % 12) - 45, 800 + 70.0 * lampRow);
            lamps << project.addLoad(loadFromType(*lamp, position));
            QVERIFY(!lamps.last().isEmpty());
            addWire(terminalId(breakers[i], u"2"_s), terminalId(lamps[i], u"L"_s), 1.5);
            if (i == 0)
                continue;
            addWire(terminalId(breakers[i - 1], u"1"_s), terminalId(breakers[i], u"1"_s), 6);
            addWire(terminalId(lamps[i - 1], u"N"_s), terminalId(lamps[i], u"N"_s), 1.5);
        }
    }
    emit project.changed();
}

// Refuses every change of a wire.
class LockedWires : public ActionGate
{
public:
    QString refusal(UserAction &action) override
    {
        return action.kind == UserAction::Kind::EditWire ? u"Locked"_s : QString();
    }
};

}

class TestHandWires : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void freezingAWireMovesNothingTutorial() { freezingAWireMovesNothing(false); }
    void freezingAWireMovesNothingHouse() { freezingAWireMovesNothing(true); }
    void movingAWireMovesFewOthersTutorial() { movingAWireMovesFewOthers(false); }
    void movingAWireMovesFewOthersHouse() { movingAWireMovesFewOthers(true); }
    void newHandDrawnWireMovesOnlyWhatIsInItsWay();
    void movedDeviceKeepsThePoints();
    void reopenedPanelLooksTheSame();
    void enclosureChangeCarriesPoints();
    void handChangeSpeed();
    void drawsAWireByHand();
    void clicksAboveALoadLeadStraightIn();
    void previewShowsTheCorner();
    void previewOfABlackWire();
    void rightClickTakesBackAPoint();
    void escDropsTheWireThenLeaves();
    void fullTerminalKeepsTheWireGoing();
    void startTerminalAgainKeepsThePoints();
    void startTerminalAgainRepeatsTheHint();
    void doubleClickAddsOnePoint();
    void toolsExcludeEachOther();
    void undoOfTheStartDropsTheWire();
    void disabledInTheTutorial();
    void switchesDontReact();
    void toolbarFitsInEveryLanguage();
    void showsAPointAtEveryTurn();
    void pointingLightsTheWireUp();
    void dragsAPointOfAnAutomaticWire();
    void dragsPointsByOneLaneTutorial() { dragsPointsByOneLane(false); }
    void dragsPointsByOneLaneHouse() { dragsPointsByOneLane(true); }
    void aDragSnapsLevelWithTheOtherTurns();
    void aDragBackToItsPlaceChangesNothing();
    void escDuringADragPutsThePointBack();
    void undoDuringADragDropsIt();
    void lostReleaseDropsTheDrag();
    void leavingDuringADragDropsIt();
    void otherButtonsLeaveADragRunning();
    void dragStartedByADoubleClick();
    void doubleClickOnTheLastTerminalEndsTheWire();
    void removesAPointFromTheMenu();
    void neededPointsCantBeRemoved();
    void addsAPointFromTheMenu();
    void otherThingsKeepTheirMenu();
    void selectedWireGetsThePress();
    void selectedWiresDotCoversItsNeighbour();
    void nearerOfPointAndTerminalGetsThePress();
    void clickSelects();
    void drawingIgnoresDots();
    void openingAProjectShowsItsDots();
    void newWiresUnderADeletedSelection();
    void lockedWiresDontMove();
    void drawsAndCorrectsWiresByHand();
    void drawingOverAnAutomaticWire();
    void drawingOverMovesOnlyWhatIsInTheWayTutorial() { drawingOverMovesOnlyWhatIsInTheWay(false); }
    void drawingOverMovesOnlyWhatIsInTheWayHouse() { drawingOverMovesOnlyWhatIsInTheWay(true); }
    void drawingOverFromTheOtherEnd();
    void drawingOverAHandDrawnWire();
    void drawingOverAtFullTerminals();
    void drawingOverUnderACombBusbar();
    void fullStartRefusesAnotherWire();
    void lockedWiresArentDrawnOver();
    void terminalsAreRedOnlyWhereAClickIsRefused();

private:
    void freezingAWireMovesNothing(bool house);
    void movingAWireMovesFewOthers(bool house);
    void dragsPointsByOneLane(bool house);
    void drawingOverMovesOnlyWhatIsInTheWay(bool house);
    void addPanel(bool house);
    [[nodiscard]] WireItem *wireItem(const QString &id) const;
    [[nodiscard]] QString wireBetween(const QString &a, const QString &b) const;
    [[nodiscard]] QMap<QString, QPolygonF> routesByEnds() const;
    [[nodiscard]] QStringList wireIds() const;
    void setPoints(const QString &id, const QList<QPointF> &points, bool startedAutomatic);
    void makeAutomatic(const QString &id);
    // The wire's points with its longest inner line moved by 9; empty if it has none.
    [[nodiscard]] QList<QPointF> withLineMoved(const QString &id) const;
    // Points that run round the left of every wire, from the wire's first end to its second.
    [[nodiscard]] QList<QPointF> roundTheLeft(const QString &from, const QString &to) const;

    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }
    // The tutorial panel without the wire From–To, with the regime on.
    void startDrawing();
    void clickToolButton(const char *action);
    void clickMenuAction(const char *menuName, const char *actionName);
    void clickTerminal(const QString &id);
    void clickPlace(QPointF scenePos, Qt::MouseButton button = Qt::LeftButton);
    void hover(QPointF scenePos);
    // Sends Esc where the user's key press goes: to the focus widget.
    void pressEscape();
    // A place left of the enclosure near this y, on the lane that is column lanes further out.
    [[nodiscard]] QPointF leftOfPanel(int column, double y) const;
    // Where the cursor at scenePos puts the next point of a wire from From through the clicks.
    [[nodiscard]] QPointF snapped(QPointF scenePos, const QList<QPointF> &clicks = {}) const;
    // What a wire From–To through the clicks keeps.
    [[nodiscard]] QList<QPointF> joined(const QList<QPointF> &clicks) const;
    // The points of the wire From–To; empty if it is automatic or not there.
    [[nodiscard]] QList<QPointF> drawnPoints() const;
    // The vertices of the preview of the wire being drawn; empty while it isn't shown.
    [[nodiscard]] QPolygonF preview() const;
    [[nodiscard]] QString message() const { return window->statusBar()->currentMessage(); }

    // The tutorial panel with the regime on.
    void showPoints();
    [[nodiscard]] QList<PointItem *> dots() const;
    // Where the wire's dots are, in the order of their indices.
    [[nodiscard]] QList<QPointF> dotsOf(const QString &id) const;
    // Every wire has a dot at each of its points and none else.
    void checkDots() const;
    [[nodiscard]] QStringList litWires() const;
    // Where the scene sees the cursor when it is sent to scenePos.
    [[nodiscard]] QPointF seen(QPointF scenePos) const;
    // The wire's points after its dot at index is taken by its centre and dragged by that much.
    [[nodiscard]] QList<QPointF> dragged(const QString &id, qsizetype index, QPointF by) const;
    // The line to draw for these points of the wire.
    [[nodiscard]] QPolygonF routeThrough(const QString &id, const QList<QPointF> &points) const;
    // What a hand-drawn wire keeps; empty if it is automatic.
    [[nodiscard]] QList<QPointF> storedPoints(const QString &id) const;
    // The parts of a drag with the left button.
    void press(QPointF scenePos);
    void dragTo(QPointF scenePos, Qt::MouseButtons buttons = Qt::LeftButton);
    void release(QPointF scenePos);
    // A press there, the cursor moved by so many pixels, one after the other, and the release.
    void dragByPixels(QPointF scenePos, QPoint by);
    // The menu a right-click there opens, nullptr if none.
    [[nodiscard]] QMenu *menuAt(QPointF scenePos);
    void pressUndo();
    void pressDelete();
    // Clicks a File menu action and types the path into the dialog it opens.
    void chooseFile(const char *action, const QString &path);
    void zoomIn(QPointF scenePos);
    // What a wire between these terminals keeps if it is drawn with a click at each of these
    // places; nullopt if a click would be on a terminal.
    [[nodiscard]] std::optional<QList<QPointF>>
    clicked(const QString &from, const QList<QPointF> &places, const QString &to) const;
    // The colour of the ring on the terminal with the cursor there; none without a ring.
    [[nodiscard]] QColor ringOn(const QString &terminal);

    const QString From = u"d3:2"_s;
    const QString To = u"l1:L"_s;
    const QString StartHint = u"Click a terminal to start a wire, or drag a point."_s;
    const QString DrawHint
            = u"Click to add points, then a terminal. Right-click takes back the last point."_s;

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
};

WireItem *TestHandWires::wireItem(const QString &id) const
{
    return dynamic_cast<WireItem *>(sceneItem(scene, id));
}

QString TestHandWires::wireBetween(const QString &a, const QString &b) const
{
    for (const Wire &w : window->project().wires()) {
        if ((w.from == a && w.to == b) || (w.from == b && w.to == a))
            return w.id;
    }
    return {};
}

QMap<QString, QPolygonF> TestHandWires::routesByEnds() const
{
    QMap<QString, QPolygonF> routes;
    for (const Wire &wire : window->project().wires()) {
        QPolygonF route = wireItem(wire.id)->route();
        if (wire.to < wire.from)
            std::reverse(route.begin(), route.end());
        routes.insert(endsKey(wire), route);
    }
    return routes;
}

QStringList TestHandWires::wireIds() const
{
    QStringList ids;
    for (const Wire &wire : window->project().wires())
        ids << wire.id;
    return ids;
}

void TestHandWires::setPoints(const QString &id, const QList<QPointF> &points,
                              bool startedAutomatic)
{
    Wire wire = *window->project().wire(id);
    wire.points = points;
    wire.startedAutomatic = startedAutomatic;
    QVERIFY(window->project().updateWire(wire));
}

void TestHandWires::makeAutomatic(const QString &id)
{
    Wire wire = *window->project().wire(id);
    wire.points.reset();
    wire.startedAutomatic = false;
    QVERIFY(window->project().updateWire(wire));
}

QList<QPointF> TestHandWires::withLineMoved(const QString &id) const
{
    const QPolygonF route = wireItem(id)->route();
    qsizetype longest = 0;
    double length = 0;
    for (qsizetype i = 2; i + 1 < route.size(); ++i) {
        if (QLineF(route[i - 1], route[i]).length() > length) {
            length = QLineF(route[i - 1], route[i]).length();
            longest = i;
        }
    }
    if (longest == 0)
        return {};
    const Wire &wire = *window->project().wire(id);
    const auto [from, to] = scene->handEnds(wire.from, wire.to);
    const QList<QPointF> points = scene->wirePoints(id);
    const bool horizontal = route[longest - 1].y() == route[longest].y();
    return movedPoint(from, points, to, longest - 2,
                      points[longest - 2] + (horizontal ? QPointF(0, 9) : QPointF(9, 0)));
}

QList<QPointF> TestHandWires::roundTheLeft(const QString &from, const QString &to) const
{
    double left = scene->terminalPos(from).x();
    for (const QPolygonF &route : routesByEnds())
        left = std::min(left, route.boundingRect().left());
    const double laneX = scene->laneX();
    const double x = laneX + LaneWidth * std::floor((left - 45 - laneX) / LaneWidth);
    const auto [start, end] = scene->handEnds(from, to);
    return { { start.point.x(), start.outside },
             { x, start.outside },
             { x, end.outside },
             { end.point.x(), end.outside } };
}

void TestHandWires::addPanel(bool house)
{
    Project &project = window->project();
    if (house) {
        addHousePanel(project);
    } else {
        addRelayTutorialPanel(project);
        addTutorialLoads(project);
    }
    canvas->fitToPanel();
}

void TestHandWires::startDrawing()
{
    addPanel(false);
    QVERIFY(window->project().removeWire(wireBetween(From, To)));
    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
}

void TestHandWires::clickToolButton(const char *action)
{
    QWidget *button = named<QToolBar>("editToolBar")->widgetForAction(named<QAction>(action));
    QVERIFY2(button, action);
    QTest::mouseClick(button, Qt::LeftButton);
}

void TestHandWires::clickMenuAction(const char *menuName, const char *actionName)
{
    auto *menu = named<QMenu>(menuName);
    auto *action = named<QAction>(actionName);
    QVERIFY2(menu && action, actionName);
    // A menu ignores a click where the pointer was when it opened.
    QMenuBar *bar = window->menuBar();
    QTest::mouseMove(bar, bar->actionGeometry(menu->menuAction()).center());
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, action);
}

void TestHandWires::clickTerminal(const QString &id)
{
    clickPlace(scene->terminalPos(id));
}

void TestHandWires::clickPlace(QPointF scenePos, Qt::MouseButton button)
{
    const QPoint pos = viewportPoint(canvas, scenePos);
    QVERIFY(canvas->viewport()->rect().contains(pos));
    QTest::mouseClick(canvas->viewport(), button, {}, pos);
}

// A move to where the pointer already is would not arrive, so the pointer steps aside first.
void TestHandWires::hover(QPointF scenePos)
{
    const QPoint pos = viewportPoint(canvas, scenePos);
    QVERIFY(canvas->viewport()->rect().contains(pos));
    QTest::mouseMove(canvas->viewport(), pos + QPoint(1, 0));
    QTest::mouseMove(canvas->viewport(), pos);
}

void TestHandWires::pressEscape()
{
    QWidget *focus = QApplication::focusWidget();
    QVERIFY(focus);
    QTest::keyClick(focus, Qt::Key_Escape);
}

QPointF TestHandWires::leftOfPanel(int column, double y) const
{
    const double left = roundTheLeft(From, To).at(1).x() + 36;
    return { left - column * LaneWidth + 1, y + 1 };
}

QPointF TestHandWires::snapped(QPointF scenePos, const QList<QPointF> &clicks) const
{
    return snappedPoint(canvas->mapToScene(viewportPoint(canvas, scenePos)),
                        QList<QPointF>{ scene->terminalPos(From) } + clicks, scene->laneX());
}

QList<QPointF> TestHandWires::joined(const QList<QPointF> &clicks) const
{
    const auto [from, to] = scene->handEnds(From, To);
    return joinedPoints(from, clicks, to);
}

QList<QPointF> TestHandWires::drawnPoints() const
{
    const Wire *wire = window->project().wire(wireBetween(From, To));
    return wire && wire->points ? *wire->points : QList<QPointF>();
}

QPolygonF TestHandWires::preview() const
{
    const auto *item = qgraphicsitem_cast<QGraphicsPathItem *>(sceneItem(scene, u"handPreview"_s));
    QPolygonF vertices;
    if (!item || !item->isVisible())
        return vertices;
    const QPainterPath path = item->path();
    for (int i = 0; i < path.elementCount(); ++i)
        vertices << QPointF(path.elementAt(i));
    return vertices;
}

void TestHandWires::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestHandWires::init()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = window->findChild<CanvasView *>(QStringLiteral("canvasView"));
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
}

void TestHandWires::cleanup()
{
    window.reset();
    Settings::saveEngineeringDetails(false);
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestHandWires::freezingAWireMovesNothing(bool house)
{
    addPanel(house);
    const QMap<QString, QPolygonF> before = routesByEnds();
    QCOMPARE(before.size(), house ? 46 : 29);
    for (const QString &id : wireIds()) {
        setPoints(id, scene->wirePoints(id), true);
        QVERIFY2(routesByEnds() == before, qPrintable(id));
        makeAutomatic(id);
        QVERIFY2(routesByEnds() == before, qPrintable(id));
    }
}

void TestHandWires::movingAWireMovesFewOthers(bool house)
{
    addPanel(house);
    const QMap<QString, QPolygonF> before = routesByEnds();
    int moved = 0, others = 0, most = 0;
    for (const QString &id : wireIds()) {
        const QList<QPointF> points = withLineMoved(id);
        if (points.isEmpty())
            continue;
        setPoints(id, points, true);
        const Wire &wire = *window->project().wire(id);
        const auto [from, to] = scene->handEnds(wire.from, wire.to);
        const QList<QPointF> route = handRoute(from, points, to);
        QCOMPARE(wireItem(id)->route(), QPolygonF(route));
        const int count = differing(routesByEnds(), before, endsKey(wire));
        QVERIFY2(count <= 4, qPrintable(u"%1 moved %2 others"_s.arg(id).arg(count)));
        ++moved;
        others += count;
        most = std::max(most, count);
        makeAutomatic(id);
    }
    QVERIFY(moved > 20);
    qInfo("%d wires moved, %.2f others on average, at most %d", moved,
          static_cast<double>(others) / moved, most);
    QVERIFY(static_cast<double>(others) / moved < 1.5);
}

void TestHandWires::newHandDrawnWireMovesOnlyWhatIsInItsWay()
{
    addPanel(false);
    Project &project = window->project();
    const QString from = u"d3:2"_s, to = u"l1:L"_s;
    Wire wire = *project.wire(wireBetween(from, to));
    QVERIFY(project.removeWire(wire.id));
    const QMap<QString, QPolygonF> before = routesByEnds();
    wire.id.clear();
    wire.points = roundTheLeft(wire.from, wire.to);
    QVERIFY(!project.addWire(wire).isEmpty());
    const QString id = wireBetween(from, to);
    const QPolygonF added = wireItem(id)->route();
    QVERIFY(orthogonal(added));
    QCOMPARE(added.first(), scene->terminalPos(wire.from));
    QCOMPARE(added.last(), scene->terminalPos(wire.to));
    for (const QPolygonF &route : before)
        QVERIFY(added.boundingRect().left() < route.boundingRect().left());
    const QMap<QString, QPolygonF> after = routesByEnds();
    int moved = 0;
    for (auto it = before.cbegin(); it != before.cend(); ++it) {
        if (after.value(it.key()) == it.value())
            continue;
        ++moved;
        QVERIFY2(runsAlong(it.value(), added, 3.6), qPrintable(it.key()));
    }
    qInfo("%d routes moved for the new wire", moved);
    canvas->fitToPanel();
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"model-tutorial"_s));
}

void TestHandWires::movedDeviceKeepsThePoints()
{
    addPanel(false);
    Project &project = window->project();
    QVERIFY(project.setEnclosure(u"enclosure-24"_s));
    const QString id = wireBetween(u"d3:2"_s, u"l1:L"_s);
    QVERIFY(!id.isEmpty());
    const QList<QPointF> stored = scene->wirePoints(id);
    setPoints(id, stored, false);
    const QMap<QString, QPolygonF> before = routesByEnds();
    QUndoStack &stack = window->undoStack();
    const Wire wire = *project.wire(id);
    const PlacedDevice d3 = *project.device(u"d3"_s);
    const QString onDevice = wire.from == u"d3:2"_s ? wire.from : wire.to;
    for (const auto &[row, module] : { std::pair(0, 10), std::pair(1, 3) }) {
        const QPointF terminal = scene->terminalPos(onDevice);
        PlacedDevice moved = d3;
        moved.row = row;
        moved.module = module;
        stack.push(new UpdateDeviceCommand(project, moved));
        QVERIFY(scene->terminalPos(onDevice) != terminal);
        const QPolygonF route = wireItem(id)->route();
        QVERIFY(orthogonal(route));
        QCOMPARE(route.first(), scene->terminalPos(wire.from));
        QCOMPARE(route.last(), scene->terminalPos(wire.to));
        for (const QPointF &point : stored) {
            if (point.x() != stored.first().x())
                QVERIFY2(route.contains(point),
                         qPrintable(u"row %1: %2"_s.arg(row).arg(point.x())));
        }
    }
    stack.undo();
    stack.undo();
    QVERIFY(routesByEnds() == before);
}

void TestHandWires::reopenedPanelLooksTheSame()
{
    addPanel(true);
    Project &project = window->project();
    QStringList withLine;
    for (const QString &id : wireIds()) {
        if (!withLineMoved(id).isEmpty())
            withLine << id;
    }
    QVERIFY(withLine.size() > 2);
    setPoints(withLine[0], withLineMoved(withLine[0]), true);
    Wire anew = *project.wire(withLine[2]);
    const QList<QPointF> points = withLineMoved(anew.id);
    QVERIFY(project.removeWire(anew.id));
    anew.id.clear();
    anew.points = points;
    QVERIFY(!project.addWire(anew).isEmpty());
    const QMap<QString, QPolygonF> before = routesByEnds();
    canvas->fitToPanel();
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"model-house"_s));

    Project reopened(project.catalog());
    QCOMPARE(readProject(writeProject(project, {}), reopened).status, OpenResult::Status::Opened);
    project.replace(reopened);
    QVERIFY(routesByEnds() == before);
}

void TestHandWires::enclosureChangeCarriesPoints()
{
    addPanel(false);
    Project &project = window->project();
    const QString id = wireBetween(u"pebar:2"_s, u"l1:PE"_s);
    QVERIFY(!id.isEmpty());
    setPoints(id, scene->wirePoints(id), false);
    const QMap<QString, QPolygonF> before = routesByEnds();
    const Wire wire = *project.wire(id);
    window->undoStack().push(new SetEnclosureCommand(project, u"enclosure-24"_s));
    const QPolygonF route = wireItem(id)->route();
    QVERIFY(orthogonal(route));
    QCOMPARE(route.first(), scene->terminalPos(wire.from));
    QCOMPARE(route.last(), scene->terminalPos(wire.to));
    QRectF bars;
    for (const QGraphicsItem *item : scene->items()) {
        if (item->data(0).toString() == u"nbar"_s || item->data(0).toString() == u"pebar"_s)
            bars |= item->sceneBoundingRect();
    }
    QVERIFY(!bars.isEmpty());
    QVERIFY(!crossesInside(route, bars));
    window->undoStack().undo();
    QVERIFY(routesByEnds() == before);
}

void TestHandWires::handChangeSpeed()
{
    Project &project = window->project();
    addFullPanel(project);
    QString id;
    QList<QPointF> there, back;
    for (const QString &candidate : wireIds()) {
        there = withLineMoved(candidate);
        if (!there.isEmpty()) {
            id = candidate;
            break;
        }
    }
    QVERIFY(!id.isEmpty());
    back = scene->wirePoints(id);
    setPoints(id, back, true);
    bool toggle = false;
    QBENCHMARK
    {
        setPoints(id, toggle ? back : there, true);
        toggle = !toggle;
    }
}

// The same wire as the Wire tool's, but through the points that were clicked.
void TestHandWires::drawsAWireByHand()
{
    addPanel(false);
    Project &project = window->project();
    QUndoStack &stack = window->undoStack();
    QVERIFY(project.removeWire(wireBetween(From, To)));
    auto *button = qobject_cast<QToolButton *>(
            named<QToolBar>("editToolBar")->widgetForAction(named<QAction>("handAction")));
    QVERIFY(button);
    QCOMPARE(button->text(), u"Draw by hand"_s);
    QCOMPARE(button->toolTip(), u"Draw a wire point by point, or move the points of any wire."_s);
    QCOMPARE(button->toolButtonStyle(), Qt::ToolButtonTextBesideIcon);

    clickToolButton("wireAction");
    clickTerminal(From);
    clickTerminal(To);
    QVERIFY(!wireBetween(From, To).isEmpty());
    Wire expected = *project.wire(wireBetween(From, To));
    QVERIFY(!expected.points);
    stack.undo();
    const QList<Wire> others = project.wires();

    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
    QVERIFY(button->isChecked());
    QCOMPARE(message(), StartHint);
    const QPointF start = scene->terminalPos(From);
    const QPointF end = scene->terminalPos(To);
    const QPointF first = leftOfPanel(0, start.y() + 18);
    const QPointF second = leftOfPanel(0, end.y() - 18);
    clickTerminal(From);
    QCOMPARE(scene->wireStart(), From);
    QCOMPARE(message(), DrawHint);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);
    const QPointF secondPoint = snapped(second, { firstPoint });
    clickPlace(second);
    QCOMPARE(project.wires(), others);
    clickTerminal(To);

    QCOMPARE(project.wires().size(), others.size() + 1);
    const Wire drawn = project.wires().last();
    expected.id = drawn.id;
    expected.points = joined({ firstPoint, secondPoint });
    const QList<QPointF> points = drawnPoints();
    // Out to the left, down and back in, with a corner under one terminal and over the other.
    QCOMPARE(points,
             (QList<QPointF>{ { start.x(), firstPoint.y() },
                              firstPoint,
                              secondPoint,
                              { end.x(), secondPoint.y() } }));
    QVERIFY(!drawn.startedAutomatic);
    QVERIFY(drawn == expected);
    QCOMPARE(scene->selectedWireId(), drawn.id);
    QCOMPARE(scene->selectedItems().size(), 1);
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QVERIFY(scene->isHandMode());
    QCOMPARE(message(), StartHint);

    stack.undo();
    QCOMPARE(project.wires(), others);
    stack.redo();
    QCOMPARE(project.wires(), others + QList<Wire>{ drawn });
    QCOMPARE(wireItem(drawn.id)->route(),
             QPolygonF(QList<QPointF>{ start } + points + QList<QPointF>{ end }));

    // Without a click between the terminals it is drawn by hand too.
    stack.undo();
    clickTerminal(From);
    clickTerminal(To);
    const Wire direct = *project.wire(wireBetween(From, To));
    QCOMPARE(drawnPoints(), joined({}));
    QVERIFY(!direct.startedAutomatic);
}

// The lamp's terminal stands half a unit off the lane the clicks above it are on.
void TestHandWires::clicksAboveALoadLeadStraightIn()
{
    startDrawing();
    const QPointF start = scene->terminalPos(From);
    const QPointF end = scene->terminalPos(To);
    clickTerminal(From);
    clickPlace(start + QPointF(0, 18));
    clickPlace({ end.x(), start.y() + 18 });
    clickPlace(end - QPointF(0, 18));
    const QList<QPointF> expected{ { 149, 148.5 }, { 9, 148.5 }, { 9, 256.5 } };
    hover(end);
    const QPolygonF shown = preview();
    clickTerminal(To);
    QCOMPARE(drawnPoints(), expected);
    const QPolygonF route = wireItem(wireBetween(From, To))->route();
    QCOMPARE(route, QPolygonF({ start, expected[0], expected[1], end }));
    QCOMPARE(shown, route);
    for (qsizetype i = 1; i < route.size(); ++i)
        QVERIFY(QLineF(route[i - 1], route[i]).length() >= LaneWidth);
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"straight-into-the-lamp"_s));
}

void TestHandWires::previewShowsTheCorner()
{
    startDrawing();
    QVERIFY(preview().isEmpty());
    const QPointF start = scene->terminalPos(From);
    const QPointF end = scene->terminalPos(To);
    clickTerminal(From);
    const QPointF first = leftOfPanel(0, start.y() + 18);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);

    const QPointF offLevel = leftOfPanel(4, end.y() - 18);
    const QPointF cursor = snapped(offLevel, { firstPoint });
    QVERIFY(cursor.x() != firstPoint.x() && cursor.y() != firstPoint.y());
    hover(offLevel);
    const QPolygonF before = preview();
    QVERIFY(orthogonal(before));
    const QPointF corner(cursor.x(), firstPoint.y());
    QCOMPARE(before,
             (QPolygonF{ { start, { start.x(), firstPoint.y() }, firstPoint, corner, cursor } }));
    const auto *item = qgraphicsitem_cast<QGraphicsPathItem *>(sceneItem(scene, u"handPreview"_s));
    QCOMPARE(item->zValue(), 3.0);
    QCOMPARE(item->pen().style(), Qt::DashLine);
    QCOMPARE(item->pen().color(), Theme::conductorColor(Conductor::L));
    QCOMPARE(item->brush().style(), Qt::NoBrush);
    QVERIFY(!sceneItem(scene, u"handPreviewCore"_s)->isVisible());
    QVERIFY(!sceneItem(scene, u"wirePreview"_s)->isVisible());
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"drawing"_s));

    clickPlace(offLevel);
    const QPointF beside = leftOfPanel(4, end.y() - 45);
    hover(beside);
    QCOMPARE(preview().first(5), before);

    // Over a terminal that can take the wire, the preview is the wire as it would be.
    hover(end);
    const QPolygonF finished = preview();
    QVERIFY(orthogonal(finished));
    QCOMPARE(finished.first(), start);
    QCOMPARE(finished.last(), end);
    clickTerminal(To);
    const QString id = wireBetween(From, To);
    QCOMPARE(wireItem(id)->route(), finished);
    QVERIFY(drawnPoints().contains(corner));
}

// A black wire's preview has the light edge of the Wire tool's.
void TestHandWires::previewOfABlackWire()
{
    QVERIFY(window->project().setSupply(QString::fromLatin1(Project::ThreePhaseSupplyId)));
    canvas->fitToPanel();
    const QPointF aside = scene->terminalPos(u"supply:L2"_s) + QPointF(60, 60);
    clickToolButton("wireAction");
    clickTerminal(u"supply:L2"_s);
    const auto *line = qgraphicsitem_cast<QGraphicsLineItem *>(sceneItem(scene, u"wirePreview"_s));
    const auto *lineCore
            = qgraphicsitem_cast<QGraphicsLineItem *>(sceneItem(scene, u"wirePreviewCore"_s));
    QVERIFY(line->isVisible() && lineCore->isVisible());

    clickToolButton("handAction");
    clickTerminal(u"supply:L2"_s);
    hover(aside);
    const auto *path = qgraphicsitem_cast<QGraphicsPathItem *>(sceneItem(scene, u"handPreview"_s));
    const auto *core
            = qgraphicsitem_cast<QGraphicsPathItem *>(sceneItem(scene, u"handPreviewCore"_s));
    QVERIFY(path && core);
    QVERIFY(path->isVisible() && core->isVisible());
    QVERIFY(!line->isVisible() && !lineCore->isVisible());
    QCOMPARE(path->pen(), line->pen());
    QCOMPARE(core->pen(), lineCore->pen());
    QCOMPARE(core->path(), path->path());
    QVERIFY(path->path().elementCount() > 2);
    pressEscape();
    QVERIFY(!path->isVisible() && !core->isVisible());
}

void TestHandWires::rightClickTakesBackAPoint()
{
    startDrawing();
    const QPointF start = scene->terminalPos(From);
    const QPointF first = leftOfPanel(0, start.y() + 18);
    const QPointF second = leftOfPanel(4, scene->terminalPos(To).y() - 18);
    clickTerminal(From);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);
    clickPlace(second);
    QVERIFY(joined({ firstPoint }) != joined({ firstPoint, snapped(second, { firstPoint }) }));
    clickPlace(second, Qt::RightButton);
    QCOMPARE(scene->wireStart(), From);
    clickTerminal(To);
    QCOMPARE(drawnPoints(), joined({ firstPoint }));
    window->undoStack().undo();

    // With no points left the wire goes, without the editor's menu.
    clickTerminal(From);
    clickPlace(first);
    clickPlace(second, Qt::RightButton);
    QCOMPARE(scene->wireStart(), From);
    clickPlace(second, Qt::RightButton);
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QVERIFY(scene->isHandMode());
    QCOMPARE(message(), StartHint);
    const auto *menu = named<QMenu>("deviceContextMenu");
    QVERIFY(!menu || !menu->isVisible());
    QVERIFY(wireBetween(From, To).isEmpty());
}

void TestHandWires::escDropsTheWireThenLeaves()
{
    startDrawing();
    const QList<Wire> wires = window->project().wires();
    const double y = scene->terminalPos(From).y();
    clickTerminal(From);
    clickPlace(leftOfPanel(0, y + 18));
    clickPlace(leftOfPanel(4, y + 90));
    pressEscape();
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QVERIFY(scene->isHandMode());
    QCOMPARE(message(), StartHint);
    QCOMPARE(window->project().wires(), wires);
    // Its points went with it.
    clickTerminal(From);
    clickTerminal(To);
    QCOMPARE(drawnPoints(), joined({}));

    pressEscape();
    QVERIFY(!scene->isHandMode());
    QVERIFY(!named<QAction>("handAction")->isChecked());
    QCOMPARE(message(), u"Ready"_s);
    QVERIFY(!sceneItem(scene, u"terminalHighlight"_s)->isVisible());
}

void TestHandWires::fullTerminalKeepsTheWireGoing()
{
    startDrawing();
    const QPointF first = leftOfPanel(0, scene->terminalPos(From).y() + 18);
    const QPointF second = leftOfPanel(4, scene->terminalPos(To).y() - 18);
    clickTerminal(From);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);
    const QPointF secondPoint = snapped(second, { firstPoint });
    clickPlace(second);

    const QPointF full = scene->terminalPos(u"d4:1"_s);
    hover(full);
    QVERIFY(orthogonal(preview()));
    QCOMPARE(preview().last(), snapped(full, { firstPoint, secondPoint }));
    const qsizetype count = window->project().wires().size();
    clickPlace(full);
    QCOMPARE(message(), u"This terminal already has two wires."_s);
    QCOMPARE(scene->wireStart(), From);
    QCOMPARE(window->project().wires().size(), count);
    clickTerminal(To);
    QCOMPARE(drawnPoints(), joined({ firstPoint, secondPoint }));
}

void TestHandWires::startTerminalAgainKeepsThePoints()
{
    startDrawing();
    clickTerminal(From);
    clickTerminal(From);
    QVERIFY(scene->wireStart().isEmpty());
    QCOMPARE(message(), StartHint);

    const QPointF first = leftOfPanel(0, scene->terminalPos(From).y() + 18);
    clickTerminal(From);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);
    clickTerminal(From);
    QCOMPARE(scene->wireStart(), From);
    clickTerminal(To);
    QCOMPARE(drawnPoints(), joined({ firstPoint }));
}

void TestHandWires::startTerminalAgainRepeatsTheHint()
{
    startDrawing();
    clickTerminal(From);
    clickPlace(leftOfPanel(0, scene->terminalPos(From).y() + 18));
    window->statusBar()->clearMessage(); // as after a while
    clickTerminal(From);
    QCOMPARE(scene->wireStart(), From);
    QCOMPARE(message(), DrawHint);
}

// A double click and a second click on the same place each leave one point to take back.
void TestHandWires::doubleClickAddsOnePoint()
{
    startDrawing();
    QWidget *viewport = canvas->viewport();
    const QPointF place = leftOfPanel(0, scene->terminalPos(From).y() + 18);
    const QPoint pos = viewportPoint(canvas, place);
    const QPoint beside = pos + QPoint(0, 5); // as far as a second click still counts as double
    QVERIFY(snapped(canvas->mapToScene(beside), { snapped(place) }) != snapped(place));
    clickTerminal(From);
    QTest::mousePress(viewport, Qt::LeftButton, {}, pos);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, pos);
    QTest::mouseDClick(viewport, Qt::LeftButton, {}, beside);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, beside);
    clickPlace(place, Qt::RightButton);
    QCOMPARE(scene->wireStart(), From);
    clickPlace(place, Qt::RightButton);
    QVERIFY(scene->wireStart().isEmpty());

    clickTerminal(From);
    clickPlace(place);
    clickPlace(place);
    clickPlace(place, Qt::RightButton);
    QCOMPARE(scene->wireStart(), From);
    clickPlace(place, Qt::RightButton);
    QVERIFY(scene->wireStart().isEmpty());
}

void TestHandWires::toolsExcludeEachOther()
{
    startDrawing();
    const auto *wireAction = named<QAction>("wireAction");
    const auto *handAction = named<QAction>("handAction");
    clickTerminal(From);
    clickPlace(leftOfPanel(0, scene->terminalPos(From).y() + 18));
    QVERIFY(!preview().isEmpty());

    clickToolButton("wireAction");
    QVERIFY(scene->isWireMode() && wireAction->isChecked());
    QVERIFY(!scene->isHandMode() && !handAction->isChecked());
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QCOMPARE(message(), u"Click a terminal to start a wire."_s);

    auto *combo = named<QComboBox>("wireSectionCombo");
    chooseComboItem(combo, combo->itemText(combo->findData(4.0)));
    clickTerminal(From);
    QCOMPARE(scene->wireStart(), From);
    clickToolButton("handAction");
    QVERIFY(scene->isHandMode() && handAction->isChecked());
    QVERIFY(!scene->isWireMode() && !wireAction->isChecked());
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(!sceneItem(scene, u"wirePreview"_s)->isVisible());
    QCOMPARE(message(), StartHint);

    clickTerminal(From);
    clickTerminal(To);
    QCOMPARE(window->project().wire(wireBetween(From, To))->section, 4.0);
    chooseComboItem(combo, combo->itemText(combo->findData(6.0)));
    window->undoStack().undo();
    clickTerminal(From);
    clickTerminal(To);
    QCOMPARE(window->project().wire(wireBetween(From, To))->section, 6.0);

    // Esc still leaves after the switch, and the button turns the regime off too.
    pressEscape();
    QVERIFY(!scene->isHandMode() && !scene->isWireMode());
    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
    clickToolButton("handAction");
    QVERIFY(!scene->isHandMode());
    QCOMPARE(message(), u"Ready"_s);
}

void TestHandWires::undoOfTheStartDropsTheWire()
{
    startDrawing();
    dropPreset(canvas, named<PaletteWidget>("paletteTree"), u"breaker-1p-c16"_s,
               viewportPoint(canvas, scene->slotRect(0, 10, 1).center()));
    const PlacedDevice dropped = window->project().devices().last();
    QCOMPARE(dropped.module, 10);
    clickTerminal(dropped.id + u":2"_s);
    clickPlace(leftOfPanel(0, scene->terminalPos(From).y() + 18));
    QCOMPARE(scene->wireStart(), dropped.id + u":2"_s);
    QVERIFY(!preview().isEmpty());

    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(!window->project().device(dropped.id));
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QVERIFY(scene->isHandMode());
    QCOMPARE(message(), StartHint);
}

void TestHandWires::disabledInTheTutorial()
{
    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
    const auto *handAction = named<QAction>("handAction");
    clickMenuAction("helpMenu", "tutorialAction");
    QVERIFY(window->isTutorialRunning());
    QVERIFY(!scene->isHandMode());
    QVERIFY(!handAction->isChecked());
    QVERIFY(!handAction->isEnabled());
    clickToolButton("handAction");
    QVERIFY(!scene->isHandMode());

    bool answered = false;
    QTimer::singleShot(100, window.get(), [&answered] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box)
            return;
        answered = box->objectName() == u"skipTutorialBox"_s;
        QTest::mouseClick(box->button(QMessageBox::Yes), Qt::LeftButton);
    });
    QTest::mouseClick(named<QPushButton>("tutorialSkipButton"), Qt::LeftButton);
    QVERIFY(answered);
    QVERIFY(!window->isTutorialRunning());
    QVERIFY(handAction->isEnabled());
    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
}

// Under the regime a left press is never the editor's: no switching, selecting or moving.
void TestHandWires::switchesDontReact()
{
    addPanel(false);
    Simulation &simulation = window->simulation();
    const bool on = simulation.isOn(u"d3"_s);
    clickPlace(scene->switchSceneRect(u"d3"_s).center());
    QCOMPARE(simulation.isOn(u"d3"_s), !on);
    QCOMPARE(scene->selectedDeviceId(), u"d3"_s);

    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
    const bool other = simulation.isOn(u"d4"_s);
    window->statusBar()->clearMessage();
    QVERIFY(message() != StartHint);
    clickPlace(scene->switchSceneRect(u"d4"_s).center());
    QCOMPARE(message(), StartHint);
    QCOMPARE(simulation.isOn(u"d4"_s), other);
    QCOMPARE(scene->selectedDeviceId(), u"d3"_s);
    QCOMPARE(scene->selectedItems().size(), 1);

    mouseDrag(canvas->viewport(), viewportPoint(canvas, scene->slotRect(0, 8, 1).center()),
              viewportPoint(canvas, scene->slotRect(0, 10, 1).center()));
    QCOMPARE(window->project().device(u"d5"_s)->module, 8);
    QCOMPARE(window->undoStack().count(), 0);
}

// With everything on that takes room: engineering details and the currents of three phases.
void TestHandWires::toolbarFitsInEveryLanguage()
{
    addPanel(true);
    for (const QString &id : housePanelOn())
        window->simulation().setOn(id, true);
    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    QCOMPARE(window->width(), 1280);
    for (const char *language : { "ru", "kk", "en" }) {
        clickMenuAction("languageMenu", qPrintable(u"languageAction_"_s + QLatin1String(language)));
        QCoreApplication::sendPostedEvents(); // the toolbars' new layout
        for (const char *name : { "editToolBar", "simulationToolBar" }) {
            auto *bar = named<QToolBar>(name);
            const QString where = QLatin1String(language) + u' ' + QLatin1String(name);
            QVERIFY2(bar->width() >= bar->sizeHint().width(), qPrintable(where));
            for (QAction *action : bar->actions()) {
                const QWidget *widget = bar->widgetForAction(action);
                QVERIFY2(widget->isVisible(), qPrintable(where + u' ' + action->objectName()));
                QVERIFY2(bar->rect().contains(widget->geometry()),
                         qPrintable(where + u' ' + action->objectName()));
            }
        }
        QVERIFY(saveScreenshot(*window, u"f20-toolbar"_s, QLatin1String(language)));
    }
}

void TestHandWires::showPoints()
{
    addPanel(false);
    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
}

QList<PointItem *> TestHandWires::dots() const
{
    QList<PointItem *> result;
    for (QGraphicsItem *item : scene->items()) {
        if (auto *dot = dynamic_cast<PointItem *>(item))
            result << dot;
    }
    return result;
}

QList<QPointF> TestHandWires::dotsOf(const QString &id) const
{
    QMap<qsizetype, QPointF> places;
    for (const PointItem *dot : dots()) {
        if (dot->wireId() == id)
            places.insert(dot->index(), dot->scenePos());
    }
    return places.values();
}

void TestHandWires::checkDots() const
{
    qsizetype count = 0;
    for (const QString &id : wireIds()) {
        const QList<QPointF> points = scene->wirePoints(id);
        QCOMPARE(dotsOf(id), points);
        count += points.size();
    }
    QCOMPARE(dots().size(), count);
}

QStringList TestHandWires::litWires() const
{
    QStringList lit;
    for (const QString &id : wireIds()) {
        if (wireItem(id)->isLit())
            lit << id;
    }
    return lit;
}

QPointF TestHandWires::seen(QPointF scenePos) const
{
    return canvas->mapToScene(viewportPoint(canvas, scenePos));
}

QList<QPointF> TestHandWires::dragged(const QString &id, qsizetype index, QPointF by) const
{
    const Wire &wire = *window->project().wire(id);
    const auto [from, to] = scene->handEnds(wire.from, wire.to);
    const QList<QPointF> points = scene->wirePoints(id);
    const QList<bool> straight = straightPoints(points);
    QList<QPointF> level{ from.point, to.point };
    for (qsizetype i = 0; i < points.size(); ++i) {
        if (i != index && !straight[i])
            level << points[i];
    }
    const QPointF place = points[index] + seen(points[index] + by) - seen(points[index]);
    return movedPoint(from, points, to, index, snappedPoint(place, level, scene->laneX()));
}

QPolygonF TestHandWires::routeThrough(const QString &id, const QList<QPointF> &points) const
{
    const Wire &wire = *window->project().wire(id);
    const auto [from, to] = scene->handEnds(wire.from, wire.to);
    return { handRoute(from, points, to) };
}

QList<QPointF> TestHandWires::storedPoints(const QString &id) const
{
    return window->project().wire(id)->points.value_or(QList<QPointF>());
}

void TestHandWires::press(QPointF scenePos)
{
    const QPoint pos = viewportPoint(canvas, scenePos);
    QVERIFY(canvas->viewport()->rect().contains(pos));
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, {}, pos);
}

void TestHandWires::dragTo(QPointF scenePos, Qt::MouseButtons buttons)
{
    QWidget *viewport = canvas->viewport();
    const QPoint pos = viewportPoint(canvas, scenePos);
    QVERIFY(viewport->rect().contains(pos));
    for (const QPoint &step : { pos + QPoint(7, 7), pos }) {
        QMouseEvent move(QEvent::MouseMove, step, viewport->mapToGlobal(step), Qt::NoButton,
                         buttons, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
    }
}

void TestHandWires::release(QPointF scenePos)
{
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, {}, viewportPoint(canvas, scenePos));
}

void TestHandWires::dragByPixels(QPointF scenePos, QPoint by)
{
    QWidget *viewport = canvas->viewport();
    const QPoint start = viewportPoint(canvas, scenePos);
    QVERIFY(viewport->rect().contains(start) && viewport->rect().contains(start + by));
    QTest::mousePress(viewport, Qt::LeftButton, {}, start);
    const int steps = by.manhattanLength();
    for (int i = 1; i <= steps; ++i) {
        const QPoint pos = start + by * i / steps;
        QMouseEvent move(QEvent::MouseMove, pos, viewport->mapToGlobal(pos), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
    }
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, start + by);
}

QMenu *TestHandWires::menuAt(QPointF scenePos)
{
    clickPlace(scenePos, Qt::RightButton);
    auto *menu = named<QMenu>("deviceContextMenu");
    return menu && menu->isVisible() ? menu : nullptr;
}

// A closed menu stays the active window offscreen.
void TestHandWires::pressUndo()
{
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
}

void TestHandWires::pressDelete()
{
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
}

void TestHandWires::zoomIn(QPointF scenePos)
{
    wheel(canvas->viewport(), viewportPoint(canvas, scenePos), 1800);
    QVERIFY(canvas->transform().m11() > 4);
}

void TestHandWires::showsAPointAtEveryTurn()
{
    addPanel(false);
    QVERIFY(dots().isEmpty());
    clickToolButton("handAction");
    QCOMPARE(dots().size(), 92);
    checkDots();
    for (const PointItem *dot : dots()) {
        QCOMPARE(dot->data(EditorScene::IdKey).toString(), u"point"_s);
        for (const QString &terminal : window->project().terminalIds())
            QVERIFY(QLineF(dot->scenePos(), scene->terminalPos(terminal)).length() > 1);
    }
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"points-dark"_s));
    Theme::apply(Theme::Mode::Light);
    QCoreApplication::processEvents(); // the palette reaches widgets through posted events
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"points-light"_s));
    zoomIn(scene->terminalPos(u"nbar:1"_s));
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"points-light-closer"_s));
    Theme::apply(Theme::Mode::Dark);
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"points-dark-closer"_s));
    pressEscape();
    QVERIFY(!scene->isHandMode());
    QVERIFY(dots().isEmpty());
}

void TestHandWires::pointingLightsTheWireUp()
{
    showPoints();
    const QString id = wireBetween(u"d5:2"_s, u"l5:L"_s);
    const QList<QPointF> points = scene->wirePoints(id);
    const QPointF middle = (points[1] + points[2]) / 2; // of its longest line, down to the socket
    QCOMPARE(points[1].x(), points[2].x());
    const QRect line(viewportPoint(canvas, middle) - QPoint(8, 8), QSize(17, 17));
    const auto picture = [&] { return canvas->viewport()->grab(line).toImage(); };
    const QPointF away = leftOfPanel(0, 100);

    hover(away);
    QCOMPARE(litWires(), QStringList());
    const QImage plain = picture();
    hover(points[1]);
    QCOMPARE(litWires(), QStringList{ id });
    QVERIFY(scene->selectedWireId().isEmpty());
    const QImage lit = picture();
    QVERIFY(lit != plain);
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"points-lit"_s));
    hover(away);
    QCOMPARE(litWires(), QStringList());
    QCOMPARE(picture(), plain);

    // The same look as when it is selected.
    clickPlace(middle);
    QCOMPARE(scene->selectedWireId(), id);
    hover(away);
    QCOMPARE(litWires(), QStringList());
    QCOMPARE(picture(), lit);

    hover(points[1]);
    QCOMPARE(litWires(), QStringList{ id });
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(canvas->viewport(), &leave);
    QCOMPARE(litWires(), QStringList());
    hover(points[1]);
    QCOMPARE(litWires(), QStringList{ id });
    pressEscape();
    QCOMPARE(litWires(), QStringList());
}

void TestHandWires::dragsAPointOfAnAutomaticWire()
{
    showPoints();
    Project &project = window->project();
    QUndoStack &stack = window->undoStack();
    const QString id = wireBetween(From, To);
    const QString key = endsKey(*project.wire(id));
    const QMap<QString, QPolygonF> before = routesByEnds();
    const QList<QPointF> points = scene->wirePoints(id);
    const QPointF dot = points[1];
    const QPointF by(-27, 18);
    const QList<QPointF> expected = dragged(id, 1, by);
    QCOMPARE(expected[1], dot + by);
    QCOMPARE(expected.size(), points.size());

    press(dot);
    QCOMPARE(scene->selectedWireId(), id);
    QVERIFY(routesByEnds() == before);
    dragTo(dot + by);
    QCOMPARE(wireItem(id)->route(), routeThrough(id, expected));
    QCOMPARE(dotsOf(id), expected);
    QCOMPARE(dots().size(), 92);
    QCOMPARE(litWires(), QStringList{ id });
    QCOMPARE(differing(before, routesByEnds(), key), 0);
    QVERIFY(!project.wire(id)->points);
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"dragging"_s));
    release(dot + by);

    const Wire moved = *project.wire(id);
    QCOMPARE(storedPoints(id), expected);
    QVERIFY(moved.startedAutomatic);
    QCOMPARE(wireItem(id)->route(), routeThrough(id, expected));
    checkDots();
    QCOMPARE(stack.count(), 1);
    const QMap<QString, QPolygonF> after = routesByEnds();

    pressUndo();
    QVERIFY(!project.wire(id)->points);
    QVERIFY(!project.wire(id)->startedAutomatic);
    QVERIFY(routesByEnds() == before);
    checkDots();
    stack.redo();
    QVERIFY(*project.wire(id) == moved);
    QVERIFY(routesByEnds() == after);
    checkDots();

    // A wire drawn by hand from the start stays one.
    stack.undo();
    setPoints(id, points, false);
    press(dot);
    dragTo(dot + by);
    release(dot + by);
    QCOMPARE(storedPoints(id), expected);
    QVERIFY(!project.wire(id)->startedAutomatic);
}

// In the window as it opens a lane is 5 to 8 pixels wide. The first turn of every wire goes a lane
// away from its terminal; a shaky click on it does nothing.
void TestHandWires::dragsPointsByOneLane(bool house)
{
    QCOMPARE(window->size(), QSize(1280, 800));
    addPanel(house);
    clickToolButton("handAction");
    Project &project = window->project();
    QUndoStack &stack = window->undoStack();
    int moved = 0;
    for (const QString &id : wireIds()) {
        const QList<QPointF> points = scene->wirePoints(id);
        if (points.isEmpty())
            continue;
        const auto [from, to] = scene->handEnds(project.wire(id)->from, project.wire(id)->to);
        const QPointF by(0, from.exit == Exit::Down ? LaneWidth : -LaneWidth);
        const QPolygonF route = wireItem(id)->route();
        scene->select(id); // its dots get the press
        for (const QPoint &shake : { QPoint(0, 3), QPoint(-3, 0), QPoint(2, -1) }) {
            dragByPixels(points.first(), shake);
            QVERIFY2(stack.count() == 0, qPrintable(id));
            QCOMPARE(wireItem(id)->route(), route);
        }
        const QList<QPointF> expected = movedPoint(from, points, to, 0, points.first() + by);
        QVERIFY(expected != points);
        dragByPixels(points.first(),
                     viewportPoint(canvas, points.first() + by)
                             - viewportPoint(canvas, points.first()));
        QVERIFY2(storedPoints(id) == expected, qPrintable(id));
        if (++moved == 1)
            QVERIFY(saveScreenshot(*window, u"f20"_s,
                                   house ? u"one-lane-house"_s : u"one-lane-tutorial"_s));
        stack.undo();
        stack.clear();
    }
    QCOMPARE(moved, house ? 43 : 27);
}

// The wire reaches the lamp's terminal, which stands half a unit off the lanes, by a step of 4
// units.
void TestHandWires::aDragSnapsLevelWithTheOtherTurns()
{
    showPoints();
    const QString id = wireBetween(From, To);
    const QList<QPointF> points = scene->wirePoints(id);
    QCOMPARE(points.size(), 6);
    const double column = scene->terminalPos(To).x();
    QCOMPARE(points[3].x(), column - 4);
    press(points[3]);
    dragTo(points[3] + QPointF(45, 0));
    dragTo(points[3] + QPointF(5, 1));
    release(points[3] + QPointF(5, 1));
    // The step is gone.
    const QPointF corner(column, points[3].y());
    QCOMPARE(storedPoints(id), points.first(3) + QList<QPointF>{ corner });

    // A turn between the lanes is as good, though there is a lane nearer to the cursor.
    QList<QPointF> offLane = points;
    offLane[1].setX(points[1].x() + 1.5);
    offLane[2].setX(points[2].x() + 1.5);
    setPoints(id, offLane, true);
    const QPointF place(points[2].x() + 0.5, points[3].y());
    press(points[3]);
    dragTo(place);
    release(place);
    const QPointF below(offLane[2].x(), points[4].y());
    QCOMPARE(storedPoints(id), offLane.first(2) + QList<QPointF>{ below } + points.sliced(5));
}

void TestHandWires::aDragBackToItsPlaceChangesNothing()
{
    showPoints();
    const QString id = wireBetween(From, To);
    const QMap<QString, QPolygonF> before = routesByEnds();
    for (const QPointF &dot : scene->wirePoints(id)) {
        press(dot);
        dragTo(dot + QPointF(45, 45));
        QVERIFY(routesByEnds() != before);
        dragTo(dot);
        release(dot);
        QCOMPARE(window->undoStack().count(), 0);
        QVERIFY(!window->project().wire(id)->points);
        QVERIFY(routesByEnds() == before);
        checkDots();
    }
}

void TestHandWires::escDuringADragPutsThePointBack()
{
    showPoints();
    const QMap<QString, QPolygonF> before = routesByEnds();
    const QPointF dot = scene->wirePoints(wireBetween(From, To)).at(1);
    press(dot);
    dragTo(dot + QPointF(-27, 18));
    QVERIFY(routesByEnds() != before);
    pressEscape();
    QVERIFY(scene->isHandMode());
    QVERIFY(routesByEnds() == before);
    checkDots();
    dragTo(dot + QPointF(-27, 36));
    QVERIFY(routesByEnds() == before);
    release(dot + QPointF(-27, 36));
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(routesByEnds() == before);

    pressEscape();
    QVERIFY(!scene->isHandMode());
}

void TestHandWires::undoDuringADragDropsIt()
{
    showPoints();
    QUndoStack &stack = window->undoStack();
    const QMap<QString, QPolygonF> before = routesByEnds();
    const QPointF other = scene->wirePoints(wireBetween(u"d1:2"_s, u"d6:1"_s)).at(1);
    press(other);
    dragTo(other + QPointF(-45, 0));
    release(other + QPointF(-45, 0));
    QCOMPARE(stack.count(), 1);
    QVERIFY(routesByEnds() != before);

    const QPointF dot = scene->wirePoints(wireBetween(From, To)).at(1);
    press(dot);
    dragTo(dot + QPointF(-27, 18));
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(stack.index(), 0);
    QVERIFY(routesByEnds() == before);
    checkDots();
    dragTo(dot + QPointF(-27, 36));
    QVERIFY(routesByEnds() == before);
    release(dot + QPointF(-27, 36));
    QCOMPARE(stack.index(), 0);
    QCOMPARE(stack.count(), 1);
    QVERIFY(stack.canRedo());
    QVERIFY(routesByEnds() == before);
}

// A popup, say, can take the release.
void TestHandWires::lostReleaseDropsTheDrag()
{
    showPoints();
    Project &project = window->project();
    const QMap<QString, QPolygonF> before = routesByEnds();
    const QString id = wireBetween(From, To);
    const QPointF dot = scene->wirePoints(id).at(1);
    press(dot);
    dragTo(dot + QPointF(-27, 18));
    QVERIFY(routesByEnds() != before);
    dragTo(dot + QPointF(-27, 36), Qt::NoButton);
    QVERIFY(routesByEnds() == before);
    checkDots();

    press(dot);
    dragTo(dot + QPointF(-27, 18));
    const QString next = wireBetween(u"d5:2"_s, u"l5:L"_s);
    const QPointF nextDot = scene->wirePoints(next).at(1);
    const QList<QPointF> expected = dragged(next, 1, { 18, 18 });
    press(nextDot);
    QVERIFY(routesByEnds() == before);
    dragTo(nextDot + QPointF(18, 18));
    release(nextDot + QPointF(18, 18));
    QCOMPARE(window->undoStack().count(), 1);
    QVERIFY(!project.wire(id)->points);
    QCOMPARE(storedPoints(next), expected);
    checkDots();
}

void TestHandWires::leavingDuringADragDropsIt()
{
    showPoints();
    const QMap<QString, QPolygonF> before = routesByEnds();
    const QPointF dot = scene->wirePoints(wireBetween(From, To)).at(1);
    const QPointF place = dot + QPointF(-27, 18);
    for (const char *action : { "handAction", "wireAction" }) {
        scene->setHandMode(true);
        press(dot);
        dragTo(place);
        QVERIFY(routesByEnds() != before);
        named<QAction>(action)->trigger();
        QVERIFY(!scene->isHandMode());
        QVERIFY(routesByEnds() == before);
        QVERIFY(dots().isEmpty());
        release(place);
        QCOMPARE(window->undoStack().count(), 0);
        QVERIFY(routesByEnds() == before);
    }
    for (const char *action : { "newAction", "tutorialAction" }) {
        if (window->project().wires().isEmpty())
            addPanel(false);
        scene->setHandMode(true);
        press(dot);
        dragTo(place);
        QVERIFY(routesByEnds() != before);
        named<QAction>(action)->trigger();
        QVERIFY(window->project().wires().isEmpty());
        QVERIFY(dots().isEmpty());
        dragTo(dot);
        release(dot);
        QCOMPARE(window->undoStack().count(), 0);
        QVERIFY(dots().isEmpty());
    }
    QVERIFY(window->isTutorialRunning());
}

void TestHandWires::otherButtonsLeaveADragRunning()
{
    showPoints();
    const QString id = wireBetween(From, To);
    const QPointF dot = scene->wirePoints(id).at(1);
    const QPointF by(-27, 18);
    const QList<QPointF> expected = dragged(id, 1, by);
    press(dot);
    dragTo(dot + by);
    for (const Qt::MouseButton button : { Qt::RightButton, Qt::MiddleButton }) {
        QWidget *viewport = canvas->viewport();
        const QPoint pos = viewportPoint(canvas, dot + by);
        QMouseEvent down(QEvent::MouseButtonPress, pos, viewport->mapToGlobal(pos), button,
                         Qt::LeftButton | button, Qt::NoModifier);
        QApplication::sendEvent(viewport, &down);
        QMouseEvent up(QEvent::MouseButtonRelease, pos, viewport->mapToGlobal(pos), button,
                       Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &up);
        QCOMPARE(scene->selectedWireId(), id);
        QCOMPARE(wireItem(id)->route(), routeThrough(id, expected));
        const auto *menu = named<QMenu>("deviceContextMenu");
        QVERIFY(!menu || !menu->isVisible());
    }
    release(dot + by);
    QCOMPARE(storedPoints(id), expected);
}

// The press of a quick second drag arrives as a double click.
void TestHandWires::dragStartedByADoubleClick()
{
    showPoints();
    const QString id = wireBetween(From, To);
    const QPointF dot = scene->wirePoints(id).at(1);
    const QPointF by(-27, 18);
    const QList<QPointF> expected = dragged(id, 1, by);
    press(dot);
    release(dot);
    QTest::mouseDClick(canvas->viewport(), Qt::LeftButton, {}, viewportPoint(canvas, dot));
    dragTo(dot + by);
    release(dot + by);
    QCOMPARE(window->undoStack().count(), 1);
    QCOMPARE(storedPoints(id), expected);
}

// Its second press doesn't start another wire there.
void TestHandWires::doubleClickOnTheLastTerminalEndsTheWire()
{
    startDrawing();
    const QPointF end = scene->terminalPos(To);
    clickTerminal(From);
    press(end);
    release(end);
    QTest::mouseDClick(canvas->viewport(), Qt::LeftButton, {}, viewportPoint(canvas, end));
    release(end);
    QVERIFY(!wireBetween(From, To).isEmpty());
    QVERIFY(scene->wireStart().isEmpty());
    QCOMPARE(message(), StartHint);
}

void TestHandWires::removesAPointFromTheMenu()
{
    showPoints();
    Project &project = window->project();
    const QString id = wireBetween(u"d1:2"_s, u"d6:1"_s);
    const QMap<QString, QPolygonF> before = routesByEnds();
    const QList<QPointF> points = scene->wirePoints(id);
    QCOMPARE(points.size(), 4);
    const Wire wire = *project.wire(id);
    const auto [from, to] = scene->handEnds(wire.from, wire.to);
    const QList<QPointF> expected = withoutPoint(from, points, to, 1).value_or(QList<QPointF>());
    QCOMPARE(expected.size(), 2);

    QMenu *menu = menuAt(points[1]);
    QVERIFY(menu);
    QCOMPARE(scene->selectedWireId(), id);
    auto *removal = named<QAction>("removePointAction");
    QCOMPARE(menu->actions(), (QList<QAction *>{ removal, named<QAction>("deleteAction") }));
    QCOMPARE(removal->text(), u"Remove point"_s);
    QVERIFY(removal->isEnabled());
    QVERIFY(saveScreenshot(*menu, u"f20"_s, u"menu-point"_s));
    clickMenuItem(menu, removal);
    QCOMPARE(storedPoints(id), expected);
    QVERIFY(project.wire(id)->startedAutomatic);
    QCOMPARE(window->undoStack().count(), 1);
    checkDots();

    pressUndo();
    QVERIFY(!project.wire(id)->points);
    QVERIFY(routesByEnds() == before);
    checkDots();

    menu = menuAt(points[1]);
    QVERIFY(menu);
    clickMenuItem(menu, named<QAction>("deleteAction"));
    QVERIFY(!project.wire(id));
    checkDots();
}

void TestHandWires::neededPointsCantBeRemoved()
{
    showPoints();
    const QString id = wireBetween(u"d3:1"_s, u"d4:1"_s);
    const QList<QPointF> points = scene->wirePoints(id);
    QCOMPARE(points.size(), 2);
    QMenu *menu = menuAt(points[0]);
    QVERIFY(menu);
    QCOMPARE(scene->selectedWireId(), id);
    auto *removal = named<QAction>("removePointAction");
    QVERIFY(menu->actions().contains(removal));
    QVERIFY(!removal->isEnabled());
    clickMenuItem(menu, removal);
    QCOMPARE(window->undoStack().count(), 0);
    QTest::keyClick(menu, Qt::Key_Escape);

    // It is enabled again for a point that can go.
    menu = menuAt(scene->wirePoints(wireBetween(u"d1:2"_s, u"d6:1"_s)).at(1));
    QVERIFY(menu);
    QVERIFY(removal->isEnabled());
    QTest::keyClick(menu, Qt::Key_Escape);
}

void TestHandWires::addsAPointFromTheMenu()
{
    showPoints();
    Project &project = window->project();
    const QString id = wireBetween(u"d5:2"_s, u"l5:L"_s);
    const QMap<QString, QPolygonF> before = routesByEnds();
    const QList<QPointF> points = scene->wirePoints(id);
    const QPointF middle = (points[1] + points[2]) / 2; // of its longest line, down to the socket
    const Wire wire = *project.wire(id);
    const auto [from, to] = scene->handEnds(wire.from, wire.to);
    const QList<QPointF> expected
            = withPoint(from, points, to, seen(middle), scene->laneX()).value_or(QList<QPointF>());

    QMenu *menu = menuAt(middle);
    QVERIFY(menu);
    QCOMPARE(scene->selectedWireId(), id);
    auto *addition = named<QAction>("addPointAction");
    QCOMPARE(menu->actions(), (QList<QAction *>{ addition, named<QAction>("deleteAction") }));
    QCOMPARE(addition->text(), u"Add point"_s);
    QVERIFY(addition->isEnabled());
    clickMenuItem(menu, addition);
    QCOMPARE(storedPoints(id), expected);
    QCOMPARE(expected.size(), points.size() + 1);
    QVERIFY(straightPoints(expected).at(2));
    QVERIFY(QLineF(expected[2], middle).length() < LaneWidth);
    QVERIFY(project.wire(id)->startedAutomatic);
    QCOMPARE(window->undoStack().count(), 1);
    QVERIFY(routesByEnds() == before);
    QCOMPARE(dots().size(), 93);
    checkDots();

    // Off its line it makes a step.
    const QPointF by(27, 0);
    const QList<QPointF> step = dragged(id, 2, by);
    QCOMPARE(step.size(), expected.size() + 1);
    press(expected[2]);
    dragTo(expected[2] + by);
    QCOMPARE(dotsOf(id), step);
    release(expected[2] + by);
    QCOMPARE(storedPoints(id), step);
    QCOMPARE(straightPoints(step).count(true), 0);
    QCOMPARE(window->undoStack().count(), 2);
    checkDots();

    window->undoStack().undo();
    pressUndo();
    QVERIFY(*project.wire(id) == wire);
    checkDots();
}

void TestHandWires::otherThingsKeepTheirMenu()
{
    showPoints();
    auto *const deletion = named<QAction>("deleteAction");
    QMenu *menu = menuAt(scene->slotRect(0, 7, 1).center());
    QVERIFY(menu);
    QCOMPARE(scene->selectedDeviceId(), u"d4"_s);
    QCOMPARE(menu->actions(), QList<QAction *>{ deletion });
    QTest::keyClick(menu, Qt::Key_Escape);

    menu = menuAt(scene->itemSceneRect(u"l3"_s).center());
    QVERIFY(menu);
    QCOMPARE(scene->selectedLoadId(), u"l3"_s);
    QVERIFY(menu->actions().contains(named<QAction>("shortCircuitAction")));
    QVERIFY(!menu->actions().contains(named<QAction>("addPointAction")));
    QTest::keyClick(menu, Qt::Key_Escape);

    // A busbar lies on the wires that run past it and takes their presses.
    Project &project = window->project();
    const QString busbar = project.addBusbar({ {}, u"comb-1p"_s, 0, 9, 2 });
    QVERIFY(!busbar.isEmpty());
    const QPolygonF route = wireItem(wireBetween(u"d2:2"_s, u"d3:1"_s))->route();
    const QPointF crossing(route.at(2).x(), scene->itemSceneRect(busbar).center().y());
    QVERIFY(scene->itemSceneRect(busbar).contains(crossing));
    QVERIFY(route.at(3).y() < crossing.y() && crossing.y() < route.at(2).y());
    clickPlace(crossing);
    QCOMPARE(scene->selectedWireId(), QString());
    menu = menuAt(crossing);
    QVERIFY(menu);
    QCOMPARE(scene->selectedBusbarId(), busbar);
    QCOMPARE(menu->actions(), QList<QAction *>{ deletion });
    QTest::keyClick(menu, Qt::Key_Escape);

    clickMenuAction("settingsMenu", "engineeringDetailsAction");
    clickMenuAction("fileMenu", "newThreePhaseAction");
    QVERIFY(scene->isHandMode());
    menu = menuAt(sceneItem(scene, u"supply"_s)->sceneBoundingRect().center());
    QVERIFY(menu);
    QVERIFY(scene->isSupplySelected());
    QCOMPARE(menu->actions(), QList<QAction *>{ named<QAction>("penAction") });
    QCOMPARE(menu->actions().first()->text(), u"PEN break"_s);
    QTest::keyClick(menu, Qt::Key_Escape);
    QVERIFY(scene->isHandMode());
}

// The jumpers on either side of d4:1 turn on the same spot over it.
void TestHandWires::selectedWireGetsThePress()
{
    showPoints();
    Project &project = window->project();
    const QString first = wireBetween(u"d3:1"_s, u"d4:1"_s);
    const QString last = wireBetween(u"d4:1"_s, u"d5:1"_s);
    QVERIFY(wireIds().indexOf(first) < wireIds().indexOf(last));
    const QList<QPointF> firstPoints = scene->wirePoints(first);
    const QList<QPointF> lastPoints = scene->wirePoints(last);
    const QPointF shared = firstPoints.last();
    QCOMPARE(lastPoints.first(), shared);
    const QPointF up(0, -18);
    const QList<QPointF> movedFirst = dragged(first, 1, up);
    const QList<QPointF> movedLast = dragged(last, 0, up);
    const auto top = [this, shared] {
        QString id;
        for (const QGraphicsItem *item : scene->items(shared)) {
            if (const auto *dot = dynamic_cast<const PointItem *>(item); dot && id.isEmpty())
                id = dot->wireId();
        }
        return id;
    };
    const auto drag = [&] {
        press(shared);
        dragTo(shared + up);
        release(shared + up);
    };

    // With neither selected, the one drawn last is on top.
    QVERIFY(scene->selectedWireId().isEmpty());
    QCOMPARE(top(), last);
    drag();
    QCOMPARE(storedPoints(last), movedLast);
    QVERIFY(!project.wire(first)->points);
    window->undoStack().undo();

    clickPlace((firstPoints.first() + shared) / 2);
    QCOMPARE(scene->selectedWireId(), first);
    QCOMPARE(top(), first);
    hover(shared);
    QCOMPARE(litWires(), QStringList{ first });
    drag();
    QCOMPARE(storedPoints(first), movedFirst);
    QVERIFY(!project.wire(last)->points);
    window->undoStack().undo();

    clickPlace((shared + lastPoints.last()) / 2);
    QCOMPARE(scene->selectedWireId(), last);
    QCOMPARE(top(), last);
    drag();
    QCOMPARE(storedPoints(last), movedLast);
    QVERIFY(!project.wire(first)->points);
}

// Over the lamp two wires turn one lane apart, so their dots overlap. The selected one's is on top
// and gets a press anywhere on it, also where the other's centre is nearer.
void TestHandWires::selectedWiresDotCoversItsNeighbour()
{
    showPoints();
    const QString lower = wireBetween(From, To);
    const QString upper = wireBetween(u"l1:L"_s, u"l2:L"_s);
    const QList<QPointF> lowerPoints = scene->wirePoints(lower);
    const QPointF lowerDot = lowerPoints.last();
    const QPointF upperDot = scene->wirePoints(upper).first();
    QCOMPARE(lowerDot - upperDot, QPointF(0, LaneWidth));
    zoomIn(lowerDot);
    const QPointF up(0, -18);
    const QPointF onLower = lowerDot - QPointF(0, 2.5);
    const QPointF onUpper = upperDot + QPointF(0, 2.5);
    const QList<QPointF> movedLower = dragged(lower, lowerPoints.size() - 1, up);
    const QList<QPointF> movedUpper = dragged(upper, 0, up);

    clickPlace(lowerPoints.at(4) - QPointF(0, 10)); // on its line down to the lamp
    QCOMPARE(scene->selectedWireId(), lower);
    hover(lowerDot - QPointF(0, 3.5)); // past its edge
    QCOMPARE(litWires(), QStringList{ upper });
    hover(onLower);
    QCOMPARE(litWires(), QStringList{ lower });
    press(onLower);
    dragTo(onLower + up);
    release(onLower + up);
    QCOMPARE(storedPoints(lower), movedLower);
    QCOMPARE(storedPoints(upper), QList<QPointF>());
    window->undoStack().undo();

    clickPlace(upperDot + QPointF(29, 0));
    QCOMPARE(scene->selectedWireId(), upper);
    hover(onUpper);
    QCOMPARE(litWires(), QStringList{ upper });
    press(onUpper);
    dragTo(onUpper + up);
    release(onUpper + up);
    QCOMPARE(storedPoints(upper), movedUpper);
    QCOMPARE(storedPoints(lower), QList<QPointF>());
}

void TestHandWires::nearerOfPointAndTerminalGetsThePress()
{
    showPoints();
    const QString id = wireBetween(u"supply:L"_s, u"d1:1"_s);
    const QPointF terminal = scene->terminalPos(u"d1:1"_s);
    const QPointF dot(terminal.x(), terminal.y() - 6.5);
    setPoints(id, { dot }, true);
    zoomIn(terminal);
    const QGraphicsItem *highlight = sceneItem(scene, u"terminalHighlight"_s);

    const QPointF nearDot = dot + QPointF(0, 2.75);
    hover(nearDot);
    QCOMPARE(litWires(), QStringList{ id });
    QVERIFY(!highlight->isVisible());
    clickPlace(nearDot);
    QVERIFY(scene->wireStart().isEmpty());
    QCOMPARE(scene->selectedWireId(), id);

    const QPointF nearTerminal = terminal - QPointF(0, 2.75);
    hover(nearTerminal);
    QCOMPARE(litWires(), QStringList());
    QVERIFY(highlight->isVisible());
    clickPlace(nearTerminal);
    QCOMPARE(scene->wireStart(), u"d1:1"_s);
}

void TestHandWires::clickSelects()
{
    showPoints();
    const QString byLine = wireBetween(u"d5:2"_s, u"l5:L"_s);
    const QString byDot = wireBetween(u"d1:2"_s, u"d6:1"_s);
    const QList<QPointF> points = scene->wirePoints(byLine);
    clickPlace((points[1] + points[2]) / 2);
    QCOMPARE(scene->selectedWireId(), byLine);
    QCOMPARE(scene->selectedItems().size(), 1);
    clickPlace(scene->wirePoints(byDot).at(1));
    QCOMPARE(scene->selectedWireId(), byDot);
    QCOMPARE(scene->selectedItems().size(), 1);
    QCOMPARE(window->undoStack().count(), 0);

    pressDelete();
    QVERIFY(!window->project().wire(byDot));
    QVERIFY(window->project().wire(byLine));
    checkDots();
    pressUndo();
    QVERIFY(window->project().wire(byDot));
    QCOMPARE(dots().size(), 92);
    checkDots();
}

void TestHandWires::drawingIgnoresDots()
{
    startDrawing();
    const QList<Wire> wires = window->project().wires();
    const QPointF dot = scene->wirePoints(wireBetween(u"d1:2"_s, u"d6:1"_s)).at(1);
    hover(dot);
    QCOMPARE(litWires().size(), 1);
    clickTerminal(From);
    hover(dot);
    QCOMPARE(litWires(), QStringList());
    const QPointF added = snapped(dot);
    QCOMPARE(added, dot);
    press(dot);
    dragTo(dot + QPointF(-27, 0));
    release(dot + QPointF(-27, 0));
    QCOMPARE(window->project().wires(), wires);
    QVERIFY(scene->selectedWireId().isEmpty());
    QCOMPARE(scene->wireStart(), From);
    checkDots();
    clickTerminal(To);
    QCOMPARE(drawnPoints(), joined({ added }));
    QVERIFY(drawnPoints().contains(dot));
    checkDots();
}

void TestHandWires::openingAProjectShowsItsDots()
{
    const QString path
            = QDir::cleanPath(QDir::current().absoluteFilePath(u"../core/data/v4-house.panel"_s));
    startDrawing();
    QVERIFY(!dots().isEmpty());
    clickTerminal(From);
    clickPlace(leftOfPanel(0, scene->terminalPos(From).y() + 18));
    clickMenuAction("fileMenu", "newAction");
    QVERIFY(window->project().wires().isEmpty());
    QVERIFY(scene->isHandMode());
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(dots().isEmpty());

    clickTerminal(u"supply:L"_s);
    clickPlace(scene->terminalPos(u"supply:L"_s) + QPointF(-27, 27));
    QCOMPARE(scene->wireStart(), u"supply:L"_s);
    // Types the path into the dialog once it is there, and never leaves it open.
    QTimer timer;
    connect(&timer, &QTimer::timeout, &timer, [&timer, &path] {
        auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        timer.stop();
        auto *edit = dialog->findChild<QLineEdit *>(u"fileNameEdit"_s);
        if (edit && QTest::qWaitFor([edit] { return edit->hasFocus(); })) {
            QTest::keyClicks(edit, path);
            QTest::keyClick(edit, Qt::Key_Return);
        }
        if (dialog->isVisible())
            dialog->close();
    });
    timer.start(10);
    clickMenuAction("fileMenu", "openAction");
    QCOMPARE(window->filePath(), path);
    QCOMPARE(window->project().wires().size(), 46);
    QVERIFY(scene->isHandMode());
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QCOMPARE(dots().size(), 164);
    checkDots();
    canvas->fitToPanel();
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"points-house"_s));
}

// Deleting the selected device changes the selection before the new wire is on the canvas.
void TestHandWires::newWiresUnderADeletedSelection()
{
    Project &project = window->project();
    const QString device = project.addDevice(deviceFromPreset(preset(u"breaker-1p-c16"_s), 0, 0));
    clickToolButton("handAction");
    scene->select(device);
    QCOMPARE(scene->selectedDeviceId(), device);
    Project other(project.catalog());
    const Wire wire{ {}, u"supply:N"_s, u"nbar:1"_s, 10, Conductor::N };
    QVERIFY(!other.addWire(wire).isEmpty());
    project.replace(other);
    QVERIFY(scene->selectedItems().isEmpty());
    QVERIFY(!dots().isEmpty());
    checkDots();
}

void TestHandWires::lockedWiresDontMove()
{
    showPoints();
    LockedWires gate;
    window->setActionGate(&gate);
    const QMap<QString, QPolygonF> before = routesByEnds();
    const QString id = wireBetween(u"d1:2"_s, u"d6:1"_s);
    const QPointF dot = scene->wirePoints(id).at(1);
    press(dot);
    dragTo(dot + QPointF(-45, 0));
    release(dot + QPointF(-45, 0));
    QCOMPARE(message(), u"Locked"_s);
    QVERIFY(routesByEnds() == before);
    checkDots();

    window->statusBar()->clearMessage();
    QMenu *menu = menuAt(dot);
    QVERIFY(menu);
    clickMenuItem(menu, named<QAction>("removePointAction"));
    QCOMPARE(message(), u"Locked"_s);
    QVERIFY(!window->project().wire(id)->points);
    QCOMPARE(window->undoStack().count(), 0);
    window->setActionGate(nullptr);
}

void TestHandWires::chooseFile(const char *action, const QString &path)
{
    QTimer timer;
    connect(&timer, &QTimer::timeout, &timer, [&timer, &path] {
        auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        timer.stop();
        auto *edit = dialog->findChild<QLineEdit *>(u"fileNameEdit"_s);
        if (edit && QTest::qWaitFor([edit] { return edit->hasFocus(); })) {
            QTest::keyClicks(edit, path);
            QTest::keyClick(edit, Qt::Key_Return);
        }
        if (dialog->isVisible())
            dialog->close();
    });
    timer.start(10);
    clickMenuAction("fileMenu", action);
}

// The whole feature as the user meets it, on the tutorial panel and by mouse.
void TestHandWires::drawsAndCorrectsWiresByHand()
{
    addPanel(false);
    Project &project = window->project();
    QUndoStack &stack = window->undoStack();
    const auto checkRoutes = [this, &project] {
        for (const Wire &wire : project.wires()) {
            const QPolygonF route = wireItem(wire.id)->route();
            QVERIFY2(orthogonal(route), qPrintable(wire.id));
            QCOMPARE(route.first(), scene->terminalPos(wire.from));
            QCOMPARE(route.last(), scene->terminalPos(wire.to));
        }
    };
    checkRoutes();
    QList<QList<Wire>> wiresAfter{ project.wires() };
    QList<QMap<QString, QPolygonF>> routesAfter{ routesByEnds() };
    const auto remember = [&] {
        wiresAfter << project.wires();
        routesAfter << routesByEnds();
        checkRoutes();
        checkDots();
    };

    clickToolButton("handAction");
    QVERIFY(scene->isHandMode());
    checkDots();
    QVERIFY(saveScreenshot(*window, u"f20-scenario"_s, u"regime"_s));

    // Delete the wire From-To through the menu of one of its points, and draw it anew.
    const QString old = wireBetween(From, To);
    QMenu *menu = menuAt(scene->wirePoints(old).at(1));
    QVERIFY(menu);
    QCOMPARE(scene->selectedWireId(), old);
    clickMenuItem(menu, named<QAction>("deleteAction"));
    QVERIFY(wireBetween(From, To).isEmpty());
    remember();

    const QPointF start = scene->terminalPos(From);
    const QPointF end = scene->terminalPos(To);
    const QPointF first = leftOfPanel(0, start.y() + 18);
    const QPointF second = leftOfPanel(0, (start.y() + end.y()) / 2);
    const QPointF third = leftOfPanel(0, end.y() - 18);
    clickTerminal(From);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);
    const QPointF secondPoint = snapped(second, { firstPoint });
    clickPlace(second);
    const QPointF thirdPoint = snapped(third, { firstPoint, secondPoint });
    clickPlace(third);
    clickTerminal(To);
    const QString drawn = wireBetween(From, To);
    QVERIFY(!drawn.isEmpty());
    QCOMPARE(drawnPoints(), joined({ firstPoint, secondPoint, thirdPoint }));
    for (const QPointF &point : { firstPoint, secondPoint, thirdPoint })
        QVERIFY(drawnPoints().contains(point));
    QVERIFY(!project.wire(drawn)->startedAutomatic);
    remember();
    QVERIFY(saveScreenshot(*window, u"f20-scenario"_s, u"drawn"_s));

    // Drag a turn of an automatic wire.
    const QString turned = wireBetween(u"d1:2"_s, u"d6:1"_s);
    const QMap<QString, QPolygonF> beforeDrag = routesByEnds();
    const QList<QPointF> turns = scene->wirePoints(turned);
    const QPointF by(-27, 18);
    const QList<QPointF> afterDrag = dragged(turned, 1, by);
    press(turns[1]);
    dragTo(turns[1] + by);
    release(turns[1] + by);
    QCOMPARE(storedPoints(turned), afterDrag);
    QVERIFY(project.wire(turned)->startedAutomatic);
    QVERIFY(differing(beforeDrag, routesByEnds(), endsKey(*project.wire(turned))) <= 3);
    remember();
    QVERIFY(saveScreenshot(*window, u"f20-scenario"_s, u"dragged"_s));

    // Remove a point of another automatic wire.
    QString shortened;
    QList<QPointF> afterRemoval;
    for (const Wire &wire : project.wires()) {
        const QList<QPointF> points = scene->wirePoints(wire.id);
        const auto [from, to] = scene->handEnds(wire.from, wire.to);
        if (wire.points || points.size() < 4)
            continue;
        const auto without = withoutPoint(from, points, to, 1);
        if (without && wire.id != turned) {
            shortened = wire.id;
            afterRemoval = *without;
            break;
        }
    }
    QVERIFY(!shortened.isEmpty());
    menu = menuAt(scene->wirePoints(shortened).at(1));
    QVERIFY(menu);
    QCOMPARE(scene->selectedWireId(), shortened);
    clickMenuItem(menu, named<QAction>("removePointAction"));
    QCOMPARE(storedPoints(shortened), afterRemoval);
    remember();

    // Add a point to a wire and pull it into a step.
    const QString stepped = wireBetween(u"d5:2"_s, u"l5:L"_s);
    const QList<QPointF> line = scene->wirePoints(stepped);
    const QPointF middle = (line[1] + line[2]) / 2;
    menu = menuAt(middle);
    QVERIFY(menu);
    QCOMPARE(scene->selectedWireId(), stepped);
    clickMenuItem(menu, named<QAction>("addPointAction"));
    const QList<QPointF> added = storedPoints(stepped);
    QCOMPARE(added.size(), line.size() + 1);
    remember();
    const QPointF pull(27, 0);
    const QList<QPointF> step = dragged(stepped, 2, pull);
    press(added[2]);
    dragTo(added[2] + pull);
    release(added[2] + pull);
    QCOMPARE(storedPoints(stepped), step);
    remember();
    QCOMPARE(stack.count(), 6);
    QVERIFY(saveScreenshot(*window, u"f20-scenario"_s, u"corrected"_s));

    // Undo all of it, then redo all of it.
    for (qsizetype i = stack.count(); i > 0; --i) {
        stack.undo();
        QCOMPARE(project.wires(), wiresAfter[i - 1]);
        QVERIFY(routesByEnds() == routesAfter[i - 1]);
        checkDots();
    }
    for (qsizetype i = 1; i <= wiresAfter.size() - 1; ++i) {
        stack.redo();
        QCOMPARE(project.wires(), wiresAfter[i]);
        QVERIFY(routesByEnds() == routesAfter[i]);
        checkDots();
    }

    // Leaving the regime hides the dots; the printout never had any.
    clickToolButton("handAction");
    QVERIFY(!scene->isHandMode());
    QVERIFY(dots().isEmpty());
    QCOMPARE(routesByEnds(), routesAfter.last());
    QVERIFY(saveScreenshot(*window, u"f20-scenario"_s, u"left"_s));
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    PanelPrint print(project, u"Flat 12"_s, QDate(2026, 12, 18));
    const QString png = folder.filePath(u"printout.png"_s);
    QCOMPARE(print.writePng(png), QString());
    QImage page(png);
    QVERIFY(!page.isNull());
    QVERIFY(saveScreenshot(QPixmap::fromImage(page), u"f20"_s, u"printout"_s));

    // Moving a device by a module keeps every wire on its terminals.
    mouseDrag(canvas->viewport(), viewportPoint(canvas, scene->slotRect(0, 8, 1).center()),
              viewportPoint(canvas, scene->slotRect(0, 9, 1).center()));
    QCOMPARE(project.device(u"d5"_s)->module, 9);
    QCOMPARE(stack.count(), 7);
    checkRoutes();
    QVERIFY(saveScreenshot(*window, u"f20-scenario"_s, u"device-moved"_s));

    // Save, start anew and open: every wire is where it was.
    const QString path = folder.filePath(u"hand.panel"_s);
    const QList<Wire> wires = project.wires();
    const QMap<QString, QPolygonF> routes = routesByEnds();
    chooseFile("saveAsAction", path);
    QCOMPARE(window->filePath(), path);
    clickMenuAction("fileMenu", "newAction");
    QVERIFY(window->project().wires().isEmpty());
    chooseFile("openAction", path);
    QCOMPARE(window->filePath(), path);
    QCOMPARE(window->project().wires(), wires);
    QVERIFY(routesByEnds() == routes);
    checkRoutes();
    QVERIFY(saveScreenshot(*window, u"f20-scenario"_s, u"reopened"_s));
}

std::optional<QList<QPointF>>
TestHandWires::clicked(const QString &from, const QList<QPointF> &places, const QString &to) const
{
    const auto [start, end] = scene->handEnds(from, to);
    QList<QPointF> clicks;
    for (const QPointF &place : places) {
        if (!scene->terminalAt(seen(place)).isEmpty())
            return std::nullopt;
        clicks << snappedPoint(seen(place), QList<QPointF>{ start.point } + clicks, scene->laneX());
    }
    return joinedPoints(start, clicks, end);
}

QColor TestHandWires::ringOn(const QString &terminal)
{
    hover(scene->terminalPos(terminal));
    const auto *ring
            = qgraphicsitem_cast<QGraphicsEllipseItem *>(sceneItem(scene, u"terminalHighlight"_s));
    return ring->isVisible() && ring->pos() == scene->terminalPos(terminal) ? ring->pen().color()
                                                                            : QColor();
}

// Between the terminals of an automatic wire no second wire is drawn: that wire gets the new way,
// and keeps everything else.
void TestHandWires::drawingOverAnAutomaticWire()
{
    showPoints();
    Project &project = window->project();
    QUndoStack &stack = window->undoStack();
    // Nothing a new wire here would get.
    Wire old = *project.wire(wireBetween(From, To));
    QVERIFY(!old.points);
    QCOMPARE(old.from, From);
    old.length = 7.5;
    old.conductor = Conductor::N;
    old.ampacity = 17;
    QVERIFY(project.updateWire(old));
    auto *combo = named<QComboBox>("wireSectionCombo");
    chooseComboItem(combo, combo->itemText(combo->findData(6.0)));
    QCOMPARE(scene->wireSection(), 6.0);
    QCOMPARE(old.section, 1.5);
    const QList<Wire> wires = project.wires();
    const QMap<QString, QPolygonF> before = routesByEnds();

    const QPointF start = scene->terminalPos(From);
    const QPointF end = scene->terminalPos(To);
    const QPointF first = leftOfPanel(0, start.y() + 18);
    const QPointF second = leftOfPanel(0, end.y() - 18);
    clickTerminal(From);
    QCOMPARE(message(), DrawHint);
    const QPointF firstPoint = snapped(first);
    clickPlace(first);
    const QPointF secondPoint = snapped(second, { firstPoint });
    clickPlace(second);
    const QList<QPointF> points{
        { start.x(), firstPoint.y() }, firstPoint, secondPoint, { end.x(), secondPoint.y() }
    };
    // Over the terminal the preview is the wire as it will be; the old one is still there.
    hover(end);
    QCOMPARE(preview(), QPolygonF(QList<QPointF>{ start } + points + QList<QPointF>{ end }));
    QVERIFY(routesByEnds() == before);
    const QPolygonF shown = preview();
    clickTerminal(To);

    Wire expected = old;
    expected.points = points;
    expected.startedAutomatic = true;
    QList<Wire> wiresAfter = wires;
    wiresAfter[wires.indexOf(old)] = expected;
    QCOMPARE(project.wires(), wiresAfter);
    QCOMPARE(wireItem(old.id)->route(), shown);
    QCOMPARE(scene->selectedWireId(), old.id);
    QCOMPARE(scene->selectedItems().size(), 1);
    QVERIFY(scene->wireStart().isEmpty());
    QVERIFY(preview().isEmpty());
    QVERIFY(scene->isHandMode());
    QCOMPARE(message(), StartHint);
    checkDots();
    QCOMPARE(stack.count(), 1);
    const QMap<QString, QPolygonF> after = routesByEnds();

    pressUndo();
    QCOMPARE(project.wires(), wires);
    QVERIFY(routesByEnds() == before);
    stack.redo();
    QCOMPARE(project.wires(), wiresAfter);
    QVERIFY(routesByEnds() == after);
}

// Along its present line a wire is in nobody's way, so nothing else moves. Each gets one more
// point on its longest line, as without any change there would be nothing to do.
void TestHandWires::drawingOverMovesOnlyWhatIsInTheWay(bool house)
{
    addPanel(house);
    clickToolButton("handAction");
    Project &project = window->project();
    QUndoStack &stack = window->undoStack();
    const QMap<QString, QPolygonF> before = routesByEnds();
    int drawn = 0, others = 0;
    for (const QString &id : wireIds()) {
        const Wire wire = *project.wire(id);
        const QPolygonF route = wireItem(id)->route();
        qsizetype longest = 1;
        for (qsizetype i = 2; i < route.size(); ++i) {
            if (QLineF(route[i - 1], route[i]).length()
                > QLineF(route[longest - 1], route[longest]).length())
                longest = i;
        }
        const auto [from, to] = scene->handEnds(wire.from, wire.to);
        const auto added = withPoint(from, scene->wirePoints(id), to,
                                     (route[longest - 1] + route[longest]) / 2, scene->laneX());
        if (!added)
            QFAIL(qPrintable(id));
        const QList<QPointF> &points = *added;
        Wire expected = wire;
        expected.points = points;
        expected.startedAutomatic = true;
        const bool toLoad
                = project.load(terminalObject(wire.from)) || project.load(terminalObject(wire.to));
        const bool byMouse = clicked(wire.from, points, wire.to) == points;
        QVERIFY2(byMouse || house || !toLoad, qPrintable(id));
        if (byMouse) {
            ++drawn;
            clickTerminal(wire.from);
            for (const QPointF &point : points)
                clickPlace(point);
            clickTerminal(wire.to);
        } else {
            stack.push(new UpdateWireCommand(project, expected));
        }
        QCOMPARE(stack.count(), 1);
        QVERIFY2(*project.wire(id) == expected, qPrintable(id));
        QCOMPARE(wireItem(id)->route(), route);
        const int count = differing(before, routesByEnds(), endsKey(wire));
        others += count;
        QVERIFY2(count == 0, qPrintable(u"%1 moved %2 others"_s.arg(id).arg(count)));
        stack.undo();
        stack.clear();
    }
    QVERIFY(routesByEnds() == before);
    qInfo("%d of %d wires drawn over by mouse, %d others moved", drawn, int(before.size()), others);
}

// The points are kept in the wire's own order, whichever end it is drawn from.
void TestHandWires::drawingOverFromTheOtherEnd()
{
    showPoints();
    const QString id = wireBetween(From, To);
    const Wire old = *window->project().wire(id);
    const QPointF start = scene->terminalPos(From);
    const QPointF end = scene->terminalPos(To);
    const QPointF upper = leftOfPanel(0, start.y() + 18);
    const QPointF lower = leftOfPanel(0, end.y() - 18);
    const QPointF upperPoint = snapped(upper);
    const QPointF lowerPoint = snapped(lower);
    clickTerminal(To);
    clickPlace(lower);
    clickPlace(upper);
    hover(start);
    QPolygonF shown = preview();
    QVERIFY(saveScreenshot(*window, u"f20"_s, u"drawn-over"_s));
    clickTerminal(From);

    Wire expected = old;
    expected.points = {
        { start.x(), upperPoint.y() }, upperPoint, lowerPoint, { end.x(), lowerPoint.y() }
    };
    expected.startedAutomatic = true;
    QCOMPARE(expected.from, From);
    QVERIFY(*window->project().wire(id) == expected);
    const QPolygonF route = wireItem(id)->route();
    QCOMPARE(route, QPolygonF(QList<QPointF>{ start } + *expected.points + QList<QPointF>{ end }));
    if (shown.first() != start)
        std::reverse(shown.begin(), shown.end());
    QCOMPARE(shown, route);
}

// A wire that never had a place in the automatic layout gets none.
void TestHandWires::drawingOverAHandDrawnWire()
{
    startDrawing();
    QUndoStack &stack = window->undoStack();
    clickTerminal(From);
    clickTerminal(To);
    const Wire first = window->project().wires().last();
    QCOMPARE(drawnPoints(), joined({}));
    QVERIFY(!first.startedAutomatic);
    QCOMPARE(stack.count(), 1);

    const QPointF place = leftOfPanel(0, scene->terminalPos(From).y() + 18);
    const QPointF point = snapped(place);
    Wire expected = first;
    expected.points = joined({ point });
    QVERIFY(expected.points != first.points);
    // The second time there is nothing new to keep.
    for (int i = 0; i < 2; ++i) {
        scene->clearSelection();
        clickTerminal(From);
        clickPlace(place);
        clickTerminal(To);
        QVERIFY(window->project().wires().last() == expected);
        QCOMPARE(stack.count(), 2);
        QCOMPARE(scene->selectedWireId(), first.id);
        QVERIFY(scene->wireStart().isEmpty());
        QCOMPARE(message(), StartHint);
    }
    QCOMPARE(window->project().wires().size(), 29);
}

void TestHandWires::drawingOverAtFullTerminals()
{
    showPoints();
    Project &project = window->project();
    const QString hole = u"nbar:2"_s, lamp = u"l1:N"_s;
    QCOMPARE(project.placesUsed(hole), 1);
    QCOMPARE(project.wireCapacity(hole), 1);
    QCOMPARE(project.placesUsed(lamp), 2);
    QCOMPARE(project.wireCapacity(lamp), 2);
    const QString id = wireBetween(hole, lamp);
    // Round the left; the wire starts at the hole.
    const QPointF start = scene->terminalPos(hole);
    const QPointF end = scene->terminalPos(lamp);
    const QPointF first = leftOfPanel(0, start.y() - 18);
    const QPointF second = leftOfPanel(0, end.y() - 18);
    const QPointF firstPoint = snapped(first);
    const QPointF secondPoint = snapped(second);
    const QList<QPointF> points{
        { start.x(), firstPoint.y() }, firstPoint, secondPoint, { end.x(), secondPoint.y() }
    };
    for (const bool fromHole : { true, false }) {
        clickTerminal(fromHole ? hole : lamp);
        QCOMPARE(scene->wireStart(), fromHole ? hole : lamp);
        QCOMPARE(message(), DrawHint);
        clickPlace(fromHole ? first : second);
        clickPlace(fromHole ? second : first);
        clickTerminal(fromHole ? lamp : hole);
        QVERIFY(scene->wireStart().isEmpty());
        QCOMPARE(message(), StartHint);
        QCOMPARE(project.wires().size(), 29);
        QCOMPARE(window->undoStack().count(), 1);
        QCOMPARE(storedPoints(id), points);
        window->undoStack().undo();
        window->undoStack().clear();
        QVERIFY(!project.wire(id)->points);
    }
}

// A terminal under a comb busbar is full with one wire.
void TestHandWires::drawingOverUnderACombBusbar()
{
    Project &project = window->project();
    for (int module : { 4, 5 })
        project.addDevice(deviceFromPreset(preset(u"breaker-1p-c16"_s), 0, module));
    QVERIFY(!project.addBusbar(Busbar{ {}, u"comb-1p"_s, 0, 4, 2 }).isEmpty());
    const QString supply = u"supply:L"_s, comb = u"d1:1"_s;
    const QString id = project.addWire(Wire{ {}, supply, comb, 10 });
    QVERIFY(!id.isEmpty());
    QCOMPARE(project.placesUsed(comb), project.wireCapacity(comb));
    canvas->fitToPanel();
    clickToolButton("handAction");
    const QPointF place = (scene->terminalPos(supply) + scene->terminalPos(comb)) / 2;

    clickTerminal(comb);
    QCOMPARE(scene->wireStart(), comb);
    clickPlace(place);
    clickTerminal(u"d2:2"_s);
    QCOMPARE(message(), u"This terminal already holds the comb busbar and a wire."_s);
    QCOMPARE(scene->wireStart(), comb);
    clickTerminal(supply);
    QCOMPARE(project.wires().size(), 1);
    QVERIFY(!storedPoints(id).isEmpty());

    window->undoStack().undo();
    clickTerminal(supply);
    clickPlace(place);
    clickTerminal(comb);
    QCOMPARE(project.wires().size(), 1);
    QVERIFY(!storedPoints(id).isEmpty());
}

void TestHandWires::fullStartRefusesAnotherWire()
{
    showPoints();
    const QList<Wire> wires = window->project().wires();
    const QString hole = u"nbar:2"_s, lamp = u"l1:N"_s;
    const QPointF first = leftOfPanel(0, scene->terminalPos(hole).y() - 18);
    const QPointF second = leftOfPanel(0, scene->terminalPos(lamp).y() - 18);
    clickTerminal(hole);
    clickPlace(first);
    clickPlace(second);
    // The hint names the terminal that is full, of two the second.
    clickTerminal(u"d5:2"_s);
    QCOMPARE(message(), u"This bar hole already has a wire."_s);
    QCOMPARE(scene->wireStart(), hole);
    clickTerminal(u"d4:1"_s);
    QCOMPARE(message(), u"This terminal already has two wires."_s);
    QCOMPARE(scene->wireStart(), hole);
    QCOMPARE(window->project().wires(), wires);
    QCOMPARE(window->undoStack().count(), 0);

    clickTerminal(lamp);
    const QList<QPointF> stored = storedPoints(wireBetween(hole, lamp));
    QVERIFY(stored.contains(snapped(first)) && stored.contains(snapped(second)));
}

void TestHandWires::lockedWiresArentDrawnOver()
{
    showPoints();
    LockedWires gate;
    window->setActionGate(&gate);
    const QList<Wire> wires = window->project().wires();
    clickTerminal(From);
    clickPlace(leftOfPanel(0, scene->terminalPos(From).y() + 18));
    clickTerminal(To);
    QCOMPARE(message(), u"Locked"_s);
    QCOMPARE(window->project().wires(), wires);
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(scene->wireStart(), From);
    window->setActionGate(nullptr);
}

void TestHandWires::terminalsAreRedOnlyWhereAClickIsRefused()
{
    showPoints();
    const QString hole = u"nbar:2"_s, lamp = u"l1:N"_s, full = u"d4:1"_s, spare = u"d5:2"_s;
    const QColor good = Theme::selectionColor();
    const QColor refused = Theme::refusedColor();
    // Any wire may be drawn over, so a wire may start anywhere.
    for (const QString &terminal : { hole, lamp, full, spare })
        QCOMPARE(ringOn(terminal), good);

    clickTerminal(From);
    QCOMPARE(ringOn(full), refused);
    QCOMPARE(ringOn(hole), refused);
    QCOMPARE(ringOn(spare), good);
    QCOMPARE(ringOn(To), good); // full too, but joined to the start
    QCOMPARE(ringOn(From), good);
    pressEscape();

    clickTerminal(hole);
    QCOMPARE(ringOn(full), refused);
    QCOMPARE(ringOn(spare), refused);
    QCOMPARE(ringOn(lamp), good);
    QCOMPARE(ringOn(hole), good); // a click there drops the wire

    clickToolButton("wireAction");
    QCOMPARE(ringOn(full), refused);
    QCOMPARE(ringOn(spare), good);
}

QTEST_MAIN(TestHandWires)
#include "tst_handwires.moc"
