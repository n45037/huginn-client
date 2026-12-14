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

#include "app/config.h"
#include "app/hotkeys/key_mapping.h"
#include "app/preferences.h"
#include "model/hotkeys.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using huginn::model::HotkeyAction;
using huginn::model::HotkeyBindings;

class HotkeysTest final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void defaultsCoverEveryAction();
    void validatesGlobalCombinations();
    void mapsModifiersAndKeys();
    void rejectsUnsupportedSequences();
    void normalizesPortableText();
    void preferencesRoundTrip();
    void corruptPreferenceFallsBackToDefault();
};

void HotkeysTest::initTestCase() {
    QCoreApplication::setOrganizationName(QStringLiteral("HuginnTest"));
    QCoreApplication::setApplicationName(QStringLiteral("HotkeysTest"));
}

void HotkeysTest::defaultsCoverEveryAction() {
    const HotkeyBindings bindings = huginn::model::defaultHotkeyBindings();
    QCOMPARE(bindings.size(), 2);
    const auto* mute = huginn::model::findHotkeyBinding(bindings, HotkeyAction::ToggleMute);
    QVERIFY(mute != nullptr);
    QCOMPARE(mute->sequence, QStringLiteral("Ctrl+Shift+U"));
    const auto* deafen = huginn::model::findHotkeyBinding(bindings, HotkeyAction::ToggleDeafen);
    QVERIFY(deafen != nullptr);
    QCOMPARE(deafen->sequence, QStringLiteral("Ctrl+Shift+D"));
    QCOMPARE(huginn::model::hotkeyActionKey(HotkeyAction::ToggleMute),
             QStringLiteral("toggle_mute"));
    QCOMPARE(huginn::model::hotkeyActionKey(HotkeyAction::ToggleDeafen),
             QStringLiteral("toggle_deafen"));
}

void HotkeysTest::validatesGlobalCombinations() {
    QVERIFY(huginn::model::isValidGlobalHotkey(QKeyCombination(Qt::CTRL | Qt::SHIFT, Qt::Key_U)));
    QVERIFY(huginn::model::isValidGlobalHotkey(QKeyCombination(Qt::ALT, Qt::Key_F1)));
    QVERIFY(huginn::model::isValidGlobalHotkey(QKeyCombination(Qt::CTRL | Qt::ALT, Qt::Key_Space)));
    QVERIFY(huginn::model::isValidGlobalHotkey(QKeyCombination(Qt::ALT, Qt::Key_Tab)));

    // Modifier-only, bare-key, Shift-only, Win-key, and unmapped keys.
    QVERIFY(!huginn::model::isValidGlobalHotkey(QKeyCombination(Qt::CTRL, Qt::Key_unknown)));
    QVERIFY(!huginn::model::isValidGlobalHotkey(QKeyCombination(Qt::Key_U)));
    QVERIFY(!huginn::model::isValidGlobalHotkey(QKeyCombination(Qt::SHIFT, Qt::Key_U)));
    QVERIFY(!huginn::model::isValidGlobalHotkey(QKeyCombination(Qt::META | Qt::CTRL, Qt::Key_U)));
    QVERIFY(!huginn::model::isValidGlobalHotkey(QKeyCombination(Qt::CTRL, Qt::Key_Escape)));
}

void HotkeysTest::mapsModifiersAndKeys() {
    using namespace huginn::hotkeys;

    const auto letters = toWindowsHotkey(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_U));
    QVERIFY(letters.has_value());
    QCOMPARE(letters->modifiers, kWindowsModControl | kWindowsModShift);
    QCOMPARE(letters->virtualKey, static_cast<unsigned int>('U'));

    const auto function = toWindowsHotkey(QKeySequence(Qt::ALT | Qt::Key_F12));
    QVERIFY(function.has_value());
    QCOMPARE(function->modifiers, kWindowsModAlt);
    QCOMPARE(function->virtualKey, kWindowsVkF1 + 11U);

    const auto digit = toWindowsHotkey(QKeySequence(Qt::CTRL | Qt::Key_7));
    QVERIFY(digit.has_value());
    QCOMPARE(digit->virtualKey, static_cast<unsigned int>('7'));

    const auto page = toWindowsHotkey(QKeySequence(Qt::CTRL | Qt::Key_PageUp));
    QVERIFY(page.has_value());
    QCOMPARE(page->virtualKey, kWindowsVkPrior);

    const auto space = toWindowsHotkey(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Space));
    QVERIFY(space.has_value());
    QCOMPARE(space->modifiers, kWindowsModControl | kWindowsModAlt);
    QCOMPARE(space->virtualKey, kWindowsVkSpace);

    const auto tab = toWindowsHotkey(QKeySequence(Qt::ALT | Qt::Key_Tab));
    QVERIFY(tab.has_value());
    QCOMPARE(tab->virtualKey, kWindowsVkTab);
}

