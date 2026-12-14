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

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <algorithm>

namespace {

constexpr const char* kChannelId = "chn_01ARZ3NDEKTSV4RRFFQ69G5FAV";
constexpr const char* kMessageId = "msg_01ARZ3NDEKTSV4RRFFQ69G5FAV";

QJsonObject voiceState(const QString& userId, const QString& channelId, const QString& sessionId,
                       bool selfMute = false, bool selfDeaf = false, bool serverMute = false,
                       bool serverDeaf = false) {
    QJsonObject data;
    data[QStringLiteral("channel_id")] =
        channelId.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(channelId);
    data[QStringLiteral("user_id")] = userId;
    data[QStringLiteral("self_mute")] = selfMute;
    data[QStringLiteral("self_deaf")] = selfDeaf;
    data[QStringLiteral("server_mute")] = serverMute;
    data[QStringLiteral("server_deaf")] = serverDeaf;
    if (!sessionId.isEmpty()) {
        data[QStringLiteral("voice_session_id")] = sessionId;
    }
    data[QStringLiteral("self_video")] = false;
    data[QStringLiteral("self_stream")] = false;
    return data;
}

QJsonObject voiceSession(bool selfMute = false, bool selfDeaf = false) {
    QJsonObject opus;
    opus[QStringLiteral("sample_rate_hz")] = 48000;
    opus[QStringLiteral("channels")] = 1;
    opus[QStringLiteral("frame_duration_ms")] = 20;
    opus[QStringLiteral("max_bitrate_bps")] = 64000;
    opus[QStringLiteral("dtx")] = true;
    opus[QStringLiteral("fec")] = true;
    QJsonObject media;
    media[QStringLiteral("audio_codecs")] = QJsonArray{QStringLiteral("opus")};
    media[QStringLiteral("video_codecs")] = QJsonArray{};
    media[QStringLiteral("opus")] = opus;
    media[QStringLiteral("max_participants")] = 10;

    QJsonArray participants;
    QJsonObject self;
    self[QStringLiteral("channel_id")] = QStringLiteral("chn_a");
    self[QStringLiteral("user_id")] = QString::fromLatin1(fakegateway::kUserId);
    self[QStringLiteral("voice_session_id")] = QStringLiteral("voice-session-0001");
    self[QStringLiteral("self_mute")] = selfMute;
    self[QStringLiteral("self_deaf")] = selfDeaf;
    self[QStringLiteral("server_mute")] = false;
    self[QStringLiteral("server_deaf")] = false;
    participants.append(self);
    QJsonObject other;
    other[QStringLiteral("channel_id")] = QStringLiteral("chn_a");
    other[QStringLiteral("user_id")] = QStringLiteral("usr_b");
    other[QStringLiteral("voice_session_id")] = QStringLiteral("voice-session-0002");
    other[QStringLiteral("self_mute")] = false;
    other[QStringLiteral("self_deaf")] = false;
    other[QStringLiteral("server_mute")] = false;
    other[QStringLiteral("server_deaf")] = false;
    participants.append(other);

    QJsonObject session;
    session[QStringLiteral("voice_session_id")] = QStringLiteral("voice-session-0001");
    session[QStringLiteral("channel_id")] = QStringLiteral("chn_a");
    session[QStringLiteral("user_id")] = QString::fromLatin1(fakegateway::kUserId);
    session[QStringLiteral("self_mute")] = selfMute;
    session[QStringLiteral("self_deaf")] = selfDeaf;
    session[QStringLiteral("self_video")] = false;
    session[QStringLiteral("self_stream")] = false;
    session[QStringLiteral("server_mute")] = false;
    session[QStringLiteral("server_deaf")] = false;
    session[QStringLiteral("polite")] = true;
    session[QStringLiteral("ice_servers")] = QJsonArray{};
    session[QStringLiteral("media")] = media;
    session[QStringLiteral("participants")] = participants;
    return session;
}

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

QJsonObject memberEventData(const QString& userId, const QString& displayName, bool owner,
                            const QStringList& roles = {}, const QString& nickname = {}) {
    QJsonObject user;
    user[QStringLiteral("id")] = userId;
    user[QStringLiteral("display_name")] = displayName;
    QJsonObject data;
    data[QStringLiteral("user")] = user;
    data[QStringLiteral("nickname")] =
        nickname.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(nickname);
    data[QStringLiteral("roles")] = QJsonArray::fromStringList(roles);
    data[QStringLiteral("is_owner")] = owner;
    data[QStringLiteral("joined_at")] = QString::fromLatin1(fakegateway::kTimestamp);
    return data;
}

QJsonObject roleEventData(const QString& id, const QString& name, const QString& color,
                          const QString& permissions, int position, bool isDefault = false) {
    QJsonObject data;
    data[QStringLiteral("id")] = id;
    data[QStringLiteral("name")] = name;
    data[QStringLiteral("color")] = color;
    data[QStringLiteral("permissions")] = permissions;
    data[QStringLiteral("position")] = position;
    data[QStringLiteral("hoist")] = true;
    data[QStringLiteral("mentionable")] = true;
    data[QStringLiteral("is_default")] = isDefault;
    data[QStringLiteral("created_at")] = QString::fromLatin1(fakegateway::kTimestamp);
    return data;
}

void routeEmptyCommunity(FakeHttpServer& http) {
    for (const char* path : {"/api/v1/nest/rooms", "/api/v1/nest/channels", "/api/v1/nest/members",
                             "/api/v1/nest/roles"}) {
        http.routeJson("GET", QString::fromLatin1(path), "{\"items\":[]}");
    }
}

QByteArray tokenPair(const QString& accessToken, const QString& refreshToken) {
    QJsonObject user;
    user[QStringLiteral("id")] = QString::fromLatin1(fakegateway::kUserId);
    user[QStringLiteral("display_name")] = QStringLiteral("Ada");
    QJsonObject document;
    document[QStringLiteral("token_type")] = QStringLiteral("Bearer");
    document[QStringLiteral("access_token")] = accessToken;
    document[QStringLiteral("refresh_token")] = refreshToken;
    document[QStringLiteral("access_expires_at")] =
        QDateTime::currentDateTimeUtc().addSecs(15 * 60).toString(Qt::ISODateWithMs);
    document[QStringLiteral("refresh_expires_at")] =
        QDateTime::currentDateTimeUtc().addDays(30).toString(Qt::ISODateWithMs);
    document[QStringLiteral("user")] = user;
    return QJsonDocument(document).toJson(QJsonDocument::Compact);
}

} // namespace

