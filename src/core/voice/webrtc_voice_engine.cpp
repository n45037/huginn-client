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

#include "api/audio/audio_device.h"
#include "api/audio/audio_device_defines.h"
#include "api/audio/create_audio_device_module.h"
#include "api/audio_options.h"
#include "api/create_modular_peer_connection_factory.h"
#include "api/enable_media_with_defaults.h"
#include "api/environment/environment.h"
#include "api/environment/environment_factory.h"
#include "api/jsep.h"
#include "api/make_ref_counted.h"
#include "api/media_stream_interface.h"
#include "api/media_types.h"
#include "api/peer_connection_interface.h"
#include "api/rtp_parameters.h"
#include "api/rtp_sender_interface.h"
#include "api/rtp_transceiver_interface.h"
#include "api/scoped_refptr.h"
#include "api/set_remote_description_observer_interface.h"

#include "rtc_base/logging.h"
#include "rtc_base/thread.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>
#include <QUuid>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace huginn::voice {
namespace {

constexpr int kAdmMaxDeviceNameSize = 128;
constexpr int kAdmMaxGuidSize = 128;

QString freshNegotiationId() {
    return QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-'));
}

/// DTLS-SRTP is mandatory. Refuse an SDP without a certificate fingerprint
/// before handing it to the peer connection.
bool hasDtlsFingerprint(const QString& sdp) {
    return sdp.contains(QStringLiteral("a=fingerprint:"), Qt::CaseInsensitive);
}

/// Rewrites the Opus fmtp parameters in an SDP offer. libwebrtc builds the
/// media sections, but the codec policy (DTX, FEC, maximum average bitrate)
/// comes from the nest's VoiceSession. Answers are left untouched: the server
/// selects the final values from the offer.
QString applyOpusPolicy(const QString& sdp, const VoicePeerConfig& config) {
    QStringList lines = sdp.split(QStringLiteral("\r\n"));
    QString payloadType;
    for (const QString& line : lines) {
        if (line.startsWith(QStringLiteral("a=rtpmap:")) &&
            line.contains(QStringLiteral(" opus/48000"), Qt::CaseInsensitive)) {
            const QString rest = line.mid(QStringLiteral("a=rtpmap:").size());
            payloadType = rest.section(QLatin1Char(' '), 0, 0);
            break;
        }
    }
    if (payloadType.isEmpty()) {
        return sdp;
    }
    const QString prefix = QStringLiteral("a=fmtp:") + payloadType + QLatin1Char(' ');
    for (QString& line : lines) {
        if (!line.startsWith(prefix)) {
            continue;
        }
        QStringList parameters;
        const QStringList existing = line.mid(prefix.size()).split(QLatin1Char(';'));
        for (const QString& parameter : existing) {
            const QString trimmed = parameter.trimmed();
            if (trimmed.isEmpty()) {
                continue;
            }
            const QString key = trimmed.section(QLatin1Char('='), 0, 0);
            if (key == QStringLiteral("useinbandfec") || key == QStringLiteral("usedtx") ||
                key == QStringLiteral("maxaveragebitrate")) {
                continue;
            }
            parameters.append(trimmed);
        }
        parameters.append(QStringLiteral("minptime=10"));
        parameters.append(QStringLiteral("useinbandfec=%1").arg(config.fec ? 1 : 0));
        if (config.dtx) {
            parameters.append(QStringLiteral("usedtx=1"));
        }
        if (config.maxBitrateBps > 0) {
            parameters.append(QStringLiteral("maxaveragebitrate=%1").arg(config.maxBitrateBps));
        }
        line = prefix + parameters.join(QLatin1Char(';'));
    }
    return lines.join(QStringLiteral("\r\n"));
}

class PeerObserver final : public webrtc::PeerConnectionObserver {
public:
    explicit PeerObserver(VoicePeerCallbacks callbacks) : callbacks_(std::move(callbacks)) {}

    void OnSignalingChange(webrtc::PeerConnectionInterface::SignalingState) override {}
    void OnDataChannel(webrtc::scoped_refptr<webrtc::DataChannelInterface>) override {}
    void OnIceGatheringChange(webrtc::PeerConnectionInterface::IceGatheringState state) override {
        if (state == webrtc::PeerConnectionInterface::IceGatheringState::kIceGatheringComplete &&
            callbacks_.localCandidate) {
            callbacks_.localCandidate(QString(), QJsonValue::Null);
        }
    }

    void OnIceCandidate(const webrtc::IceCandidateInterface* candidate) override {
        QJsonObject value;
        value[QStringLiteral("candidate")] = QString::fromStdString(candidate->ToString());
        value[QStringLiteral("sdp_mid")] = QString::fromStdString(candidate->sdp_mid());
        value[QStringLiteral("sdp_mline_index")] = candidate->sdp_mline_index();
        if (callbacks_.localCandidate) {
            callbacks_.localCandidate(QString(), value);
        }
    }