void HotkeysTest::rejectsUnsupportedSequences() {
    using namespace huginn::hotkeys;

    QVERIFY(!toWindowsHotkey(QKeySequence()).has_value());
    QVERIFY(!toWindowsHotkey(QKeySequence(Qt::Key_U)).has_value());
    QVERIFY(!toWindowsHotkey(QKeySequence(Qt::SHIFT | Qt::Key_U)).has_value());
    QVERIFY(!toWindowsHotkey(QKeySequence(Qt::META | Qt::Key_U)).has_value());
    QVERIFY(!toWindowsHotkey(QKeySequence(Qt::CTRL | Qt::Key_Escape)).has_value());
    QVERIFY(!toWindowsHotkey(QKeySequence(Qt::CTRL | Qt::Key_U, Qt::CTRL | Qt::Key_D)).has_value());
}

void HotkeysTest::normalizesPortableText() {
    using huginn::hotkeys::normalizeHotkeyText;

    QVERIFY(normalizeHotkeyText(QString()).isEmpty());
    QCOMPARE(normalizeHotkeyText(QStringLiteral(" ctrl+shift+u ")), QStringLiteral("Ctrl+Shift+U"));
    QCOMPARE(normalizeHotkeyText(QStringLiteral("Ctrl+Shift+U")), QStringLiteral("Ctrl+Shift+U"));
    QVERIFY(normalizeHotkeyText(QStringLiteral("definitely-not-a-key")).isEmpty());
}

void HotkeysTest::preferencesRoundTrip() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QSettings().clear();

    huginn::Config defaults;
    huginn::AppPreferences preferences;
    auto* mute =
        huginn::model::findHotkeyBinding(preferences.hotkeyBindings, HotkeyAction::ToggleMute);
    QVERIFY(mute != nullptr);
    mute->sequence = QStringLiteral("Ctrl+Alt+M");
    auto* deafen =
        huginn::model::findHotkeyBinding(preferences.hotkeyBindings, HotkeyAction::ToggleDeafen);
    QVERIFY(deafen != nullptr);
    deafen->sequence.clear();
    preferences.systemWideHotkeys = false;
    huginn::savePreferences(preferences);

    const huginn::AppPreferences loaded = huginn::loadPreferences(defaults);
    const auto* loadedMute =
        huginn::model::findHotkeyBinding(loaded.hotkeyBindings, HotkeyAction::ToggleMute);
    QVERIFY(loadedMute != nullptr);
    QCOMPARE(loadedMute->sequence, QStringLiteral("Ctrl+Alt+M"));
    const auto* loadedDeafen =
        huginn::model::findHotkeyBinding(loaded.hotkeyBindings, HotkeyAction::ToggleDeafen);
    QVERIFY(loadedDeafen != nullptr);
    QVERIFY(loadedDeafen->sequence.isEmpty());
    QVERIFY(!loaded.systemWideHotkeys);
}

void HotkeysTest::corruptPreferenceFallsBackToDefault() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QSettings().clear();
    {
        QSettings settings;
        settings.setValue(QStringLiteral("hotkeys/toggle_mute"),
                          QStringLiteral("definitely-not-a-key"));
    }

    const huginn::Config defaults;
    const huginn::AppPreferences loaded = huginn::loadPreferences(defaults);
    const auto* mute =
        huginn::model::findHotkeyBinding(loaded.hotkeyBindings, HotkeyAction::ToggleMute);
    QVERIFY(mute != nullptr);
    QCOMPARE(mute->sequence, QStringLiteral("Ctrl+Shift+U"));
}

QTEST_GUILESS_MAIN(HotkeysTest)

#include "test_hotkeys.moc"
