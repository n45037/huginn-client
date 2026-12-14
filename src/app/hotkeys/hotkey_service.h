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

#include "app/hotkeys/hotkey_backend.h"
#include "model/hotkeys.h"

#include <QObject>
#include <QString>

#include <memory>

namespace huginn::hotkeys {

/// Owns the platform backend and applies the registration policy: bindings are
/// live only while the member is in voice, the feature is enabled, and Settings
/// is closed. The GUI thread owns this object; `activated` is emitted directly
/// from the native event filter.
class HotkeyService final : public QObject {
    Q_OBJECT

public:
    explicit HotkeyService(QObject* parent = nullptr);
    explicit HotkeyService(std::unique_ptr<HotkeyBackend> backend, QObject* parent = nullptr);
    ~HotkeyService() override;

    [[nodiscard]] bool isSupported() const;
    [[nodiscard]] model::HotkeysState state() const;
    [[nodiscard]] model::HotkeyBindings bindings() const;

    void setBindings(const model::HotkeyBindings& bindings);
    void setSystemWideEnabled(bool enabled);
    void setActive(bool active);
    void suspend();
    void resume();

signals:
    void activated(huginn::model::HotkeyAction action);
    void registrationFailed(huginn::model::HotkeyAction action, const QString& reason);

private:
    [[nodiscard]] bool shouldRegister() const;
    void apply();
    void release();
    void reportFailure(model::HotkeyAction action, const QString& reason);

    std::unique_ptr<HotkeyBackend> backend_;
    model::HotkeyBindings bindings_ = model::defaultHotkeyBindings();
    bool systemWideEnabled_ = true;
    bool active_ = false;
    bool suspended_ = false;
    bool registered_ = false;
    QString status_;
};

} // namespace huginn::hotkeys