class SessionTest final : public QObject {
    Q_OBJECT

private slots:
    void persistsDispatchAndAcknowledges();
    void flushesTheOutbox();
    void runsOnItsOwnThread();
    void joinsAndSignalsVoice();
    void rejoinsVoiceAfterGatewayReconnect();
    void explicitLeaveCancelsVoiceRestore();
    void updatesSelfVoiceState();
    void appliesVoiceStateAndSpeaking();
    void listenOnlyMembersDoNotPublish();
    void loadsAndSavesVoicePreferences();
    void bookmarksRoundTrip();
    void fatalVoiceErrorLeaves();
    void appliesCommunityEvents();
    void prunesStaleCachedCommunity();
    void refreshesTokensAndReidentifies();
    void doesNotRefreshRevokedSessions();
    void managesCommunityWithPermissions();
    void clearsManagementPermissionsOnStop();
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
    const QByteArray sessionJson = QJsonDocument(voiceSession()).toJson(QJsonDocument::Compact);
    http.routeJson("POST", "/api/v1/channels/chn_a/voice", sessionJson);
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

void SessionTest::rejoinsVoiceAfterGatewayReconnect() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    routeEmptyCommunity(http);

    int voiceJoins = 0;
    QByteArray lastVoiceBody;
    http.route("POST", "/api/v1/channels/chn_a/voice",
               [&voiceJoins, &lastVoiceBody](const FakeHttpServer::Request& request) {
                   ++voiceJoins;
                   lastVoiceBody = request.body;
                   FakeHttpServer::Response response;
                   response.status = 201;
                   response.body =
                       QJsonDocument(voiceSession(true, false)).toJson(QJsonDocument::Compact);
                   return response;
               });
    http.route("DELETE", "/api/v1/channels/chn_a/voice", [](const FakeHttpServer::Request&) {
        FakeHttpServer::Response response;
        response.status = 204;
        response.body = "{}";
        return response;
    });

    huginn::session::SessionController session(dir.path());
    QSignalSpy joined(&session, &huginn::session::SessionController::voiceJoined);
    QSignalSpy left(&session, &huginn::session::SessionController::voiceLeft);
    QSignalSpy reconnecting(&session, &huginn::session::SessionController::voiceReconnecting);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);
    session.joinVoice(QStringLiteral("chn_a"), true, false);
    QTRY_COMPARE_WITH_TIMEOUT(joined.size(), 1, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(voiceJoins, 1, 5000);
    const int roomsBefore = http.paths.count(QStringLiteral("/api/v1/nest/rooms"));
    QVERIFY(roomsBefore >= 1);

    gateway.close(4008, QStringLiteral("heartbeat timeout"));
    QTRY_COMPARE_WITH_TIMEOUT(left.size(), 1, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(joined.size(), 2, 15000);
    QCOMPARE(reconnecting.count(), 1);
    QCOMPARE(voiceJoins, 2);
    const QJsonObject body = QJsonDocument::fromJson(lastVoiceBody).object();
    QCOMPARE(body.value(QStringLiteral("self_mute")).toBool(), true);
    QCOMPARE(body.value(QStringLiteral("self_deaf")).toBool(), false);

    // A resumed gateway session must not trigger another full community sync.
    QCOMPARE(http.paths.count(QStringLiteral("/api/v1/nest/rooms")), roomsBefore);
    session.stop();
}

void SessionTest::explicitLeaveCancelsVoiceRestore() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    routeEmptyCommunity(http);

    int voiceJoins = 0;
    http.route("POST", "/api/v1/channels/chn_a/voice",
               [&voiceJoins](const FakeHttpServer::Request&) {
                   ++voiceJoins;
                   FakeHttpServer::Response response;
                   response.status = 201;
                   response.body = QJsonDocument(voiceSession()).toJson(QJsonDocument::Compact);
                   return response;
               });
    http.route("DELETE", "/api/v1/channels/chn_a/voice", [](const FakeHttpServer::Request&) {
        FakeHttpServer::Response response;
        response.status = 204;
        response.body = "{}";
        return response;
    });

    huginn::session::SessionController session(dir.path());
    QSignalSpy joined(&session, &huginn::session::SessionController::voiceJoined);
    QSignalSpy left(&session, &huginn::session::SessionController::voiceLeft);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);
    session.joinVoice(QStringLiteral("chn_a"), false, false);
    QTRY_COMPARE_WITH_TIMEOUT(joined.size(), 1, 5000);

    gateway.close(4008, QStringLiteral("heartbeat timeout"));
    QTRY_COMPARE_WITH_TIMEOUT(left.size(), 1, 5000);
    session.leaveVoice();
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 15000);
    QTest::qWait(1500);
    QCOMPARE(joined.size(), 1);
    QCOMPARE(voiceJoins, 1);
    session.stop();
}