    void OnConnectionChange(webrtc::PeerConnectionInterface::PeerConnectionState state) override {
        if (state == webrtc::PeerConnectionInterface::PeerConnectionState::kConnected &&
            callbacks_.connected) {
            callbacks_.connected();
        } else if (state == webrtc::PeerConnectionInterface::PeerConnectionState::kFailed &&
                   callbacks_.error) {
            callbacks_.error(false, QStringLiteral("The media connection failed."));
        }
    }

    void OnTrack(webrtc::scoped_refptr<webrtc::RtpTransceiverInterface> transceiver) override {
        if (onTrack) {
            onTrack(std::move(transceiver));
        }
    }

    std::function<void(webrtc::scoped_refptr<webrtc::RtpTransceiverInterface>)> onTrack;

private:
    VoicePeerCallbacks callbacks_;
};

class CreateObserver : public webrtc::CreateSessionDescriptionObserver {
public:
    using Success = std::function<void(std::unique_ptr<webrtc::SessionDescriptionInterface>)>;
    using Failure = std::function<void(const QString&)>;

    CreateObserver(Success success, Failure failure)
        : success_(std::move(success)), failure_(std::move(failure)) {}

    void OnSuccess(webrtc::SessionDescriptionInterface* description) override {
        success_(std::unique_ptr<webrtc::SessionDescriptionInterface>(description));
    }

    void OnFailure(webrtc::RTCError error) override {
        failure_(QString::fromStdString(error.message()));
    }

private:
    Success success_;
    Failure failure_;
};

class SetObserver : public webrtc::SetSessionDescriptionObserver {
public:
    using Success = std::function<void()>;
    using Failure = std::function<void(const QString&)>;

    SetObserver(Success success, Failure failure)
        : success_(std::move(success)), failure_(std::move(failure)) {}

    void OnSuccess() override { success_(); }
    void OnFailure(webrtc::RTCError error) override {
        failure_(QString::fromStdString(error.message()));
    }

private:
    Success success_;
    Failure failure_;
};

class SetRemoteObserver : public webrtc::SetRemoteDescriptionObserverInterface {
public:
    using Success = std::function<void()>;
    using Failure = std::function<void(const QString&)>;

    SetRemoteObserver(Success success, Failure failure)
        : success_(std::move(success)), failure_(std::move(failure)) {}

    void OnSetRemoteDescriptionComplete(webrtc::RTCError error) override {
        if (error.ok()) {
            success_();
        } else {
            failure_(QString::fromStdString(error.message()));
        }
    }

private:
    Success success_;
    Failure failure_;
};

/// Receives captured frames from the local audio source. It drives the
/// microphone meter and the voice-activity gate.
class LocalAudioSink final : public webrtc::AudioTrackSinkInterface {
public:
    explicit LocalAudioSink(std::function<void(double)> onLevel) : onLevel_(std::move(onLevel)) {}

    void OnData(const void* audio_data, int bits_per_sample, int /* sample_rate */,
                size_t number_of_channels, size_t number_of_frames) override {
        if (audio_data == nullptr || bits_per_sample != 16 || number_of_frames == 0) {
            return;
        }
        const auto* samples = static_cast<const int16_t*>(audio_data);
        const size_t count = number_of_frames * std::max<size_t>(1, number_of_channels);
        double sum = 0.0;
        for (size_t index = 0; index < count; ++index) {
            const double value = static_cast<double>(samples[index]) / 32768.0;
            sum += value * value;
        }
        const double rms = std::sqrt(sum / static_cast<double>(count));
        onLevel_(std::min(1.0, rms));
    }

private:
    std::function<void(double)> onLevel_;
};

class WebRtcVoicePeer final : public VoicePeer {
public:
    WebRtcVoicePeer(webrtc::scoped_refptr<webrtc::PeerConnectionFactoryInterface> factory,
                    webrtc::Thread* signalingThread, VoicePeerConfig config,
                    VoicePeerCallbacks callbacks)
        : factory_(std::move(factory)), signalingThread_(signalingThread),
          config_(std::move(config)), callbacks_(std::move(callbacks)) {
        muted_.store(config_.selfMute);
        deafened_.store(config_.selfDeaf);
        serverMute_.store(config_.serverMute);
        serverDeaf_.store(config_.serverDeaf);
        canSpeak_.store(config_.canSpeak);
        mode_.store(config_.transmissionMode);
    }

    ~WebRtcVoicePeer() override { close(); }

