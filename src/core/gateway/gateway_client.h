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
#include "model/shell_state.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QUrl>

class QTimer;
class QWebSocket;

namespace huginn::gateway {

/// The gateway v1 client: HELLO → IDENTIFY → READY, heartbeat acknowledgements,
/// sequenced dispatch with a sequence gate, resume, and exponential backoff.
///
/// The client is thread-affine. C06 owns it on the thread that created it; C07
/// moves it to the session thread with the rest of the core services.
class GatewayClient final : public QObject {
    Q_OBJECT

public:
    explicit GatewayClient(QObject* parent = nullptr);
    ~GatewayClient() override;

    /// Starts the first connection. Reconnects are automatic until `stop`.
    void start(const api::NestDiscovery& discovery, const api::AuthTokens& tokens);

    /// Replaces the tokens used by the next IDENTIFY. A connected socket keeps
    /// its current session; the refreshed pair is used on the next reconnect.
    void updateTokens(const api::AuthTokens& tokens);

    /// Closes normally and stops reconnecting.
    void stop();

    [[nodiscard]] model::ConnectionState state() const;
    [[nodiscard]] qint64 lastSequence() const;
    /// The close code from the most recent socket disconnect. Zero means the
    /// peer closed without a close frame.
    [[nodiscard]] int lastCloseCode() const;

    /// C07 and later set this to false and call `acknowledge` after persisting.
    /// The default acknowledges as soon as the dispatch is emitted.
    void setAutoAck(bool enabled);
    void acknowledge(qint64 sequence);

    /// Sends a VOICE_SIGNAL data object (`type`, `negotiation_id`, `sdp` or
    /// `candidate`). The gateway client adds the opcode. Never logs the body.
    void sendVoiceSignal(const QJsonObject& data);

signals:
    void stateChanged(huginn::model::ConnectionState state);
    void reconnecting(int seconds);
    void ready(const QString& sessionId, const QString& userId, const QString& displayName,
               qint64 lastSequence, bool resumed);
    void dispatch(qint64 sequence, const QString& event, const QJsonObject& data);
    void voiceSignalReceived(const QJsonObject& data);
    void resyncRequired();
    void authRejected(const QString& reason);
    void fatal(const QString& message);
    /// Reports a transport close with the WebSocket close code and reason. A
    /// zero code is an abnormal close (no close frame).
    void connectionLost(int code, const QString& reason);
    /// Reports connection lifecycle details for the session log. Never carries
    /// tokens, SDP, or message bodies.
    void diagnostic(const QString& message);

private:
    void attemptConnect();
    void scheduleReconnect(const QString& reason, int minimumDelayMs = 0);
    void setState(model::ConnectionState state);
    void handleMessage(const QString& payload);
    void handleHello(const QJsonObject& data);
    void handleReady(const QJsonObject& data);
    void handleHeartbeat(const QJsonObject& data);
    void handleDispatch(const QJsonObject& document);
    void scheduleAck(int minimumDelayMs);
    void sendHeartbeatAck();
    void failAndClose(int code, const QString& reason);

    QWebSocket* socket_ = nullptr;
    QTimer* helloTimeout_ = nullptr;
    QTimer* readyTimeout_ = nullptr;
    QTimer* ackTimer_ = nullptr;
    QTimer* reconnectTimer_ = nullptr;
    QTimer* stallTimer_ = nullptr;
    QElapsedTimer ackClock_;
    QElapsedTimer stallClock_;

    api::NestDiscovery discovery_;
    api::AuthTokens tokens_;
    QUrl gatewayUrl_;
    QString resumeToken_;
    QString sessionId_;
    QString userId_;
    QString displayName_;
    qint64 lastSequence_ = 0;
    qint64 expectedSequence_ = 1;
    qint64 acknowledgedSequence_ = 0;
    qint64 lastAckSentAtMs_ = -1;
    int heartbeatIntervalMs_ = 0;
    int heartbeatTimeoutMs_ = 0;
    qint64 maxPayloadBytes_ = 1024 * 1024;
    int backoffMs_ = 1000;
    qint64 lastStallTickMs_ = -1;
    int lastCloseCode_ = 0;
    bool started_ = false;
    bool stopping_ = false;
    bool ready_ = false;
    bool autoAck_ = true;
    model::ConnectionState state_ = model::ConnectionState::Disconnected;
};

} // namespace huginn::gateway
