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

#include "model/voice_state.h"

#include <QDialog>
#include <QVector>

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;

namespace huginn::ui {

/// Voice and audio preferences. The dialog is presentational: it receives the
/// device lists, the current selection, and the transmission mode, and emits
/// intents. The app forwards those intents to the session controller.
class VoiceAudioDialog final : public QDialog {
    Q_OBJECT

public:
    VoiceAudioDialog(QVector<huginn::model::VoiceDevice> inputs,
                     QVector<huginn::model::VoiceDevice> outputs, int inputIndex, int outputIndex,
                     huginn::model::TransmissionMode mode, bool inVoice, QWidget* parent = nullptr);

    void setMicrophoneLevel(double level);

signals:
    void inputDeviceSelected(int index);
    void outputDeviceSelected(int index);
    void transmissionModeChanged(huginn::model::TransmissionMode mode);
    void microphoneTestRequested(bool start);

protected:
    void reject() override;

private:
    void stopMicrophoneTest();
    [[nodiscard]] static int comboIndexFor(const QComboBox* combo, int value);

    QComboBox* inputCombo_ = nullptr;
    QComboBox* outputCombo_ = nullptr;
    QComboBox* modeCombo_ = nullptr;
    QPushButton* testButton_ = nullptr;
    QProgressBar* level_ = nullptr;
    QLabel* testHint_ = nullptr;
    bool testRunning_ = false;
};

} // namespace huginn::ui