    void start() override {
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this] { startImpl(); });
        }
    }

    void setRemoteOffer(const QString& negotiationId, const QString& sdp) override {
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall(
                [this, negotiationId, sdp] { setRemoteOfferImpl(negotiationId, sdp); });
        }
    }

    void setRemoteAnswer(const QString& negotiationId, const QString& sdp) override {
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall(
                [this, negotiationId, sdp] { setRemoteAnswerImpl(negotiationId, sdp); });
        }
    }

    void addRemoteCandidate(const QString& negotiationId, const QJsonObject& candidate) override {
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this, negotiationId, candidate] {
                addRemoteCandidateImpl(negotiationId, candidate);
            });
        }
    }

    void setMuted(bool muted) override {
        muted_.store(muted);
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this] { applyLocalGate(); });
        }
    }

    void setDeafened(bool deafened) override {
        deafened_.store(deafened);
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this] {
                applyLocalGate();
                applyRemoteGateImpl();
            });
        }
    }

    void setServerMuted(bool muted) override {
        serverMute_.store(muted);
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this] { applyLocalGate(); });
        }
    }

    void setServerDeafened(bool deafened) override {
        serverDeaf_.store(deafened);
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this] { applyRemoteGateImpl(); });
        }
    }

    void setCanSpeak(bool canSpeak) override {
        canSpeak_.store(canSpeak);
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this] { applyCanSpeakImpl(); });
        }
    }

    void setTransmissionMode(TransmissionMode mode) override {
        mode_.store(mode);
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this] { applyLocalGate(); });
        }
    }

    void setPushToTalkActive(bool active) override {
        pushToTalkActive_.store(active);
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this] { applyLocalGate(); });
        }
    }

    void setMicrophoneLevelCallback(std::function<void(double)> callback) override {
        std::lock_guard<std::mutex> lock(callbackMutex_);
        levelCallback_ = std::move(callback);
    }

    void close() override {
        if (closed_.exchange(true)) {
            return;
        }
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this] { closeImpl(); });
        }
    }

