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

#include "core/gateway/gateway_client.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QTimer>
#include <QWebSocket>

#include <algorithm>

namespace huginn::gateway {
namespace {

constexpr int kHelloTimeoutMs = 5000;
constexpr int kReadyTimeoutMs = 10000;
constexpr int kMinimumAckSpacingMs = 1000;
constexpr int kAckDebounceMs = 500;
constexpr int kMinimumBackoffMs = 1000;
constexpr int kMaximumBackoffMs = 60000;
constexpr int kStallTickMs = 250;
constexpr int kStallWarnMs = 1000;
constexpr qint64 kDefaultMaxPayload = 1024 * 1024;

bool allowedGatewayUrl(const QUrl& url, QString* reason) {
    const auto fail = [reason](const QString& message) {
        if (reason != nullptr) {
            *reason = message;
        }
        return false;
    };
    if (!url.isValid() || url.host().isEmpty()) {
        return fail(QStringLiteral("The gateway URL is invalid."));
    }
    if (!url.userInfo().isEmpty()) {
        return fail(QStringLiteral("The gateway URL must not contain credentials."));
    }
    if (url.scheme() == QStringLiteral("wss")) {
        return true;
    }
    if (url.scheme() != QStringLiteral("ws")) {
        return fail(QStringLiteral("The gateway must use WSS."));
    }
    const QString host = url.host().toLower();
    const bool loopback = host == QStringLiteral("localhost") || host == QStringLiteral("::1") ||
                          host.startsWith(QStringLiteral("127."));
    return loopback ? true
                    : fail(QStringLiteral("Plain WS is allowed only on loopback addresses."));
}

} // namespace

GatewayClient::GatewayClient(QObject* parent)
    : QObject(parent), socket_(new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this)),
      helloTimeout_(new QTimer(this)), readyTimeout_(new QTimer(this)), ackTimer_(new QTimer(this)),
      reconnectTimer_(new QTimer(this)), stallTimer_(new QTimer(this)) {
    helloTimeout_->setSingleShot(true);
    readyTimeout_->setSingleShot(true);
    ackTimer_->setSingleShot(true);
    ackTimer_->setTimerType(Qt::PreciseTimer);
    reconnectTimer_->setSingleShot(true);
    stallTimer_->setInterval(kStallTickMs);
    stallTimer_->setTimerType(Qt::PreciseTimer);
    ackClock_.start();
    stallClock_.start();

    connect(socket_, &QWebSocket::connected, this,
            [this] { helloTimeout_->start(kHelloTimeoutMs); });
    connect(socket_, &QWebSocket::textMessageReceived, this,
            [this](const QString& message) { handleMessage(message); });
    connect(socket_, &QWebSocket::disconnected, this, [this] {
        const int code = static_cast<int>(socket_->closeCode());
        const QString reason = socket_->closeReason();
        lastCloseCode_ = code;
        if (!stopping_) {
            emit connectionLost(code, reason);
            emit diagnostic(QStringLiteral("gateway closed: code=%1 reason=%2")
                                .arg(code)
                                .arg(reason.isEmpty() ? QStringLiteral("(none)") : reason));
        }
        ready_ = false;
        helloTimeout_->stop();
        readyTimeout_->stop();
        ackTimer_->stop();
        lastAckSentAtMs_ = -1;

        if (stopping_) {
            setState(model::ConnectionState::Disconnected);
            stopping_ = false;
            return;
        }
        if (reconnectTimer_->isActive()) {
            return;
        }

        switch (code) {
        case 1000:
            if (started_) {
                started_ = false;
                setState(model::ConnectionState::Disconnected);
            }
            break;
        case 4001:
            started_ = false;
            setState(model::ConnectionState::Incompatible);
            emit fatal(QStringLiteral("This nest and this client share no supported gateway "
                                      "version."));
            break;
        case 4002:
        case 4010:
            started_ = false;
            setState(model::ConnectionState::Offline);
            emit authRejected(reason.isEmpty() ? QStringLiteral("The session is no longer valid.")
                                               : reason);
            break;
        case 4003:
            started_ = false;
            setState(model::ConnectionState::Offline);
            emit fatal(QStringLiteral("You do not have permission to use this gateway."));
            break;
        case 4004:
        case 4008:
            scheduleReconnect(reason);
            break;
        case 4009:
            scheduleReconnect(reason, 10000);
            break;
        case 4011:
            scheduleReconnect(reason);
            break;
        default:
            if (code >= 4000 && code < 5000) {
                started_ = false;
                setState(model::ConnectionState::Offline);
                emit fatal(reason.isEmpty() ? QStringLiteral("The gateway closed the session.")
                                            : reason);
            } else {
                scheduleReconnect(reason);
            }
            break;
        }
    });
    connect(socket_, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (stopping_ || reconnectTimer_->isActive()) {
            return;
        }
        scheduleReconnect(socket_->errorString());
    });
    connect(helloTimeout_, &QTimer::timeout, this, [this] {
        if (!ready_) {
            scheduleReconnect(QStringLiteral("The gateway did not send HELLO."));
            socket_->close(QWebSocketProtocol::CloseCodeNormal, QStringLiteral("HELLO timeout"));
        }
    });
    connect(readyTimeout_, &QTimer::timeout, this, [this] {
        if (!ready_) {
            scheduleReconnect(QStringLiteral("The gateway did not send READY."));
            socket_->close(QWebSocketProtocol::CloseCodeNormal, QStringLiteral("READY timeout"));
        }
    });
    connect(reconnectTimer_, &QTimer::timeout, this, [this] { attemptConnect(); });
    connect(ackTimer_, &QTimer::timeout, this, [this] { sendHeartbeatAck(); });
    connect(stallTimer_, &QTimer::timeout, this, [this] {
        const qint64 now = stallClock_.elapsed();
        const qint64 previous = lastStallTickMs_;
        lastStallTickMs_ = now;
        if (previous < 0) {
            return;
        }
        const qint64 lateness = now - previous - kStallTickMs;
        if (lateness >= kStallWarnMs) {
            emit diagnostic(QStringLiteral("session thread stalled for %1 ms").arg(lateness));
        }
    });
}