void SessionTest::updatesSelfVoiceState() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    QByteArray patchedBody;
    http.routeJson("POST", "/api/v1/channels/chn_a/voice",
                   QJsonDocument(voiceSession()).toJson(QJsonDocument::Compact));
    http.routeJson("DELETE", "/api/v1/channels/chn_a/voice", "{}");
    http.route("PATCH", "/api/v1/channels/chn_a/voice",
               [&patchedBody](const FakeHttpServer::Request& request) {
                   patchedBody = request.body;
                   const auto body = QJsonDocument::fromJson(request.body).object();
                   FakeHttpServer::Response response;
                   response.body =
                       QJsonDocument(
                           voiceSession(body.value(QStringLiteral("self_mute")).toBool(false),
                                        body.value(QStringLiteral("self_deaf")).toBool(false)))
                           .toJson(QJsonDocument::Compact);
                   return response;
               });

    huginn::session::SessionController session(dir.path());
    QSignalSpy joined(&session, &huginn::session::SessionController::voiceJoined);
    QSignalSpy self(&session, &huginn::session::SessionController::selfVoiceStateChanged);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);
    session.joinVoice(QStringLiteral("chn_a"), false, false);
    QTRY_COMPARE_WITH_TIMEOUT(joined.size(), 1, 5000);

    session.setSelfMuted(true);
    QTRY_COMPARE_WITH_TIMEOUT(self.size(), 1, 5000);
    QCOMPARE(self.at(0).at(0).toBool(), true);
    QCOMPARE(self.at(0).at(1).toBool(), false);
    QTRY_VERIFY_WITH_TIMEOUT(!patchedBody.isEmpty(), 5000);
    auto request = QJsonDocument::fromJson(patchedBody).object();
    QCOMPARE(request.value(QStringLiteral("self_mute")).toBool(), true);
    QVERIFY(!request.contains(QStringLiteral("self_deaf")));

    patchedBody.clear();
    session.setSelfDeafened(true);
    QTRY_COMPARE_WITH_TIMEOUT(self.size(), 2, 5000);
    QCOMPARE(self.at(1).at(0).toBool(), true);
    QCOMPARE(self.at(1).at(1).toBool(), true);
    QTRY_VERIFY_WITH_TIMEOUT(!patchedBody.isEmpty(), 5000);
    request = QJsonDocument::fromJson(patchedBody).object();
    QVERIFY(!request.contains(QStringLiteral("self_mute")));
    QCOMPARE(request.value(QStringLiteral("self_deaf")).toBool(), true);
    session.leaveVoice();
    session.stop();
}

