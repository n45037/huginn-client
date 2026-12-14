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

#include "model/hotkeys.h"
#include "ui/dialogs/settings_dialog.h"
#include "ui/theme.h"
#include "ui/widgets/hotkey_capture_edit.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTest>

using huginn::model::TransmissionMode;

namespace {

#if defined(Q_OS_MACOS)
constexpr const char* kBaselinePlatform = "macos";
#elif defined(Q_OS_WIN)
constexpr const char* kBaselinePlatform = "windows";
#else
constexpr const char* kBaselinePlatform = "linux";
#endif

huginn::model::HotkeysState hotkeysForTest(bool supported = true, bool enabled = true) {
    huginn::model::HotkeysState state;
    state.bindings = huginn::model::defaultHotkeyBindings();
    state.systemWideEnabled = enabled;
    state.systemWideSupported = supported;
    return state;
}

QString baselinePath(const QString& name) {
    return QStringLiteral(HUGINN_TEST_SOURCE_DIR) + QStringLiteral("/baselines/") +
           QString::fromUtf8(kBaselinePlatform) + QStringLiteral("/") + name +
           QStringLiteral(".png");
}

void compareOrUpdate(QWidget& dialog, const QString& name) {
    const QString path = baselinePath(name);
    const QImage actual = dialog.grab().toImage();
    if (qEnvironmentVariableIsSet("HUGINN_UPDATE_BASELINES")) {
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QVERIFY2(actual.save(path), qPrintable(QStringLiteral("could not save ") + path));
        return;
    }

    const QImage expected(path);
    if (expected.isNull()) {
        QSKIP(qPrintable(QStringLiteral("missing baseline ") + path +
                         QStringLiteral("; rerun with HUGINN_UPDATE_BASELINES=1")));
    }
    QCOMPARE(actual.size(), expected.size());

    qint64 differing = 0;
    for (int y = 0; y < actual.height(); ++y) {
        const auto* left = reinterpret_cast<const QRgb*>(actual.constScanLine(y));
        const auto* right = reinterpret_cast<const QRgb*>(expected.constScanLine(y));
        for (int x = 0; x < actual.width(); ++x) {
            const int dr = qAbs(qRed(left[x]) - qRed(right[x]));
            const int dg = qAbs(qGreen(left[x]) - qGreen(right[x]));
            const int db = qAbs(qBlue(left[x]) - qBlue(right[x]));
            if (qMax(dr, qMax(dg, db)) > 8) {
                ++differing;
            }
        }
    }

    const double ratio = static_cast<double>(differing) / (actual.width() * actual.height());
    if (ratio > 0.002) {
        QString outputDir = qEnvironmentVariable("HUGINN_SCREENSHOT_OUTPUT");
        if (outputDir.isEmpty()) {
            outputDir = QDir::tempPath();
        }
        QDir().mkpath(outputDir);
        const QString actualPath =
            outputDir + QStringLiteral("/huginn-shot-") + name + QStringLiteral(".png");
        actual.save(actualPath);
        QFAIL(qPrintable(QStringLiteral("%1 differs from baseline: %2 px; actual saved to %3")
                             .arg(name)
                             .arg(differing)
                             .arg(actualPath)));
    }
}

} // namespace

class SettingsDialogTest final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void showsCurrentValues();
    void showsHotkeyValues();
    void changesTheme();
    void changesNotifications();
    void changesHotkeys();
    void rejectsInvalidHotkey();
    void reportsUnsupportedPlatform();
    void opensAudioSettings();
    void screenshots();
};

void SettingsDialogTest::initTestCase() {
    qRegisterMetaType<huginn::model::HotkeyBindings>("huginn::model::HotkeyBindings");
}

void SettingsDialogTest::showsCurrentValues() {
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false, hotkeysForTest(),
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
    QCOMPARE(tabs->count(), 6);
    QCOMPARE(theme->currentData().toString(), QStringLiteral("dark"));
    QCOMPARE(key->text(), QStringLiteral("public-key"));
    QCOMPARE(name->text(), QStringLiteral("Ada"));
    QVERIFY(mode->text().contains(QStringLiteral("Push to talk")));
    QVERIFY(key->isReadOnly());
}

void SettingsDialogTest::showsHotkeyValues() {
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false, hotkeysForTest(),
                                      QString(), QString(), QString(),
                                      TransmissionMode::Continuous);
    auto* mute = dialog.findChild<huginn::ui::HotkeyCaptureEdit*>(QStringLiteral("muteHotkeyEdit"));
    auto* deafen =
        dialog.findChild<huginn::ui::HotkeyCaptureEdit*>(QStringLiteral("deafenHotkeyEdit"));
    auto* systemWide = dialog.findChild<QCheckBox*>(QStringLiteral("systemWideHotkeysCheck"));
    auto* status = dialog.findChild<QLabel*>(QStringLiteral("hotkeysStatusLabel"));
    QVERIFY(mute != nullptr);
    QVERIFY(deafen != nullptr);
    QVERIFY(systemWide != nullptr);
    QVERIFY(status != nullptr);
    QCOMPARE(mute->sequence(), QStringLiteral("Ctrl+Shift+U"));
    QCOMPARE(deafen->sequence(), QStringLiteral("Ctrl+Shift+D"));
    QVERIFY(systemWide->isChecked());
    QVERIFY(systemWide->isEnabled());
    QVERIFY(status->text().contains(QStringLiteral("voice channel")));
}

