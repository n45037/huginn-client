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

#include "api/audio_options.h"
#include "api/create_modular_peer_connection_factory.h"
#include "api/enable_media_with_defaults.h"
#include "api/jsep.h"
#include "api/make_ref_counted.h"
#include "api/media_stream_interface.h"
#include "api/peer_connection_interface.h"
#include "api/scoped_refptr.h"
#include "api/set_remote_description_observer_interface.h"
#include "rtc_base/logging.h"
#include "rtc_base/thread.h"

#include <QJsonObject>
#include <QUuid>

#include <atomic>

#include <memory>
#include <utility>

namespace huginn::voice {
namespace {

class PeerObserver final : public webrtc::PeerConnectionObserver {
public:
    explicit PeerObserver(VoicePeerCallbacks callbacks) : callbacks_(std::move(callbacks)) {}

    void OnSignalingChange(webrtc::PeerConnectionInterface::SignalingState) override {}
    void OnDataChannel(webrtc::scoped_refptr<webrtc::DataChannelInterface>) override {}
    void OnIceGatheringChange(webrtc::PeerConnectionInterface::IceGatheringState) override {}

    void OnIceCandidate(const webrtc::IceCandidateInterface* candidate) override {
        QJsonObject value;
        value[QStringLiteral("candidate")] =
            QString::fromStdString(candidate->candidate().ToString());
        value[QStringLiteral("sdp_mid")] = QString::fromStdString(candidate->sdp_mid());
        value[QStringLiteral("sdp_mline_index")] = candidate->sdp_mline_index();
        if (callbacks_.localCandidate) {
            callbacks_.localCandidate(QString(), value);
        }
    }

    void OnConnectionChange(webrtc::PeerConnectionInterface::PeerConnectionState state) override {
        if (state == webrtc::PeerConnectionInterface::PeerConnectionState::kFailed &&
            callbacks_.error) {
            callbacks_.error(false, QStringLiteral("The media connection failed."));
        }
    }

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

class WebRtcVoicePeer final : public VoicePeer {
public:
    WebRtcVoicePeer(webrtc::scoped_refptr<webrtc::PeerConnectionFactoryInterface> factory,
                    webrtc::Thread* signalingThread, VoicePeerConfig config,
                    VoicePeerCallbacks callbacks)
        : factory_(std::move(factory)), signalingThread_(signalingThread),
          config_(std::move(config)), callbacks_(std::move(callbacks)) {}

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

    void setRemoteAnswer(const QString& sdp) override {
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this, sdp] { setRemoteAnswerImpl(sdp); });
        }
    }

