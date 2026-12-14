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

#include <QKeySequence>
#include <QString>

#include <optional>

namespace huginn::hotkeys {

// Win32 constants used by the Windows backend. They live here, with their
// documented values, so the mapping unit-tests on every platform; the Windows
// translation unit static_asserts them against <windows.h>.
inline constexpr unsigned int kWindowsModAlt = 0x0001;
inline constexpr unsigned int kWindowsModControl = 0x0002;
inline constexpr unsigned int kWindowsModShift = 0x0004;
inline constexpr unsigned int kWindowsModWin = 0x0008;
inline constexpr unsigned int kWindowsModNoRepeat = 0x4000;

inline constexpr unsigned int kWindowsVkBack = 0x08;
inline constexpr unsigned int kWindowsVkTab = 0x09;
inline constexpr unsigned int kWindowsVkReturn = 0x0D;
inline constexpr unsigned int kWindowsVkEscape = 0x1B;
inline constexpr unsigned int kWindowsVkSpace = 0x20;
inline constexpr unsigned int kWindowsVkPrior = 0x21;
inline constexpr unsigned int kWindowsVkNext = 0x22;
inline constexpr unsigned int kWindowsVkEnd = 0x23;
inline constexpr unsigned int kWindowsVkHome = 0x24;
inline constexpr unsigned int kWindowsVkLeft = 0x25;
inline constexpr unsigned int kWindowsVkUp = 0x26;
inline constexpr unsigned int kWindowsVkRight = 0x27;
inline constexpr unsigned int kWindowsVkDown = 0x28;
inline constexpr unsigned int kWindowsVkInsert = 0x2D;
inline constexpr unsigned int kWindowsVkDelete = 0x2E;
inline constexpr unsigned int kWindowsVkF1 = 0x70;

struct WindowsHotkey {
    unsigned int modifiers = 0;
    unsigned int virtualKey = 0;
};

/// Maps one portable sequence to Win32 modifiers and a virtual-key code.
/// Returns nullopt for an empty, multi-step, or unsupported combination.
[[nodiscard]] std::optional<WindowsHotkey> toWindowsHotkey(const QKeySequence& sequence);

/// Normalizes a stored binding to portable QKeySequence text. Empty input is
/// an intentionally disabled binding and stays empty.
[[nodiscard]] QString normalizeHotkeyText(const QString& text);

} // namespace huginn::hotkeys
