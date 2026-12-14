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

#pragma once

#include "model/hotkeys.h"

#include <QString>

namespace huginn {

struct Config;

/// User-mutable presentation preferences. These are local only, contain no
/// secrets, and are stored with QSettings so they work before a nest is
/// connected. Voice device and transmission preferences live in the SQLite
/// settings table because the session owns them.
struct AppPreferences {
    QString theme = QStringLiteral("dark");
    bool desktopNotifications = true;
    bool mentionsOnly = false;
    model::HotkeyBindings hotkeyBindings = model::defaultHotkeyBindings();
    bool systemWideHotkeys = true;
};

[[nodiscard]] AppPreferences loadPreferences(const Config& defaults);
void savePreferences(const AppPreferences& preferences);

} // namespace huginn
