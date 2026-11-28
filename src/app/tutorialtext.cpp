// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/tutorialtext.h"

#include "app/editorscene.h"
#include "app/sectiontext.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/tutorial.h"

#include <QCoreApplication>

#include <algorithm>

namespace {
class TutorialText
{
    Q_DECLARE_TR_FUNCTIONS(TutorialText)
};

QString catalogText(const QString &source)
{
    return QCoreApplication::translate("Catalog", source.toUtf8().constData());
}

// Supply, N bar, PE bar, a designation, "Lamp 1" or a plug-in's catalog name.
QString objectName(const Tutorial &tutorial, const Project &project, const QString &reference)
{
    if (reference == QLatin1String("supply"))
        return TutorialText::tr("Supply");
    if (reference == QLatin1String("nbar"))
        return TutorialText::tr("N bar");
    if (reference == QLatin1String("pebar"))
        return TutorialText::tr("PE bar");
    const QString id = tutorial.objectId(reference);
    if (const PlacedLoad *load = project.load(id)) {
        const LoadType *type = project.catalog().loadType(load->type);
        return type->plugsIn ? catalogText(type->name) : loadCaption(project, *load, *type);
    }
    return project.designation(id);
}

// "QF1 1": the object's name and the terminal's.
QString terminalText(const Tutorial &tutorial, const Project &project, const QString &reference)
{
    const qsizetype colon = reference.lastIndexOf(QLatin1Char(':'));
    return objectName(tutorial, project, reference.left(colon)) + QLatin1Char(' ')
            + reference.mid(colon + 1);
}

// The load menu's entry, in the scene's words.
QString faultEntry(Fault fault)
{
    switch (fault) {
    case Fault::ShortCircuit:
        return QCoreApplication::translate("EditorScene", "Short circuit");
    case Fault::Leakage:
        return QCoreApplication::translate("EditorScene", "Leakage");
    case Fault::EarthFault:
        return QCoreApplication::translate("EditorScene", "Earth fault");
    case Fault::None:
        break;
    }
    return QCoreApplication::translate("EditorScene", "Remove fault");
}

QString waitText(const QString &name, TutorialAction::Until until)
{
    using Until = TutorialAction::Until;
    switch (until) {
    case Until::RelayClosed:
        return TutorialText::tr("Wait: %1 switches on by itself.").arg(name);
    case Until::RelayCutOff:
    case Until::Tripped:
        return TutorialText::tr("Wait: %1 switches off by itself.").arg(name);
    case Until::SurgeOver:
        return TutorialText::tr("Wait for the surge to end.");
    case Until::Burned:
    case Until::None:
        break;
    }
    return TutorialText::tr("Wait.");
}
} // namespace

QString instructionText(const Tutorial &tutorial, const Project &project,
                        const TutorialAction &action, const EditorState &state)
{
    using Kind = TutorialAction::Kind;
    const auto name
            = [&](const QString &reference) { return objectName(tutorial, project, reference); };
    const auto terminal
            = [&](const QString &reference) { return terminalText(tutorial, project, reference); };
    switch (action.kind) {
    case Kind::PlaceDevice: {
        const auto preset
                = std::ranges::find(project.catalog().presets, action.preset, &Preset::id);
        return TutorialText::tr("Drag %1 onto the ringed place.").arg(catalogText(preset->name));
    }
    case Kind::PlaceLoad:
        return TutorialText::tr("Drag %1 onto the ringed place.")
                .arg(catalogText(project.catalog().loadType(action.loadType)->name));
    case Kind::Plug:
        return TutorialText::tr("Drag %1 onto %2.")
                .arg(catalogText(project.catalog().loadType(action.loadType)->name),
                     name(action.target));
    case Kind::Wire:
        if (!state.wireMode)
            return TutorialText::tr("Turn on the Wire tool.");
        if (!qFuzzyCompare(state.section, action.section))
            return TutorialText::tr("Choose %1 in the toolbar.").arg(sectionText(action.section));
        return TutorialText::tr("Click %1, then %2.")
                .arg(terminal(action.from), terminal(action.to));
    case Kind::DeleteWire:
        return TutorialText::tr("Select the wire from %1 to %2 and press Delete.")
                .arg(terminal(action.from), terminal(action.to));
    case Kind::Switch: {
        const QString target = name(action.target);
        if (project.device(tutorial.objectId(action.target))) {
            return (action.on ? TutorialText::tr("Switch on %1: click its handle.")
                              : TutorialText::tr("Switch off %1: click its handle."))
                    .arg(target);
        }
        return (action.on ? TutorialText::tr("Switch on %1: click its button.")
                          : TutorialText::tr("Switch off %1: click its button."))
                .arg(target);
    }
    case Kind::SetFault:
        return TutorialText::tr("Right-click %1, then choose %2.")
                .arg(name(action.target), faultEntry(action.fault));
    case Kind::Replace:
        return TutorialText::tr("Right-click %1, then choose %2.")
                .arg(name(action.target), QCoreApplication::translate("EditorScene", "Replace"));
    case Kind::Surge:
        return TutorialText::tr("Press %1.")
                .arg(QCoreApplication::translate("MainWindow", "Voltage surge"));
    case Kind::Wait: {
        const QString text = waitText(name(action.target), action.until);
        return state.paused
                ? text + QLatin1Char(' ') + TutorialText::tr("Time is paused: press ×10.")
                : text;
    }
    case Kind::OpenPartsList:
        return TutorialText::tr("Open the parts list.");
    case Kind::Save:
        break;
    }
    return TutorialText::tr("Save the project.");
}

QString refusalText(const Refusal &refusal, const QString &instruction)
{
    using Reason = Refusal::Reason;
    switch (refusal.reason) {
    case Reason::None:
        break;
    case Reason::NotNow:
        return TutorialText::tr("Not now: %1").arg(instruction);
    case Reason::Locked:
        return TutorialText::tr("Not during the tutorial: finish or skip it first.");
    case Reason::WrongPlace:
        return TutorialText::tr("Put it on the ringed place.");
    case Reason::WrongTerminal:
        return TutorialText::tr("Click one of the ringed terminals.");
    case Reason::WrongSection:
        return TutorialText::tr("Choose %1 first.").arg(sectionText(refusal.section));
    }
    return {};
}
