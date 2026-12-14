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

#include "model/hotkeys.h"

namespace huginn::model {
namespace {

bool isMappableKey(Qt::Key key) {
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return true;
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        return true;
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
        return true;
    }
    switch (key) {
    case Qt::Key_Tab:
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Home:
    case Qt::Key_End:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
    case Qt::Key_Insert:
    case Qt::Key_Delete:
    case Qt::Key_Space:
        return true;
    default:
        break;
    }
    return false;
}

} // namespace

QString hotkeyActionKey(HotkeyAction action) {
    switch (action) {
    case HotkeyAction::ToggleMute:
        return QStringLiteral("toggle_mute");
    case HotkeyAction::ToggleDeafen:
        return QStringLiteral("toggle_deafen");
    }
    return {};
}

HotkeyBindings defaultHotkeyBindings() {
    return {
        {HotkeyAction::ToggleMute, QStringLiteral("Ctrl+Shift+U")},
        {HotkeyAction::ToggleDeafen, QStringLiteral("Ctrl+Shift+D")},
    };
}

const HotkeyBinding* findHotkeyBinding(const HotkeyBindings& bindings, HotkeyAction action) {
    for (const auto& binding : bindings) {
        if (binding.action == action) {
            return &binding;
        }
    }
    return nullptr;
}

HotkeyBinding* findHotkeyBinding(HotkeyBindings& bindings, HotkeyAction action) {
    for (auto& binding : bindings) {
        if (binding.action == action) {
            return &binding;
        }
    }
    return nullptr;
}

bool isValidGlobalHotkey(const QKeyCombination& combination) {
    if (!isMappableKey(combination.key())) {
        return false;
    }
    const Qt::KeyboardModifiers modifiers = combination.keyboardModifiers();
    if (modifiers.testFlag(Qt::MetaModifier)) {
        return false;
    }
    return modifiers.testFlag(Qt::ControlModifier) || modifiers.testFlag(Qt::AltModifier);
}

} // namespace huginn::model
