// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/language.h"
#include "app/theme.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace Settings {

// Unknown or missing values count as not saved.
std::optional<Language> savedLanguage();
void saveLanguage(Language language);
// Dark when unset or unknown.
Theme::Mode savedTheme();
void saveTheme(Theme::Mode mode);
// True when unset.
bool savedShowCurrents();
void saveShowCurrents(bool shown);
// False when unset.
bool savedEngineeringDetails();
void saveEngineeringDetails(bool shown);
// The folder of the file opened or saved last; when unset or no longer there, Documents, or home
// without Documents.
QString savedFileFolder();
void saveFileFolder(const QString &folder);
// Absolute paths, the newest first; empty when unset.
QStringList savedRecentFiles();
void saveRecentFiles(const QStringList &files);
// The step the tutorial was on, 0-based, while it runs; none when it isn't running.
std::optional<int> savedTutorialStep();
void saveTutorialStep(std::optional<int> step);
// The tutorial was finished or skipped once; false when unset.
bool savedTutorialEnded();
void saveTutorialEnded(bool ended);
// The parts list's brand; "" (any brand) when unset.
QString savedPartsListBrand();
void savePartsListBrand(const QString &brand);
// The Components groups that are folded, by their catalog names; empty when unset.
QStringList savedFoldedGroups();
void saveFoldedGroups(const QStringList &groups);

} // namespace Settings