private:
    void startImpl() {
        if (peer_ != nullptr) {
            return;
        }
        webrtc::PeerConnectionInterface::RTCConfiguration configuration;
        configuration.sdp_semantics = webrtc::SdpSemantics::kUnifiedPlan;
        for (const QString& url : config_.iceUrls) {
            webrtc::PeerConnectionInterface::IceServer server;
            server.urls = {url.toStdString()};
            if (!config_.iceUsername.isEmpty()) {
                server.username = config_.iceUsername.toStdString();
            }
            if (!config_.iceCredential.isEmpty()) {
                server.password = config_.iceCredential.toStdString();
            }
            configuration.servers.push_back(std::move(server));
        }

        VoicePeerCallbacks observerCallbacks = callbacks_;
        observerCallbacks.localCandidate = [this](const QString&, const QJsonValue& value) {
            if (callbacks_.localCandidate) {
                callbacks_.localCandidate(activeNegotiationId_, value);
            }
        };
        auto* observer = new PeerObserver(std::move(observerCallbacks));
        observer->onTrack = [this](webrtc::scoped_refptr<webrtc::RtpTransceiverInterface> t) {
            onRemoteTrack(std::move(t));
        };
        webrtc::PeerConnectionDependencies dependencies(observer);
        auto created =
            factory_->CreatePeerConnectionOrError(configuration, std::move(dependencies));
        if (!created.ok()) {
            fail(true, QStringLiteral("The media peer could not be created."));
            return;
        }
        peer_ = created.value();

        if (!config_.canSpeak) {
            // Listen-only: no microphone track, but the offer still needs an
            // audio m-line so the SFU can send the channel's audio to us.
            webrtc::RtpTransceiverInit init;
            init.direction = webrtc::RtpTransceiverDirection::kRecvOnly;
            auto added = peer_->AddTransceiver(webrtc::MediaType::AUDIO, init);
            if (!added.ok()) {
                fail(true, QStringLiteral("The receive audio transceiver could not be added."));
                return;
            }
            createOffer();
            return;
        }

        source_ = factory_->CreateAudioSource(webrtc::AudioOptions());
        auto track =
            factory_->CreateAudioTrack(QStringLiteral("huginn-audio").toStdString(), source_.get());
        if (track == nullptr) {
            fail(true, QStringLiteral("The microphone track could not be created."));
            return;
        }
        {
            std::lock_guard<std::mutex> lock(gateMutex_);
            track_ = track;
            applyLocalGateLocked();
        }
        auto added = peer_->AddTrack(track, {QStringLiteral("huginn").toStdString()});
        if (!added.ok()) {
            fail(true, QStringLiteral("The microphone track could not be added."));
            return;
        }
        localSink_ =
            std::make_unique<LocalAudioSink>([this](double level) { onLocalLevel(level); });
        source_->AddSink(localSink_.get());
        createOffer();
    }

    void createOffer() {
        localOfferPending_ = true;
        pendingOfferId_ = freshNegotiationId();
        activeNegotiationId_ = pendingOfferId_;
        auto observer = webrtc::make_ref_counted<CreateObserver>(
            [this](std::unique_ptr<webrtc::SessionDescriptionInterface> description) {
                if (closed_.load() || peer_ == nullptr) {
                    return;
                }
                if (description == nullptr) {
                    fail(false, QStringLiteral("The offer could not be created."));
                    return;
                }
                const QString sdp =
                    applyOpusPolicy(QString::fromStdString(description->ToString()), config_);
                auto policyApplied =
                    webrtc::CreateSessionDescription(webrtc::SdpType::kOffer, sdp.toStdString());
                if (policyApplied == nullptr) {
                    fail(false, QStringLiteral("The offer could not be prepared."));
                    return;
                }
                auto setObserver = webrtc::make_ref_counted<SetObserver>(
                    [this, sdp] {
                        if (closed_.load() || peer_ == nullptr) {
                            return;
                        }
                        applySenderPolicyImpl();
                        if (callbacks_.localDescription) {
                            callbacks_.localDescription(QStringLiteral("offer"), pendingOfferId_,
                                                        sdp);
                        }
                    },
                    [this](const QString& message) { fail(false, message); });
                peer_->SetLocalDescription(setObserver.get(), policyApplied.release());
            },
            [this](const QString& message) { fail(false, message); });
        peer_->CreateOffer(observer.get(),
                           webrtc::PeerConnectionInterface::RTCOfferAnswerOptions());
    }

    void setRemoteOfferImpl(const QString& negotiationId, const QString& sdp) {
        if (peer_ == nullptr) {
            return;
        }
        if (localOfferPending_) {
            if (!config_.polite) {
                fail(false, QStringLiteral("The media negotiation conflicted."));
                return;
            }
            // Perfect negotiation: roll back our offer, answer the remote
            // offer, then send a fresh offer under a new negotiation ID.
            auto rollback = webrtc::CreateRollbackSessionDescription();
            auto observer = webrtc::make_ref_counted<SetObserver>(
                [this, negotiationId, sdp] {
                    localOfferPending_ = false;
                    applyRemoteOffer(negotiationId, sdp, true);
                },
                [this](const QString& message) { fail(false, message); });
            peer_->SetLocalDescription(observer.get(), rollback.release());
            return;
        }
        applyRemoteOffer(negotiationId, sdp, false);
    }

    void applyRemoteOffer(const QString& negotiationId, const QString& sdp, bool reoffer) {
        if (!hasDtlsFingerprint(sdp)) {
            fail(false, QStringLiteral("The remote offer has no DTLS fingerprint."));
            return;
        }
        auto description =
            webrtc::CreateSessionDescription(webrtc::SdpType::kOffer, sdp.toStdString());
        if (description == nullptr) {
            fail(false, QStringLiteral("The remote offer is invalid."));
            return;
        }
        activeNegotiationId_ = negotiationId;
        auto observer = webrtc::make_ref_counted<SetRemoteObserver>(
            [this, negotiationId, reoffer] {
                if (closed_.load() || peer_ == nullptr) {
                    return;
                }
                auto answer = webrtc::make_ref_counted<CreateObserver>(
                    [this, negotiationId,
                     reoffer](std::unique_ptr<webrtc::SessionDescriptionInterface> description) {
                        if (description == nullptr) {
                            fail(false, QStringLiteral("The answer could not be created."));
                            return;
                        }
                        const QString answerSdp = QString::fromStdString(description->ToString());
                        auto answerDescription = webrtc::CreateSessionDescription(
                            webrtc::SdpType::kAnswer, answerSdp.toStdString());
                        if (answerDescription == nullptr) {
                            fail(false, QStringLiteral("The answer could not be prepared."));
                            return;
                        }
                        auto setObserver = webrtc::make_ref_counted<SetObserver>(
                            [this, negotiationId, answerSdp, reoffer] {
                                if (closed_.load() || peer_ == nullptr) {
                                    return;
                                }
                                applySenderPolicyImpl();
                                if (callbacks_.localDescription) {
                                    callbacks_.localDescription(QStringLiteral("answer"),
                                                                negotiationId, answerSdp);
                                }
                                if (reoffer) {
                                    createOffer();
                                }
                            },
                            [this](const QString& message) { fail(false, message); });
                        peer_->SetLocalDescription(setObserver.get(), answerDescription.release());
                    },
                    [this](const QString& message) { fail(false, message); });
                peer_->CreateAnswer(answer.get(),
                                    webrtc::PeerConnectionInterface::RTCOfferAnswerOptions());
            },
            [this](const QString& message) { fail(false, message); });
        peer_->SetRemoteDescription(std::move(description), observer);
    }

    void setRemoteAnswerImpl(const QString& negotiationId, const QString& sdp) {
        if (peer_ == nullptr || !localOfferPending_) {
            return;
        }
        if (!negotiationId.isEmpty() && negotiationId != pendingOfferId_) {
            return;
        }
        if (!hasDtlsFingerprint(sdp)) {
            fail(false, QStringLiteral("The remote answer has no DTLS fingerprint."));
            return;
        }
        auto description =
            webrtc::CreateSessionDescription(webrtc::SdpType::kAnswer, sdp.toStdString());
        if (description == nullptr) {
            fail(false, QStringLiteral("The remote answer is invalid."));
            return;
        }
        activeNegotiationId_ = pendingOfferId_;
        auto observer = webrtc::make_ref_counted<SetRemoteObserver>(
            [this] {
                if (closed_.load() || peer_ == nullptr) {
                    return;
                }
                localOfferPending_ = false;
                applySenderPolicyImpl();
                if (speakReofferPending_) {
                    speakReofferPending_ = false;
                    createOffer();
                }
            },
            [this](const QString& message) { fail(false, message); });
        peer_->SetRemoteDescription(std::move(description), observer);
    }

    void addRemoteCandidateImpl(const QString& negotiationId, const QJsonObject& candidate) {
        if (peer_ == nullptr) {
            return;
        }
        if (!negotiationId.isEmpty() && !activeNegotiationId_.isEmpty() &&
            negotiationId != activeNegotiationId_) {
            // A candidate for a stale negotiation is discarded, not fatal.
            return;
        }
        const QString sdpMid = candidate.value(QStringLiteral("sdp_mid")).toString();
        const int sdpLine = candidate.value(QStringLiteral("sdp_mline_index")).toInt();
        const QString value = candidate.value(QStringLiteral("candidate")).toString();
        if (value.isEmpty()) {
            return;
        }
        auto ice =
            webrtc::CreateIceCandidate(sdpMid.toStdString(), sdpLine, value.toStdString(), nullptr);
        if (ice == nullptr) {
            return;
        }
        peer_->AddIceCandidate(std::unique_ptr<webrtc::IceCandidateInterface>(ice),
                               [](webrtc::RTCError) {});
    }

    void onRemoteTrack(webrtc::scoped_refptr<webrtc::RtpTransceiverInterface> transceiver) {
        if (transceiver == nullptr || transceiver->receiver() == nullptr) {
            return;
        }
        auto track = transceiver->receiver()->track();
        if (track == nullptr || track->kind() != webrtc::MediaStreamTrackInterface::kAudioKind) {
            return;
        }
        auto audio = webrtc::scoped_refptr<webrtc::AudioTrackInterface>(
            static_cast<webrtc::AudioTrackInterface*>(track.get()));
        if (audio == nullptr) {
            return;
        }
        audio->set_enabled(remoteEnabled());
        remoteTracks_.push_back(std::move(audio));
    }

    void onLocalLevel(double level) {
        const auto now = std::chrono::steady_clock::now().time_since_epoch();
        const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
        std::function<void(double)> callback;
        {
            std::lock_guard<std::mutex> lock(callbackMutex_);
            callback = levelCallback_;
        }
        if (callback && nowMs - lastLevelMs_.exchange(nowMs) >= 50) {
            const bool gated = muted_.load() || deafened_.load() || serverMute_.load();
            callback(gated ? 0.0 : level);
        }
        if (mode_.load() == TransmissionMode::VoiceActivity) {
            if (level > 0.015) {
                lastVoiceMs_.store(nowMs);
            }
            const bool active = nowMs - lastVoiceMs_.load() <= 400;
            if (voiceActive_.exchange(active) != active && signalingThread_ != nullptr) {
                signalingThread_->PostTask([this] { applyLocalGate(); });
            }
        }
    }

    void applyLocalGate() {
        std::lock_guard<std::mutex> lock(gateMutex_);
        applyLocalGateLocked();
    }

    void applyCanSpeakImpl() {
        if (peer_ == nullptr) {
            return;
        }
        const bool speak = canSpeak_.load();
        if (speak && track_ == nullptr) {
            auto source = factory_->CreateAudioSource(webrtc::AudioOptions());
            auto track = factory_->CreateAudioTrack(QStringLiteral("huginn-audio").toStdString(),
                                                    source.get());
            if (track == nullptr) {
                fail(false, QStringLiteral("The microphone track could not be created."));
                return;
            }
            webrtc::scoped_refptr<webrtc::RtpTransceiverInterface> transceiver;
            for (const auto& candidate : peer_->GetTransceivers()) {
                if (candidate != nullptr && candidate->media_type() == webrtc::MediaType::AUDIO &&
                    candidate->sender() != nullptr) {
                    transceiver = candidate;
                    break;
                }
            }
            if (transceiver != nullptr) {
                if (!transceiver->sender()->SetTrack(track.get())) {
                    fail(false, QStringLiteral("The microphone track could not be attached."));
                    return;
                }
                const auto changed =
                    transceiver->SetDirectionWithError(webrtc::RtpTransceiverDirection::kSendRecv);
                if (!changed.ok()) {
                    transceiver->sender()->SetTrack(nullptr);
                    fail(false, QStringLiteral("The microphone could not be enabled."));
                    return;
                }
            } else {
                webrtc::RtpTransceiverInit init;
                init.direction = webrtc::RtpTransceiverDirection::kSendRecv;
                auto added = peer_->AddTransceiver(webrtc::MediaType::AUDIO, init);
                if (!added.ok()) {
                    fail(false, QStringLiteral("The microphone could not be enabled."));
                    return;
                }
                transceiver = added.value();
                if (!transceiver->sender()->SetTrack(track.get())) {
                    fail(false, QStringLiteral("The microphone track could not be attached."));
                    return;
                }
            }
            {
                std::lock_guard<std::mutex> lock(gateMutex_);
                source_ = source;
                track_ = track;
                applyLocalGateLocked();
            }
            auto sink =
                std::make_unique<LocalAudioSink>([this](double level) { onLocalLevel(level); });
            source->AddSink(sink.get());
            localSink_ = std::move(sink);
            if (localOfferPending_) {
                speakReofferPending_ = true;
            } else {
                createOffer();
            }
            return;
        }
        if (!speak && track_ != nullptr) {
            for (const auto& candidate : peer_->GetTransceivers()) {
                if (candidate == nullptr || candidate->sender() == nullptr ||
                    candidate->sender()->track() != track_.get()) {
                    continue;
                }
                candidate->sender()->SetTrack(nullptr);
                candidate->SetDirectionWithError(webrtc::RtpTransceiverDirection::kRecvOnly);
                break;
            }
            std::unique_ptr<LocalAudioSink> sink;
            webrtc::scoped_refptr<webrtc::AudioSourceInterface> source;
            {
                std::lock_guard<std::mutex> lock(gateMutex_);
                sink = std::move(localSink_);
                source = source_;
                track_ = nullptr;
                source_ = nullptr;
            }
            if (sink != nullptr && source != nullptr) {
                source->RemoveSink(sink.get());
            }
            sink.reset();
            if (localOfferPending_) {
                speakReofferPending_ = true;
            } else {
                createOffer();
            }
        }
    }

    void applyLocalGateLocked() {
        if (track_ == nullptr) {
            return;
        }
        if (muted_.load() || deafened_.load() || serverMute_.load()) {
            track_->set_enabled(false);
            return;
        }
        switch (mode_.load()) {
        case TransmissionMode::Continuous:
            track_->set_enabled(true);
            break;
        case TransmissionMode::PushToTalk:
            track_->set_enabled(pushToTalkActive_.load());
            break;
        case TransmissionMode::VoiceActivity:
            track_->set_enabled(voiceActive_.load());
            break;
        }
    }

    [[nodiscard]] bool remoteEnabled() const { return !deafened_.load() && !serverDeaf_.load(); }

    void applyRemoteGateImpl() {
        const bool enabled = remoteEnabled();
        for (const auto& track : remoteTracks_) {
            if (track != nullptr) {
                track->set_enabled(enabled);
            }
        }
    }

    void applySenderPolicyImpl() {
        if (peer_ == nullptr) {
            return;
        }
        for (const auto& transceiver : peer_->GetTransceivers()) {
            if (transceiver == nullptr || transceiver->media_type() != webrtc::MediaType::AUDIO) {
                continue;
            }
            auto sender = transceiver->sender();
            if (sender == nullptr) {
                continue;
            }
            auto parameters = sender->GetParameters();
            for (auto& encoding : parameters.encodings) {
                encoding.max_bitrate_bps = config_.maxBitrateBps;
            }
            sender->SetParameters(parameters);
        }
    }

    void closeImpl() {
        std::unique_ptr<LocalAudioSink> sink;
        {
            std::lock_guard<std::mutex> lock(gateMutex_);
            sink = std::move(localSink_);
            track_ = nullptr;
        }
        // RemoveSink may wait for the audio thread; do not hold the gate lock
        // while it runs or the audio callback could deadlock.
        if (sink != nullptr && source_ != nullptr) {
            source_->RemoveSink(sink.get());
        }
        sink.reset();
        remoteTracks_.clear();
        source_ = nullptr;
        if (peer_ != nullptr) {
            peer_->Close();
            peer_ = nullptr;
        }
    }

    void fail(bool fatal, const QString& message) {
        if (callbacks_.error) {
            callbacks_.error(fatal, message);
        }
    }

    webrtc::scoped_refptr<webrtc::PeerConnectionFactoryInterface> factory_;
    webrtc::Thread* signalingThread_ = nullptr;
    VoicePeerConfig config_;
    VoicePeerCallbacks callbacks_;
    webrtc::scoped_refptr<webrtc::PeerConnectionInterface> peer_;
    webrtc::scoped_refptr<webrtc::AudioSourceInterface> source_;
    webrtc::scoped_refptr<webrtc::AudioTrackInterface> track_;
    std::unique_ptr<LocalAudioSink> localSink_;
    std::vector<webrtc::scoped_refptr<webrtc::AudioTrackInterface>> remoteTracks_;
    std::mutex gateMutex_;
    std::mutex callbackMutex_;
    std::function<void(double)> levelCallback_;
    std::atomic<bool> muted_{false};
    std::atomic<bool> deafened_{false};
    std::atomic<bool> serverMute_{false};
    std::atomic<bool> serverDeaf_{false};
    std::atomic<bool> canSpeak_{true};
    std::atomic<bool> pushToTalkActive_{false};
    std::atomic<TransmissionMode> mode_{TransmissionMode::Continuous};
    std::atomic<bool> voiceActive_{false};
    std::atomic<int64_t> lastVoiceMs_{0};
    std::atomic<int64_t> lastLevelMs_{0};
    QString pendingOfferId_;
    QString activeNegotiationId_;
    bool localOfferPending_ = false;
    bool speakReofferPending_ = false;
    std::atomic<bool> closed_{false};
};

