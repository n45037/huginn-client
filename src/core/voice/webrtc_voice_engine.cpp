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

#include "api/create_modular_peer_connection_factory.h"
#include "api/enable_media_with_defaults.h"
#include "api/peer_connection_interface.h"
#include "api/scoped_refptr.h"
#include "rtc_base/logging.h"
#include "rtc_base/thread.h"

#include <memory>
#include <utility>

namespace huginn::voice {
namespace {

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
