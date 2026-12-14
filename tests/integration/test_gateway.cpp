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

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>
#include <QWebSocket>
#include <QWebSocketServer>

namespace {

constexpr const char* kUserId = "usr_01ARZ3NDEKTSV4RRFFQ69G5FAV";
constexpr const char* kTimestamp = "2026-12-10T12:00:00.000Z";

QJsonObject hello(const QString& version = QStringLiteral("1")) {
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

QJsonObject readyMessage(bool resumed, qint64 lastSequence, const QString& resumeToken) {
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

QJsonObject dispatch(qint64 sequence, const QString& event, const QJsonObject& data) {
    QJsonObject body;
    body[QStringLiteral("event")] = event;
    body[QStringLiteral("data")] = data;
    QJsonObject envelope;
    envelope[QStringLiteral("op")] = QStringLiteral("DISPATCH");
    envelope[QStringLiteral("seq")] = sequence;
    envelope[QStringLiteral("d")] = body;
    return envelope;
}

QJsonObject heartbeatMessage(qint64 sequence) {
    QJsonObject data;
    data[QStringLiteral("seq")] = sequence;
    QJsonObject envelope;
    envelope[QStringLiteral("op")] = QStringLiteral("HEARTBEAT");
    envelope[QStringLiteral("d")] = data;
    return envelope;
}

class FakeGateway final : public QObject {
public:
    FakeGateway() {
        ackClock_.start();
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
                    ackValues.append(lastAck);
                    ackTimes.append(ackClock_.elapsed());
                }
            });
            if (autoHello_) {
                socket_->sendTextMessage(
                    QString::fromUtf8(QJsonDocument(hello()).toJson(QJsonDocument::Compact)));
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
    QList<qint64> ackValues;
    QList<qint64> ackTimes;
    QElapsedTimer ackClock_;
    qint64 lastAck = -1;
    int connections = 0;
    bool autoReady_ = true;
    bool autoHello_ = true;
};

huginn::api::NestDiscovery makeDiscovery(const QUrl& gatewayUrl) {
    huginn::api::NestDiscovery discovery;
    discovery.origin = QUrl(QStringLiteral("http://127.0.0.1:1"));
    discovery.nestId = QStringLiteral("nst_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    discovery.nestName = QStringLiteral("Test Nest");
    discovery.gatewayUrl = gatewayUrl;
    discovery.gatewayVersion = 1;
    return discovery;
}

huginn::api::AuthTokens makeTokens() {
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

} // namespace

class GatewayTest final : public QObject {
    Q_OBJECT

private slots:
    void handshakeAndDispatch();
    void idleHeartbeatIsAcknowledged();
    void unpersistedDispatchIsNotAcknowledged();
    void acksArePacedAtLeastOneSecondApart();
    void sequenceGapReconnects();
    void authFailureStopsReconnect();
    void resumeTokenIsSentAfterDrop();
    void closeIsReportedWithCodeAndReason();
    void resumeDoesNotRequestResync();
    void freshReadyRequestsResync();
    void unsupportedVersionIsFatal();
    void voiceSignalsRoundTrip();
};

void GatewayTest::handshakeAndDispatch() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    huginn::gateway::GatewayClient client;
    QSignalSpy readySpy(&client, &huginn::gateway::GatewayClient::ready);
    QSignalSpy dispatchSpy(&client, &huginn::gateway::GatewayClient::dispatch);

    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(gateway.identifies.size(), 1, 5000);
    QCOMPARE(gateway.identifies.at(0).value(QStringLiteral("gateway_version")).toString(),
             QStringLiteral("1"));
    QCOMPARE(gateway.identifies.at(0).value(QStringLiteral("token")).toString(),
             QStringLiteral("access-token-0123456789"));
    QVERIFY(gateway.identifies.at(0).value(QStringLiteral("capabilities")).isArray());

    gateway.send(dispatch(1, QStringLiteral("message.create"), QJsonObject()));
    gateway.send(dispatch(2, QStringLiteral("typing.start"), QJsonObject()));
    QTRY_COMPARE_WITH_TIMEOUT(dispatchSpy.size(), 2, 5000);
    QCOMPARE(dispatchSpy.at(0).at(0).toLongLong(), 1);
    QCOMPARE(dispatchSpy.at(1).at(0).toLongLong(), 2);

    QJsonObject heartbeat;
    heartbeat[QStringLiteral("op")] = QStringLiteral("HEARTBEAT");
    heartbeat[QStringLiteral("d")] = QJsonObject{{QStringLiteral("seq"), 2}};
    gateway.send(heartbeat);
    QTRY_COMPARE_WITH_TIMEOUT(gateway.lastAck, 2, 5000);
}

void GatewayTest::idleHeartbeatIsAcknowledged() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    huginn::gateway::GatewayClient client;
    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 5000);

