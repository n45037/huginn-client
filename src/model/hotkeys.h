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

#include <QKeyCombination>
#include <QMetaType>
#include <QString>
#include <QVector>

namespace huginn::model {

/// Voice actions that can be bound to a local shortcut.
enum class HotkeyAction {
    ToggleMute,
    ToggleDeafen,
};

/// One action binding. The sequence is portable QKeySequence text such as
/// "Ctrl+Shift+U"; an empty sequence disables the binding. `src/model` stays
/// QtCore-only, so the text is parsed only in `src/ui` and `src/app`.
struct HotkeyBinding {
    HotkeyAction action = HotkeyAction::ToggleMute;
    QString sequence;

    friend bool operator==(const HotkeyBinding&, const HotkeyBinding&) = default;
};

using HotkeyBindings = QVector<HotkeyBinding>;

/// Plain snapshot for the Settings dialog. `status` carries the last
/// registration problem; it is empty when every binding registered.
struct HotkeysState {
    HotkeyBindings bindings;
    bool systemWideEnabled = true;
    bool systemWideSupported = false;
    QString status;
};

/// Stable identifier used for the stored setting and for widget object names.
[[nodiscard]] QString hotkeyActionKey(HotkeyAction action);

/// The shipped defaults: Ctrl+Shift+U and Ctrl+Shift+D. Qt's CTRL constant
/// maps to Command on macOS, so the in-app fallback stays native on every
/// platform.
[[nodiscard]] HotkeyBindings defaultHotkeyBindings();

[[nodiscard]] const HotkeyBinding* findHotkeyBinding(const HotkeyBindings& bindings,
                                                     HotkeyAction action);
[[nodiscard]] HotkeyBinding* findHotkeyBinding(HotkeyBindings& bindings, HotkeyAction action);

/// A system-wide hotkey needs a mappable non-modifier key plus Ctrl or Alt.
/// Shift may accompany them but cannot stand alone, because Shift plus a
/// letter would steal ordinary typing from every application. Meta (the
/// Windows key) is rejected because the operating system reserves those
/// combinations, and modifier-only chords cannot be registered.
[[nodiscard]] bool isValidGlobalHotkey(const QKeyCombination& combination);

} // namespace huginn::model

Q_DECLARE_METATYPE(huginn::model::HotkeyAction)
Q_DECLARE_METATYPE(huginn::model::HotkeyBinding)
Q_DECLARE_METATYPE(huginn::model::HotkeyBindings)
Q_DECLARE_METATYPE(huginn::model::HotkeysState)
