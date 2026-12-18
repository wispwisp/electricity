// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/mainwindow.h"
#include "app/panelprint.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/project.h"
#include "editorhelpers.h"
#include "housepanel.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QDate>
#include <QMap>
#include <QMenu>
#include <QTest>
#include <QToolBar>

#include <algorithm>
#include <memory>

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

// Whether the route's segment i is the one at its end, which lies on that terminal.
bool isStubAt(const QPolygonF &route, qsizetype i, QPointF end)
{
    return (i == 1 && route.first() == end) || (i == route.size() - 1 && route.last() == end);
}

// Two wires running along the same line. Only the segments at a terminal both are on may: they
// leave it together.
bool routesOverlap(const QPolygonF &a, const QPolygonF &b)
{
    for (qsizetype i = 1; i < a.size(); ++i) {
        const QRectF s = QRectF(a[i - 1], a[i]).normalized();
        for (qsizetype j = 1; j < b.size(); ++j) {
            const auto stubsAt
                    = [&](QPointF end) { return isStubAt(a, i, end) && isStubAt(b, j, end); };
            if (stubsAt(a.first()) || stubsAt(a.last()))
                continue;
            const QRectF t = QRectF(b[j - 1], b[j]).normalized();
            const bool sameRow = s.height() == 0 && t.height() == 0 && s.top() == t.top()
                    && std::min(s.right(), t.right()) > std::max(s.left(), t.left());
            const bool sameColumn = s.width() == 0 && t.width() == 0 && s.left() == t.left()
                    && std::min(s.bottom(), t.bottom()) > std::max(s.top(), t.top());
            if (sameRow || sameColumn)
                return true;
        }
    }
    return false;
}

}

class TestRouting : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void tutorialPanelRoutes();
    void housePanelRoutes();
    void tutorialPanelWiresDontOverlap();
    void housePanelWiresDontOverlap();
    void shortJumpersStayShort();
    void layoutSpeed();
    void editsThatMoveNothingKeepTheRoutes();
    void newLoadMovesWiresOutOfItsWay();
    void redrawnWireLeavesThePictureAlone();
    void fitShowsWiresOutsideThePanel();

private:
    [[nodiscard]] WireItem *wireItem(const QString &id) const;
    [[nodiscard]] QString wireBetween(const QString &a, const QString &b) const;
    [[nodiscard]] QMap<QString, QPolygonF> routesByEnds() const;
    void checkRoutes();
    void checkNoOverlaps();
    void clickWireButton();
    void clickTerminal(const QString &id);
    void clickWire(const QString &id);

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
};

WireItem *TestRouting::wireItem(const QString &id) const
{
    return dynamic_cast<WireItem *>(sceneItem(scene, id));
}

QString TestRouting::wireBetween(const QString &a, const QString &b) const
{
    for (const Wire &w : window->project().wires()) {
        if ((w.from == a && w.to == b) || (w.from == b && w.to == a))
            return w.id;
    }
    return {};
}

QMap<QString, QPolygonF> TestRouting::routesByEnds() const
{
    QMap<QString, QPolygonF> routes;
    for (const Wire &wire : window->project().wires()) {
        QPolygonF route = wireItem(wire.id)->route();
        QString a = wire.from;
        QString b = wire.to;
        if (b < a) {
            std::swap(a, b);
            std::reverse(route.begin(), route.end());
        }
        routes.insert(a + u'|' + b, route);
    }
    return routes;
}

void TestRouting::checkRoutes()
{
    const Project &project = window->project();
    for (const Wire &wire : project.wires()) {
        const QPolygonF route = wireItem(wire.id)->route();
        QVERIFY2(orthogonal(route), qPrintable(wire.id));
        QCOMPARE(route.first(), scene->terminalPos(wire.from));
        QCOMPARE(route.last(), scene->terminalPos(wire.to));
        for (const PlacedDevice &device : project.devices())
            QVERIFY2(!crossesInside(route,
                                    scene->slotRect(device.row, device.module,
                                                    project.moduleWidth(device))),
                     qPrintable(wire.id + u" crosses "_s + device.id));
        QVERIFY2(!crossesInside(route, sceneItem(scene, u"supply"_s)->sceneBoundingRect()),
                 qPrintable(wire.id));
        for (const PlacedLoad &load : project.loads())
            if (load.socket.isEmpty())
                QVERIFY2(!crossesInside(route, project.loadOutline(load)),
                         qPrintable(wire.id + u" crosses "_s + load.id));
    }
}

QString points(const QPolygonF &route)
{
    QStringList parts;
    for (const QPointF &p : route)
        parts << u"(%1,%2)"_s.arg(p.x()).arg(p.y());
    return parts.join(u' ');
}