    void addRemoteCandidate(const QJsonObject& candidate) override {
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall(
                [this, candidate] { addRemoteCandidateImpl(candidate); });
        }
    }

    void setMuted(bool muted) override {
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this, muted] {
                if (track_ != nullptr) {
                    track_->set_enabled(!muted);
                }
            });
        }
    }

    void setDeafened(bool deafened) override {
        if (signalingThread_ != nullptr) {
            signalingThread_->BlockingCall([this, deafened] { deafened_ = deafened; });
        }
    }

    void close() override {
        if (closed_) {
            return;
        }
        closed_ = true;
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

        negotiationId_ =
            QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-'));
        VoicePeerCallbacks observerCallbacks = callbacks_;
        observerCallbacks.localCandidate = [this](const QString&, const QJsonObject& value) {
            if (callbacks_.localCandidate) {
                callbacks_.localCandidate(negotiationId_, value);
            }
        };
        webrtc::PeerConnectionDependencies dependencies(
            new PeerObserver(std::move(observerCallbacks)));
        auto created =
            factory_->CreatePeerConnectionOrError(configuration, std::move(dependencies));
        if (!created.ok()) {
            fail(true, QStringLiteral("The media peer could not be created."));
            return;
        }
        peer_ = created.value();

        source_ = factory_->CreateAudioSource(webrtc::AudioOptions());
        track_ =
            factory_->CreateAudioTrack(QStringLiteral("huginn-audio").toStdString(), source_.get());
        if (track_ == nullptr) {
            fail(true, QStringLiteral("The microphone track could not be created."));
            return;
        }
        track_->set_enabled(!config_.selfMute);
        auto added = peer_->AddTrack(track_, {QStringLiteral("huginn").toStdString()});
        if (!added.ok()) {
            fail(true, QStringLiteral("The microphone track could not be added."));
            return;
        }

        auto observer = webrtc::make_ref_counted<CreateObserver>(
            [this](std::unique_ptr<webrtc::SessionDescriptionInterface> description) {
                if (description == nullptr) {
                    fail(false, QStringLiteral("The offer could not be created."));
                    return;
                }
                const QString sdp = QString::fromStdString(description->ToString());
                auto setObserver = webrtc::make_ref_counted<SetObserver>(
                    [this, sdp] {
                        if (callbacks_.localDescription) {
                            callbacks_.localDescription(QStringLiteral("offer"), negotiationId_,
                                                        sdp);
                        }
                    },
                    [this](const QString& message) { fail(false, message); });
                peer_->SetLocalDescription(setObserver.get(), description.release());
            },
            [this](const QString& message) { fail(false, message); });
        peer_->CreateOffer(observer.get(),
                           webrtc::PeerConnectionInterface::RTCOfferAnswerOptions());
    }

    void setRemoteOfferImpl(const QString&, const QString& sdp) {
        if (peer_ == nullptr) {
            return;
        }
        auto description =
            webrtc::CreateSessionDescription(webrtc::SdpType::kOffer, sdp.toStdString());
        if (description == nullptr) {
            fail(false, QStringLiteral("The remote offer is invalid."));
            return;
        }
        auto observer = webrtc::make_ref_counted<SetRemoteObserver>(
            [this] {
                auto answer = webrtc::make_ref_counted<CreateObserver>(
                    [this](std::unique_ptr<webrtc::SessionDescriptionInterface> description) {
                        if (description == nullptr) {
                            fail(false, QStringLiteral("The answer could not be created."));
                            return;
                        }
                        const QString answerSdp = QString::fromStdString(description->ToString());
                        auto setObserver = webrtc::make_ref_counted<SetObserver>(
                            [this, answerSdp] {
                                if (callbacks_.localDescription) {
                                    callbacks_.localDescription(QStringLiteral("answer"),
                                                                negotiationId_, answerSdp);
                                }
                            },
                            [this](const QString& message) { fail(false, message); });
                        peer_->SetLocalDescription(setObserver.get(), description.release());
                    },
                    [this](const QString& message) { fail(false, message); });
                peer_->CreateAnswer(answer.get(),
                                    webrtc::PeerConnectionInterface::RTCOfferAnswerOptions());
            },
            [this](const QString& message) { fail(false, message); });
        peer_->SetRemoteDescription(std::move(description), observer);
    }

    void setRemoteAnswerImpl(const QString& sdp) {
        if (peer_ == nullptr) {
            return;
        }
        auto description =
            webrtc::CreateSessionDescription(webrtc::SdpType::kAnswer, sdp.toStdString());
        if (description == nullptr) {
            fail(false, QStringLiteral("The remote answer is invalid."));
            return;
        }
        auto observer = webrtc::make_ref_counted<SetRemoteObserver>(
            [] {}, [this](const QString& message) { fail(false, message); });
        peer_->SetRemoteDescription(std::move(description), observer);
    }

    void addRemoteCandidateImpl(const QJsonObject& candidate) {
        if (peer_ == nullptr) {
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

    void closeImpl() {
        if (peer_ != nullptr) {
            peer_->Close();
            peer_ = nullptr;
        }
        track_ = nullptr;
        source_ = nullptr;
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
    QString negotiationId_;
    bool deafened_ = false;
    bool closed_ = false;
};

/// The C02 spike boundary. It proves that the pinned libwebrtc port links and
/// that the default media stack (desktop audio device, echo cancellation, noise
/// suppression, gain control, Opus) constructs. C10 replaces the internal
/// plumbing with the real session engine.
class WebRtcVoiceEngine final : public VoiceEngine {
public:
    WebRtcVoiceEngine()
        : signaling_thread_(webrtc::Thread::Create()), worker_thread_(webrtc::Thread::Create()) {
        // C10 routes libwebrtc through the client log sink with redaction.
        // Until then, keep the per-call info chatter out of the application log.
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

        webrtc::PeerConnectionFactoryDependencies dependencies;
        dependencies.signaling_thread = signaling_thread_.get();
        dependencies.worker_thread = worker_thread_.get();
        webrtc::EnableMediaWithDefaults(dependencies);

        factory_ = webrtc::CreateModularPeerConnectionFactory(std::move(dependencies));
    }

    ~WebRtcVoiceEngine() override {
        // The factory borrows the threads, so release it before stopping them.
        factory_ = nullptr;
        if (worker_started_) {
            worker_thread_->Stop();
        }
        if (signaling_started_) {
            signaling_thread_->Stop();
        }
    }

    WebRtcVoiceEngine(const WebRtcVoiceEngine&) = delete;
    WebRtcVoiceEngine& operator=(const WebRtcVoiceEngine&) = delete;

    [[nodiscard]] bool available() const override { return factory_ != nullptr; }

    [[nodiscard]] QString backendName() const override { return QStringLiteral("webrtc"); }

    [[nodiscard]] std::unique_ptr<VoicePeer> createPeer(const VoicePeerConfig& config,
                                                        VoicePeerCallbacks callbacks) override {
        if (factory_ == nullptr) {
            return nullptr;
        }
        return std::make_unique<WebRtcVoicePeer>(factory_, signaling_thread_.get(), config,
                                                 std::move(callbacks));
    }

private:
    // Declared before the factory so the factory is destroyed first.
    std::unique_ptr<webrtc::Thread> signaling_thread_;
    std::unique_ptr<webrtc::Thread> worker_thread_;
    bool signaling_started_ = false;
    bool worker_started_ = false;
    webrtc::scoped_refptr<webrtc::PeerConnectionFactoryInterface> factory_;
};

} // namespace

std::unique_ptr<VoiceEngine> create_voice_engine() {
    return std::make_unique<WebRtcVoiceEngine>();
}

} // namespace huginn::voice