void SessionTest::appliesVoiceStateAndSpeaking() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    http.routeJson("POST", "/api/v1/channels/chn_a/voice",
                   QJsonDocument(voiceSession()).toJson(QJsonDocument::Compact));
    http.routeJson("DELETE", "/api/v1/channels/chn_a/voice", "{}");

    huginn::session::SessionController session(dir.path());
    QSignalSpy joined(&session, &huginn::session::SessionController::voiceJoined);
    QSignalSpy left(&session, &huginn::session::SessionController::voiceLeft);
    QSignalSpy roster(&session, &huginn::session::SessionController::voiceRosterChanged);
    QSignalSpy speaking(&session, &huginn::session::SessionController::voiceSpeakingChanged);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);
    session.joinVoice(QStringLiteral("chn_a"), false, false);
    QTRY_COMPARE_WITH_TIMEOUT(joined.size(), 1, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!roster.isEmpty(), 5000);
    QCOMPARE(roster.constLast().at(0).toString(), QStringLiteral("chn_a"));
    auto current = qvariant_cast<huginn::model::VoiceRoster>(roster.constLast().at(1));
    QCOMPARE(current.size(), 2);

    gateway.send(fakegateway::dispatchMessage(
        1, QStringLiteral("voice.state"),
        voiceState(QStringLiteral("usr_b"), QStringLiteral("chn_a"),
                   QStringLiteral("voice-session-0002"), true, false)));
    QTRY_VERIFY_WITH_TIMEOUT(roster.size() >= 2, 5000);
    current = qvariant_cast<huginn::model::VoiceRoster>(roster.constLast().at(1));
    const auto other = std::find_if(current.cbegin(), current.cend(), [](const auto& value) {
        return value.userId == QStringLiteral("usr_b");
    });
    QVERIFY(other != current.cend());
    QVERIFY(other->selfMute);

    gateway.send(fakegateway::dispatchMessage(
        2, QStringLiteral("voice.speaking"),
        QJsonObject{{QStringLiteral("channel_id"), QStringLiteral("chn_a")},
                    {QStringLiteral("user_id"), QStringLiteral("usr_b")},
                    {QStringLiteral("speaking"), true}}));
    QTRY_COMPARE_WITH_TIMEOUT(speaking.size(), 1, 5000);
    QCOMPARE(speaking.at(0).at(0).toString(), QStringLiteral("usr_b"));
    QCOMPARE(speaking.at(0).at(1).toBool(), true);

    gateway.send(fakegateway::dispatchMessage(
        3, QStringLiteral("voice.state"),
        voiceState(QString::fromLatin1(fakegateway::kUserId), QStringLiteral("chn_a"),
                   QStringLiteral("voice-session-0001"), false, false, true, true)));
    QTRY_VERIFY_WITH_TIMEOUT(roster.size() >= 4, 5000);
    current = qvariant_cast<huginn::model::VoiceRoster>(roster.constLast().at(1));
    const auto self = std::find_if(current.cbegin(), current.cend(), [](const auto& value) {
        return value.userId == QString::fromLatin1(fakegateway::kUserId);
    });
    QVERIFY(self != current.cend());
    QVERIFY(self->serverMute);
    QVERIFY(self->serverDeaf);

    gateway.send(
        fakegateway::dispatchMessage(4, QStringLiteral("voice.state"),
                                     voiceState(QStringLiteral("usr_c"), QStringLiteral("chn_b"),
                                                QStringLiteral("voice-session-0003"))));
    QTRY_VERIFY_WITH_TIMEOUT(roster.size() >= 5, 5000);
    QCOMPARE(roster.constLast().at(0).toString(), QStringLiteral("chn_b"));
    current = qvariant_cast<huginn::model::VoiceRoster>(roster.constLast().at(1));
    QCOMPARE(current.size(), 1);
    QCOMPARE(current.constFirst().userId, QStringLiteral("usr_c"));

    gateway.send(fakegateway::dispatchMessage(
        5, QStringLiteral("voice.speaking"),
        QJsonObject{{QStringLiteral("channel_id"), QStringLiteral("chn_b")},
                    {QStringLiteral("user_id"), QStringLiteral("usr_c")},
                    {QStringLiteral("speaking"), true}}));
    QTRY_COMPARE_WITH_TIMEOUT(speaking.size(), 2, 5000);
    QCOMPARE(roster.constLast().at(0).toString(), QStringLiteral("chn_b"));
    current = qvariant_cast<huginn::model::VoiceRoster>(roster.constLast().at(1));
    QVERIFY(current.constFirst().speaking);

    gateway.send(
        fakegateway::dispatchMessage(6, QStringLiteral("voice.state"),
                                     voiceState(QStringLiteral("usr_b"), QString(), QString())));
    QTRY_VERIFY_WITH_TIMEOUT(roster.size() >= 7, 5000);
    QCOMPARE(roster.constLast().at(0).toString(), QStringLiteral("chn_a"));
    current = qvariant_cast<huginn::model::VoiceRoster>(roster.constLast().at(1));
    QCOMPARE(current.size(), 1);

    gateway.send(fakegateway::dispatchMessage(
        7, QStringLiteral("voice.state"),
        voiceState(QString::fromLatin1(fakegateway::kUserId), QString(), QString())));
    QTRY_COMPARE_WITH_TIMEOUT(left.size(), 1, 5000);
    session.stop();
}

void SessionTest::listenOnlyMembersDoNotPublish() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    http.routeJson("GET", "/api/v1/nest/rooms",
                   R"({"items":[],"page":{"next":null,"prev":null,"has_more":false}})");
    http.routeJson("GET", "/api/v1/nest/channels",
                   R"({"items":[],"page":{"next":null,"prev":null,"has_more":false}})");
    http.routeJson(
        "GET", "/api/v1/nest/members",
        R"({"items":[{"user":{"id":"usr_01ARZ3NDEKTSV4RRFFQ69G5FAV",)"
        R"("display_name":"Ada","avatar_url":null,"created_at":"2026-12-10T12:00:00.000Z"},)"
        R"("nickname":null,"joined_at":"2026-12-10T12:00:00.000Z","roles":["role_member"],)"
        R"("timeout_until":null,"is_owner":false}],)"
        R"("page":{"next":null,"prev":null,"has_more":false}})");
    http.routeJson("GET", "/api/v1/nest/roles",
                   R"({"items":[{"id":"role_member","name":"Member","color":"#336699",)"
                   R"("permissions":"1","position":0,"hoist":false,"mentionable":false,)"
                   R"("is_default":true}],"page":{"next":null,"prev":null,"has_more":false}})");
    http.routeJson("POST", "/api/v1/channels/chn_a/voice",
                   QJsonDocument(voiceSession()).toJson(QJsonDocument::Compact));
    http.routeJson("DELETE", "/api/v1/channels/chn_a/voice", "{}");

