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
#include "app/hotkeys/key_mapping.h"

#include <QSettings>

namespace huginn {
namespace {

QString normalizedTheme(const QString& value) {
    return value.compare(QStringLiteral("light"), Qt::CaseInsensitive) == 0
               ? QStringLiteral("light")
               : QStringLiteral("dark");
}

QString hotkeySettingKey(model::HotkeyAction action) {
    return QStringLiteral("hotkeys/") + model::hotkeyActionKey(action);
}

/// Starts from the shipped defaults so a binding list that lost an action, or
/// a config written by a future version, still produces every known action.
model::HotkeyBindings completeBindings(const model::HotkeyBindings& stored) {
    model::HotkeyBindings result = model::defaultHotkeyBindings();
    for (const auto& binding : stored) {
        if (auto* target = model::findHotkeyBinding(result, binding.action)) {
            target->sequence = hotkeys::normalizeHotkeyText(binding.sequence);
        }
    }
    return result;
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
    preferences.hotkeyBindings = model::defaultHotkeyBindings();
    for (auto& binding : preferences.hotkeyBindings) {
        const QString fallback = binding.sequence;
        const QString stored =
            settings.value(hotkeySettingKey(binding.action), fallback).toString();
        if (stored.trimmed().isEmpty()) {
            // An empty value is a deliberately disabled binding.
            binding.sequence.clear();
            continue;
        }
        binding.sequence = hotkeys::normalizeHotkeyText(stored);
        if (binding.sequence.isEmpty()) {
            // Corrupt or unparsable text must not silently disable a feature.
            binding.sequence = fallback;
        }
    }
    preferences.systemWideHotkeys =
        settings.value(QStringLiteral("hotkeys/system_wide"), true).toBool();
    return preferences;
}

void savePreferences(const AppPreferences& preferences) {
    QSettings settings;
    settings.setValue(QStringLiteral("appearance/theme"), normalizedTheme(preferences.theme));
    settings.setValue(QStringLiteral("notifications/desktop"), preferences.desktopNotifications);
    settings.setValue(QStringLiteral("notifications/mentions_only"), preferences.mentionsOnly);
    for (const auto& binding : completeBindings(preferences.hotkeyBindings)) {
        settings.setValue(hotkeySettingKey(binding.action), binding.sequence);
    }
    settings.setValue(QStringLiteral("hotkeys/system_wide"), preferences.systemWideHotkeys);
    settings.sync();
}

} // namespace huginn
