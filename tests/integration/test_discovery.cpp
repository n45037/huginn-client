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

#include "core/api/discovery.h"
#include "core/api/http_client.h"

#include "fake_http_server.h"

#include <QTest>

namespace {

constexpr const char* kNestId = "nst_01ARZ3NDEKTSV4RRFFQ69G5FAV";

QByteArray wellKnown(const QUrl& origin, const QString& apiBaseUrl, const QString& apiVersions,
                     const QString& gatewayUrl) {
    return QStringLiteral(R"({
  "spec_version": "1.0.0-rc.2",
  "nest": {
    "id": "%1",
    "name": "Test Nest",
    "description": "A disposable test nest.",
    "icon_url": null,
    "public_url": "%2"
  },
  "software": {"name": "huginn-nest", "version": "0.1.0"},
  "api": {"versions": %3, "base_url": "%4"},
  "gateway": {"versions": ["1"], "url": "%5"},
  "features": {"media": true, "voice": true, "flock_registration": true},
  "limits": {"message_length": 2000, "attachment_mb": 25}
})")
        .arg(QString::fromLatin1(kNestId), origin.toString(), apiVersions, apiBaseUrl, gatewayUrl)
        .toUtf8();
}

} // namespace

class DiscoveryTest final : public QObject {
    Q_OBJECT

private slots:
    void allowedUrlPolicy();
    void validDocument();
    void mediaFlagsAreAdditive();
    void rejectsAnotherOrigin();
    void rejectsUnsupportedVersion();
    void rejectsMalformedDocument();
};

void DiscoveryTest::allowedUrlPolicy() {
    QVERIFY(huginn::api::HttpClient::allowedUrl(QUrl(QStringLiteral("https://nest.example"))));
    QVERIFY(huginn::api::HttpClient::allowedUrl(QUrl(QStringLiteral("http://localhost:8080"))));
    QVERIFY(huginn::api::HttpClient::allowedUrl(QUrl(QStringLiteral("http://127.0.0.1:9000"))));
    QVERIFY(!huginn::api::HttpClient::allowedUrl(QUrl(QStringLiteral("http://nest.example"))));
    QVERIFY(!huginn::api::HttpClient::allowedUrl(
        QUrl(QStringLiteral("https://user:pass@nest.example"))));
    QVERIFY(!huginn::api::HttpClient::allowedUrl(QUrl(QStringLiteral("https://nest.example/#x"))));
}

void DiscoveryTest::validDocument() {
    FakeHttpServer server;
    QVERIFY(server.ready());
    const QUrl origin = server.url();
    QUrl gateway = origin;
    gateway.setScheme(QStringLiteral("ws"));
    const QByteArray document =
        wellKnown(origin, origin.toString() + "/api/v1", R"(["v1"])", gateway.toString());
    int calls = 0;
    server.route("GET", "/.well-known/huginn", [&calls, document](const FakeHttpServer::Request&) {
        ++calls;
        FakeHttpServer::Response response;
        response.body = document;
        return response;
    });

    huginn::api::HttpClient client;
    huginn::api::DiscoveryResult result;
    bool done = false;
    huginn::api::fetchDiscovery(client, origin, [&](huginn::api::DiscoveryResult value) {
        result = std::move(value);
        done = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
    QVERIFY2(result.discovery.has_value(), qPrintable(result.error.message));
    QCOMPARE(result.discovery->nestId, QString::fromLatin1(kNestId));
    QCOMPARE(result.discovery->nestName, QStringLiteral("Test Nest"));
    QCOMPARE(result.discovery->apiMajor, 1);
    QCOMPARE(result.discovery->gatewayVersion, 1);
    QCOMPARE(result.discovery->messageLength, 2000);
    QCOMPARE(result.discovery->attachmentMb, 25);
    QVERIFY(result.discovery->feature(QStringLiteral("media")));
    QVERIFY(!result.discovery->feature(QStringLiteral("unknown")));
}

void DiscoveryTest::mediaFlagsAreAdditive() {
    huginn::api::NestDiscovery discovery;
    discovery.features.insert(QStringLiteral("media"), true);
    QVERIFY(discovery.feature(QStringLiteral("media")));
    QVERIFY(discovery.feature(QStringLiteral("voice")));
    QVERIFY(discovery.feature(QStringLiteral("video")));
    QVERIFY(!discovery.feature(QStringLiteral("unknown")));

    discovery.features.insert(QStringLiteral("voice"), false);
    QVERIFY(!discovery.feature(QStringLiteral("voice")));
    QVERIFY(discovery.feature(QStringLiteral("video")));

    discovery.features.insert(QStringLiteral("media"), false);
    QVERIFY(!discovery.feature(QStringLiteral("voice")));
    QVERIFY(!discovery.feature(QStringLiteral("video")));
}

void DiscoveryTest::rejectsAnotherOrigin() {
    FakeHttpServer server;
    QVERIFY(server.ready());
    const QUrl origin = server.url();
    server.routeJson("GET", "/.well-known/huginn",
                     wellKnown(origin, QStringLiteral("https://other.example/api/v1"), R"(["v1"])",
                               QStringLiteral("wss://other.example/gateway")));

    huginn::api::HttpClient client;
    huginn::api::DiscoveryResult result;
    bool done = false;
    huginn::api::fetchDiscovery(client, origin, [&](huginn::api::DiscoveryResult value) {
        result = std::move(value);
        done = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
    QVERIFY(!result.discovery.has_value());
    QCOMPARE(result.error.code, QStringLiteral("invalid_discovery"));
}

void DiscoveryTest::rejectsUnsupportedVersion() {
    FakeHttpServer server;
    QVERIFY(server.ready());
    const QUrl origin = server.url();
    QUrl gateway = origin;
    gateway.setScheme(QStringLiteral("ws"));
    server.routeJson(
        "GET", "/.well-known/huginn",
        wellKnown(origin, origin.toString() + "/api/v2", R"(["v2"])", gateway.toString()));

    huginn::api::HttpClient client;
    huginn::api::DiscoveryResult result;
    bool done = false;
    huginn::api::fetchDiscovery(client, origin, [&](huginn::api::DiscoveryResult value) {
        result = std::move(value);
        done = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
    QVERIFY(!result.discovery.has_value());
    QCOMPARE(result.error.code, QStringLiteral("incompatible"));
}

void DiscoveryTest::rejectsMalformedDocument() {
    FakeHttpServer server;
    QVERIFY(server.ready());
    server.routeJson("GET", "/.well-known/huginn", R"({"spec_version":"x"})");

    huginn::api::HttpClient client;
    huginn::api::DiscoveryResult result;
    bool done = false;
    huginn::api::fetchDiscovery(client, server.url(), [&](huginn::api::DiscoveryResult value) {
        result = std::move(value);
        done = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
    QVERIFY(!result.discovery.has_value());
    QCOMPARE(result.error.code, QStringLiteral("invalid_discovery"));
}

QTEST_GUILESS_MAIN(DiscoveryTest)

#include "test_discovery.moc"