#if HUGINN_VOICE_ENABLED
    huginn::session::SessionController session(dir.path());
    QSignalSpy joined(&session, &huginn::session::SessionController::voiceJoined);
    bool communityReady = false;
    QObject::connect(&session, &huginn::session::SessionController::communityChanged, &session,
                     [&communityReady](const huginn::model::CommunityState& community) {
                         if (!community.roles.isEmpty() && !community.members.isEmpty()) {
                             communityReady = true;
                         }
                     });
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(communityReady, 5000);
    session.joinVoice(QStringLiteral("chn_a"), false, false);
    QTRY_COMPARE_WITH_TIMEOUT(joined.size(), 1, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(
        std::any_of(gateway.voiceSignals.cbegin(), gateway.voiceSignals.cend(),
                    [](const QJsonObject& signal) {
                        const QString sdp = signal.value(QStringLiteral("sdp")).toString();
                        return signal.value(QStringLiteral("type")).toString() ==
                                   QStringLiteral("offer") &&
                               sdp.contains(QStringLiteral("m=audio")) &&
                               sdp.contains(QStringLiteral("a=recvonly")) &&
                               !sdp.contains(QStringLiteral("a=sendrecv"));
                    }),
        10000);
    session.leaveVoice();
    session.stop();
#else
    QSKIP("listen-only publishing needs the voice engine");
#endif
}

void SessionTest::loadsAndSavesVoicePreferences() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    {
        huginn::store::Database database;
        QString error;
        QVERIFY2(database.open(dir.path() + QStringLiteral("/cache.sqlite"), &error),
                 qPrintable(error));
        QVERIFY2(database.setSetting(QStringLiteral("voice.transmission_mode"),
                                     QStringLiteral("push_to_talk"), &error),
                 qPrintable(error));
    }
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());

    huginn::session::SessionController session(dir.path());
    QSignalSpy preferences(&session, &huginn::session::SessionController::voicePreferencesLoaded);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(preferences.size(), 1, 5000);
    QCOMPARE(preferences.at(0).at(0).value<huginn::model::TransmissionMode>(),
             huginn::model::TransmissionMode::PushToTalk);

    session.setTransmissionMode(huginn::model::TransmissionMode::VoiceActivity);
    session.stop();

    huginn::store::Database database;
    QString error;
    QVERIFY2(database.open(dir.path() + QStringLiteral("/cache.sqlite"), &error),
             qPrintable(error));
    QCOMPARE(database.setting(QStringLiteral("voice.transmission_mode")),
             QStringLiteral("voice_activity"));
}

void SessionTest::bookmarksRoundTrip() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());

    huginn::session::SessionController session(dir.path());
    QSignalSpy loaded(&session, &huginn::session::SessionController::bookmarksLoaded);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);

    session.requestBookmarks();
    QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 5000);
    auto bookmarks = qvariant_cast<huginn::model::BookmarkList>(loaded.constLast().at(0));
    QCOMPARE(bookmarks.size(), 1);
    QCOMPARE(bookmarks.constFirst().url, QStringLiteral("http://127.0.0.1:1"));
    QCOMPARE(bookmarks.constFirst().displayName, QStringLiteral("Test Nest"));

    session.stop();
    session.requestBookmarks();
    QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 2, 5000);
    bookmarks = qvariant_cast<huginn::model::BookmarkList>(loaded.constLast().at(0));
    QCOMPARE(bookmarks.size(), 1);
    QCOMPARE(bookmarks.constFirst().url, QStringLiteral("http://127.0.0.1:1"));

    session.removeBookmark(bookmarks.constFirst().url);
    QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 3, 5000);
    bookmarks = qvariant_cast<huginn::model::BookmarkList>(loaded.constLast().at(0));
    QVERIFY(bookmarks.isEmpty());
    session.stop();
}

void SessionTest::fatalVoiceErrorLeaves() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    http.routeJson("POST", "/api/v1/channels/chn_a/voice",
                   QJsonDocument(voiceSession()).toJson(QJsonDocument::Compact));
    bool deleted = false;
    http.route("DELETE", "/api/v1/channels/chn_a/voice",
               [&deleted](const FakeHttpServer::Request&) {
                   deleted = true;
                   FakeHttpServer::Response response;
                   response.status = 204;
                   response.body = "{}";
                   return response;
               });

    huginn::session::SessionController session(dir.path());
    QSignalSpy joined(&session, &huginn::session::SessionController::voiceJoined);
    QSignalSpy left(&session, &huginn::session::SessionController::voiceLeft);
    QSignalSpy errors(&session, &huginn::session::SessionController::errorOccurred);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);
    session.joinVoice(QStringLiteral("chn_a"), false, false);
    QTRY_COMPARE_WITH_TIMEOUT(joined.size(), 1, 5000);

    QJsonObject signal;
    signal[QStringLiteral("voice_session_id")] = QStringLiteral("voice-session-0001");
    signal[QStringLiteral("type")] = QStringLiteral("error");
    signal[QStringLiteral("code")] = QStringLiteral("session_expired");
    signal[QStringLiteral("message")] = QStringLiteral("The voice session ended.");
    signal[QStringLiteral("fatal")] = true;
    QJsonObject envelope;
    envelope[QStringLiteral("op")] = QStringLiteral("VOICE_SIGNAL");
    envelope[QStringLiteral("d")] = signal;
    gateway.send(envelope);

    QTRY_COMPARE_WITH_TIMEOUT(left.size(), 1, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(deleted, 5000);
    QVERIFY(!errors.isEmpty());
    session.stop();
}