GatewayClient::~GatewayClient() {
    stopping_ = true;
    started_ = false;
    socket_->close(QWebSocketProtocol::CloseCodeNormal, QString());
}

model::ConnectionState GatewayClient::state() const {
    return state_;
}

qint64 GatewayClient::lastSequence() const {
    return lastSequence_;
}

int GatewayClient::lastCloseCode() const {
    return lastCloseCode_;
}

void GatewayClient::setAutoAck(bool enabled) {
    autoAck_ = enabled;
}

void GatewayClient::acknowledge(qint64 sequence) {
    if (!ready_ || sequence <= acknowledgedSequence_) {
        return;
    }
    acknowledgedSequence_ = std::min(sequence, lastSequence_);
    scheduleAck(kAckDebounceMs);
}

void GatewayClient::start(const api::NestDiscovery& discovery, const api::AuthTokens& tokens) {
    discovery_ = discovery;
    tokens_ = tokens;
    resumeToken_.clear();
    sessionId_.clear();
    userId_.clear();
    displayName_.clear();
    lastSequence_ = 0;
    expectedSequence_ = 1;
    acknowledgedSequence_ = 0;
    lastAckSentAtMs_ = -1;
    backoffMs_ = kMinimumBackoffMs;
    started_ = true;
    stopping_ = false;
    ready_ = false;
    reconnectTimer_->stop();
    ackTimer_->stop();
    ackClock_.restart();
    stallTimer_->start();
    lastStallTickMs_ = -1;
    stallClock_.restart();

    QString reason;
    if (!allowedGatewayUrl(discovery_.gatewayUrl, &reason)) {
        started_ = false;
        setState(model::ConnectionState::Offline);
        emit fatal(reason);
        return;
    }
    gatewayUrl_ = discovery_.gatewayUrl;
    attemptConnect();
}

