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

#include "core/api/http_client.h"
#include "core/api/nest_api.h"

#include "fake_http_server.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

namespace {

QByteArray page(const QByteArray& items, const QByteArray& next) {
    return "{\"items\":" + items + ",\"page\":{\"next\":" + next +
           ",\"prev\":null,\"has_more\":false}}";
}

} // namespace

class NestApiTest final : public QObject {
    Q_OBJECT

private slots:
    void fetchesAndPagesTheCommunity();
    void fetchesMessages();
    void joinsAndLeavesVoice();
    void updatesVoiceState();
    void reportsAnError();
};

void NestApiTest::fetchesAndPagesTheCommunity() {
    FakeHttpServer server;
    QVERIFY(server.ready());

    int roomCalls = 0;
    server.route("GET", "/api/v1/nest/rooms", [&roomCalls](const FakeHttpServer::Request&) {
        ++roomCalls;
        FakeHttpServer::Response response;
        if (roomCalls == 1) {
            response.body = page(R"([{"id":"rm_a","name":"First","position":0}])", R"("next")");
        } else {
            response.body = page(R"([{"id":"rm_b","name":"Second","position":1}])", "null");
        }
        return response;
    });
    server.routeJson("GET", "/api/v1/nest/channels",
                     page(R"([{"id":"chn_a","room_id":"rm_a","type":"text","name":"# general",)"
                          R"("topic":"Topic","position":0,"nsfw":false,"slowmode_seconds":5}])",
                          "null"));
    server.routeJson("GET", "/api/v1/nest/members",
                     page(R"([{"user":{"id":"usr_a","display_name":"Ada","avatar_url":null,)"
                          R"("created_at":"2026-12-10T12:00:00.000Z"},"nickname":null,)"
                          R"("joined_at":"2026-12-10T12:00:00.000Z","roles":["role_a"],)"
                          R"("timeout_until":null,"is_owner":true}])",
                          "null"));
    server.routeJson("GET", "/api/v1/nest/roles",
                     page(R"([{"id":"role_a","name":"Member","color":"#336699",)"
                          R"("permissions":"1","position":0,"hoist":true,)"
                          R"("mentionable":true,"is_default":true,)"
                          R"("created_at":"2026-12-10T12:00:00.000Z"}])",
                          "null"));

    huginn::api::HttpClient client;
    huginn::api::NestApi api(client);
    huginn::api::ApiCommunity community;
    huginn::api::ApiError error;
    bool done = false;
    api.fetchCommunity(QUrl(server.url().toString() + QStringLiteral("/api/v1")),
                       QStringLiteral("access-token-0123456789"),
                       [&](huginn::api::ApiCommunity value, huginn::api::ApiError failure) {
                           community = std::move(value);
                           error = failure;
                           done = true;
                       });
    QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
    QVERIFY2(!error.isError(), qPrintable(error.message));
    QCOMPARE(roomCalls, 2);
    QCOMPARE(community.rooms.size(), 2);
    QCOMPARE(community.rooms.at(1).name, QStringLiteral("Second"));
    QCOMPARE(community.channels.size(), 1);
    QCOMPARE(community.channels.at(0).slowmodeSeconds, 5);
    QCOMPARE(community.members.size(), 1);
    QVERIFY(community.members.at(0).owner);
    QCOMPARE(community.roles.size(), 1);
    QCOMPARE(community.roles.at(0).permissions, 1U);
}

void NestApiTest::fetchesMessages() {
    FakeHttpServer server;
    QVERIFY(server.ready());
    server.routeJson("GET", "/api/v1/channels/chn_a/messages",
                     page(R"([{"id":"msg_a","channel_id":"chn_a",)"
                          R"("author":{"id":"usr_a","display_name":"Ada","avatar_url":null,)"
                          R"("created_at":"2026-12-10T12:00:00.000Z"},"content":"Hello",)"
                          R"("created_at":"2026-12-10T12:00:00.000Z","edited_at":null}])",
                          "null"));

    huginn::api::HttpClient client;
    huginn::api::NestApi api(client);
    QVector<huginn::api::ApiMessage> messages;
    huginn::api::ApiError error;
    bool done = false;
    api.fetchMessages(QUrl(server.url().toString() + QStringLiteral("/api/v1")),
                      QStringLiteral("access-token-0123456789"), QStringLiteral("chn_a"), 50,
                      [&](QVector<huginn::api::ApiMessage> value, huginn::api::ApiError failure) {
                          messages = std::move(value);
                          error = failure;
                          done = true;
                      });
    QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
    QVERIFY2(!error.isError(), qPrintable(error.message));
    QCOMPARE(messages.size(), 1);
    QCOMPARE(messages.at(0).authorName, QStringLiteral("Ada"));
    QCOMPARE(messages.at(0).content, QStringLiteral("Hello"));
}