    gateway.send(heartbeatMessage(0));
    QTRY_COMPARE_WITH_TIMEOUT(gateway.lastAck, qint64(0), 5000);
}

void GatewayTest::unpersistedDispatchIsNotAcknowledged() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    huginn::gateway::GatewayClient client;
    client.setAutoAck(false);
    QSignalSpy dispatchSpy(&client, &huginn::gateway::GatewayClient::dispatch);
    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 5000);

    gateway.send(dispatch(1, QStringLiteral("message.create"), QJsonObject()));
    QTRY_COMPARE_WITH_TIMEOUT(dispatchSpy.size(), 1, 5000);
    QTest::qWait(700);
    QCOMPARE(gateway.lastAck, qint64(-1));

    gateway.send(heartbeatMessage(1));
    QTRY_COMPARE_WITH_TIMEOUT(gateway.lastAck, qint64(0), 5000);
}

void GatewayTest::acksArePacedAtLeastOneSecondApart() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    huginn::gateway::GatewayClient client;
    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 5000);

    gateway.send(dispatch(1, QStringLiteral("message.create"), QJsonObject()));
    QTRY_COMPARE_WITH_TIMEOUT(gateway.lastAck, qint64(1), 5000);
    QCOMPARE(gateway.ackTimes.size(), 1);
    const qint64 firstAck = gateway.ackTimes.at(0);

    gateway.send(dispatch(2, QStringLiteral("message.create"), QJsonObject()));
    QTRY_COMPARE_WITH_TIMEOUT(gateway.lastAck, qint64(2), 5000);
    QCOMPARE(gateway.ackTimes.size(), 2);
    const qint64 spacing = gateway.ackTimes.at(1) - firstAck;
    QVERIFY2(spacing >= 950,
             qPrintable(QStringLiteral("heartbeat acks were %1 ms apart").arg(spacing)));
}

void GatewayTest::sequenceGapReconnects() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    huginn::gateway::GatewayClient client;
    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 5000);

    gateway.send(dispatch(1, QStringLiteral("message.create"), QJsonObject()));
    gateway.send(dispatch(3, QStringLiteral("message.create"), QJsonObject()));
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Reconnecting, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(gateway.connections, 2, 6000);
}

void GatewayTest::authFailureStopsReconnect() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    huginn::gateway::GatewayClient client;
    QSignalSpy auth(&client, &huginn::gateway::GatewayClient::authRejected);
    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 5000);
    gateway.close(4002, QStringLiteral("invalid token"));
    QTRY_COMPARE_WITH_TIMEOUT(auth.size(), 1, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Offline, 5000);
    QTest::qWait(1500);
    QCOMPARE(gateway.connections, 1);
}

void GatewayTest::resumeTokenIsSentAfterDrop() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    huginn::gateway::GatewayClient client;
    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 5000);
    gateway.close(1001, QStringLiteral("going away"));
    QTRY_COMPARE_WITH_TIMEOUT(gateway.connections, 2, 6000);
    QTRY_COMPARE_WITH_TIMEOUT(gateway.identifies.size(), 2, 6000);
    QCOMPARE(gateway.identifies.at(1).value(QStringLiteral("resume_token")).toString(),
             QStringLiteral("resume-token-0123456789"));
}