void GatewayClient::updateTokens(const api::AuthTokens& tokens) {
    tokens_ = tokens;
}

void GatewayClient::stop() {
    started_ = false;
    stopping_ = true;
    reconnectTimer_->stop();
    helloTimeout_->stop();
    readyTimeout_->stop();
    ackTimer_->stop();
    stallTimer_->stop();
    lastStallTickMs_ = -1;
    lastAckSentAtMs_ = -1;
    socket_->close(QWebSocketProtocol::CloseCodeNormal, QString());
    setState(model::ConnectionState::Disconnected);
}

void GatewayClient::attemptConnect() {
    if (!started_) {
        return;
    }
    ready_ = false;
    setState(model::ConnectionState::Connecting);
    socket_->open(gatewayUrl_);
}

void GatewayClient::scheduleReconnect(const QString& reason, int minimumDelayMs) {
    if (!started_ || reconnectTimer_->isActive()) {
        return;
    }
    Q_UNUSED(reason);
    const int base = std::max(backoffMs_, minimumDelayMs);
    const int jitter = base / 5;
    const int delay =
        base + (jitter > 0 ? QRandomGenerator::global()->bounded(-jitter, jitter + 1) : 0);
    backoffMs_ = std::min(backoffMs_ * 2, kMaximumBackoffMs);
    setState(model::ConnectionState::Reconnecting);
    emit diagnostic(QStringLiteral("gateway reconnect in %1 ms: %2")
                        .arg(std::max(1, delay))
                        .arg(reason.isEmpty() ? QStringLiteral("(no reason)") : reason));
    emit reconnecting(std::max(1, delay / 1000));
    reconnectTimer_->start(std::max(1, delay));
}

void GatewayClient::setState(model::ConnectionState state) {
    if (state_ == state) {
        return;
    }
    state_ = state;
    emit stateChanged(state);
}

void GatewayClient::handleMessage(const QString& payload) {
    if (static_cast<qint64>(payload.toUtf8().size()) > maxPayloadBytes_) {
        failAndClose(QWebSocketProtocol::CloseCodeTooMuchData,
                     QStringLiteral("The gateway payload is too large."));
        return;
    }
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(payload.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        failAndClose(4000, QStringLiteral("The gateway sent an unreadable frame."));
        return;
    }
    const QJsonObject object = document.object();
    const QString op = object.value(QStringLiteral("op")).toString();
    if (op == QStringLiteral("HELLO")) {
        handleHello(object.value(QStringLiteral("d")).toObject());
    } else if (op == QStringLiteral("READY")) {
        handleReady(object.value(QStringLiteral("d")).toObject());
    } else if (op == QStringLiteral("HEARTBEAT")) {
        handleHeartbeat(object.value(QStringLiteral("d")).toObject());
    } else if (op == QStringLiteral("DISPATCH")) {
        handleDispatch(object);
    } else if (op == QStringLiteral("VOICE_SIGNAL")) {
        const QJsonObject data = object.value(QStringLiteral("d")).toObject();
        if (!data.value(QStringLiteral("voice_session_id")).toString().isEmpty() &&
            !data.value(QStringLiteral("type")).toString().isEmpty()) {
            emit voiceSignalReceived(data);
        }
    }
    // Unknown server opcodes are ignored; heartbeats above remain answered.
}