class AdmMicrophoneTest final : public MicrophoneTest, private webrtc::AudioTransport {
public:
    AdmMicrophoneTest(webrtc::Environment environment, int deviceIndex,
                      std::function<void(double)> level, std::function<void(const QString&)> error)
        : environment_(std::move(environment)), deviceIndex_(deviceIndex), level_(std::move(level)),
          error_(std::move(error)) {}

    ~AdmMicrophoneTest() override { stop(); }

    bool start() override {
        if (adm_ != nullptr) {
            return true;
        }
        adm_ = webrtc::CreateAudioDeviceModule(environment_,
                                               webrtc::AudioDeviceModule::kPlatformDefaultAudio);
        if (adm_ == nullptr) {
            report(QStringLiteral("The microphone could not be opened."));
            return false;
        }
        if (adm_->Init() != 0) {
            report(QStringLiteral("The audio device could not be initialized."));
            adm_ = nullptr;
            return false;
        }
        if (deviceIndex_ >= 0) {
            adm_->SetRecordingDevice(static_cast<uint16_t>(deviceIndex_));
        }
        if (adm_->InitRecording() != 0) {
            report(QStringLiteral("The microphone could not be initialized."));
            adm_ = nullptr;
            return false;
        }
        adm_->RegisterAudioCallback(this);
        if (adm_->StartRecording() != 0) {
            report(QStringLiteral("The microphone could not be started."));
            adm_->RegisterAudioCallback(nullptr);
            adm_->Terminate();
            adm_ = nullptr;
            return false;
        }
        return true;
    }

