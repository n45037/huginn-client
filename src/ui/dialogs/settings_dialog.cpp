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

#include "ui/dialogs/settings_dialog.h"

#include "model/hotkeys.h"
#include "ui/widgets/hotkey_capture_edit.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>

namespace huginn::ui {
namespace {

QFont titleFont(QFont font) {
    font.setBold(true);
    if (font.pixelSize() > 0) {
        font.setPixelSize(font.pixelSize() + 4);
    } else {
        font.setPointSize(qMax(10, font.pointSize() + 2));
    }
    return font;
}

QString modeName(huginn::model::TransmissionMode mode) {
    switch (mode) {
    case huginn::model::TransmissionMode::Continuous:
        return QStringLiteral("Continuous");
    case huginn::model::TransmissionMode::VoiceActivity:
        return QStringLiteral("Voice activity");
    case huginn::model::TransmissionMode::PushToTalk:
        return QStringLiteral("Push to talk");
    }
    return QStringLiteral("Continuous");
}

} // namespace

SettingsDialog::SettingsDialog(const QString& theme, bool desktopNotifications, bool mentionsOnly,
                               const huginn::model::HotkeysState& hotkeys, const QString& publicKey,
                               const QString& displayName, const QString& aboutText,
                               huginn::model::TransmissionMode mode, QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("settingsDialog"));
    setWindowTitle(tr("Settings"));
    setModal(true);
    resize(560, 460);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);

    auto* title = new QLabel(tr("Settings"), this);
    title->setObjectName(QStringLiteral("settingsTitle"));
    title->setFont(titleFont(font()));
    layout->addWidget(title);

    auto* tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("settingsTabs"));
    tabs->addTab(buildAppearancePage(theme), tr("Appearance"));
    tabs->addTab(buildNotificationsPage(desktopNotifications, mentionsOnly), tr("Notifications"));
    tabs->addTab(buildHotkeysPage(hotkeys), tr("Hotkeys"));
    tabs->addTab(buildVoicePage(mode), tr("Voice"));
    tabs->addTab(buildIdentityPage(publicKey, displayName), tr("Identity"));
    tabs->addTab(buildAboutPage(aboutText), tr("About"));
    layout->addWidget(tabs, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

QWidget* SettingsDialog::buildAppearancePage(const QString& theme) {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    auto* form = new QFormLayout();
    themeCombo_ = new QComboBox(page);
    themeCombo_->setObjectName(QStringLiteral("themeCombo"));
    themeCombo_->setAccessibleName(tr("Theme"));
    themeCombo_->addItem(tr("Dark"), QStringLiteral("dark"));
    themeCombo_->addItem(tr("Light"), QStringLiteral("light"));
    themeCombo_->setCurrentIndex(themeCombo_->findData(
        theme.compare(QStringLiteral("light"), Qt::CaseInsensitive) == 0 ? QStringLiteral("light")
                                                                         : QStringLiteral("dark")));
    form->addRow(tr("Theme"), themeCombo_);
    layout->addLayout(form);

    auto* note = new QLabel(tr("The theme applies immediately. It is stored locally and does not "
                               "change the nest."),
                            page);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch(1);

    connect(themeCombo_, &QComboBox::currentIndexChanged, this,
            [this](int) { emit themeChanged(themeCombo_->currentData().toString()); });
    return page;
}

QWidget* SettingsDialog::buildNotificationsPage(bool desktopNotifications, bool mentionsOnly) {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    desktopNotifications_ = new QCheckBox(tr("Show desktop notifications"), page);
    desktopNotifications_->setObjectName(QStringLiteral("desktopNotificationsCheck"));
    desktopNotifications_->setChecked(desktopNotifications);
    layout->addWidget(desktopNotifications_);

    mentionsOnly_ = new QCheckBox(tr("Only for mentions"), page);
    mentionsOnly_->setObjectName(QStringLiteral("mentionsOnlyCheck"));
    mentionsOnly_->setChecked(mentionsOnly);
    mentionsOnly_->setEnabled(desktopNotifications);
    layout->addWidget(mentionsOnly_);

    auto* note = new QLabel(tr("Notifications are local, ignore the active channel and your own "
                               "messages, and never send message text to a nest or analytics "
                               "service."),
                            page);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch(1);

    connect(desktopNotifications_, &QCheckBox::toggled, this, [this](bool enabled) {
        mentionsOnly_->setEnabled(enabled);
        emit notificationSettingsChanged(enabled, mentionsOnly_->isChecked());
    });
    connect(mentionsOnly_, &QCheckBox::toggled, this, [this](bool mentions) {
        emit notificationSettingsChanged(desktopNotifications_->isChecked(), mentions);
    });
    return page;
}

QWidget* SettingsDialog::buildHotkeysPage(const huginn::model::HotkeysState& hotkeys) {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("hotkeysPage"));
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    auto* form = new QFormLayout();
    muteHotkey_ = new HotkeyCaptureEdit(page);
    muteHotkey_->setObjectName(QStringLiteral("muteHotkeyEdit"));
    muteHotkey_->setAccessibleName(tr("Toggle microphone mute shortcut"));
    if (const auto* binding = huginn::model::findHotkeyBinding(
            hotkeys.bindings, huginn::model::HotkeyAction::ToggleMute)) {
        muteHotkey_->setSequence(binding->sequence);
    }
    form->addRow(tr("Toggle microphone mute"), muteHotkey_);

    deafenHotkey_ = new HotkeyCaptureEdit(page);
    deafenHotkey_->setObjectName(QStringLiteral("deafenHotkeyEdit"));
    deafenHotkey_->setAccessibleName(tr("Toggle deafen shortcut"));
    if (const auto* binding = huginn::model::findHotkeyBinding(
            hotkeys.bindings, huginn::model::HotkeyAction::ToggleDeafen)) {
        deafenHotkey_->setSequence(binding->sequence);
    }
    form->addRow(tr("Toggle deafen"), deafenHotkey_);
    layout->addLayout(form);

    systemWideHotkeys_ = new QCheckBox(tr("Enable system-wide hotkeys"), page);
    systemWideHotkeys_->setObjectName(QStringLiteral("systemWideHotkeysCheck"));
    systemWideHotkeys_->setChecked(hotkeys.systemWideEnabled);
    systemWideHotkeys_->setEnabled(hotkeys.systemWideSupported);
    if (!hotkeys.systemWideSupported) {
        systemWideHotkeys_->setToolTip(
            tr("System-wide hotkeys are not available on this platform yet."));
    }
    layout->addWidget(systemWideHotkeys_);

    if (!hotkeys.systemWideSupported) {
        defaultHotkeyStatus_ =
            tr("System-wide hotkeys are not available on this platform yet. The shortcuts still "
               "work inside Huginn.");
    } else if (!hotkeys.status.isEmpty()) {
        defaultHotkeyStatus_ = hotkeys.status;
    } else {
        defaultHotkeyStatus_ =
            tr("While you are in a voice channel these shortcuts also work when another "
               "application has focus.");
    }
    hotkeysStatus_ = new QLabel(defaultHotkeyStatus_, page);
    hotkeysStatus_->setObjectName(QStringLiteral("hotkeysStatusLabel"));
    hotkeysStatus_->setWordWrap(true);
    layout->addWidget(hotkeysStatus_);

    auto* note = new QLabel(tr("Click a field and press a combination. Escape cancels, Backspace "
                               "or Delete clears the binding. The same binding is used inside "
                               "Huginn and system-wide."),
                            page);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch(1);

    connect(muteHotkey_, &HotkeyCaptureEdit::sequenceChanged, this, [this](const QString&) {
        showHotkeyStatus(defaultHotkeyStatus_);
        emitHotkeyBindings();
    });
    connect(deafenHotkey_, &HotkeyCaptureEdit::sequenceChanged, this, [this](const QString&) {
        showHotkeyStatus(defaultHotkeyStatus_);
        emitHotkeyBindings();
    });
    connect(muteHotkey_, &HotkeyCaptureEdit::rejected, this, &SettingsDialog::showHotkeyStatus);
    connect(deafenHotkey_, &HotkeyCaptureEdit::rejected, this, &SettingsDialog::showHotkeyStatus);
    connect(systemWideHotkeys_, &QCheckBox::toggled, this,
            &SettingsDialog::systemWideHotkeysChanged);
    return page;
}

