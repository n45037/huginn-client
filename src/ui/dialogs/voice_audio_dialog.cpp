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

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

namespace huginn::ui {
namespace {

QString deviceLabel(const huginn::model::VoiceDevice& device) {
    return device.name.isEmpty() ? QStringLiteral("Device %1").arg(device.index + 1) : device.name;
}

} // namespace

VoiceAudioDialog::VoiceAudioDialog(QVector<huginn::model::VoiceDevice> inputs,
                                   QVector<huginn::model::VoiceDevice> outputs, int inputIndex,
                                   int outputIndex, huginn::model::TransmissionMode mode,
                                   bool inVoice, QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("voiceAudioDialog"));
    setWindowTitle(tr("Audio settings"));
    setModal(true);
    setMinimumWidth(460);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 18, 18, 18);
    layout->setSpacing(12);

    auto* title = new QLabel(tr("Voice and audio"), this);
    title->setObjectName(QStringLiteral("voiceAudioTitle"));
    QFont titleFont = title->font();
    titleFont.setBold(true);
    if (titleFont.pixelSize() > 0) {
        titleFont.setPixelSize(titleFont.pixelSize() + 4);
    } else {
        titleFont.setPointSize(qMax(10, titleFont.pointSize() + 2));
    }
    title->setFont(titleFont);
    layout->addWidget(title);

    auto* hint =
        new QLabel(tr("Devices and the transmission mode apply immediately. The microphone test "
                      "opens the selected input and never publishes media."),
                   this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto* form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setSpacing(8);

    inputCombo_ = new QComboBox(this);
    inputCombo_->setObjectName(QStringLiteral("inputDeviceCombo"));
    inputCombo_->setAccessibleName(tr("Input device"));
    for (const auto& device : inputs) {
        inputCombo_->addItem(deviceLabel(device), device.index);
    }
    if (inputCombo_->count() == 0) {
        inputCombo_->addItem(tr("No input devices"), -1);
    }
    inputCombo_->setCurrentIndex(comboIndexFor(inputCombo_, inputIndex));
    form->addRow(tr("Input device"), inputCombo_);

    outputCombo_ = new QComboBox(this);
    outputCombo_->setObjectName(QStringLiteral("outputDeviceCombo"));
    outputCombo_->setAccessibleName(tr("Output device"));
    for (const auto& device : outputs) {
        outputCombo_->addItem(deviceLabel(device), device.index);
    }
    if (outputCombo_->count() == 0) {
        outputCombo_->addItem(tr("No output devices"), -1);
    }
    outputCombo_->setCurrentIndex(comboIndexFor(outputCombo_, outputIndex));
    form->addRow(tr("Output device"), outputCombo_);

    modeCombo_ = new QComboBox(this);
    modeCombo_->setObjectName(QStringLiteral("transmissionModeCombo"));
    modeCombo_->setAccessibleName(tr("Transmission mode"));
    modeCombo_->addItem(tr("Continuous"),
                        static_cast<int>(huginn::model::TransmissionMode::Continuous));
    modeCombo_->addItem(tr("Voice activity"),
                        static_cast<int>(huginn::model::TransmissionMode::VoiceActivity));
    modeCombo_->addItem(tr("Push to talk"),
                        static_cast<int>(huginn::model::TransmissionMode::PushToTalk));
    modeCombo_->setCurrentIndex(comboIndexFor(modeCombo_, static_cast<int>(mode)));
    form->addRow(tr("Transmission"), modeCombo_);
    layout->addLayout(form);

    auto* testRow = new QHBoxLayout();
    testRow->setSpacing(8);
    testButton_ = new QPushButton(tr("Test microphone"), this);
    testButton_->setObjectName(QStringLiteral("microphoneTestButton"));
    testButton_->setCheckable(true);
    testButton_->setEnabled(inputCombo_->currentData().toInt() >= 0 && !inVoice);
    if (inVoice) {
        testButton_->setToolTip(tr("Leave the voice channel before testing the microphone."));
    }
    testRow->addWidget(testButton_);

    level_ = new QProgressBar(this);
    level_->setObjectName(QStringLiteral("microphoneLevel"));
    level_->setRange(0, 100);
    level_->setValue(0);
    level_->setTextVisible(false);
    level_->setFixedHeight(10);
    testRow->addWidget(level_, 1);
    layout->addLayout(testRow);

    testHint_ = new QLabel(inVoice ? tr("The microphone test is unavailable while in voice.")
                                   : tr("Speak normally; the bar shows the selected input."),
                           this);
    testHint_->setWordWrap(true);
    layout->addWidget(testHint_);
    layout->addWidget(testHint_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &VoiceAudioDialog::reject);
    layout->addWidget(buttons);

    connect(inputCombo_, &QComboBox::currentIndexChanged, this, [this](int) {
        const int index = inputCombo_->currentData().toInt();
        testButton_->setEnabled(index >= 0 && !testRunning_);
        if (index >= 0) {
            emit inputDeviceSelected(index);
        }
    });
    connect(outputCombo_, &QComboBox::currentIndexChanged, this, [this](int) {
        const int index = outputCombo_->currentData().toInt();
        if (index >= 0) {
            emit outputDeviceSelected(index);
        }
    });
    connect(modeCombo_, &QComboBox::currentIndexChanged, this, [this](int) {
        const auto selected =
            static_cast<huginn::model::TransmissionMode>(modeCombo_->currentData().toInt());
        emit transmissionModeChanged(selected);
    });
    connect(testButton_, &QPushButton::toggled, this, [this](bool checked) {
        testRunning_ = checked;
        testButton_->setText(checked ? tr("Stop test") : tr("Test microphone"));
        testHint_->setText(checked ? tr("Listening to the selected input…")
                                   : tr("Speak normally; the bar shows the selected input."));
        inputCombo_->setEnabled(!checked);
        outputCombo_->setEnabled(!checked);
        modeCombo_->setEnabled(!checked);
        if (!checked) {
            level_->setValue(0);
        }
        emit microphoneTestRequested(checked);
    });
}

void VoiceAudioDialog::setMicrophoneLevel(double level) {
    level_->setValue(qBound(0, qRound(level * 400.0), 100));
}

void VoiceAudioDialog::reject() {
    stopMicrophoneTest();
    QDialog::reject();
}

void VoiceAudioDialog::stopMicrophoneTest() {
    if (testButton_->isChecked()) {
        testButton_->setChecked(false);
    } else {
        testRunning_ = false;
    }
}

int VoiceAudioDialog::comboIndexFor(const QComboBox* combo, int value) {
    const int index = combo->findData(value);
    return index >= 0 ? index : 0;
}

} // namespace huginn::ui
