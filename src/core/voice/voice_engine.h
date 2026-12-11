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

#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>
#include <QVector>

#include "model/voice_state.h"

#include <functional>

#include <memory>

namespace huginn::voice {

using huginn::model::TransmissionMode;
using huginn::model::VoiceDevice;

struct VoicePeerConfig {
    bool polite = true;
    bool canSpeak = true;
    bool selfMute = false;
    bool selfDeaf = false;
    bool serverMute = false;
    bool serverDeaf = false;
    TransmissionMode transmissionMode = TransmissionMode::Continuous;
    QStringList iceUrls;
    QString iceUsername;
    QString iceCredential;
    int maxBitrateBps = 64000;
    bool dtx = true;
    bool fec = true;
    int frameDurationMs = 20;
};

struct VoicePeerCallbacks {
    std::function<void(const QString& type, const QString& negotiationId, const QString& sdp)>
        localDescription;
    std::function<void(const QString& negotiationId, const QJsonValue& candidate)> localCandidate;
    std::function<void()> connected;
    std::function<void(bool fatal, const QString& message)> error;
};

/// One negotiated media peer. Calls are made on the owner's thread except the
/// callbacks, which arrive on WebRTC threads and must be marshalled by the
/// caller.
class VoicePeer {
public:
    virtual ~VoicePeer() = default;
    virtual void start() = 0;
    virtual void setRemoteOffer(const QString& negotiationId, const QString& sdp) = 0;
    virtual void setRemoteAnswer(const QString& negotiationId, const QString& sdp) = 0;
    virtual void addRemoteCandidate(const QString& negotiationId, const QJsonObject& candidate) = 0;
    virtual void setMuted(bool muted) = 0;
    virtual void setDeafened(bool deafened) = 0;
    virtual void setServerMuted(bool muted) = 0;
    virtual void setServerDeafened(bool deafened) = 0;
    /// Enables or disables the microphone track without tearing down the peer.
    /// Used when a live role or member update changes `SPEAK`.
    virtual void setCanSpeak(bool canSpeak) = 0;
    virtual void setTransmissionMode(TransmissionMode mode) = 0;
    virtual void setPushToTalkActive(bool active) = 0;
    virtual void setMicrophoneLevelCallback(std::function<void(double)> callback) = 0;
    virtual void close() = 0;
};

/// A short, local microphone check that does not join a voice session.
class MicrophoneTest {
public:
    virtual ~MicrophoneTest() = default;
    virtual bool start() = 0;
    virtual void stop() = 0;
};

/// The media engine boundary. C02 chooses the implementation; C10 implements
/// the session controller on top of it.
class VoiceEngine {
public:
    virtual ~VoiceEngine() = default;

    [[nodiscard]] virtual bool available() const = 0;
    [[nodiscard]] virtual QString backendName() const = 0;
    [[nodiscard]] virtual QVector<VoiceDevice> inputDevices() = 0;
    [[nodiscard]] virtual QVector<VoiceDevice> outputDevices() = 0;
    virtual bool selectInputDevice(int index) = 0;
    virtual bool selectOutputDevice(int index) = 0;
    [[nodiscard]] virtual std::unique_ptr<VoicePeer> createPeer(const VoicePeerConfig& config,
                                                                VoicePeerCallbacks callbacks) = 0;
    [[nodiscard]] virtual std::unique_ptr<MicrophoneTest>
    createMicrophoneTest(std::function<void(double)> level,
                         std::function<void(const QString&)> error) = 0;
};

/// Returns the engine selected at build time. Without the `voice` feature this
/// is the null engine, which reports itself as unavailable.
[[nodiscard]] std::unique_ptr<VoiceEngine> create_voice_engine();

} // namespace huginn::voice
