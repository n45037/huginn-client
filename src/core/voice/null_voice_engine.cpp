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

#include "core/voice/voice_engine.h"

namespace huginn::voice {
namespace {

class NullVoiceEngine final : public VoiceEngine {
public:
    [[nodiscard]] bool available() const override { return false; }
    [[nodiscard]] QString backendName() const override { return QStringLiteral("null"); }
    [[nodiscard]] QVector<VoiceDevice> inputDevices() override { return {}; }
    [[nodiscard]] QVector<VoiceDevice> outputDevices() override { return {}; }
    bool selectInputDevice(int) override { return false; }
    bool selectOutputDevice(int) override { return false; }
    [[nodiscard]] std::unique_ptr<VoicePeer> createPeer(const VoicePeerConfig&,
                                                        VoicePeerCallbacks) override {
        return nullptr;
    }
    [[nodiscard]] std::unique_ptr<MicrophoneTest>
    createMicrophoneTest(std::function<void(double)>,
                         std::function<void(const QString&)>) override {
        return nullptr;
    }
};

} // namespace

std::unique_ptr<VoiceEngine> create_voice_engine() {
    // The voice feature compiles webrtc_voice_engine.cpp instead of this file.
    return std::make_unique<NullVoiceEngine>();
}

} // namespace huginn::voice
