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

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTest>

using huginn::model::TransmissionMode;

class SettingsDialogTest final : public QObject {
    Q_OBJECT

private slots:
    void showsCurrentValues();
    void changesTheme();
    void changesNotifications();
    void opensAudioSettings();
};

void SettingsDialogTest::showsCurrentValues() {
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false,
                                      QStringLiteral("public-key"), QStringLiteral("Ada"),
                                      QStringLiteral("Huginn 0.1.0"), TransmissionMode::PushToTalk);
    dialog.show();
    auto* tabs = dialog.findChild<QTabWidget*>(QStringLiteral("settingsTabs"));
    auto* theme = dialog.findChild<QComboBox*>(QStringLiteral("themeCombo"));
    auto* key = dialog.findChild<QLineEdit*>(QStringLiteral("identityPublicKey"));
    auto* name = dialog.findChild<QLineEdit*>(QStringLiteral("identityDisplayName"));
    auto* mode = dialog.findChild<QLabel*>(QStringLiteral("transmissionModeLabel"));
    QVERIFY(tabs);
    QVERIFY(theme);
    QVERIFY(key);
    QVERIFY(name);
    QVERIFY(mode);
    QCOMPARE(tabs->count(), 5);
    QCOMPARE(theme->currentData().toString(), QStringLiteral("dark"));
    QCOMPARE(key->text(), QStringLiteral("public-key"));
    QCOMPARE(name->text(), QStringLiteral("Ada"));
    QVERIFY(mode->text().contains(QStringLiteral("Push to talk")));
    QVERIFY(key->isReadOnly());
}

void SettingsDialogTest::changesTheme() {
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false, QString(), QString(),
                                      QString(), TransmissionMode::Continuous);
    auto* theme = dialog.findChild<QComboBox*>(QStringLiteral("themeCombo"));
    QSignalSpy spy(&dialog, &huginn::ui::SettingsDialog::themeChanged);
    theme->setCurrentIndex(theme->findData(QStringLiteral("light")));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("light"));
}

void SettingsDialogTest::changesNotifications() {
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false, QString(), QString(),
                                      QString(), TransmissionMode::Continuous);
    auto* desktop = dialog.findChild<QCheckBox*>(QStringLiteral("desktopNotificationsCheck"));
    auto* mentions = dialog.findChild<QCheckBox*>(QStringLiteral("mentionsOnlyCheck"));
    QVERIFY(desktop);
    QVERIFY(mentions);
    QVERIFY(desktop->isChecked());
    QVERIFY(!mentions->isChecked());
    QSignalSpy spy(&dialog, &huginn::ui::SettingsDialog::notificationSettingsChanged);
    mentions->setChecked(true);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    QCOMPARE(spy.at(0).at(1).toBool(), true);

    desktop->setChecked(false);
    QVERIFY(!mentions->isEnabled());
    QCOMPARE(spy.count(), 2);
    QCOMPARE(spy.at(1).at(0).toBool(), false);
}

void SettingsDialogTest::opensAudioSettings() {
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false, QString(), QString(),
                                      QString(), TransmissionMode::Continuous);
    auto* button = dialog.findChild<QPushButton*>(QStringLiteral("openVoiceSettingsButton"));
    QVERIFY(button);
    QSignalSpy spy(&dialog, &huginn::ui::SettingsDialog::audioSettingsRequested);
    button->click();
    QCOMPARE(spy.count(), 1);
}

QTEST_MAIN(SettingsDialogTest)

#include "test_settings_dialog.moc"
