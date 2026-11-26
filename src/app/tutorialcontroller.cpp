// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/tutorialcontroller.h"

#include "app/editorscene.h"
#include "app/tutorialpanel.h"
#include "app/tutorialtext.h"
#include "core/tutorial.h"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QUndoStack>

namespace {
QString tutorialText(const QString &source)
{
    return QCoreApplication::translate("Tutorial", source.toUtf8().constData());
}
} // namespace

TutorialController::TutorialController(const TutorialParts &parts, QObject *parent)
    : QObject(parent)
    , m_parts(parts)
    , m_tutorial(new Tutorial(embeddedTutorial(), parts.project, parts.simulation, this))
{
    connect(m_tutorial, &Tutorial::progressed, this, &TutorialController::refresh);
    connect(&parts.pauseAction, &QAction::toggled, this, &TutorialController::refresh);
    connect(&parts.scene, &EditorScene::wireModeChanged, this, &TutorialController::refresh);
    connect(&parts.sectionCombo, &QComboBox::currentIndexChanged, this,
            &TutorialController::refresh);
    connect(&parts.panel, &TutorialPanel::backClicked, this,
            [this] { start(m_tutorial->step() - 1); });
    connect(&parts.panel, &TutorialPanel::nextClicked, this, &TutorialController::next);
    connect(&parts.panel, &TutorialPanel::skipClicked, this, &TutorialController::skipRequested);
    connect(&parts.panel, &TutorialPanel::saveClicked, this, &TutorialController::saveRequested);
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
    return result.isEmpty()
            ? QCoreApplication::translate("TutorialText", "Done. Press Next to go on.")
            : tutorialText(result);
}

// Asked silently on every drag move too, so it changes nothing but a PlaceLoad's position.
QString TutorialController::refusal(UserAction &action)
{
    return refusalText(m_tutorial->check(action), instruction());
}

void TutorialController::refresh()
{
    const int step = m_tutorial->step();
    const qsizetype count = m_tutorial->steps().size();
    const TutorialStep &current = m_tutorial->steps().at(step);
    m_parts.panel.setStep(step, static_cast<int>(count), tutorialText(current.title),
                          tutorialText(current.text), instruction(), step == count - 1);
}

// Next does what is left of a step first, so that its result is seen, and goes on after.
void TutorialController::next()
{
    const int step = m_tutorial->step();
    if (step == m_tutorial->steps().size() - 1)
        emit finishRequested();
    else if (!m_tutorial->isStepDone())
        m_tutorial->finishStep();
    else
        start(step + 1);
}
