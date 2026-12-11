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

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QUrl>
#include <QWebSocket>
#include <QWebSocketServer>

namespace fakegateway {

inline constexpr const char* kUserId = "usr_01ARZ3NDEKTSV4RRFFQ69G5FAV";
inline constexpr const char* kTimestamp = "2026-12-10T12:00:00.000Z";

inline QJsonObject helloMessage(const QString& version = QStringLiteral("1")) {
    QJsonObject data;
    data[QStringLiteral("gateway_version")] = version;
    data[QStringLiteral("heartbeat_interval_ms")] = 1000;
    data[QStringLiteral("heartbeat_timeout_ms")] = 5000;
    data[QStringLiteral("max_payload_bytes")] = 1024 * 1024;
    data[QStringLiteral("resume_window_ms")] = 300000;
    data[QStringLiteral("server_time")] = QString::fromLatin1(kTimestamp);
    QJsonObject envelope;
    envelope[QStringLiteral("op")] = QStringLiteral("HELLO");
    envelope[QStringLiteral("d")] = data;
    return envelope;
}

inline QJsonObject readyMessage(bool resumed, qint64 lastSequence, const QString& resumeToken) {
    QJsonObject user;
    user[QStringLiteral("id")] = QString::fromLatin1(kUserId);
    user[QStringLiteral("display_name")] = QStringLiteral("Ada");
    user[QStringLiteral("avatar_url")] = QJsonValue::Null;
    user[QStringLiteral("created_at")] = QString::fromLatin1(kTimestamp);

    QJsonObject data;
    data[QStringLiteral("gateway_version")] = QStringLiteral("1");
    data[QStringLiteral("session_id")] = QStringLiteral("test-session-0001");
    data[QStringLiteral("resumed")] = resumed;
    data[QStringLiteral("resume_token")] = resumeToken;
    data[QStringLiteral("resume_expires_at")] = QStringLiteral("2026-12-10T12:10:00.000Z");
    data[QStringLiteral("heartbeat_interval_ms")] = 1000;
    data[QStringLiteral("heartbeat_timeout_ms")] = 5000;
    data[QStringLiteral("last_seq")] = lastSequence;
    data[QStringLiteral("user")] = user;
    QJsonObject envelope;
    envelope[QStringLiteral("op")] = QStringLiteral("READY");
    envelope[QStringLiteral("d")] = data;
    return envelope;
}

inline QJsonObject dispatchMessage(qint64 sequence, const QString& event, const QJsonObject& data) {
    QJsonObject body;
    body[QStringLiteral("event")] = event;
    body[QStringLiteral("data")] = data;
    QJsonObject envelope;
    envelope[QStringLiteral("op")] = QStringLiteral("DISPATCH");
    envelope[QStringLiteral("seq")] = sequence;
    envelope[QStringLiteral("d")] = body;
    return envelope;
}

inline huginn::api::NestDiscovery makeDiscovery(const QUrl& gatewayUrl,
                                                const QUrl& apiBaseUrl = {}) {
    huginn::api::NestDiscovery discovery;
    discovery.origin = QUrl(QStringLiteral("http://127.0.0.1:1"));
    discovery.nestId = QStringLiteral("nst_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    discovery.nestName = QStringLiteral("Test Nest");
    discovery.apiBaseUrl = apiBaseUrl;
    discovery.gatewayUrl = gatewayUrl;
    discovery.gatewayVersion = 1;
    discovery.features.insert(QStringLiteral("media"), true);
    return discovery;
}

inline huginn::api::AuthTokens makeTokens() {
    huginn::api::AuthTokens tokens;
    tokens.accessToken = QStringLiteral("access-token-0123456789");
    tokens.refreshToken = QStringLiteral("refresh-token-0123456789");
    tokens.accessExpiresAt =
        QDateTime::fromString(QStringLiteral("2026-12-10T12:15:00.000Z"), Qt::ISODateWithMs);
    tokens.refreshExpiresAt =
        QDateTime::fromString(QStringLiteral("2027-01-09T12:00:00.000Z"), Qt::ISODateWithMs);
    tokens.userId = QString::fromLatin1(kUserId);
    tokens.displayName = QStringLiteral("Ada");
    tokens.publicKey = QStringLiteral("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
    tokens.origin = QUrl(QStringLiteral("http://127.0.0.1:1"));
    return tokens;
}

class FakeGateway final : public QObject {
public:
    FakeGateway() {
        server_.listen(QHostAddress::LocalHost, 0);
        connect(&server_, &QWebSocketServer::newConnection, this, [this] {
            socket_ = server_.nextPendingConnection();
            ++connections;
            connect(socket_, &QWebSocket::textMessageReceived, this, [this](const QString& text) {
                const QJsonObject object = QJsonDocument::fromJson(text.toUtf8()).object();
                const QString op = object.value(QStringLiteral("op")).toString();
                if (op == QStringLiteral("IDENTIFY")) {
                    const QJsonObject identify = object.value(QStringLiteral("d")).toObject();
                    identifies.append(identify);
                    if (autoReady_) {
                        const bool resumed = identify.contains(QStringLiteral("resume_token"));
                        socket_->sendTextMessage(QString::fromUtf8(
                            QJsonDocument(readyMessage(resumed, resumed ? 5 : 0,
                                                       QStringLiteral("resume-token-0123456789")))
                                .toJson(QJsonDocument::Compact)));
                    }
                } else if (op == QStringLiteral("VOICE_SIGNAL")) {
                    voiceSignals.append(object.value(QStringLiteral("d")).toObject());
                } else if (op == QStringLiteral("HEARTBEAT")) {
                    lastAck = object.value(QStringLiteral("d"))
                                  .toObject()
                                  .value(QStringLiteral("ack_seq"))
                                  .toInteger(-1);
                }
            });
            if (autoHello_) {
                socket_->sendTextMessage(QString::fromUtf8(
                    QJsonDocument(helloMessage()).toJson(QJsonDocument::Compact)));
            }
        });
    }

    [[nodiscard]] bool ready() const { return server_.isListening(); }

    [[nodiscard]] QUrl url() const {
        return QUrl(QStringLiteral("ws://127.0.0.1:%1/gateway/v1").arg(server_.serverPort()));
    }

    void send(const QJsonObject& message) {
        if (socket_ != nullptr) {
            socket_->sendTextMessage(
                QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
        }
    }

    void close(int code, const QString& reason) {
        if (socket_ != nullptr) {
            socket_->close(static_cast<QWebSocketProtocol::CloseCode>(code), reason);
        }
    }

    QWebSocketServer server_{QStringLiteral("test-gateway"), QWebSocketServer::NonSecureMode};
    QWebSocket* socket_ = nullptr;
    QList<QJsonObject> identifies;
    QList<QJsonObject> voiceSignals;
    qint64 lastAck = -1;
    int connections = 0;
    bool autoReady_ = true;
    bool autoHello_ = true;
};

} // namespace fakegateway