void GatewayClient::handleHello(const QJsonObject& data) {
    if (ready_) {
        failAndClose(4000, QStringLiteral("Unexpected HELLO."));
        return;
    }
    helloTimeout_->stop();
    const QString version = data.value(QStringLiteral("gateway_version")).toString();
    if (version != QStringLiteral("1")) {
        started_ = false;
        setState(model::ConnectionState::Incompatible);
        emit fatal(QStringLiteral("This nest and this client share no supported gateway version."));
        socket_->close(QWebSocketProtocol::CloseCodeNormal,
                       QStringLiteral("unsupported gateway version"));
        return;
    }
    heartbeatIntervalMs_ = data.value(QStringLiteral("heartbeat_interval_ms")).toInt();
    heartbeatTimeoutMs_ = data.value(QStringLiteral("heartbeat_timeout_ms")).toInt();
    maxPayloadBytes_ = std::max<qint64>(
        data.value(QStringLiteral("max_payload_bytes")).toInteger(kDefaultMaxPayload), 1024);
    if (heartbeatIntervalMs_ < 1000 || heartbeatTimeoutMs_ < 1000) {
        failAndClose(4000, QStringLiteral("The gateway sent invalid heartbeat values."));
        return;
    }

    QJsonObject identify;
    identify[QStringLiteral("token")] = tokens_.accessToken;
    identify[QStringLiteral("gateway_version")] = QStringLiteral("1");
    identify[QStringLiteral("capabilities")] = QJsonArray{QStringLiteral("media.v1")};
    if (!resumeToken_.isEmpty()) {
        identify[QStringLiteral("resume_token")] = resumeToken_;
    }
    QJsonObject envelope;
    envelope[QStringLiteral("op")] = QStringLiteral("IDENTIFY");
    envelope[QStringLiteral("d")] = identify;
    socket_->sendTextMessage(
        QString::fromUtf8(QJsonDocument(envelope).toJson(QJsonDocument::Compact)));
    readyTimeout_->start(kReadyTimeoutMs);
}

void GatewayClient::handleReady(const QJsonObject& data) {
    if (ready_ || !readyTimeout_->isActive()) {
        failAndClose(4000, QStringLiteral("Unexpected READY."));
        return;
    }
    readyTimeout_->stop();
    const bool resumed = data.value(QStringLiteral("resumed")).toBool();
    const qint64 lastSequence = data.value(QStringLiteral("last_seq")).toInteger(-1);
    const QString resumeToken = data.value(QStringLiteral("resume_token")).toString();
    sessionId_ = data.value(QStringLiteral("session_id")).toString();
    const QJsonObject user = data.value(QStringLiteral("user")).toObject();
    userId_ = user.value(QStringLiteral("id")).toString();
    displayName_ = user.value(QStringLiteral("display_name")).toString();
    if (data.value(QStringLiteral("gateway_version")).toString() != QStringLiteral("1") ||
        lastSequence < 0 || sessionId_.isEmpty() || userId_.isEmpty() || displayName_.isEmpty() ||
        resumeToken.isEmpty()) {
        failAndClose(4000, QStringLiteral("The gateway sent an invalid READY."));
        return;
    }

    helloTimeout_->stop();
    ready_ = true;
    backoffMs_ = kMinimumBackoffMs;
    lastSequence_ = lastSequence;
    expectedSequence_ = lastSequence + 1;
    acknowledgedSequence_ = lastSequence;
    lastAckSentAtMs_ = -1;
    ackTimer_->stop();
    ackClock_.restart();
    resumeToken_ = resumeToken;
    heartbeatIntervalMs_ = data.value(QStringLiteral("heartbeat_interval_ms")).toInt();
    heartbeatTimeoutMs_ = data.value(QStringLiteral("heartbeat_timeout_ms")).toInt();
    emit diagnostic(QStringLiteral("gateway ready: resumed=%1 last_seq=%2 heartbeat=%3/%4")
                        .arg(resumed ? QStringLiteral("true") : QStringLiteral("false"))
                        .arg(lastSequence)
                        .arg(heartbeatIntervalMs_)
                        .arg(heartbeatTimeoutMs_));
    setState(model::ConnectionState::Online);
    emit ready(sessionId_, userId_, displayName_, lastSequence, resumed);
    if (!resumed) {
        emit resyncRequired();
    }
}

void GatewayClient::handleHeartbeat(const QJsonObject& data) {
    if (!ready_) {
        return;
    }
    if (!data.contains(QStringLiteral("seq"))) {
        return;
    }
    // The gateway waits for an acknowledgement after every heartbeat, even
    // when the sequence has not advanced. A quiet connection must still answer.
    scheduleAck(0);
}

