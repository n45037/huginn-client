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
#include "model/voice_state.h"

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QTabWidget;

namespace huginn::ui {

class HotkeyCaptureEdit;

/// The settings surface. It receives plain values and emits intents; the app
/// applies the theme and notification choices and persists them.
class SettingsDialog final : public QDialog {
    Q_OBJECT

public:
    SettingsDialog(const QString& theme, bool desktopNotifications, bool mentionsOnly,
                   const huginn::model::HotkeysState& hotkeys, const QString& publicKey,
                   const QString& displayName, const QString& aboutText,
                   huginn::model::TransmissionMode mode, QWidget* parent = nullptr);

signals:
    void themeChanged(const QString& theme);
    void notificationSettingsChanged(bool desktopNotifications, bool mentionsOnly);
    void hotkeyBindingsChanged(const huginn::model::HotkeyBindings& bindings);
    void systemWideHotkeysChanged(bool enabled);
    void audioSettingsRequested();

private:
    QWidget* buildAppearancePage(const QString& theme);
    QWidget* buildNotificationsPage(bool desktopNotifications, bool mentionsOnly);
    QWidget* buildHotkeysPage(const huginn::model::HotkeysState& hotkeys);
    QWidget* buildVoicePage(huginn::model::TransmissionMode mode);
    QWidget* buildIdentityPage(const QString& publicKey, const QString& displayName);
    QWidget* buildAboutPage(const QString& aboutText);

    void emitHotkeyBindings();
    void showHotkeyStatus(const QString& status);

    QComboBox* themeCombo_ = nullptr;
    QCheckBox* desktopNotifications_ = nullptr;
    QCheckBox* mentionsOnly_ = nullptr;
    HotkeyCaptureEdit* muteHotkey_ = nullptr;
    HotkeyCaptureEdit* deafenHotkey_ = nullptr;
    QCheckBox* systemWideHotkeys_ = nullptr;
    QLabel* hotkeysStatus_ = nullptr;
    QString defaultHotkeyStatus_;
};

} // namespace huginn::ui