void TestRouting::checkNoOverlaps()
{
    const Project &project = window->project();
    for (const Wire &wire : project.wires()) {
        const QPolygonF route = wireItem(wire.id)->route();
        for (const Wire &other : project.wires()) {
            if (other.id == wire.id)
                continue;
            const QPolygonF otherRoute = wireItem(other.id)->route();
            QVERIFY2(!routesOverlap(route, otherRoute),
                     qPrintable(wire.id + u' ' + points(route) + u" on "_s + other.id + u' '
                                + points(otherRoute)));
        }
    }
}

void TestRouting::clickWireButton()
{
    auto *toolbar = window->findChild<QToolBar *>(u"editToolBar"_s);
    QVERIFY(toolbar);
    auto *action = window->findChild<QAction *>(u"wireAction"_s);
    QVERIFY(action);
    QWidget *button = toolbar->widgetForAction(action);
    QVERIFY(button);
    QTest::mouseClick(button, Qt::LeftButton);
}

void TestRouting::clickTerminal(const QString &id)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->terminalPos(id)));
}

// Clicks the midpoint of the longest segment that no other wire covers.
void TestRouting::clickWire(const QString &id)
{
    WireItem *item = wireItem(id);
    QVERIFY(item);
    const QPolygonF route = item->route();
    QList<QLineF> segments;
    for (qsizetype i = 1; i < route.size(); ++i)
        segments << QLineF(route[i - 1], route[i]);
    std::ranges::stable_sort(segments, std::ranges::greater{}, &QLineF::length);
    for (const QLineF &segment : segments) {
        const QPoint pos = viewportPoint(canvas, segment.center());
        if (!canvas->viewport()->rect().contains(pos))
            continue;
        // The pixel the view hit-tests a click with.
        const QRectF pixel = canvas->mapToScene(QRect(pos, QSize(1, 1))).boundingRect();
        QStringList wires;
        for (QGraphicsItem *hit : scene->items(pixel)) {
            if (dynamic_cast<WireItem *>(hit))
                wires << hit->data(0).toString();
        }
        if (wires == QStringList{ id }) {
            QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, pos);
            return;
        }
    }
    QFAIL(qPrintable(id + " has no segment midpoint free of other wires"));
}

void TestRouting::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestRouting::init()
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

void TestRouting::cleanup()
{
    window.reset();
    Theme::apply(Theme::Mode::Dark);
}

void TestRouting::tutorialPanelRoutes()
{
    Project &project = window->project();
    addRelayTutorialPanel(project);
    addTutorialLoads(project);
    canvas->fitToPanel();
    checkRoutes();
    QVERIFY(saveScreenshot(*window, u"f19"_s, u"tutorial-panel"_s));
    QCOMPARE(PanelPrint(project, u"F19"_s, QDate(2026, 12, 17))
                     .writePng(QStringLiteral(SCREENSHOT_DIR "/f19-tutorial-printout.png")),
             QString());
}

void TestRouting::housePanelRoutes()
{
    Project &project = window->project();
    addHousePanel(project);
    canvas->fitToPanel();
    checkRoutes();
    QVERIFY(saveScreenshot(*window, u"f19"_s, u"house-panel"_s));
    QCOMPARE(PanelPrint(project, u"F19"_s, QDate(2026, 12, 17))
                     .writePng(QStringLiteral(SCREENSHOT_DIR "/f19-house-printout.png")),
             QString());
}

void TestRouting::tutorialPanelWiresDontOverlap()
{
    Project &project = window->project();
    addRelayTutorialPanel(project);
    addTutorialLoads(project);
    canvas->fitToPanel();
    checkNoOverlaps();
}

void TestRouting::housePanelWiresDontOverlap()
{
    addHousePanel(window->project());
    canvas->fitToPanel();
    checkNoOverlaps();
}

void TestRouting::shortJumpersStayShort()
{
    Project &project = window->project();
    addRelayTutorialPanel(project);
    addTutorialLoads(project);
    for (const auto &[a, b] :
         { std::pair(u"d3:1"_s, u"d4:1"_s), std::pair(u"d4:1"_s, u"d5:1"_s) }) {
        const QString id = wireBetween(a, b);
        QVERIFY(!id.isEmpty());
        const QPolygonF route = wireItem(id)->route();
        const qreal terminals = scene->terminalPos(a).y();
        QCOMPARE(scene->terminalPos(b).y(), terminals);
        for (const QPointF &p : route)
            QVERIFY2(p.y() >= terminals - 36 && p.y() <= terminals, qPrintable(points(route)));
    }
}

void TestRouting::layoutSpeed()
{
    Project &project = window->project();
    addHousePanel(project);
    // Adding a wire and removing it: two changes that route every wire.
    const QString from = u"nbar:12"_s, to = u"l10:N"_s;
    const Wire wire{ {}, from, to, 2.5, project.conductorFor(from, to) };
    QBENCHMARK
    {
        const QString id = project.addWire(wire);
        QVERIFY(!id.isEmpty());
        QVERIFY(project.removeWire(id));
    }
}

