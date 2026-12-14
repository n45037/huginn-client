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

#include "app/hotkeys/hotkey_backend.h"

#include <QCoreApplication>

namespace huginn::hotkeys {
namespace {

class NullHotkeyBackend final : public HotkeyBackend {
public:
    [[nodiscard]] bool isSupported() const override { return false; }

    HotkeyRegistrationResult registerHotkey(const model::HotkeyBinding&) override {
        HotkeyRegistrationResult result;
        result.status = HotkeyRegistrationStatus::Unsupported;
        result.message = QCoreApplication::translate(
            "HotkeyBackend", "System-wide hotkeys are not available on this platform.");
        return result;
    }

    void unregisterAll() override {}
    void setActivationCallback(ActivationCallback) override {}
};

} // namespace

std::unique_ptr<HotkeyBackend> createHotkeyBackend() {
    return std::make_unique<NullHotkeyBackend>();
}

} // namespace huginn::hotkeys