void SettingsDialog::emitHotkeyBindings() {
    huginn::model::HotkeyBindings bindings;
    bindings.append({huginn::model::HotkeyAction::ToggleMute,
                     muteHotkey_ != nullptr ? muteHotkey_->sequence() : QString()});
    bindings.append({huginn::model::HotkeyAction::ToggleDeafen,
                     deafenHotkey_ != nullptr ? deafenHotkey_->sequence() : QString()});
    emit hotkeyBindingsChanged(bindings);
}

void SettingsDialog::showHotkeyStatus(const QString& status) {
    if (hotkeysStatus_ != nullptr && !status.isEmpty()) {
        hotkeysStatus_->setText(status);
    }
}

QWidget* SettingsDialog::buildVoicePage(huginn::model::TransmissionMode mode) {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    auto* modeLabel = new QLabel(tr("Transmission mode: %1").arg(modeName(mode)), page);
    modeLabel->setObjectName(QStringLiteral("transmissionModeLabel"));
    layout->addWidget(modeLabel);

    auto* button = new QPushButton(tr("Open voice and audio settings…"), page);
    button->setObjectName(QStringLiteral("openVoiceSettingsButton"));
    connect(button, &QPushButton::clicked, this, &SettingsDialog::audioSettingsRequested);
    layout->addWidget(button);

    auto* note = new QLabel(tr("Input and output devices, the transmission mode, and the "
                               "microphone test live in the voice audio dialog."),
                            page);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch(1);
    return page;
}

QWidget* SettingsDialog::buildIdentityPage(const QString& publicKey, const QString& displayName) {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    auto* form = new QFormLayout();
    auto* name = new QLineEdit(displayName, page);
    name->setObjectName(QStringLiteral("identityDisplayName"));
    name->setReadOnly(true);
    form->addRow(tr("Display name"), name);

    auto* key = new QLineEdit(publicKey, page);
    key->setObjectName(QStringLiteral("identityPublicKey"));
    key->setReadOnly(true);
    key->setCursorPosition(0);
    form->addRow(tr("Public key"), key);
    layout->addLayout(form);

    auto* note = new QLabel(tr("The public key is your portable identity. The private key stays in "
                               "the system keychain or encrypted vault and is never shown here."),
                            page);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch(1);
    return page;
}

QWidget* SettingsDialog::buildAboutPage(const QString& aboutText) {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    auto* about = new QLabel(aboutText, page);
    about->setObjectName(QStringLiteral("settingsAboutText"));
    about->setWordWrap(true);
    about->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(about);

    auto* line = new QFrame(page);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    layout->addWidget(line);

    auto* license =
        new QLabel(tr("Huginn Client is free software under the GNU Affero General Public "
                      "License, version 3 or later. Qt and third-party notices ship with "
                      "the application."),
                   page);
    license->setWordWrap(true);
    layout->addWidget(license);
    layout->addStretch(1);
    return page;
}

} // namespace huginn::ui