    void stop() override {
        if (adm_ == nullptr) {
            return;
        }
        adm_->StopRecording();
        adm_->RegisterAudioCallback(nullptr);
        adm_->Terminate();
        adm_ = nullptr;
    }

private:
    int32_t RecordedDataIsAvailable(const void* audioSamples, size_t nSamples,
                                    size_t nBytesPerSample, size_t nChannels,
                                    uint32_t /* samplesPerSec */, uint32_t /* totalDelayMS */,
                                    int32_t /* clockDrift */, uint32_t /* currentMicLevel */,
                                    bool /* keyPressed */, uint32_t& newMicLevel) override {
        newMicLevel = 0;
        if (level_ && audioSamples != nullptr && nBytesPerSample == 2 && nSamples > 0) {
            const auto* samples = static_cast<const int16_t*>(audioSamples);
            const size_t count = nSamples * std::max<size_t>(1, nChannels);
            double sum = 0.0;
            for (size_t index = 0; index < count; ++index) {
                const double value = static_cast<double>(samples[index]) / 32768.0;
                sum += value * value;
            }
            level_(std::min(1.0, std::sqrt(sum / static_cast<double>(count))));
        }
        return 0;
    }

    int32_t NeedMorePlayData(size_t nSamples, size_t nBytesPerSample, size_t nChannels,
                             uint32_t /* samplesPerSec */, void* audioSamples, size_t& nSamplesOut,
                             int64_t* elapsed_time_ms, int64_t* ntp_time_ms) override {
        nSamplesOut = nSamples;
        if (audioSamples != nullptr) {
            std::memset(audioSamples, 0, nSamples * nBytesPerSample * nChannels);
        }
        if (elapsed_time_ms != nullptr) {
            *elapsed_time_ms = 0;
        }
        if (ntp_time_ms != nullptr) {
            *ntp_time_ms = 0;
        }
        return 0;
    }

