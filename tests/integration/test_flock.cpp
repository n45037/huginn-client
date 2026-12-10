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

#include "core/api/flock.h"
#include "core/api/http_client.h"

#include "fake_http_server.h"

#include <QTest>

namespace {

constexpr const char* kNestA = "nst_01ARZ3NDEKTSV4RRFFQ69G5FAV";
constexpr const char* kNestB = "nst_01ARZ3NDEKTSV4RRFFQ69G5FBW";
constexpr const char* kNestC = "nst_01ARZ3NDEKTSV4RRFFQ69G5FCX";

QByteArray flockWellKnown(const QUrl& origin, const QString& apiBaseUrl) {
    return QStringLiteral(R"({
  "spec_version": "1.0.0-rc.2",
  "flock": {"name": "Test Flock", "description": "Test only.", "public_url": "%1"},
  "api": {"versions": ["v1"], "base_url": "%2"},
  "features": {"registration": true}
})")
        .arg(origin.toString(), apiBaseUrl)
        .toUtf8();
}

QByteArray listings() {
    return QStringLiteral(R"({
  "items": [
    {"nest_id": "%1", "url": "%4nest-a.example", "name": "Nest A",
     "description": "First nest", "tags": ["gaming", "chat"], "status": "listed"},
    {"nest_id": "%2", "url": "%4nest-b.example", "name": "Nest B",
     "description": null, "tags": [], "status": "unreachable"},
    {"nest_id": "%3", "url": "%4nest-c.example", "name": "Nest C",
     "description": null, "tags": [], "status": "delisted"}
  ],
  "page": {"next": null, "prev": null, "has_more": false}
})")
        .arg(QString::fromLatin1(kNestA), QString::fromLatin1(kNestB), QString::fromLatin1(kNestC),
             QStringLiteral("https://"))
        .toUtf8();
}

} // namespace

class FlockTest final : public QObject {
    Q_OBJECT

private slots:
    void searchesListedNests();
    void rejectsAnotherOrigin();
    void reportsUnreachableFlock();
};

void FlockTest::searchesListedNests() {
    FakeHttpServer server;
    QVERIFY(server.ready());
    const QUrl origin = server.url();
    server.routeJson("GET", "/.well-known/huginn-flock.json",
                     flockWellKnown(origin, origin.toString() + "/api/v1"));
    server.routeJson("GET", "/api/v1/nests", listings());

    huginn::api::HttpClient client;
    huginn::api::FlockSearchResult result;
    bool done = false;
    huginn::api::searchFlock(client, origin, QStringLiteral("  nest  "), [&](auto value) {
        result = std::move(value);
        done = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
    QVERIFY2(!result.error.isError(),
             qPrintable(result.error.code + QStringLiteral(": ") + result.error.message));
    QCOMPARE(result.items.size(), 2);
    QCOMPARE(result.items.at(0).nestId, QString::fromLatin1(kNestA));
    QCOMPARE(result.items.at(0).name, QStringLiteral("Nest A"));
    QCOMPARE(result.items.at(0).tags,
             QStringList({QStringLiteral("gaming"), QStringLiteral("chat")}));
    QCOMPARE(result.items.at(1).status, QStringLiteral("unreachable"));
}

void FlockTest::rejectsAnotherOrigin() {
    FakeHttpServer server;
    QVERIFY(server.ready());
    server.routeJson("GET", "/.well-known/huginn-flock.json",
                     flockWellKnown(server.url(), QStringLiteral("https://other.example/api/v1")));

    huginn::api::HttpClient client;
    huginn::api::FlockSearchResult result;
    bool done = false;
    huginn::api::searchFlock(client, server.url(), {}, [&](auto value) {
        result = std::move(value);
        done = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
    QVERIFY(result.error.isError());
    QCOMPARE(result.error.code, QStringLiteral("invalid_flock"));
}

void FlockTest::reportsUnreachableFlock() {
    huginn::api::HttpClient client;
    huginn::api::FlockSearchResult result;
    bool done = false;
    // Nothing listens on this loopback port.
    huginn::api::searchFlock(client, QUrl(QStringLiteral("http://127.0.0.1:1")), {},
                             [&](auto value) {
                                 result = std::move(value);
                                 done = true;
                             });
    QTRY_VERIFY_WITH_TIMEOUT(done, 20000);
    QVERIFY(result.error.isError());
    QCOMPARE(result.error.code, QStringLiteral("network_error"));
}

QTEST_GUILESS_MAIN(FlockTest)

#include "test_flock.moc"
