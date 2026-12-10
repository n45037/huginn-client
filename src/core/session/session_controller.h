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

#include "core/api/auth.h"
#include "core/api/discovery.h"
#include "core/api/http_client.h"
#include "core/api/nest_api.h"
#include "core/gateway/gateway_client.h"
#include "core/store/database.h"
#include "core/voice/voice_engine.h"
#include "model/chat_model.h"
#include "model/community_state.h"
#include "model/shell_state.h"

#include <QJsonObject>
#include <QObject>
#include <QString>

#include <memory>
#include <optional>

class QThread;
class QTimer;

namespace huginn::session {

/// Owns the cached nest state and the gateway for one session. Persists
/// message events before acknowledging them, keeps the nest sequence, clears
/// derived state when a resume is rejected, and runs the message outbox.
///
/// The controller currently lives on the thread that creates it; ADR 0004
/// moves it to the session thread with the rest of the core services. Every
/// call is asynchronous.
class SessionController final : public QObject {
    Q_OBJECT

public:
    explicit SessionController(QString dataDir, QObject* parent = nullptr);
    ~SessionController() override;

    /// Opens the cache and starts a fresh gateway session. Resume tokens are
    /// kept in memory by the gateway only.
    void start(const api::NestDiscovery& discovery, const api::AuthTokens& tokens);
    void stop();

    /// Moves the controller and its member QObjects to `thread` before start.
    /// Call only while idle, from the object's current thread.
    void relocateTo(QThread* thread);

    [[nodiscard]] model::ConnectionState state() const;
    [[nodiscard]] bool cacheOpen() const;

    /// Queues a message with a stable nonce. The request is attempted when the
    /// gateway is online and retried with backoff.
    [[nodiscard]] QString enqueueMessage(const QString& channelId, const QString& content,
                                         QString* error = nullptr);

    /// Loads cached history immediately, then refreshes from REST when online.
    void loadChannel(const QString& channelId);
    void sendMessage(const QString& channelId, const QString& content);
    void saveDraft(const QString& channelId, const QString& text);

    /// Joins a voice channel over REST. Signaling is forwarded to the gateway;
    /// the media peer is wired in the C10 continuation.
    void joinVoice(const QString& channelId, bool selfMute, bool selfDeaf);
    void leaveVoice();
    void sendVoiceSignal(const QJsonObject& data);

    void flushOutbox();

signals:
    void stateChanged(huginn::model::ConnectionState state);
    void reconnecting(int seconds);
    void messageCached(qint64 sequence, const QString& channelId, const QString& messageId);
    void communityChanged(const huginn::model::CommunityState& community);
    void messagesLoaded(const QString& channelId,
                        const QVector<huginn::model::ChatMessage>& messages);
    void messageAppended(const huginn::model::ChatMessage& message);
    void draftLoaded(const QString& channelId, const QString& text);
    void voiceJoined(const huginn::api::ApiVoiceSession& session);
    void voiceLeft();
    void voiceSignalReceived(const QJsonObject& data);
    void resyncRequired();
    void outboxSent(const QString& nonce);
    void errorOccurred(const QString& message);

private:
    void persistDispatch(qint64 sequence, const QString& event, const QJsonObject& data);
    void startVoicePeer();
    void stopVoicePeer();
    void handleVoiceSignal(const QJsonObject& data);
    void syncCommunity();
    void loadCachedCommunity();
    void saveCommunityToCache();
    void applyRoomEvent(const QString& event, const QString& roomId, const QJsonObject& data);
    void applyChannelEvent(const QString& event, const QString& channelId, const QJsonObject& data);
    void scheduleOutboxRetry(int delayMs);
    void sendOutboxEntry(const store::OutboxRecord& entry);

    QString dataDir_;
    store::Database database_;
    gateway::GatewayClient gateway_;
    api::HttpClient http_;
    api::NestApi nestApi_;
    QTimer* outboxTimer_ = nullptr;
    model::CommunityState community_;

    api::NestDiscovery discovery_;
    api::AuthTokens tokens_;
    QString nestUrl_;
    bool started_ = false;
    bool outboxBusy_ = false;
    std::optional<api::ApiVoiceSession> voiceSession_;
    std::unique_ptr<voice::VoiceEngine> voiceEngine_;
    std::unique_ptr<voice::VoicePeer> voicePeer_;
};

} // namespace huginn::session
