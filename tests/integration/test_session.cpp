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

#include "core/session/session_controller.h"
#include "core/store/database.h"

#include "fake_gateway.h"
#include "fake_http_server.h"

#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <algorithm>

namespace {

constexpr const char* kChannelId = "chn_01ARZ3NDEKTSV4RRFFQ69G5FAV";
constexpr const char* kMessageId = "msg_01ARZ3NDEKTSV4RRFFQ69G5FAV";

QJsonObject messageData() {
    QJsonObject author;
    author[QStringLiteral("id")] = QString::fromLatin1(fakegateway::kUserId);
    author[QStringLiteral("display_name")] = QStringLiteral("Ada");
    QJsonObject data;
    data[QStringLiteral("id")] = QString::fromLatin1(kMessageId);
    data[QStringLiteral("channel_id")] = QString::fromLatin1(kChannelId);
    data[QStringLiteral("author")] = author;
    data[QStringLiteral("content")] = QStringLiteral("Hello from the gateway");
    data[QStringLiteral("created_at")] = QString::fromLatin1(fakegateway::kTimestamp);
    data[QStringLiteral("edited_at")] = QJsonValue::Null;
    return data;
}

} // namespace

class SessionTest final : public QObject {
    Q_OBJECT

private slots:
    void persistsDispatchAndAcknowledges();
    void flushesTheOutbox();
    void runsOnItsOwnThread();
    void joinsAndSignalsVoice();
};

void SessionTest::persistsDispatchAndAcknowledges() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());

    huginn::session::SessionController session(dir.path());
    QSignalSpy cached(&session, &huginn::session::SessionController::messageCached);
    session.start(fakegateway::makeDiscovery(gateway.url(), http.url()), fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);

    gateway.send(fakegateway::dispatchMessage(1, QStringLiteral("message.create"), messageData()));
    QTRY_COMPARE_WITH_TIMEOUT(cached.size(), 1, 5000);
    QCOMPARE(cached.at(0).at(1).toString(), QString::fromLatin1(kChannelId));
    QCOMPARE(cached.at(0).at(2).toString(), QString::fromLatin1(kMessageId));
    QTRY_VERIFY_WITH_TIMEOUT(gateway.lastAck >= 1, 5000);

    huginn::store::Database database;
    QString error;
    QVERIFY2(database.open(dir.path() + QStringLiteral("/cache.sqlite"), &error),
             qPrintable(error));
    const auto messages = database.messages(QString::fromLatin1(kChannelId));
    QCOMPARE(messages.size(), 1);
    QVERIFY(messages.at(0).canonicalJson.contains("Hello from the gateway"));
    QCOMPARE(database.nests().at(0).lastSequence, 1);

    gateway.send(fakegateway::dispatchMessage(2, QStringLiteral("member.add"), QJsonObject()));
    QTRY_VERIFY_WITH_TIMEOUT(gateway.lastAck >= 2, 5000);
    session.stop();
}

void SessionTest::flushesTheOutbox() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    QByteArray postedBody;
    http.route("POST",
               QStringLiteral("/api/v1/channels/%1/messages").arg(QString::fromLatin1(kChannelId)),
               [&postedBody](const FakeHttpServer::Request& request) {
                   postedBody = request.body;
                   FakeHttpServer::Response response;
                   response.status = 201;
                   response.body = "{}";
                   return response;
               });

    huginn::session::SessionController session(dir.path());
    QSignalSpy sent(&session, &huginn::session::SessionController::outboxSent);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);

    QString error;
    const QString nonce = session.enqueueMessage(QString::fromLatin1(kChannelId),
                                                 QStringLiteral("queued message"), &error);
    QVERIFY2(!nonce.isEmpty(), qPrintable(error));
    QTRY_COMPARE_WITH_TIMEOUT(sent.size(), 1, 5000);
    QCOMPARE(sent.at(0).at(0).toString(), nonce);

    const auto request = QJsonDocument::fromJson(postedBody).object();
    QCOMPARE(request.value(QStringLiteral("content")).toString(), QStringLiteral("queued message"));
    QCOMPARE(request.value(QStringLiteral("nonce")).toString(), nonce);
    session.stop();
}

