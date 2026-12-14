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
#include "app/hotkeys/hotkey_service.h"
#include "app/hotkeys/key_mapping.h"
#include "app/preferences.h"
#include "model/hotkeys.h"

#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>
#include <utility>

using huginn::model::HotkeyAction;
using huginn::model::HotkeyBindings;

namespace {

class FakeHotkeyBackend final : public huginn::hotkeys::HotkeyBackend {
public:
    [[nodiscard]] bool isSupported() const override { return supported; }

    huginn::hotkeys::HotkeyRegistrationResult
    registerHotkey(const huginn::model::HotkeyBinding& binding) override {
        ++registerCalls;
        huginn::hotkeys::HotkeyRegistrationResult result;
        if (!supported) {
            result.status = huginn::hotkeys::HotkeyRegistrationStatus::Unsupported;
            return result;
        }
        if (binding.sequence == conflictSequence) {
            result.status = huginn::hotkeys::HotkeyRegistrationStatus::AlreadyInUse;
            result.message = QStringLiteral("in use by another application");
            return result;
        }
        registered.append(binding);
        result.status = huginn::hotkeys::HotkeyRegistrationStatus::Registered;
        return result;
    }

    void unregisterAll() override {
        registered.clear();
        ++unregisterCalls;
    }

    void setActivationCallback(huginn::hotkeys::ActivationCallback value) override {
        callback = std::move(value);
    }

    bool supported = true;
    QString conflictSequence;
    QVector<huginn::model::HotkeyBinding> registered;
    int registerCalls = 0;
    int unregisterCalls = 0;
    huginn::hotkeys::ActivationCallback callback;
};

} // namespace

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
    void serviceRegistersOnlyWhenActive();
    void serviceSuspendsAndResumes();
    void serviceRebindsAndClears();
    void serviceReportsConflicts();
    void serviceRejectsDuplicateBindings();
    void serviceHonorsTheSystemWideSwitch();
    void unsupportedBackendStaysInert();
    void backendActivationReachesTheService();
};

void HotkeysTest::initTestCase() {
    QCoreApplication::setOrganizationName(QStringLiteral("HuginnTest"));
    QCoreApplication::setApplicationName(QStringLiteral("HotkeysTest"));
    qRegisterMetaType<HotkeyAction>("huginn::model::HotkeyAction");
    qRegisterMetaType<HotkeyBindings>("huginn::model::HotkeyBindings");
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

void HotkeysTest::serviceRegistersOnlyWhenActive() {
    auto owned = std::make_unique<FakeHotkeyBackend>();
    FakeHotkeyBackend* backend = owned.get();
    huginn::hotkeys::HotkeyService service(std::move(owned));

    QVERIFY(service.isSupported());
    QVERIFY(backend->registered.isEmpty());
    QCOMPARE(service.state().bindings.size(), 2);
    QVERIFY(service.state().systemWideSupported);

    service.setActive(true);
    QCOMPARE(backend->registered.size(), 2);

    service.setActive(false);
    QVERIFY(backend->registered.isEmpty());

    service.setActive(true);
    QCOMPARE(backend->registered.size(), 2);
}

void HotkeysTest::serviceSuspendsAndResumes() {
    auto owned = std::make_unique<FakeHotkeyBackend>();
    FakeHotkeyBackend* backend = owned.get();
    huginn::hotkeys::HotkeyService service(std::move(owned));
    service.setActive(true);
    QCOMPARE(backend->registered.size(), 2);

    service.suspend();
    QVERIFY(backend->registered.isEmpty());
    service.setActive(true);
    QVERIFY(backend->registered.isEmpty());

    service.resume();
    QCOMPARE(backend->registered.size(), 2);
    service.resume();
    QCOMPARE(backend->registered.size(), 2);
}

void HotkeysTest::serviceRebindsAndClears() {
    auto owned = std::make_unique<FakeHotkeyBackend>();
    FakeHotkeyBackend* backend = owned.get();
    huginn::hotkeys::HotkeyService service(std::move(owned));
    service.setActive(true);
    QCOMPARE(backend->registered.size(), 2);

    const HotkeyBindings bindings = {
        {HotkeyAction::ToggleMute, QStringLiteral("ctrl+alt+m")},
        {HotkeyAction::ToggleDeafen, QStringLiteral("Ctrl+Alt+D")},
    };
    service.setBindings(bindings);
    QCOMPARE(backend->registered.size(), 2);
    const auto* mute =
        huginn::model::findHotkeyBinding(backend->registered, HotkeyAction::ToggleMute);
    QVERIFY(mute != nullptr);
    QCOMPARE(mute->sequence, QStringLiteral("Ctrl+Alt+M"));

    const int callsAfterRebind = backend->registerCalls;
    service.setBindings(bindings);
    QCOMPARE(backend->registerCalls, callsAfterRebind);

    service.setBindings({
        {HotkeyAction::ToggleMute, QString()},
        {HotkeyAction::ToggleDeafen, QStringLiteral("Ctrl+Alt+D")},
    });
    QCOMPARE(backend->registered.size(), 1);
    QCOMPARE(backend->registered.first().action, HotkeyAction::ToggleDeafen);
}

void HotkeysTest::serviceReportsConflicts() {
    auto owned = std::make_unique<FakeHotkeyBackend>();
    FakeHotkeyBackend* backend = owned.get();
    backend->conflictSequence = QStringLiteral("Ctrl+Shift+U");
    huginn::hotkeys::HotkeyService service(std::move(owned));
    QSignalSpy failed(&service, &huginn::hotkeys::HotkeyService::registrationFailed);

    service.setActive(true);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.at(0).at(0).value<HotkeyAction>(), HotkeyAction::ToggleMute);
    QCOMPARE(failed.at(0).at(1).toString(), QStringLiteral("in use by another application"));
    QCOMPARE(backend->registered.size(), 1);
    QCOMPARE(backend->registered.first().action, HotkeyAction::ToggleDeafen);
    QCOMPARE(service.state().status, QStringLiteral("in use by another application"));
}