void SessionTest::appliesCommunityEvents() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    routeEmptyCommunity(http);

    const auto discovery = fakegateway::makeDiscovery(
        gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1")));
    huginn::session::SessionController session(dir.path());
    QSignalSpy community(&session, &huginn::session::SessionController::communityChanged);
    const auto lastState = [&community]() {
        return community.last().at(0).value<huginn::model::CommunityState>();
    };
    session.start(discovery, fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);
    // A fresh READY clears the cache and synchronizes once. Wait for the
    // cached snapshot, the cleared snapshot, and the resync to settle.
    QTRY_COMPARE_WITH_TIMEOUT(community.size(), 3, 5000);

    gateway.send(fakegateway::dispatchMessage(1, QStringLiteral("member.add"),
                                              memberEventData(QStringLiteral("usr_other"),
                                                              QStringLiteral("Grace"), false, {},
                                                              QStringLiteral("Amazing Grace"))));
    QTRY_VERIFY_WITH_TIMEOUT(!community.isEmpty() && lastState().members.size() == 1, 5000);
    auto state = lastState();
    QCOMPARE(state.members.at(0).userId, QStringLiteral("usr_other"));
    QCOMPARE(state.members.at(0).nickname, QStringLiteral("Amazing Grace"));
    QCOMPARE(state.members.at(0).presence, QStringLiteral("offline"));

    gateway.send(fakegateway::dispatchMessage(
        2, QStringLiteral("role.create"),
        roleEventData(QStringLiteral("role_mod"), QStringLiteral("Moderator"),
                      QStringLiteral("#3BA55D"), QStringLiteral("1106"), 10)));
    QTRY_VERIFY_WITH_TIMEOUT(!community.isEmpty() && lastState().roles.size() == 1, 5000);
    state = lastState();
    QCOMPARE(state.roles.at(0).permissions, quint64(1106));

    gateway.send(fakegateway::dispatchMessage(
        3, QStringLiteral("presence.update"),
        QJsonObject{{QStringLiteral("user_id"), QStringLiteral("usr_other")},
                    {QStringLiteral("status"), QStringLiteral("online")}}));
    QTRY_VERIFY_WITH_TIMEOUT(!community.isEmpty() && !lastState().members.isEmpty() &&
                                 lastState().members.at(0).presence == QStringLiteral("online"),
                             5000);

    gateway.send(fakegateway::dispatchMessage(
        4, QStringLiteral("role.update"),
        roleEventData(QStringLiteral("role_mod"), QStringLiteral("Moderator"),
                      QStringLiteral("#EB459E"), QStringLiteral("1024"), 20)));
    QTRY_VERIFY_WITH_TIMEOUT(!community.isEmpty() && !lastState().roles.isEmpty() &&
                                 lastState().roles.at(0).color == QStringLiteral("#EB459E"),
                             5000);
    state = lastState();
    QCOMPARE(state.roles.at(0).position, 20);

    gateway.send(fakegateway::dispatchMessage(
        5, QStringLiteral("member.remove"),
        QJsonObject{{QStringLiteral("user_id"), QStringLiteral("usr_other")}}));
    QTRY_VERIFY_WITH_TIMEOUT(!community.isEmpty() && lastState().members.isEmpty(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(gateway.lastAck >= 5, 5000);

    session.stop();
    huginn::store::Database database;
    QString error;
    QVERIFY2(database.open(dir.path() + QStringLiteral("/cache.sqlite"), &error),
             qPrintable(error));
    QVERIFY(database.members(discovery.nestId).isEmpty());
    QCOMPARE(database.roles(discovery.nestId).size(), 1);
}

void SessionTest::prunesStaleCachedCommunity() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    routeEmptyCommunity(http);

    const auto discovery = fakegateway::makeDiscovery(
        gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1")));
    QString error;
    huginn::store::Database database;
    QVERIFY2(database.open(dir.path() + QStringLiteral("/cache.sqlite"), &error),
             qPrintable(error));
    huginn::store::RoomRow room;
    room.nestId = discovery.nestId;
    room.roomId = QStringLiteral("rm_stale");
    room.name = QStringLiteral("Stale");
    QVERIFY2(database.saveRoom(room, &error), qPrintable(error));
    huginn::store::ChannelRow channel;
    channel.nestId = discovery.nestId;
    channel.channelId = QStringLiteral("chn_stale");
    channel.roomId = room.roomId;
    channel.type = QStringLiteral("text");
    channel.name = QStringLiteral("# stale");
    QVERIFY2(database.saveChannel(channel, &error), qPrintable(error));
    QVERIFY2(database.saveMember(discovery.nestId, QStringLiteral("usr_stale"),
                                 R"({"user":{"id":"usr_stale","display_name":"Stale"},)"
                                 R"("nickname":null,"roles":["role_stale"]})",
                                 &error),
             qPrintable(error));
    QVERIFY2(database.saveRole(discovery.nestId, QStringLiteral("role_stale"),
                               R"({"id":"role_stale","name":"Stale","permissions":"0",)"
                               R"("position":0})",
                               &error),
             qPrintable(error));
    database.close();

    huginn::session::SessionController session(dir.path());
    QSignalSpy community(&session, &huginn::session::SessionController::communityChanged);
    session.start(discovery, fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(community.size(), 3, 5000);
    session.stop();

    QVERIFY2(database.open(dir.path() + QStringLiteral("/cache.sqlite"), &error),
             qPrintable(error));
    QVERIFY(database.rooms(discovery.nestId).isEmpty());
    QVERIFY(database.channels(discovery.nestId).isEmpty());
    QVERIFY(database.members(discovery.nestId).isEmpty());
    QVERIFY(database.roles(discovery.nestId).isEmpty());
}

void SessionTest::refreshesTokensAndReidentifies() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    routeEmptyCommunity(http);
    int refreshCalls = 0;
    http.route("POST", "/api/v1/auth/refresh",
               [&refreshCalls](const FakeHttpServer::Request& request) {
                   ++refreshCalls;
                   Q_UNUSED(request);
                   FakeHttpServer::Response response;
                   response.body = tokenPair(QStringLiteral("refreshed-access-token-000002"),
                                             QStringLiteral("refreshed-refresh-token-000002"));
                   return response;
               });

    auto tokens = fakegateway::makeTokens();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    // Six seconds is short enough to refresh within the test window: tokens
    // under two minutes refresh at half their lifetime.
    tokens.accessExpiresAt = now.addSecs(6);
    tokens.refreshExpiresAt = now.addDays(30);

    huginn::session::SessionController session(dir.path());
    QSignalSpy refreshed(&session, &huginn::session::SessionController::tokensRefreshed);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  tokens);
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);

    QTRY_COMPARE_WITH_TIMEOUT(refreshed.size(), 1, 5000);
    const auto renewed = refreshed.at(0).at(0).value<huginn::api::AuthTokens>();
    QCOMPARE(renewed.accessToken, QStringLiteral("refreshed-access-token-000002"));
    QVERIFY(refreshCalls >= 1);

    gateway.close(4002, QStringLiteral("token_expired"));
    QTRY_VERIFY_WITH_TIMEOUT(gateway.connections >= 2, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(gateway.identifies.size() >= 2, 5000);
    QCOMPARE(gateway.identifies.last().value(QStringLiteral("token")).toString(),
             QStringLiteral("refreshed-access-token-000002"));
    session.stop();
}

void SessionTest::doesNotRefreshRevokedSessions() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());

    const QByteArray revoked =
        R"({"error":{"code":"token_revoked","message":"The session was revoked.",)"
        R"("details":null,"request_id":"test"}})";
    http.routeJson("GET", "/api/v1/nest/rooms", revoked, 401);
    int refreshCalls = 0;
    http.route("POST", "/api/v1/auth/refresh", [&refreshCalls](const FakeHttpServer::Request&) {
        ++refreshCalls;
        FakeHttpServer::Response response;
        response.body =
            tokenPair(QStringLiteral("unexpected-access"), QStringLiteral("unexpected-refresh"));
        return response;
    });

    huginn::session::SessionController session(dir.path());
    QSignalSpy errors(&session, &huginn::session::SessionController::errorOccurred);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty(), 5000);
    QTest::qWait(100);
    QCOMPARE(refreshCalls, 0);
    session.stop();
}