void NestApiTest::joinsAndLeavesVoice() {
    FakeHttpServer server;
    QVERIFY(server.ready());
    server.routeJson("POST", "/api/v1/channels/chn_a/voice",
                     R"({"voice_session_id":"voice-session-0001","channel_id":"chn_a",)"
                     R"("user_id":"usr_a","self_mute":false,"self_deaf":false,)"
                     R"("self_video":false,"self_stream":false,"server_mute":false,)"
                     R"("server_deaf":false,"polite":true,)"
                     R"("ice_servers":[{"urls":["stun:stun.example.test:3478"]}],)"
                     R"("media":{"audio_codecs":["opus"],"video_codecs":[],)"
                     R"("opus":{"sample_rate_hz":48000,"channels":2,"frame_duration_ms":20,)"
                     R"("max_bitrate_bps":64000,"dtx":true,"fec":true},"max_participants":10},)"
                     R"("participants":[]})");
    server.routeJson("DELETE", "/api/v1/channels/chn_a/voice", "{}");

    huginn::api::HttpClient client;
    huginn::api::NestApi api(client);
    huginn::api::ApiVoiceSession session;
    huginn::api::ApiError error;
    bool joined = false;
    api.joinVoice(QUrl(server.url().toString() + QStringLiteral("/api/v1")),
                  QStringLiteral("access-token-0123456789"), QStringLiteral("chn_a"), true, false,
                  [&](huginn::api::ApiVoiceSession value, huginn::api::ApiError failure) {
                      session = std::move(value);
                      error = failure;
                      joined = true;
                  });
    QTRY_VERIFY_WITH_TIMEOUT(joined, 5000);
    QVERIFY2(!error.isError(), qPrintable(error.message));
    QCOMPARE(session.sessionId, QStringLiteral("voice-session-0001"));
    QVERIFY(session.polite);
    QCOMPARE(session.iceServers.size(), 1);
    QCOMPARE(session.iceServers.at(0).urls.at(0), QStringLiteral("stun:stun.example.test:3478"));
    QCOMPARE(session.media.audioCodecs, QStringList{QStringLiteral("opus")});
    QCOMPARE(session.media.sampleRateHz, 48000);
    QCOMPARE(session.media.channels, 2);
    QCOMPARE(session.media.frameDurationMs, 20);
    QCOMPARE(session.media.maxBitrateBps, 64000);
    QVERIFY(session.media.dtx);
    QVERIFY(session.media.fec);
    QCOMPARE(session.media.maxParticipants, 10);
    QVERIFY(session.participants.isEmpty());

    bool left = false;
    api.leaveVoice(QUrl(server.url().toString() + QStringLiteral("/api/v1")),
                   QStringLiteral("access-token-0123456789"), QStringLiteral("chn_a"),
                   [&](huginn::api::ApiError failure) {
                       error = failure;
                       left = true;
                   });
    QTRY_VERIFY_WITH_TIMEOUT(left, 5000);
    QVERIFY2(!error.isError(), qPrintable(error.message));
}

void NestApiTest::updatesVoiceState() {
    FakeHttpServer server;
    QVERIFY(server.ready());
    QByteArray patchedBody;
    server.route("PATCH", "/api/v1/channels/chn_a/voice",
                 [&patchedBody](const FakeHttpServer::Request& request) {
                     patchedBody = request.body;
                     FakeHttpServer::Response response;
                     response.body =
                         R"({"voice_session_id":"voice-session-0001","channel_id":"chn_a",)"
                         R"("user_id":"usr_a","self_mute":false,"self_deaf":true,)"
                         R"("self_video":false,"self_stream":false,"server_mute":false,)"
                         R"("server_deaf":false,"polite":true,"ice_servers":[],)"
                         R"("media":{"audio_codecs":["opus"],"video_codecs":[],)"
                         R"("opus":{"sample_rate_hz":48000,"channels":1,)"
                         R"("frame_duration_ms":20,"max_bitrate_bps":64000,)"
                         R"("dtx":true,"fec":true},"max_participants":10},"participants":[]})";
                     return response;
                 });

    huginn::api::HttpClient client;
    huginn::api::NestApi api(client);
    huginn::api::ApiVoiceSession session;
    huginn::api::ApiError error;
    bool done = false;
    api.updateVoice(QUrl(server.url().toString() + QStringLiteral("/api/v1")),
                    QStringLiteral("access-token-0123456789"), QStringLiteral("chn_a"), false, true,
                    [&](huginn::api::ApiVoiceSession value, huginn::api::ApiError failure) {
                        session = std::move(value);
                        error = failure;
                        done = true;
                    });
    QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
    QVERIFY2(!error.isError(), qPrintable(error.message));
    const auto request = QJsonDocument::fromJson(patchedBody).object();
    QCOMPARE(request.value(QStringLiteral("self_mute")).toBool(), false);
    QCOMPARE(request.value(QStringLiteral("self_deaf")).toBool(), true);
    QVERIFY(session.selfDeaf);
    QVERIFY(!session.selfMute);
}

void NestApiTest::reportsAnError() {
    FakeHttpServer server;
    QVERIFY(server.ready());
    server.routeJson(
        "GET", "/api/v1/nest/rooms",
        R"({"error":{"code":"forbidden","message":"no","details":null,"request_id":"t"}})", 403);
    huginn::api::HttpClient client;
    huginn::api::NestApi api(client);
    huginn::api::ApiError error;
    bool done = false;
    api.fetchCommunity(QUrl(server.url().toString() + QStringLiteral("/api/v1")),
                       QStringLiteral("access-token-0123456789"),
                       [&](huginn::api::ApiCommunity, huginn::api::ApiError failure) {
                           error = failure;
                           done = true;
                       });
    QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
    QCOMPARE(error.code, QStringLiteral("forbidden"));
}

QTEST_GUILESS_MAIN(NestApiTest)

#include "test_nest_api.moc"
