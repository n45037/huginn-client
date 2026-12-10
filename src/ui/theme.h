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

#include <QColor>
#include <QString>

class QApplication;

namespace huginn::ui {

enum class ThemeMode {
    Light,
    Dark,
};

/// Maps the config values `light` and `dark`; anything else falls back to dark.
[[nodiscard]] ThemeMode themeModeFromString(const QString& value);

[[nodiscard]] QString themeName(ThemeMode mode);

/// The token table from `docs/ui-design.md`.
struct ThemeColors {
    QColor window;
    QColor panel;
    QColor text;
    QColor secondary;
    QColor selection;
    QColor selectionText;
    QColor accent;
    QColor link;
    QColor border;
    QColor mention;
    QColor speaking;
    QColor error;
};

[[nodiscard]] ThemeColors themeColors(ThemeMode mode);

/// Applies the palette, the custom style sheet, and the platform UI font.
void applyTheme(QApplication& application, ThemeMode mode);

} // namespace huginn::ui