void GatewayClient::handleDispatch(const QJsonObject& document) {
    if (!ready_) {
        failAndClose(4000, QStringLiteral("DISPATCH before READY."));
        return;
    }
    const qint64 sequence = document.value(QStringLiteral("seq")).toInteger(-1);
    const QJsonObject body = document.value(QStringLiteral("d")).toObject();
    const QString event = body.value(QStringLiteral("event")).toString();
    if (sequence < 1 || event.isEmpty() || !body.value(QStringLiteral("data")).isObject()) {
        failAndClose(4000, QStringLiteral("The gateway sent an invalid DISPATCH."));
        return;
    }
    if (sequence <= lastSequence_) {
        return; // duplicate
    }
    if (sequence != expectedSequence_) {
        emit diagnostic(QStringLiteral("gateway sequence gap: expected=%1 received=%2")
                            .arg(expectedSequence_)
                            .arg(sequence));
        scheduleReconnect(QStringLiteral("sequence gap"));
        socket_->close(QWebSocketProtocol::CloseCodeNormal, QStringLiteral("sequence gap"));
        return;
    }

    lastSequence_ = sequence;
    expectedSequence_ = sequence + 1;
    emit dispatch(sequence, event, body.value(QStringLiteral("data")).toObject());
    if (autoAck_) {
        acknowledge(sequence);
    }
}

void GatewayClient::sendVoiceSignal(const QJsonObject& data) {
    if (!ready_ || !started_ || socket_->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    if (data.value(QStringLiteral("voice_session_id")).toString().isEmpty() ||
        data.value(QStringLiteral("type")).toString().isEmpty()) {
        return;
    }
    QJsonObject envelope;
    envelope[QStringLiteral("op")] = QStringLiteral("VOICE_SIGNAL");
    envelope[QStringLiteral("d")] = data;
    socket_->sendTextMessage(
        QString::fromUtf8(QJsonDocument(envelope).toJson(QJsonDocument::Compact)));
}

void GatewayClient::scheduleAck(int minimumDelayMs) {
    if (!ready_) {
        return;
    }
    qint64 delay = std::max(0, minimumDelayMs);
    if (lastAckSentAtMs_ >= 0) {
        const qint64 sinceLastAck = ackClock_.elapsed() - lastAckSentAtMs_;
        if (sinceLastAck < kMinimumAckSpacingMs) {
            delay = std::max<qint64>(delay, kMinimumAckSpacingMs - sinceLastAck);
        }
    }
    if (ackTimer_->isActive() && ackTimer_->remainingTime() <= delay) {
        return;
    }
    ackTimer_->start(static_cast<int>(delay));
}

void GatewayClient::sendHeartbeatAck() {
    if (!ready_ || socket_->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    const qint64 sinceLastAck = ackClock_.elapsed() - lastAckSentAtMs_;
    if (lastAckSentAtMs_ >= 0 && sinceLastAck < kMinimumAckSpacingMs) {
        scheduleAck(static_cast<int>(kMinimumAckSpacingMs - sinceLastAck));
        return;
    }
    QJsonObject heartbeat;
    heartbeat[QStringLiteral("ack_seq")] = acknowledgedSequence_;
    QJsonObject envelope;
    envelope[QStringLiteral("op")] = QStringLiteral("HEARTBEAT");
    envelope[QStringLiteral("d")] = heartbeat;
    const qint64 written = socket_->sendTextMessage(
        QString::fromUtf8(QJsonDocument(envelope).toJson(QJsonDocument::Compact)));
    if (written >= 0) {
        lastAckSentAtMs_ = ackClock_.elapsed();
    }
}

void GatewayClient::failAndClose(int code, const QString& reason) {
    emit diagnostic(QStringLiteral("gateway closed locally: code=%1 reason=%2")
                        .arg(code)
                        .arg(reason.isEmpty() ? QStringLiteral("(none)") : reason));
    started_ = false;
    setState(model::ConnectionState::Offline);
    socket_->close(static_cast<QWebSocketProtocol::CloseCode>(code), reason);
}

} // namespace huginn::gateway
