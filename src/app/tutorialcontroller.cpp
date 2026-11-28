// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/tutorialcontroller.h"

#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/palettewidget.h"
#include "app/ringoverlay.h"
#include "app/sceneitems.h"
#include "app/tutorialpanel.h"
#include "app/tutorialtext.h"
#include "core/tutorial.h"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QPushButton>
#include <QUndoStack>

#include <algorithm>

namespace {
constexpr qreal kTerminalRingSize = 12; // scene units, around a terminal

QString tutorialText(const QString &source)
{
    return QCoreApplication::translate("Tutorial", source.toUtf8().constData());
}

QString doneText()
{
    return QCoreApplication::translate("TutorialText", "Done. Press Next to go on.");
}
} // namespace

TutorialController::TutorialController(const TutorialParts &parts, QObject *parent)
    : QObject(parent)
    , m_parts(parts)
    , m_tutorial(new Tutorial(embeddedTutorial(), parts.project, parts.simulation, this))
    , m_ringScene(&parts.scene)
    , m_overlay(new RingOverlay(parts.palette.window()))
{
    connect(m_tutorial, &Tutorial::progressed, this, &TutorialController::refresh);
    connect(&parts.pauseAction, &QAction::toggled, this, &TutorialController::refresh);
    connect(&parts.scene, &EditorScene::wireModeChanged, this,
            &TutorialController::wireToolSwitched);
    connect(&parts.sectionCombo, &QComboBox::currentIndexChanged, this,
            &TutorialController::refresh);
    connect(&parts.panel, &TutorialPanel::backClicked, this,
            [this] { start(m_tutorial->step() - 1); });
    connect(&parts.panel, &TutorialPanel::nextClicked, this, &TutorialController::next);
    connect(&parts.panel, &TutorialPanel::skipClicked, this, &TutorialController::skipRequested);
    connect(&parts.panel, &TutorialPanel::saveClicked, this, &TutorialController::saveRequested);
    connect(&parts.panel, &TutorialPanel::partsListClicked, this,
            &TutorialController::partsListRequested);
}

// The window deletes its scene before its children.
TutorialController::~TutorialController()
{
    if (m_ringScene) {
        qDeleteAll(m_rings);
        keepInView({});
    }
    delete m_overlay;
}

// goTo() shows the step through progressed().
void TutorialController::start(int step)
{
    emit rebuilding();
    m_tutorial->goTo(step);
    m_parts.undoStack.clear();
    emit stepChanged(step);
}

Tutorial &TutorialController::tutorial()
{
    return *m_tutorial;
}

QString TutorialController::instruction() const
{
    if (const TutorialAction *action = m_tutorial->nextAction()) {
        const EditorState state{ .wireMode = m_parts.scene.isWireMode(),
                                 .section = m_parts.sectionCombo.currentData().toDouble(),
                                 .paused = m_parts.pauseAction.isChecked() };
        return instructionText(*m_tutorial, m_parts.project, *action, state);
    }
    const QString &result = m_tutorial->steps().at(m_tutorial->step()).result;
    return result.isEmpty() ? doneText() : tutorialText(result);
}

// Asked silently on every drag move too, so it changes nothing but a PlaceLoad's position. On a
// done step it points at Next rather than repeating the result.
QString TutorialController::refusal(UserAction &action)
{
    return refusalText(m_tutorial->check(action),
                       m_tutorial->isStepDone() ? doneText() : instruction());
}

RingTargets TutorialController::ringTargets() const
{
    using Kind = TutorialAction::Kind;
    const TutorialAction *action = m_tutorial->nextAction();
    RingTargets targets;
    // From the surge on, the whole panel stays in view: what burns and what is spared is seen.
    if (surgeShown())
        targets.view = m_parts.scene.panelRect();
    if (!action) {
        targets.widgets = { m_parts.panel.nextButton() };
        return targets;
    }
    const EditorScene &scene = m_parts.scene;
    switch (action->kind) {
    case Kind::PlaceDevice: {
        const auto preset
                = std::ranges::find(m_parts.project.catalog().presets, action->preset, &Preset::id);
        const int modules
                = m_parts.project.moduleWidth(deviceFromPreset(*preset, 0, action->module));
        targets.scene = { scene.slotRect(0, action->module, modules) };
        targets.paletteId = action->preset;
        break;
    }
    case Kind::PlaceLoad:
        targets.scene = { m_tutorial->spotArea(*action) };
        targets.paletteId = action->loadType;
        break;
    case Kind::Plug: {
        const QString socket = m_tutorial->objectId(action->target);
        targets.scene = { scene.itemSceneRect(socket) };
        targets.paletteId = action->loadType;
        // with its plug places, where the appliance will hang
        if (const PlacedLoad *load = m_parts.project.load(socket))
            targets.view = m_parts.project.loadOutline(*load);
        break;
    }
    case Kind::Wire:
        if (!scene.isWireMode())
            targets.widgets = { &m_parts.wireButton };
        else if (!qFuzzyCompare(m_parts.sectionCombo.currentData().toDouble(), action->section))
            targets.widgets = { &m_parts.sectionCombo };
        else
            targets.scene = { terminalRing(action->from), terminalRing(action->to) };
        break;
    case Kind::DeleteWire: // the ends: the route's bounds would enclose other wires and devices
        targets.scene = { terminalRing(action->from), terminalRing(action->to) };
        break;
    case Kind::Switch:
        targets.scene = { scene.switchSceneRect(m_tutorial->objectId(action->target)) };
        break;
    case Kind::SetFault:
    case Kind::Replace:
        targets.scene = { scene.itemSceneRect(m_tutorial->objectId(action->target)) };
        break;
    case Kind::Surge:
        targets.widgets = { &m_parts.surgeButton };
        break;
    case Kind::Save:
        targets.widgets = { m_parts.panel.saveButton() };
        break;
    case Kind::OpenPartsList:
        targets.widgets = { m_parts.panel.partsListButton() };
        break;
    case Kind::Wait:
        break;
    }
    targets.scene.removeIf([](const QRectF &rect) { return rect.isEmpty(); });
    return targets;
}

