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

#include "app/hotkeys/key_mapping.h"

#include "model/hotkeys.h"

static_assert(static_cast<int>(Qt::Key_A) == 'A');
static_assert(static_cast<int>(Qt::Key_0) == '0');

namespace huginn::hotkeys {

std::optional<WindowsHotkey> toWindowsHotkey(const QKeySequence& sequence) {
    if (sequence.isEmpty() || sequence.count() != 1) {
        return std::nullopt;
    }
    const QKeyCombination combination = sequence[0];
    if (!model::isValidGlobalHotkey(combination)) {
        return std::nullopt;
    }
    const Qt::KeyboardModifiers modifiers = combination.keyboardModifiers();
    if (modifiers.testFlag(Qt::MetaModifier)) {
        return std::nullopt;
    }

    WindowsHotkey result;
    if (modifiers.testFlag(Qt::ControlModifier)) {
        result.modifiers |= kWindowsModControl;
    }
    if (modifiers.testFlag(Qt::AltModifier)) {
        result.modifiers |= kWindowsModAlt;
    }
    if (modifiers.testFlag(Qt::ShiftModifier)) {
        result.modifiers |= kWindowsModShift;
    }

    const Qt::Key key = combination.key();
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        // Virtual-key codes for letters are the ASCII uppercase values.
        result.virtualKey = static_cast<unsigned int>(key);
        return result;
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        result.virtualKey = static_cast<unsigned int>(key);
        return result;
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
        result.virtualKey = kWindowsVkF1 + static_cast<unsigned int>(key - Qt::Key_F1);
        return result;
    }

    switch (key) {
    case Qt::Key_Tab:
        result.virtualKey = kWindowsVkTab;
        break;
    case Qt::Key_Left:
        result.virtualKey = kWindowsVkLeft;
        break;
    case Qt::Key_Right:
        result.virtualKey = kWindowsVkRight;
        break;
    case Qt::Key_Up:
        result.virtualKey = kWindowsVkUp;
        break;
    case Qt::Key_Down:
        result.virtualKey = kWindowsVkDown;
        break;
    case Qt::Key_Home:
        result.virtualKey = kWindowsVkHome;
        break;
    case Qt::Key_End:
        result.virtualKey = kWindowsVkEnd;
        break;
    case Qt::Key_PageUp:
        result.virtualKey = kWindowsVkPrior;
        break;
    case Qt::Key_PageDown:
        result.virtualKey = kWindowsVkNext;
        break;
    case Qt::Key_Insert:
        result.virtualKey = kWindowsVkInsert;
        break;
    case Qt::Key_Delete:
        result.virtualKey = kWindowsVkDelete;
        break;
    case Qt::Key_Space:
        result.virtualKey = kWindowsVkSpace;
        break;
    default:
        return std::nullopt;
    }
    return result;
}

QString normalizeHotkeyText(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const QKeySequence sequence = QKeySequence::fromString(trimmed, QKeySequence::PortableText);
    if (sequence.isEmpty()) {
        return {};
    }
    return sequence.toString(QKeySequence::PortableText);
}

} // namespace huginn::hotkeys
