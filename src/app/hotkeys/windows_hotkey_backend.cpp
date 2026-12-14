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

#include "app/hotkeys/key_mapping.h"

#include <QAbstractNativeEventFilter>
#include <QByteArray>
#include <QCoreApplication>
#include <QHash>
#include <QKeySequence>
#include <QSet>
#include <QString>

#include <optional>
#include <utility>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef WINVER
#define WINVER 0x0601
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>

static_assert(huginn::hotkeys::kWindowsModAlt == MOD_ALT);
static_assert(huginn::hotkeys::kWindowsModControl == MOD_CONTROL);
static_assert(huginn::hotkeys::kWindowsModShift == MOD_SHIFT);
static_assert(huginn::hotkeys::kWindowsModWin == MOD_WIN);
static_assert(huginn::hotkeys::kWindowsModNoRepeat == MOD_NOREPEAT);
static_assert(huginn::hotkeys::kWindowsVkTab == VK_TAB);
static_assert(huginn::hotkeys::kWindowsVkSpace == VK_SPACE);
static_assert(huginn::hotkeys::kWindowsVkPrior == VK_PRIOR);
static_assert(huginn::hotkeys::kWindowsVkNext == VK_NEXT);
static_assert(huginn::hotkeys::kWindowsVkHome == VK_HOME);
static_assert(huginn::hotkeys::kWindowsVkEnd == VK_END);
static_assert(huginn::hotkeys::kWindowsVkLeft == VK_LEFT);
static_assert(huginn::hotkeys::kWindowsVkRight == VK_RIGHT);
static_assert(huginn::hotkeys::kWindowsVkUp == VK_UP);
static_assert(huginn::hotkeys::kWindowsVkDown == VK_DOWN);
static_assert(huginn::hotkeys::kWindowsVkInsert == VK_INSERT);
static_assert(huginn::hotkeys::kWindowsVkDelete == VK_DELETE);
static_assert(huginn::hotkeys::kWindowsVkF1 == VK_F1);

namespace huginn::hotkeys {
namespace {

// The documented RegisterHotKey range is 0x0000-0xBFFF. Application ids start
// just below it; ids are per thread, not global, so two actions are enough.
constexpr int kMuteHotkeyId = 0xB000;
constexpr int kDeafenHotkeyId = 0xB001;

int idForAction(model::HotkeyAction action) {
    return action == model::HotkeyAction::ToggleMute ? kMuteHotkeyId : kDeafenHotkeyId;
}

class WindowsHotkeyBackend final : public HotkeyBackend, public QAbstractNativeEventFilter {
public:
    WindowsHotkeyBackend() {
        if (QCoreApplication::instance() != nullptr) {
            QCoreApplication::instance()->installNativeEventFilter(this);
        }
    }

    ~WindowsHotkeyBackend() override {
        unregisterAll();
        if (QCoreApplication::instance() != nullptr) {
            QCoreApplication::instance()->removeNativeEventFilter(this);
        }
    }

    [[nodiscard]] bool isSupported() const override { return true; }

    HotkeyRegistrationResult registerHotkey(const model::HotkeyBinding& binding) override {
        HotkeyRegistrationResult result;
        const int id = idForAction(binding.action);
        if (registeredIds_.contains(id)) {
            UnregisterHotKey(nullptr, id);
            registeredIds_.remove(id);
            actionById_.remove(id);
        }

        const QKeySequence sequence =
            QKeySequence::fromString(binding.sequence, QKeySequence::PortableText);
        const std::optional<WindowsHotkey> mapped = toWindowsHotkey(sequence);
        if (!mapped.has_value()) {
            result.status = HotkeyRegistrationStatus::InvalidSequence;
            result.message = QCoreApplication::translate(
                "HotkeyBackend", "The shortcut is not supported for system-wide use.");
            return result;
        }

        if (RegisterHotKey(nullptr, id, mapped->modifiers | kWindowsModNoRepeat,
                           mapped->virtualKey) == 0) {
            const DWORD error = GetLastError();
            if (error == ERROR_HOTKEY_ALREADY_REGISTERED) {
                result.status = HotkeyRegistrationStatus::AlreadyInUse;
                result.message = QCoreApplication::translate(
                    "HotkeyBackend", "The shortcut is already in use by another application.");
            } else {
                result.status = HotkeyRegistrationStatus::Failed;
                result.message = QCoreApplication::translate(
                                     "HotkeyBackend", "Windows could not register the shortcut "
                                                      "(error %1).")
                                     .arg(static_cast<uint>(error));
            }
            return result;
        }

        registeredIds_.insert(id);
        actionById_.insert(id, binding.action);
        result.status = HotkeyRegistrationStatus::Registered;
        return result;
    }

    void unregisterAll() override {
        for (const int id : std::as_const(registeredIds_)) {
            UnregisterHotKey(nullptr, id);
        }
        registeredIds_.clear();
        actionById_.clear();
    }

    void setActivationCallback(ActivationCallback callback) override {
        callback_ = std::move(callback);
    }

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override {
        if (eventType != QByteArrayLiteral("windows_dispatcher_MSG") &&
            eventType != QByteArrayLiteral("windows_generic_MSG")) {
            return false;
        }
        if (message == nullptr) {
            return false;
        }
        auto* nativeMessage = static_cast<MSG*>(message);
        if (nativeMessage->message != WM_HOTKEY) {
            return false;
        }
        const auto action = actionById_.constFind(static_cast<int>(nativeMessage->wParam));
        if (action == actionById_.cend()) {
            return false;
        }
        if (result != nullptr) {
            *result = 0;
        }
        if (callback_) {
            callback_(action.value());
        }
        return true;
    }

private:
    ActivationCallback callback_;
    QSet<int> registeredIds_;
    QHash<int, model::HotkeyAction> actionById_;
};

} // namespace

std::unique_ptr<HotkeyBackend> createHotkeyBackend() {
    return std::make_unique<WindowsHotkeyBackend>();
}

} // namespace huginn::hotkeys