    void PullRenderData(int bits_per_sample, int sample_rate, size_t number_of_channels,
                        size_t number_of_frames, void* audio_data, int64_t* /* elapsed_time_ms */,
                        int64_t* /* ntp_time_ms */) override {
        Q_UNUSED(sample_rate);
        if (audio_data != nullptr) {
            std::memset(audio_data, 0,
                        (bits_per_sample / 8) * number_of_channels * number_of_frames);
        }
    }

    void report(const QString& message) {
        if (error_) {
            error_(message);
        }
    }

    webrtc::Environment environment_;
    int deviceIndex_ = -1;
    std::function<void(double)> level_;
    std::function<void(const QString&)> error_;
    webrtc::scoped_refptr<webrtc::AudioDeviceModule> adm_;
};

class WebRtcVoiceEngine final : public VoiceEngine {
public:
    WebRtcVoiceEngine()
        : environment_(webrtc::CreateEnvironment()), signaling_thread_(webrtc::Thread::Create()),
          worker_thread_(webrtc::Thread::Create()) {
        webrtc::LogMessage::LogToDebug(webrtc::LS_WARNING);

        signaling_thread_->SetName("huginn-voice-signaling", nullptr);
        worker_thread_->SetName("huginn-voice-worker", nullptr);

        if (!signaling_thread_->Start()) {
            return;
        }
        signaling_started_ = true;
        if (!worker_thread_->Start()) {
            return;
        }
        worker_started_ = true;

        // The ADM and its audio buffer are owned by the worker thread; every
        // device operation and the final release run there so libwebrtc's
        // thread checks hold.
        worker_thread_->BlockingCall([this] {
            adm_ = webrtc::CreateAudioDeviceModule(
                environment_, webrtc::AudioDeviceModule::kPlatformDefaultAudio);
        });

        webrtc::PeerConnectionFactoryDependencies dependencies;
        dependencies.env = environment_;
        dependencies.signaling_thread = signaling_thread_.get();
        dependencies.worker_thread = worker_thread_.get();
        if (adm_ != nullptr) {
            dependencies.adm = adm_;
        }
        webrtc::EnableMediaWithDefaults(dependencies);

        factory_ = webrtc::CreateModularPeerConnectionFactory(std::move(dependencies));
    }

