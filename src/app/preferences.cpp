// Huginn Client — the native, TeamSpeak-style desktop client for the Huginn network.
// Copyright (C) 2026 Artemii Fedotov (n45037)
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as published
// by the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

#include "app/preferences.h"

#include "app/config.h"

#include <QSettings>

namespace huginn {
namespace {

QString normalizedTheme(const QString& value) {
    return value.compare(QStringLiteral("light"), Qt::CaseInsensitive) == 0
               ? QStringLiteral("light")
               : QStringLiteral("dark");
}

} // namespace

AppPreferences loadPreferences(const Config& defaults) {
    const QSettings settings;
    AppPreferences preferences;
    preferences.theme = normalizedTheme(
        settings.value(QStringLiteral("appearance/theme"), defaults.theme).toString());
    preferences.desktopNotifications =
        settings.value(QStringLiteral("notifications/desktop"), defaults.notificationsDesktop)
            .toBool();
    preferences.mentionsOnly =
        settings.value(QStringLiteral("notifications/mentions_only"), false).toBool();
    return preferences;
}

void savePreferences(const AppPreferences& preferences) {
    QSettings settings;
    settings.setValue(QStringLiteral("appearance/theme"), normalizedTheme(preferences.theme));
    settings.setValue(QStringLiteral("notifications/desktop"), preferences.desktopNotifications);
    settings.setValue(QStringLiteral("notifications/mentions_only"), preferences.mentionsOnly);
    settings.sync();
}

} // namespace huginn