void SessionTest::runsOnItsOwnThread() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());

    QThread thread;
    auto* session = new huginn::session::SessionController(dir.path());
    session->relocateTo(&thread);
    connect(&thread, &QThread::finished, session, &QObject::deleteLater);
    QSignalSpy states(session, &huginn::session::SessionController::stateChanged);
    thread.start();

    const auto discovery = fakegateway::makeDiscovery(gateway.url());
    const auto tokens = fakegateway::makeTokens();
    QMetaObject::invokeMethod(
        session, [session, discovery, tokens] { session->start(discovery, tokens); },
        Qt::QueuedConnection);
    QTRY_VERIFY_WITH_TIMEOUT(states.count() >= 2, 5000);
    QCOMPARE(states.last().at(0).value<huginn::model::ConnectionState>(),
             huginn::model::ConnectionState::Online);

    QMetaObject::invokeMethod(session, &huginn::session::SessionController::stop,
                              Qt::BlockingQueuedConnection);
    thread.quit();
    QVERIFY(thread.wait(5000));
}

void SessionTest::joinsAndSignalsVoice() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    const QByteArray voiceSession = R"json({
  "voice_session_id": "voice-session-0001",
  "channel_id": "chn_a",
  "user_id": "usr_a",
  "self_mute": false,
  "self_deaf": false,
  "self_video": false,
  "self_stream": false,
  "server_mute": false,
  "server_deaf": false,
  "polite": true,
  "ice_servers": [],
  "media": {
    "audio_codecs": ["opus"],
    "video_codecs": [],
    "opus": {"sample_rate_hz": 48000, "channels": 1, "frame_duration_ms": 20,
             "max_bitrate_bps": 64000, "dtx": true, "fec": true},
    "max_participants": 10
  },
  "participants": []
})json";
    http.routeJson("POST", "/api/v1/channels/chn_a/voice", voiceSession);
    http.routeJson("DELETE", "/api/v1/channels/chn_a/voice", "{}");

    huginn::session::SessionController session(dir.path());
    QSignalSpy joined(&session, &huginn::session::SessionController::voiceJoined);
    QSignalSpy left(&session, &huginn::session::SessionController::voiceLeft);
    QSignalSpy received(&session, &huginn::session::SessionController::voiceSignalReceived);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);

    session.joinVoice(QStringLiteral("chn_a"), false, false);
    QTRY_COMPARE_WITH_TIMEOUT(joined.size(), 1, 5000);
#if HUGINN_VOICE_ENABLED
    QSignalSpy errors(&session, &huginn::session::SessionController::errorOccurred);
    QTRY_VERIFY_WITH_TIMEOUT(!gateway.voiceSignals.isEmpty() || errors.count() > 0, 15000);
    bool sawOffer = false;
    for (const auto& signal : gateway.voiceSignals) {
        if (signal.value(QStringLiteral("type")).toString() == QStringLiteral("offer") &&
            !signal.value(QStringLiteral("sdp")).toString().isEmpty()) {
            sawOffer = true;
        }
    }
    QVERIFY2(sawOffer, qPrintable(errors.isEmpty() ? QStringLiteral("no offer")
                                                   : errors.constFirst().at(0).toString()));
#endif

    QJsonObject incoming;
    incoming[QStringLiteral("voice_session_id")] = QStringLiteral("voice-session-0001");
    incoming[QStringLiteral("type")] = QStringLiteral("offer");
    incoming[QStringLiteral("negotiation_id")] = QStringLiteral("neg-0001");
    incoming[QStringLiteral("sdp")] = QStringLiteral("v=0");
    gateway.send(fakegateway::dispatchMessage(1, QStringLiteral("voice.state"), QJsonObject()));
    QJsonObject envelope;
    envelope[QStringLiteral("op")] = QStringLiteral("VOICE_SIGNAL");
    envelope[QStringLiteral("d")] = incoming;
    gateway.send(envelope);
    QTRY_COMPARE_WITH_TIMEOUT(received.size(), 1, 5000);

    QJsonObject outgoing;
    outgoing[QStringLiteral("type")] = QStringLiteral("answer");
    outgoing[QStringLiteral("negotiation_id")] = QStringLiteral("neg-0001");
    outgoing[QStringLiteral("sdp")] = QStringLiteral("v=0");
    session.sendVoiceSignal(outgoing);
    QTRY_VERIFY_WITH_TIMEOUT(
        std::any_of(gateway.voiceSignals.cbegin(), gateway.voiceSignals.cend(),
                    [](const QJsonObject& signal) {
                        return signal.value(QStringLiteral("type")).toString() ==
                                   QStringLiteral("answer") &&
                               signal.value(QStringLiteral("voice_session_id")).toString() ==
                                   QStringLiteral("voice-session-0001");
                    }),
        5000);

    session.leaveVoice();
    QTRY_COMPARE_WITH_TIMEOUT(left.size(), 1, 5000);
    session.stop();
}

QTEST_GUILESS_MAIN(SessionTest)

#include "test_session.moc"