void GatewayTest::closeIsReportedWithCodeAndReason() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    huginn::gateway::GatewayClient client;
    QSignalSpy lost(&client, &huginn::gateway::GatewayClient::connectionLost);
    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 5000);

    gateway.close(4008, QStringLiteral("heartbeat timeout"));
    QTRY_COMPARE_WITH_TIMEOUT(lost.size(), 1, 5000);
    QCOMPARE(lost.at(0).at(0).toInt(), 4008);
    QCOMPARE(lost.at(0).at(1).toString(), QStringLiteral("heartbeat timeout"));
    QCOMPARE(client.lastCloseCode(), 4008);
    client.stop();
}

void GatewayTest::resumeDoesNotRequestResync() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    huginn::gateway::GatewayClient client;
    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 5000);
    QSignalSpy resync(&client, &huginn::gateway::GatewayClient::resyncRequired);

    gateway.close(4008, QStringLiteral("heartbeat timeout"));
    QTRY_COMPARE_WITH_TIMEOUT(gateway.connections, 2, 6000);
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 6000);
    QCOMPARE(gateway.identifies.at(1).value(QStringLiteral("resume_token")).toString(),
             QStringLiteral("resume-token-0123456789"));
    QCOMPARE(resync.count(), 0);
    client.stop();
}

void GatewayTest::freshReadyRequestsResync() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    huginn::gateway::GatewayClient client;
    QSignalSpy resync(&client, &huginn::gateway::GatewayClient::resyncRequired);
    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 5000);
    QCOMPARE(resync.count(), 1);
    client.stop();
}

void GatewayTest::unsupportedVersionIsFatal() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    gateway.autoHello_ = false;
    huginn::gateway::GatewayClient client;
    QSignalSpy fatal(&client, &huginn::gateway::GatewayClient::fatal);
    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(gateway.connections, 1, 5000);
    gateway.send(hello(QStringLiteral("2")));
    QTRY_COMPARE_WITH_TIMEOUT(fatal.size(), 1, 5000);
    QCOMPARE(client.state(), huginn::model::ConnectionState::Incompatible);
}

void GatewayTest::voiceSignalsRoundTrip() {
    FakeGateway gateway;
    QVERIFY(gateway.ready());
    huginn::gateway::GatewayClient client;
    QSignalSpy voice(&client, &huginn::gateway::GatewayClient::voiceSignalReceived);
    client.start(makeDiscovery(gateway.url()), makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), huginn::model::ConnectionState::Online, 5000);

    QJsonObject incoming;
    incoming[QStringLiteral("voice_session_id")] = QStringLiteral("voice-session-0001");
    incoming[QStringLiteral("type")] = QStringLiteral("offer");
    incoming[QStringLiteral("negotiation_id")] = QStringLiteral("negotiation-0001");
    incoming[QStringLiteral("sdp")] = QStringLiteral("v=0");
    QJsonObject envelope;
    envelope[QStringLiteral("op")] = QStringLiteral("VOICE_SIGNAL");
    envelope[QStringLiteral("d")] = incoming;
    gateway.send(envelope);
    QTRY_COMPARE_WITH_TIMEOUT(voice.size(), 1, 5000);

    QJsonObject outgoing;
    outgoing[QStringLiteral("voice_session_id")] = QStringLiteral("voice-session-0001");
    outgoing[QStringLiteral("type")] = QStringLiteral("answer");
    outgoing[QStringLiteral("negotiation_id")] = QStringLiteral("negotiation-0001");
    outgoing[QStringLiteral("sdp")] = QStringLiteral("v=0");
    client.sendVoiceSignal(outgoing);
    QTRY_COMPARE_WITH_TIMEOUT(gateway.voiceSignals.size(), 1, 5000);
    QCOMPARE(gateway.voiceSignals.at(0).value(QStringLiteral("type")).toString(),
             QStringLiteral("answer"));
}

QTEST_GUILESS_MAIN(GatewayTest)

#include "test_gateway.moc"
