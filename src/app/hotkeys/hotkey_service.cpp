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

#include "app/hotkeys/hotkey_service.h"

#include "app/hotkeys/key_mapping.h"

#include <QStringList>

#include <utility>

namespace huginn::hotkeys {

HotkeyService::HotkeyService(QObject* parent) : HotkeyService(createHotkeyBackend(), parent) {}

HotkeyService::HotkeyService(std::unique_ptr<HotkeyBackend> backend, QObject* parent)
    : QObject(parent), backend_(backend ? std::move(backend) : createHotkeyBackend()) {
    if (backend_) {
        backend_->setActivationCallback(
            [this](model::HotkeyAction action) { emit activated(action); });
    }
}

HotkeyService::~HotkeyService() {
    if (backend_) {
        backend_->unregisterAll();
    }
}

bool HotkeyService::isSupported() const {
    return backend_ != nullptr && backend_->isSupported();
}

model::HotkeysState HotkeyService::state() const {
    model::HotkeysState state;
    state.bindings = bindings_;
    state.systemWideEnabled = systemWideEnabled_;
    state.systemWideSupported = isSupported();
    state.status = status_;
    return state;
}

model::HotkeyBindings HotkeyService::bindings() const {
    return bindings_;
}

void HotkeyService::setBindings(const model::HotkeyBindings& bindings) {
    model::HotkeyBindings normalized;
    normalized.reserve(bindings.size());
    for (const auto& binding : bindings) {
        normalized.append({binding.action, normalizeHotkeyText(binding.sequence)});
    }
    if (normalized == bindings_) {
        return;
    }
    bindings_ = std::move(normalized);
    status_.clear();
    if (registered_) {
        release();
    }
    if (shouldRegister()) {
        apply();
    }
}

void HotkeyService::setSystemWideEnabled(bool enabled) {
    if (systemWideEnabled_ == enabled) {
        return;
    }
    systemWideEnabled_ = enabled;
    status_.clear();
    if (registered_) {
        release();
    }
    if (shouldRegister()) {
        apply();
    }
}

void HotkeyService::setActive(bool active) {
    if (active_ == active) {
        return;
    }
    active_ = active;
    status_.clear();
    if (registered_) {
        release();
    }
    if (shouldRegister()) {
        apply();
    }
}

void HotkeyService::suspend() {
    if (suspended_) {
        return;
    }
    suspended_ = true;
    status_.clear();
    if (registered_) {
        release();
    }
}

void HotkeyService::resume() {
    if (!suspended_) {
        return;
    }
    suspended_ = false;
    if (shouldRegister()) {
        apply();
    }
}

bool HotkeyService::shouldRegister() const {
    return active_ && !suspended_ && systemWideEnabled_;
}

void HotkeyService::apply() {
    if (backend_ == nullptr || !backend_->isSupported()) {
        return;
    }
    release();
    QStringList assigned;
    for (const auto& binding : bindings_) {
        if (binding.sequence.isEmpty()) {
            continue;
        }
        const QString canonical = normalizeHotkeyText(binding.sequence);
        if (canonical.isEmpty()) {
            reportFailure(binding.action, tr("The shortcut is not a valid key combination."));
            continue;
        }
        if (assigned.contains(canonical, Qt::CaseInsensitive)) {
            reportFailure(binding.action,
                          tr("The shortcut is already assigned to another Huginn action."));
            continue;
        }
        assigned.append(canonical);
        const HotkeyRegistrationResult result =
            backend_->registerHotkey({binding.action, canonical});
        if (result.status == HotkeyRegistrationStatus::Registered) {
            continue;
        }
        reportFailure(binding.action, result.message.isEmpty()
                                          ? tr("The shortcut could not be registered.")
                                          : result.message);
    }
    registered_ = true;
}

void HotkeyService::release() {
    if (backend_ != nullptr) {
        backend_->unregisterAll();
    }
    registered_ = false;
}

void HotkeyService::reportFailure(model::HotkeyAction action, const QString& reason) {
    status_ = reason;
    emit registrationFailed(action, reason);
}

} // namespace huginn::hotkeys