QRectF TutorialController::terminalRing(const QString &terminal) const
{
    const QPointF centre = m_parts.scene.terminalPos(m_tutorial->terminalId(terminal));
    return { centre - QPointF(kTerminalRingSize, kTerminalRingSize) / 2,
             QSizeF(kTerminalRingSize, kTerminalRingSize) };
}

bool TutorialController::surgeShown() const
{
    const TutorialAction *next = m_tutorial->nextAction();
    for (const TutorialAction &action : m_tutorial->steps().at(m_tutorial->step()).actions) {
        if (action.kind == TutorialAction::Kind::Surge)
            return true;
        if (&action == next)
            return false;
    }
    return false;
}

// New scene targets are brought into view; the same ones again aren't, so that a learner who pans
// away isn't pulled back.
void TutorialController::layRings()
{
    const RingTargets targets = ringTargets();
    qDeleteAll(m_rings);
    m_rings.clear();
    QRectF area = targets.view;
    for (const QRectF &rect : targets.scene) {
        auto *ring = new RingItem(rect);
        m_parts.scene.addItem(ring);
        m_rings << ring;
        area |= ring->sceneBoundingRect();
    }
    if (targets.scene != m_ringRects || targets.view != m_viewRect) {
        m_ringRects = targets.scene;
        m_viewRect = targets.view;
        keepInView(area);
    }
    m_overlay->setRings(targets.widgets, &m_parts.palette, targets.paletteId);
}

void TutorialController::keepInView(const QRectF &area)
{
    for (QGraphicsView *view : m_parts.scene.views()) {
        if (auto *canvas = qobject_cast<CanvasView *>(view))
            canvas->keepInView(area);
    }
}

// The learner turned the Wire tool on while the next action isn't a wire: it goes off again, and
// the status bar says why.
void TutorialController::wireToolSwitched(bool on)
{
    const TutorialAction *action = m_tutorial->nextAction();
    if (on && action && action->kind != TutorialAction::Kind::Wire) {
        m_parts.scene.setWireMode(false); // refreshes
        emit hint(refusalText({ Refusal::Reason::NotNow }, instruction()));
        return;
    }
    refresh();
}

// Turning the Wire tool off refreshes again, through wireModeChanged().
void TutorialController::refresh()
{
    const TutorialAction *action = m_tutorial->nextAction();
    if (action && action->kind != TutorialAction::Kind::Wire)
        m_parts.scene.setWireMode(false);

    const int step = m_tutorial->step();
    const qsizetype count = m_tutorial->steps().size();
    const TutorialStep &current = m_tutorial->steps().at(step);
    m_parts.panel.setStep(step, static_cast<int>(count), tutorialText(current.title),
                          tutorialText(current.text), instruction(), step == count - 1);
    m_parts.panel.showPartsListButton(action
                                      && action->kind == TutorialAction::Kind::OpenPartsList);
    layRings();
}

// Next does what is left of a step first, so that its result is seen, and goes on after. A wire in
// progress goes, as the wires it was for are drawn; the tool stays on.
void TutorialController::next()
{
    const int step = m_tutorial->step();
    if (step == m_tutorial->steps().size() - 1) {
        emit finishRequested();
    } else if (!m_tutorial->isStepDone()) {
        const TutorialAction *action = m_tutorial->nextAction();
        if (action && action->kind == TutorialAction::Kind::OpenPartsList) {
            emit partsListRequested();
            return;
        }
        if (!m_parts.scene.wireStart().isEmpty())
            m_parts.scene.escapeWireTool();
        m_tutorial->finishStep();
    } else {
        start(step + 1);
    }
}