// Routing again would give an equal route in a new list, so a route that still shares its points
// with the copy taken before the edit was not routed again.
void TestRouting::editsThatMoveNothingKeepTheRoutes()
{
    Project &project = window->project();
    addRelayTutorialPanel(project);
    addTutorialLoads(project);
    const QString id = wireBetween(u"d3:2"_s, u"l1:L"_s);
    QVERIFY(!id.isEmpty());
    const QPolygonF before = wireItem(id)->route();

    QVERIFY(project.setCableLength(id, 16));
    QCOMPARE(wireItem(id)->route().constData(), before.constData());

    Wire wire = *project.wire(id);
    wire.section = 2.5;
    QVERIFY(project.updateWire(wire));
    QCOMPARE(wireItem(id)->route().constData(), before.constData());

    PlacedLoad lamp = *project.load(u"l1"_s);
    lamp.power += 40;
    QVERIFY(project.updateLoad(lamp));
    QCOMPARE(wireItem(id)->route().constData(), before.constData());
}

// No wire is added or changes its ends: only what the wires go around changes.
void TestRouting::newLoadMovesWiresOutOfItsWay()
{
    Project &project = window->project();
    addRelayTutorialPanel(project);
    addTutorialLoads(project);
    // The supply PE comes down just left of the enclosure.
    const QPolygonF before = wireItem(wireBetween(u"supply:PE"_s, u"pebar:1"_s))->route();
    const QString id = project.addLoad(
            loadFromType(*project.catalog().loadType(u"ceiling-lamp"_s), { -40.5, 90 }));
    QVERIFY(!id.isEmpty());
    QVERIFY2(crossesInside(before, project.loadOutline(*project.load(id))),
             qPrintable(points(before)));
    checkRoutes();
}

void TestRouting::redrawnWireLeavesThePictureAlone()
{
    Project &project = window->project();
    addRelayTutorialPanel(project);
    addTutorialLoads(project);
    canvas->fitToPanel();
    const QMap<QString, QPolygonF> before = routesByEnds();

    const QString id = wireBetween(u"d1:2"_s, u"d6:1"_s);
    QVERIFY(!id.isEmpty());
    clickWire(id);
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(wireBetween(u"d1:2"_s, u"d6:1"_s).isEmpty());

    clickWireButton();
    clickTerminal(u"d6:1"_s);
    clickTerminal(u"d1:2"_s);
    QVERIFY(!wireBetween(u"d1:2"_s, u"d6:1"_s).isEmpty());
    QCOMPARE(routesByEnds(), before);
    QVERIFY(saveScreenshot(*window, u"f19"_s, u"redrawn"_s));

    QTest::keyClick(canvas, Qt::Key_Escape);
    QTest::keyClick(canvas, Qt::Key_Z, Qt::ControlModifier);
    QTest::keyClick(canvas, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(wireBetween(u"d1:2"_s, u"d6:1"_s), id);
    QCOMPARE(routesByEnds(), before);
}

void TestRouting::fitShowsWiresOutsideThePanel()
{
    Project &project = window->project();
    addRelayTutorialPanel(project);
    const QRectF panel = scene->panelRect();
    // A lamp above and left of everything: its wire comes in from above, outside the old frame.
    const QPointF topLeft(std::floor(panel.left() / 4.5) * 4.5 - 90,
                          std::floor(panel.top() / 4.5) * 4.5 - 63);
    const QString lamp = project.addLoad(
            loadFromType(*project.catalog().loadType(u"ceiling-lamp"_s), topLeft));
    QVERIFY(!lamp.isEmpty());
    canvas->fitToPanel();
    clickWireButton();
    clickTerminal(u"d3:2"_s);
    clickTerminal(lamp + u":L"_s);
    QVERIFY(!wireBetween(u"d3:2"_s, lamp + u":L"_s).isEmpty());
    QTest::keyClick(canvas, Qt::Key_Escape);
    auto *viewMenu = window->findChild<QMenu *>(u"viewMenu"_s);
    clickMenuBarItem(*window, viewMenu);
    clickMenuItem(viewMenu, window->findChild<QAction *>(u"fitAction"_s));
    for (const Wire &wire : project.wires()) {
        const QRectF rect = wireItem(wire.id)->sceneBoundingRect();
        QVERIFY2(scene->panelRect().contains(rect), qPrintable(wire.id));
        QVERIFY2(fullyVisible(canvas, rect), qPrintable(wire.id));
    }
    QVERIFY(saveScreenshot(*window, u"f19"_s, u"fit"_s));
}

QTEST_MAIN(TestRouting)
#include "tst_routing.moc"