void HotkeysTest::serviceRejectsDuplicateBindings() {
    auto owned = std::make_unique<FakeHotkeyBackend>();
    FakeHotkeyBackend* backend = owned.get();
    huginn::hotkeys::HotkeyService service(std::move(owned));
    service.setBindings({{HotkeyAction::ToggleMute, QStringLiteral("Ctrl+Alt+X")},
                         {HotkeyAction::ToggleDeafen, QStringLiteral("Ctrl+Alt+X")}});
    QSignalSpy failed(&service, &huginn::hotkeys::HotkeyService::registrationFailed);

    service.setActive(true);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.at(0).at(0).value<HotkeyAction>(), HotkeyAction::ToggleDeafen);
    QVERIFY(failed.at(0).at(1).toString().contains(QStringLiteral("another Huginn action")));
    QCOMPARE(backend->registered.size(), 1);
    QCOMPARE(backend->registered.first().action, HotkeyAction::ToggleMute);
}

void HotkeysTest::serviceHonorsTheSystemWideSwitch() {
    auto owned = std::make_unique<FakeHotkeyBackend>();
    FakeHotkeyBackend* backend = owned.get();
    huginn::hotkeys::HotkeyService service(std::move(owned));

    service.setSystemWideEnabled(false);
    service.setActive(true);
    QVERIFY(backend->registered.isEmpty());
    QVERIFY(!service.state().systemWideEnabled);

    service.setSystemWideEnabled(true);
    QCOMPARE(backend->registered.size(), 2);

    service.setSystemWideEnabled(false);
    QVERIFY(backend->registered.isEmpty());
}

void HotkeysTest::unsupportedBackendStaysInert() {
    auto owned = std::make_unique<FakeHotkeyBackend>();
    FakeHotkeyBackend* backend = owned.get();
    backend->supported = false;
    huginn::hotkeys::HotkeyService service(std::move(owned));
    QSignalSpy failed(&service, &huginn::hotkeys::HotkeyService::registrationFailed);

    QVERIFY(!service.isSupported());
    service.setActive(true);
    QVERIFY(backend->registered.isEmpty());
    QCOMPARE(failed.count(), 0);
    QVERIFY(!service.state().systemWideSupported);
}

void HotkeysTest::backendActivationReachesTheService() {
    auto owned = std::make_unique<FakeHotkeyBackend>();
    FakeHotkeyBackend* backend = owned.get();
    huginn::hotkeys::HotkeyService service(std::move(owned));
    QSignalSpy activated(&service, &huginn::hotkeys::HotkeyService::activated);
    QVERIFY(static_cast<bool>(backend->callback));

    backend->callback(HotkeyAction::ToggleDeafen);
    QCOMPARE(activated.count(), 1);
    QCOMPARE(activated.at(0).at(0).value<HotkeyAction>(), HotkeyAction::ToggleDeafen);
}

QTEST_GUILESS_MAIN(HotkeysTest)

#include "test_hotkeys.moc"