void SessionTest::managesCommunityWithPermissions() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    routeEmptyCommunity(http);

    QByteArray roomBody;
    QByteArray channelBody;
    QByteArray roleBody;
    http.route("POST", "/api/v1/nest/rooms", [&roomBody](const FakeHttpServer::Request& request) {
        roomBody = request.body;
        FakeHttpServer::Response response;
        response.status = 201;
        response.body = "{\"id\":\"rm_new\",\"name\":\"Ops\",\"position\":3}";
        return response;
    });
    http.route("POST", "/api/v1/nest/channels",
               [&channelBody](const FakeHttpServer::Request& request) {
                   channelBody = request.body;
                   FakeHttpServer::Response response;
                   response.status = 201;
                   response.body = "{\"id\":\"chn_new\",\"room_id\":\"rm_new\",\"type\":\"voice\","
                                   "\"name\":\"Lounge\",\"topic\":\"Topic\",\"position\":2,"
                                   "\"nsfw\":true,\"slowmode_seconds\":30}";
                   return response;
               });
    http.route("POST", "/api/v1/nest/roles", [&roleBody](const FakeHttpServer::Request& request) {
        roleBody = request.body;
        FakeHttpServer::Response response;
        response.status = 201;
        response.body = "{\"id\":\"role_new\",\"name\":\"Moderator\","
                        "\"color\":\"#3BA55D\",\"permissions\":\"1106\","
                        "\"position\":10,\"hoist\":true,\"mentionable\":true,"
                        "\"is_default\":false}";
        return response;
    });

    huginn::session::SessionController session(dir.path());
    QSignalSpy community(&session, &huginn::session::SessionController::communityChanged);
    QSignalSpy errors(&session, &huginn::session::SessionController::errorOccurred);
    QSignalSpy management(&session,
                          &huginn::session::SessionController::managementPermissionsChanged);
    const auto lastState = [&community]() {
        return community.last().at(0).value<huginn::model::CommunityState>();
    };
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(community.size(), 3, 5000);

    gateway.send(fakegateway::dispatchMessage(
        1, QStringLiteral("member.add"),
        memberEventData(QString::fromLatin1(fakegateway::kUserId), QStringLiteral("Ada"), true)));
    QTRY_VERIFY_WITH_TIMEOUT(!community.isEmpty() && lastState().members.size() == 1, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!management.isEmpty() && management.last().at(0).toBool(), 5000);
    QCOMPARE(management.last().at(1).toBool(), true);

    session.createRoom(QStringLiteral("Ops"), 3);
    QTRY_VERIFY_WITH_TIMEOUT(!roomBody.isEmpty(), 5000);
    auto body = QJsonDocument::fromJson(roomBody).object();
    QCOMPARE(body.value(QStringLiteral("name")).toString(), QStringLiteral("Ops"));
    QCOMPARE(body.value(QStringLiteral("position")).toInt(), 3);

    session.createChannel(QStringLiteral("rm_new"), QStringLiteral("voice"),
                          QStringLiteral("Lounge"), QStringLiteral("Topic"), 2, true, 30);
    QTRY_VERIFY_WITH_TIMEOUT(!channelBody.isEmpty(), 5000);
    body = QJsonDocument::fromJson(channelBody).object();
    QCOMPARE(body.value(QStringLiteral("room_id")).toString(), QStringLiteral("rm_new"));
    QCOMPARE(body.value(QStringLiteral("type")).toString(), QStringLiteral("voice"));
    QCOMPARE(body.value(QStringLiteral("nsfw")).toBool(), true);
    QCOMPARE(body.value(QStringLiteral("slowmode_seconds")).toInt(), 30);

    session.createRole(QStringLiteral("Moderator"), QStringLiteral("#3BA55D"), 1106, 10, true,
                       true);
    QTRY_VERIFY_WITH_TIMEOUT(!roleBody.isEmpty(), 5000);
    body = QJsonDocument::fromJson(roleBody).object();
    QCOMPARE(body.value(QStringLiteral("name")).toString(), QStringLiteral("Moderator"));
    QCOMPARE(body.value(QStringLiteral("permissions")).toString(), QStringLiteral("1106"));
    QCOMPARE(body.value(QStringLiteral("hoist")).toBool(), true);

    QTRY_VERIFY_WITH_TIMEOUT(!community.isEmpty() && lastState().rooms.size() == 1 &&
                                 lastState().channels.size() == 1 && lastState().roles.size() == 1,
                             5000);
    const auto state = lastState();
    QCOMPARE(state.rooms.last().name, QStringLiteral("Ops"));
    QCOMPARE(state.channels.at(0).slowmodeSeconds, 30);
    QCOMPARE(state.roles.size(), 1);

    gateway.send(fakegateway::dispatchMessage(
        2, QStringLiteral("member.update"),
        memberEventData(QString::fromLatin1(fakegateway::kUserId), QStringLiteral("Ada"), false)));
    QTRY_VERIFY_WITH_TIMEOUT(!management.isEmpty() && !management.last().at(0).toBool(), 5000);

    const int errorsBefore = errors.size();
    const QByteArray roomsBefore = roomBody;
    session.createRoom(QStringLiteral("Denied"), 0);
    QTRY_VERIFY_WITH_TIMEOUT(errors.size() > errorsBefore, 5000);
    QCOMPARE(roomBody, roomsBefore);
    session.stop();
}