    ~WebRtcVoiceEngine() override {
        // The factory and the media engine must be released on the signaling
        // thread; the media engine posts its own destruction to the worker,
        // which also owns the ADM and its audio buffer. Drain that task before
        // stopping the worker, or libwebrtc's thread checks abort.
        if (signaling_started_) {
            signaling_thread_->BlockingCall([this] { factory_ = nullptr; });
        } else {
            factory_ = nullptr;
        }
        if (worker_started_) {
            worker_thread_->BlockingCall([this] { adm_ = nullptr; });
            worker_thread_->Stop();
        } else {
            adm_ = nullptr;
        }
        if (signaling_started_) {
            signaling_thread_->Stop();
        }
    }

    WebRtcVoiceEngine(const WebRtcVoiceEngine&) = delete;
    WebRtcVoiceEngine& operator=(const WebRtcVoiceEngine&) = delete;

    [[nodiscard]] bool available() const override { return factory_ != nullptr; }

    [[nodiscard]] QString backendName() const override { return QStringLiteral("webrtc"); }

    [[nodiscard]] QVector<VoiceDevice> inputDevices() override {
        QVector<VoiceDevice> devices;
        if (!worker_started_) {
            return devices;
        }
        worker_thread_->BlockingCall([this, &devices] { devices = enumerate(true); });
        return devices;
    }

    [[nodiscard]] QVector<VoiceDevice> outputDevices() override {
        QVector<VoiceDevice> devices;
        if (!worker_started_) {
            return devices;
        }
        worker_thread_->BlockingCall([this, &devices] { devices = enumerate(false); });
        return devices;
    }

    bool selectInputDevice(int index) override {
        if (!worker_started_) {
            return false;
        }
        return worker_thread_->BlockingCall([this, index] {
            if (adm_ == nullptr || index < 0 || index >= adm_->RecordingDevices()) {
                return false;
            }
            if (adm_->SetRecordingDevice(static_cast<uint16_t>(index)) != 0) {
                return false;
            }
            selectedInput_ = index;
            return true;
        });
    }

    bool selectOutputDevice(int index) override {
        if (!worker_started_) {
            return false;
        }
        return worker_thread_->BlockingCall([this, index] {
            if (adm_ == nullptr || index < 0 || index >= adm_->PlayoutDevices()) {
                return false;
            }
            return adm_->SetPlayoutDevice(static_cast<uint16_t>(index)) == 0;
        });
    }

    [[nodiscard]] std::unique_ptr<VoicePeer> createPeer(const VoicePeerConfig& config,
                                                        VoicePeerCallbacks callbacks) override {
        if (factory_ == nullptr) {
            return nullptr;
        }
        return std::make_unique<WebRtcVoicePeer>(factory_, signaling_thread_.get(), config,
                                                 std::move(callbacks));
    }

    [[nodiscard]] std::unique_ptr<MicrophoneTest>
    createMicrophoneTest(std::function<void(double)> level,
                         std::function<void(const QString&)> error) override {
        if (adm_ == nullptr) {
            return nullptr;
        }
        return std::make_unique<AdmMicrophoneTest>(environment_, selectedInput_, std::move(level),
                                                   std::move(error));
    }

private:
    QVector<VoiceDevice> enumerate(bool input) {
        QVector<VoiceDevice> devices;
        if (adm_ == nullptr) {
            return devices;
        }
        const int16_t count = input ? adm_->RecordingDevices() : adm_->PlayoutDevices();
        for (int16_t index = 0; index < count; ++index) {
            char name[kAdmMaxDeviceNameSize] = {};
            char guid[kAdmMaxGuidSize] = {};
            const int32_t result =
                input ? adm_->RecordingDeviceName(static_cast<uint16_t>(index), name, guid)
                      : adm_->PlayoutDeviceName(static_cast<uint16_t>(index), name, guid);
            if (result != 0) {
                continue;
            }
            VoiceDevice device;
            device.index = index;
            device.name = QString::fromUtf8(name);
            device.guid = QString::fromUtf8(guid);
            devices.append(std::move(device));
        }
        return devices;
    }

    webrtc::Environment environment_;
    // Declared before the factory so the factory is destroyed first.
    std::unique_ptr<webrtc::Thread> signaling_thread_;
    std::unique_ptr<webrtc::Thread> worker_thread_;
    bool signaling_started_ = false;
    bool worker_started_ = false;
    webrtc::scoped_refptr<webrtc::AudioDeviceModule> adm_;
    int selectedInput_ = -1;
    webrtc::scoped_refptr<webrtc::PeerConnectionFactoryInterface> factory_;
};

} // namespace

std::unique_ptr<VoiceEngine> create_voice_engine() {
    return std::make_unique<WebRtcVoiceEngine>();
}

} // namespace huginn::voice
