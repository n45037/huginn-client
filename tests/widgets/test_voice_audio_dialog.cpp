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

#include "ui/dialogs/voice_audio_dialog.h"
#include "ui/theme.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

using huginn::model::TransmissionMode;
using huginn::model::VoiceDevice;

namespace {

QVector<VoiceDevice> inputs() {
    return {{0, QStringLiteral("Built-in Microphone"), QStringLiteral("mic-guid")},
            {1, QStringLiteral("USB Microphone"), QStringLiteral("usb-guid")}};
}

QVector<VoiceDevice> outputs() {
    return {{0, QStringLiteral("Built-in Output"), QStringLiteral("out-guid")}};
}

#if defined(Q_OS_MACOS)
constexpr const char* kBaselinePlatform = "macos";
#elif defined(Q_OS_WIN)
constexpr const char* kBaselinePlatform = "windows";
#else
constexpr const char* kBaselinePlatform = "linux";
#endif

QString baselinePath(const QString& name) {
    return QStringLiteral(HUGINN_TEST_SOURCE_DIR) + QStringLiteral("/baselines/") +
           QString::fromUtf8(kBaselinePlatform) + QStringLiteral("/") + name +
           QStringLiteral(".png");
}

void compareOrUpdate(QWidget& widget, const QString& name) {
    const QString path = baselinePath(name);
    const QImage actual = widget.grab().toImage();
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
    QCOMPARE(actual, expected);
}

} // namespace

class VoiceAudioDialogTest final : public QObject {
    Q_OBJECT

private slots:
    void populatesDevicesAndMode();
    void emitsDeviceAndModeChanges();
    void drivesTheMicrophoneTest();
    void disablesTheTestInVoice();
    void handlesMissingDevices();
    void screenshot();
};

void VoiceAudioDialogTest::populatesDevicesAndMode() {
    huginn::ui::VoiceAudioDialog dialog(inputs(), outputs(), 1, 0, TransmissionMode::VoiceActivity,
                                        false);
    dialog.show();
    auto* inputCombo = dialog.findChild<QComboBox*>(QStringLiteral("inputDeviceCombo"));
    auto* outputCombo = dialog.findChild<QComboBox*>(QStringLiteral("outputDeviceCombo"));
    auto* modeCombo = dialog.findChild<QComboBox*>(QStringLiteral("transmissionModeCombo"));
    QVERIFY(inputCombo);
    QVERIFY(outputCombo);
    QVERIFY(modeCombo);
    QCOMPARE(inputCombo->count(), 2);
    QCOMPARE(inputCombo->currentData().toInt(), 1);
    QCOMPARE(outputCombo->count(), 1);
    QCOMPARE(outputCombo->currentData().toInt(), 0);
    QCOMPARE(modeCombo->currentData().toInt(), static_cast<int>(TransmissionMode::VoiceActivity));
}

void VoiceAudioDialogTest::emitsDeviceAndModeChanges() {
    huginn::ui::VoiceAudioDialog dialog(inputs(), outputs(), 1, 0, TransmissionMode::Continuous,
                                        false);
    dialog.show();
    auto* inputCombo = dialog.findChild<QComboBox*>(QStringLiteral("inputDeviceCombo"));
    auto* modeCombo = dialog.findChild<QComboBox*>(QStringLiteral("transmissionModeCombo"));
    QSignalSpy inputSpy(&dialog, &huginn::ui::VoiceAudioDialog::inputDeviceSelected);
    QSignalSpy outputSpy(&dialog, &huginn::ui::VoiceAudioDialog::outputDeviceSelected);
    QSignalSpy modeSpy(&dialog, &huginn::ui::VoiceAudioDialog::transmissionModeChanged);

    inputCombo->setCurrentIndex(0);
    QCOMPARE(inputSpy.count(), 1);
    QCOMPARE(inputSpy.at(0).at(0).toInt(), 0);

    modeCombo->setCurrentIndex(modeCombo->findData(static_cast<int>(TransmissionMode::PushToTalk)));
    QCOMPARE(modeSpy.count(), 1);
    QCOMPARE(modeSpy.at(0).at(0).value<TransmissionMode>(), TransmissionMode::PushToTalk);

    auto* outputCombo = dialog.findChild<QComboBox*>(QStringLiteral("outputDeviceCombo"));
    outputCombo->setCurrentIndex(0);
    QCOMPARE(outputSpy.count(), 0); // already selected
}

void VoiceAudioDialogTest::drivesTheMicrophoneTest() {
    huginn::ui::VoiceAudioDialog dialog(inputs(), outputs(), 1, 0, TransmissionMode::Continuous,
                                        false);
    dialog.show();
    auto* testButton = dialog.findChild<QPushButton*>(QStringLiteral("microphoneTestButton"));
    auto* level = dialog.findChild<QProgressBar*>(QStringLiteral("microphoneLevel"));
    QVERIFY(testButton);
    QVERIFY(level);
    QSignalSpy testSpy(&dialog, &huginn::ui::VoiceAudioDialog::microphoneTestRequested);

    testButton->click();
    QCOMPARE(testSpy.count(), 1);
    QCOMPARE(testSpy.at(0).at(0).toBool(), true);
    QCOMPARE(testButton->text(), QStringLiteral("Stop test"));
    dialog.setMicrophoneLevel(0.10);
    QCOMPARE(level->value(), 40);

    dialog.close();
    QCOMPARE(testSpy.count(), 2);
    QCOMPARE(testSpy.at(1).at(0).toBool(), false);
}

void VoiceAudioDialogTest::disablesTheTestInVoice() {
    huginn::ui::VoiceAudioDialog dialog(inputs(), outputs(), 0, 0, TransmissionMode::Continuous,
                                        true);
    auto* testButton = dialog.findChild<QPushButton*>(QStringLiteral("microphoneTestButton"));
    QVERIFY(testButton);
    QVERIFY(!testButton->isEnabled());
}

void VoiceAudioDialogTest::handlesMissingDevices() {
    huginn::ui::VoiceAudioDialog dialog({}, {}, -1, -1, TransmissionMode::Continuous, false);
    dialog.show();
    auto* inputCombo = dialog.findChild<QComboBox*>(QStringLiteral("inputDeviceCombo"));
    auto* testButton = dialog.findChild<QPushButton*>(QStringLiteral("microphoneTestButton"));
    QVERIFY(inputCombo);
    QVERIFY(testButton);
    QCOMPARE(inputCombo->count(), 1);
    QCOMPARE(inputCombo->currentData().toInt(), -1);
    QVERIFY(!testButton->isEnabled());
}

void VoiceAudioDialogTest::screenshot() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    huginn::ui::VoiceAudioDialog dialog(inputs(), outputs(), 0, 0, TransmissionMode::VoiceActivity,
                                        false);
    dialog.show();
    QCoreApplication::processEvents();
    compareOrUpdate(dialog, QStringLiteral("voice-audio-dark"));
}

QTEST_MAIN(VoiceAudioDialogTest)

#include "test_voice_audio_dialog.moc"