void SessionTest::clearsManagementPermissionsOnStop() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    fakegateway::FakeGateway gateway;
    QVERIFY(gateway.ready());
    FakeHttpServer http;
    QVERIFY(http.ready());
    routeEmptyCommunity(http);
    bool roomRequested = false;
    http.route("POST", "/api/v1/nest/rooms", [&roomRequested](const FakeHttpServer::Request&) {
        roomRequested = true;
        FakeHttpServer::Response response;
        response.status = 201;
        response.body = "{\"id\":\"rm_new\",\"name\":\"Stopped\",\"position\":0}";
        return response;
    });

    huginn::session::SessionController session(dir.path());
    QSignalSpy community(&session, &huginn::session::SessionController::communityChanged);
    QSignalSpy errors(&session, &huginn::session::SessionController::errorOccurred);
    QSignalSpy management(&session,
                          &huginn::session::SessionController::managementPermissionsChanged);
    session.start(fakegateway::makeDiscovery(
                      gateway.url(), QUrl(http.url().toString() + QStringLiteral("/api/v1"))),
                  fakegateway::makeTokens());
    QTRY_COMPARE_WITH_TIMEOUT(session.state(), huginn::model::ConnectionState::Online, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(community.size(), 3, 5000);

    gateway.send(fakegateway::dispatchMessage(
        1, QStringLiteral("member.add"),
        memberEventData(QString::fromLatin1(fakegateway::kUserId), QStringLiteral("Ada"), true)));
    QTRY_VERIFY_WITH_TIMEOUT(!management.isEmpty() && management.last().at(0).toBool(), 5000);

    session.stop();
    QTRY_VERIFY_WITH_TIMEOUT(!management.isEmpty() && !management.last().at(0).toBool() &&
                                 !management.last().at(1).toBool(),
                             5000);

    const int errorsBefore = errors.size();
    session.createRoom(QStringLiteral("Stopped"), 0);
    QTRY_VERIFY_WITH_TIMEOUT(errors.size() > errorsBefore, 5000);
    QVERIFY(!roomRequested);
}

QTEST_GUILESS_MAIN(SessionTest)

#include "test_session.moc"
