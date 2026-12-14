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

#include <functional>
#include <memory>

namespace huginn::hotkeys {

enum class HotkeyRegistrationStatus {
    Registered,
    Unsupported,
    InvalidSequence,
    AlreadyInUse,
    Failed,
};

struct HotkeyRegistrationResult {
    HotkeyRegistrationStatus status = HotkeyRegistrationStatus::Failed;
    QString message;
};

using ActivationCallback = std::function<void(model::HotkeyAction)>;

/// Platform seam for the service. The Windows implementation owns the native
/// registration and the event filter; every other platform uses the null
/// backend. Kept free of <windows.h> so the interface compiles everywhere.
class HotkeyBackend {
public:
    virtual ~HotkeyBackend() = default;

    [[nodiscard]] virtual bool isSupported() const = 0;
    virtual HotkeyRegistrationResult registerHotkey(const model::HotkeyBinding& binding) = 0;
    virtual void unregisterAll() = 0;
    virtual void setActivationCallback(ActivationCallback callback) = 0;
};

/// Defined once by the platform translation unit selected in CMakeLists.txt.
[[nodiscard]] std::unique_ptr<HotkeyBackend> createHotkeyBackend();

} // namespace huginn::hotkeys