void SettingsDialogTest::changesHotkeys() {
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false, hotkeysForTest(),
                                      QString(), QString(), QString(),
                                      TransmissionMode::Continuous);
    dialog.show();
    auto* mute = dialog.findChild<huginn::ui::HotkeyCaptureEdit*>(QStringLiteral("muteHotkeyEdit"));
    auto* systemWide = dialog.findChild<QCheckBox*>(QStringLiteral("systemWideHotkeysCheck"));
    QVERIFY(mute != nullptr);
    QVERIFY(systemWide != nullptr);

    QSignalSpy bindingsSpy(&dialog, &huginn::ui::SettingsDialog::hotkeyBindingsChanged);
    QSignalSpy enabledSpy(&dialog, &huginn::ui::SettingsDialog::systemWideHotkeysChanged);
    mute->setFocus();
    QTest::keyClick(mute, Qt::Key_U, Qt::ControlModifier | Qt::AltModifier);
    QCOMPARE(mute->sequence(), QStringLiteral("Ctrl+Alt+U"));
    QCOMPARE(bindingsSpy.count(), 1);
    const auto bindings = bindingsSpy.at(0).at(0).value<huginn::model::HotkeyBindings>();
    QCOMPARE(bindings.size(), 2);
    const auto* muteBinding =
        huginn::model::findHotkeyBinding(bindings, huginn::model::HotkeyAction::ToggleMute);
    QVERIFY(muteBinding != nullptr);
    QCOMPARE(muteBinding->sequence, QStringLiteral("Ctrl+Alt+U"));

    QTest::keyClick(mute, Qt::Key_Backspace);
    QVERIFY(mute->sequence().isEmpty());
    QCOMPARE(bindingsSpy.count(), 2);
    const auto cleared = bindingsSpy.at(1).at(0).value<huginn::model::HotkeyBindings>();
    const auto* clearedBinding =
        huginn::model::findHotkeyBinding(cleared, huginn::model::HotkeyAction::ToggleMute);
    QVERIFY(clearedBinding != nullptr);
    QVERIFY(clearedBinding->sequence.isEmpty());

    systemWide->setChecked(false);
    QCOMPARE(enabledSpy.count(), 1);
    QCOMPARE(enabledSpy.at(0).at(0).toBool(), false);
}

void SettingsDialogTest::rejectsInvalidHotkey() {
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false, hotkeysForTest(),
                                      QString(), QString(), QString(),
                                      TransmissionMode::Continuous);
    dialog.show();
    auto* mute = dialog.findChild<huginn::ui::HotkeyCaptureEdit*>(QStringLiteral("muteHotkeyEdit"));
    auto* status = dialog.findChild<QLabel*>(QStringLiteral("hotkeysStatusLabel"));
    QVERIFY(mute != nullptr);
    QVERIFY(status != nullptr);
    QSignalSpy bindingsSpy(&dialog, &huginn::ui::SettingsDialog::hotkeyBindingsChanged);
    mute->setFocus();
    QTest::keyClick(mute, Qt::Key_F1);
    QCOMPARE(mute->sequence(), QStringLiteral("Ctrl+Shift+U"));
    QCOMPARE(bindingsSpy.count(), 0);
    QVERIFY(status->text().contains(QStringLiteral("Ctrl or Alt")));

    QTest::keyClick(mute, Qt::Key_U, Qt::MetaModifier);
    QCOMPARE(mute->sequence(), QStringLiteral("Ctrl+Shift+U"));
    QCOMPARE(bindingsSpy.count(), 0);
}

void SettingsDialogTest::reportsUnsupportedPlatform() {
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false,
                                      hotkeysForTest(false, false), QString(), QString(), QString(),
                                      TransmissionMode::Continuous);
    auto* systemWide = dialog.findChild<QCheckBox*>(QStringLiteral("systemWideHotkeysCheck"));
    auto* status = dialog.findChild<QLabel*>(QStringLiteral("hotkeysStatusLabel"));
    QVERIFY(systemWide != nullptr);
    QVERIFY(status != nullptr);
    QVERIFY(!systemWide->isEnabled());
    QVERIFY(status->text().contains(QStringLiteral("not available")));
}

void SettingsDialogTest::changesTheme() {
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false, hotkeysForTest(),
                                      QString(), QString(), QString(),
                                      TransmissionMode::Continuous);
    auto* theme = dialog.findChild<QComboBox*>(QStringLiteral("themeCombo"));
    QSignalSpy spy(&dialog, &huginn::ui::SettingsDialog::themeChanged);
    theme->setCurrentIndex(theme->findData(QStringLiteral("light")));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("light"));
}

void SettingsDialogTest::changesNotifications() {
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false, hotkeysForTest(),
                                      QString(), QString(), QString(),
                                      TransmissionMode::Continuous);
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
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false, hotkeysForTest(),
                                      QString(), QString(), QString(),
                                      TransmissionMode::Continuous);
    auto* button = dialog.findChild<QPushButton*>(QStringLiteral("openVoiceSettingsButton"));
    QVERIFY(button);
    QSignalSpy spy(&dialog, &huginn::ui::SettingsDialog::audioSettingsRequested);
    button->click();
    QCOMPARE(spy.count(), 1);
}

void SettingsDialogTest::screenshots() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    huginn::ui::SettingsDialog dialog(QStringLiteral("dark"), true, false, hotkeysForTest(),
                                      QStringLiteral("public-key"), QStringLiteral("Ada"),
                                      QStringLiteral("Huginn 0.1.0"), TransmissionMode::Continuous);
    auto* tabs = dialog.findChild<QTabWidget*>(QStringLiteral("settingsTabs"));
    QVERIFY(tabs != nullptr);
    tabs->setCurrentIndex(2);
    dialog.show();
    QCoreApplication::processEvents();
    compareOrUpdate(dialog, QStringLiteral("settings-hotkeys-dark"));
}

QTEST_MAIN(SettingsDialogTest)

#include "test_settings_dialog.moc"
