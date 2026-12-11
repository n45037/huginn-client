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

#include "core/api/auth.h"
#include "core/api/connect_service.h"
#include "core/api/discovery.h"
#include "core/api/http_client.h"
#include "core/identity/identity.h"
#include "core/identity/secure_store.h"
#include "model/connection_service.h"

#include "fake_http_server.h"

#include <nlohmann/json.hpp>
#include <sodium.h>

#include <QSignalSpy>
#include <QTest>

#include <atomic>

namespace {

constexpr const char* kNestId = "nst_01ARZ3NDEKTSV4RRFFQ69G5FAV";
constexpr const char* kUserId = "usr_01ARZ3NDEKTSV4RRFFQ69G5FAV";
constexpr const char* kChallenge = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";
constexpr const char* kTimestamp = "2026-12-10T12:00:00.000Z";
constexpr const char* kExpiry = "2026-12-10T12:15:00.000Z";

QByteArray wellKnown(const QUrl& origin) {
    QUrl gateway = origin;
    gateway.setScheme(QStringLiteral("ws"));
    return QStringLiteral(R"({
  "spec_version": "1.0.0-rc.2",
  "nest": {"id": "%1", "name": "Test Nest", "description": null, "icon_url": null,
           "public_url": "%2"},
  "api": {"versions": ["v1"], "base_url": "%2/api/v1"},
  "gateway": {"versions": ["1"], "url": "%3"},
  "features": {"media": true},
  "limits": {"message_length": 2000, "attachment_mb": 25}
})")
        .arg(QString::fromLatin1(kNestId), origin.toString(), gateway.toString())
        .toUtf8();
}

QByteArray tokenPair() {
    return QStringLiteral(R"({
  "token_type": "Bearer",
  "access_token": "access-token-0123456789",
  "access_expires_at": "%1",
  "refresh_token": "refresh-token-0123456789",
  "refresh_expires_at": "2027-01-09T12:00:00.000Z",
  "user": {"id": "%2", "display_name": "Ada", "avatar_url": null, "created_at": "%3"}
})")
        .arg(QString::fromLatin1(kExpiry), QString::fromLatin1(kUserId),
             QString::fromLatin1(kTimestamp))
        .toUtf8();
}

QByteArray envelope(const QString& code) {
    return QStringLiteral(
               R"({"error":{"code":"%1","message":"test","details":null,"request_id":"test-id"}})")
        .arg(code)
        .toUtf8();
}

class MemoryStore final : public huginn::identity::SecureStore {
public:
    [[nodiscard]] bool save(const QString& name, const QByteArray& secret,
                            QString* error) override {
        Q_UNUSED(error);
        secrets_.insert(name, secret);
        return true;
    }
    [[nodiscard]] std::optional<QByteArray> load(const QString& name, QString* error) override {
        Q_UNUSED(error);
        const auto found = secrets_.constFind(name);
        return found == secrets_.cend() ? std::nullopt : std::optional<QByteArray>(found.value());
    }
    [[nodiscard]] bool remove(const QString& name, QString* error) override {
        Q_UNUSED(error);
        secrets_.remove(name);
        return true;
    }
    [[nodiscard]] QString backendName() const override { return QStringLiteral("memory"); }
    [[nodiscard]] bool contains(const QString& name) const { return secrets_.contains(name); }

private:
    QHash<QString, QByteArray> secrets_;
};

struct FakeNest {
    std::atomic_bool registered = false;
    std::atomic_int challenges = 0;
    bool registrationClosed = false;
    QByteArray publicKey;

    void install(FakeHttpServer& server, const QUrl& origin) {
        server.routeJson("GET", "/.well-known/huginn", wellKnown(origin));
        server.route("POST", "/api/v1/auth/challenge", [this](const FakeHttpServer::Request&) {
            ++challenges;
            FakeHttpServer::Response response;
            response.body = QStringLiteral(R"({"nest_id":"%1","challenge":"%2","expires_at":"%3"})")
                                .arg(QString::fromLatin1(kNestId), QString::fromLatin1(kChallenge),
                                     QString::fromLatin1(kTimestamp))
                                .toUtf8();
            return response;
        });
        server.route("POST", "/api/v1/auth/verify", [this](const FakeHttpServer::Request& request) {
            FakeHttpServer::Response response;
            const auto document = nlohmann::json::parse(request.body.constData());
            const QString challenge =
                QString::fromStdString(document.at("challenge").get<std::string>());
            const QByteArray signature = QByteArray::fromBase64(
                QByteArray::fromStdString(document.at("signature").get<std::string>()),
                QByteArray::Base64UrlEncoding);
            const QByteArray bytes =
                huginn::api::canonicalAuthBytes(QString::fromLatin1(kNestId), challenge);
            if (sodium_init() < 0 ||
                crypto_sign_verify_detached(
                    reinterpret_cast<const unsigned char*>(signature.constData()),
                    reinterpret_cast<const unsigned char*>(bytes.constData()),
                    static_cast<unsigned long long>(bytes.size()),
                    reinterpret_cast<const unsigned char*>(publicKey.constData())) != 0) {
                response.status = 401;
                response.body = envelope(QStringLiteral("invalid_signature"));
                return response;
            }
            if (!registered.load()) {
                response.status = 404;
                response.body = envelope(QStringLiteral("not_registered"));
                return response;
            }
            response.body = tokenPair();
            return response;
        });
        server.route("POST", "/api/v1/auth/refresh", [](const FakeHttpServer::Request&) {
            FakeHttpServer::Response response;
            response.body = tokenPair();
            return response;
        });
        server.route("POST", "/api/v1/auth/logout", [](const FakeHttpServer::Request&) {
            FakeHttpServer::Response response;
            response.body = "{}";
            return response;
        });
        server.route("POST", "/api/v1/auth/register",
                     [this](const FakeHttpServer::Request& request) {
                         FakeHttpServer::Response response;
                         const auto document = nlohmann::json::parse(request.body.constData());
                         if (registrationClosed) {
                             response.status = 403;
                             response.body = envelope(QStringLiteral("registration_closed"));
                             return response;
                         }
                         if (!document.contains("username")) {
                             response.status = 400;
                             response.body = envelope(QStringLiteral("invalid_request"));
                             return response;
                         }
                         registered = true;
                         response.status = 201;
                         response.body = tokenPair();
                         return response;
                     });
    }
};

} // namespace

class AuthTest final : public QObject {
    Q_OBJECT

private slots:
    void canonicalBytes();
    void tokenPairJsonRoundTrip();
    void registersUnknownIdentity();
    void verifiesExistingIdentity();
    void reportsRegistrationClosed();
    void connectServiceFlow();
    void refreshesAndClearsTokens();
};

void AuthTest::canonicalBytes() {
    QCOMPARE(huginn::api::canonicalAuthBytes(QStringLiteral("nst_x"), QStringLiteral("abc")),
             QByteArray("HUGINN-AUTH-V1\nnst_x\nabc"));
}

void AuthTest::tokenPairJsonRoundTrip() {
    const QUrl origin(QStringLiteral("https://nest.example.test"));
    huginn::api::AuthTokens tokens;
    tokens.origin = origin;
    tokens.accessToken = QStringLiteral("access-token-0123456789");
    tokens.refreshToken = QStringLiteral("refresh-token-0123456789");
    tokens.userId = QString::fromLatin1(kUserId);
    tokens.displayName = QStringLiteral("Ada");
    tokens.publicKey = QStringLiteral("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
    tokens.accessExpiresAt = QDateTime::fromString(QString::fromLatin1(kExpiry), Qt::ISODateWithMs);
    tokens.refreshExpiresAt =
        QDateTime::fromString(QStringLiteral("2027-01-09T12:00:00.000Z"), Qt::ISODateWithMs);

    const QByteArray secret = huginn::api::serializeTokenPairJson(tokens);
    huginn::api::ApiError error;
    const auto parsed = huginn::api::parseTokenPairJson(secret, origin, &error);
    QVERIFY2(parsed.has_value(), qPrintable(error.message));
    QCOMPARE(parsed->origin, origin);
    QCOMPARE(parsed->accessToken, tokens.accessToken);
    QCOMPARE(parsed->refreshToken, tokens.refreshToken);
    QCOMPARE(parsed->userId, tokens.userId);
    QCOMPARE(parsed->displayName, tokens.displayName);
    QCOMPARE(parsed->publicKey, tokens.publicKey);
    QCOMPARE(parsed->accessExpiresAt, tokens.accessExpiresAt);
    QCOMPARE(parsed->refreshExpiresAt, tokens.refreshExpiresAt);

    const QByteArray wrongType = R"({"token_type":"MAC","access_token":"a","refresh_token":"b",)"
                                 R"("access_expires_at":"2026-12-10T12:15:00.000Z",)"
                                 R"("refresh_expires_at":"2027-01-09T12:00:00.000Z",)"
                                 R"("user":{"id":"usr_x","display_name":"X"}})";
    error = {};
    QVERIFY(!huginn::api::parseTokenPairJson(wrongType, origin, &error).has_value());
    QCOMPARE(error.code, QStringLiteral("invalid_response"));
}

void AuthTest::registersUnknownIdentity() {
    QString error;
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY2(identity.has_value(), qPrintable(error));
    FakeHttpServer server;
    QVERIFY(server.ready());
    FakeNest nest;
    nest.publicKey = identity->publicKey();
    nest.install(server, server.url());

    huginn::api::HttpClient client;
    huginn::api::DiscoveryResult discovery;
    bool discoveryDone = false;
    huginn::api::fetchDiscovery(client, server.url(), [&](huginn::api::DiscoveryResult value) {
        discovery = std::move(value);
        discoveryDone = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(discoveryDone, 5000);
    QVERIFY2(discovery.discovery.has_value(), qPrintable(discovery.error.message));

    MemoryStore store;
    huginn::api::NestAuth auth(client, *identity, store);
    huginn::api::AuthResult result;
    bool authDone = false;
    auth.authenticate(*discovery.discovery, QStringLiteral("ada"), {}, {}, [&](auto value) {
        result = std::move(value);
        authDone = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(authDone, 5000);
    QVERIFY2(result.tokens.has_value(), qPrintable(result.error.message));
    QCOMPARE(result.tokens->userId, QString::fromLatin1(kUserId));
    QCOMPARE(result.tokens->displayName, QStringLiteral("Ada"));
    QVERIFY(store.contains(huginn::api::NestAuth::secretNameFor(server.url())));

    auto loaded = auth.load(server.url(), &error);
    QVERIFY2(loaded.has_value(), qPrintable(error));
    QCOMPARE(loaded->accessToken, result.tokens->accessToken);
    QCOMPARE(nest.challenges.load(), 2);
}

void AuthTest::verifiesExistingIdentity() {
    QString error;
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    FakeHttpServer server;
    QVERIFY(server.ready());
    FakeNest nest;
    nest.publicKey = identity->publicKey();
    nest.registered = true;
    nest.install(server, server.url());

    huginn::api::HttpClient client;
    huginn::api::DiscoveryResult discovery;
    bool discoveryDone = false;
    huginn::api::fetchDiscovery(client, server.url(), [&](huginn::api::DiscoveryResult value) {
        discovery = std::move(value);
        discoveryDone = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(discoveryDone, 5000);
    QVERIFY(discovery.discovery.has_value());

    MemoryStore store;
    huginn::api::NestAuth auth(client, *identity, store);
    huginn::api::AuthResult result;
    bool authDone = false;
    auth.authenticate(*discovery.discovery, {}, {}, {}, [&](auto value) {
        result = std::move(value);
        authDone = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(authDone, 5000);
    QVERIFY2(result.tokens.has_value(), qPrintable(result.error.message));
    QCOMPARE(nest.challenges.load(), 1);
}

void AuthTest::reportsRegistrationClosed() {
    QString error;
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    FakeHttpServer server;
    QVERIFY(server.ready());
    FakeNest nest;
    nest.publicKey = identity->publicKey();
    nest.registrationClosed = true;
    nest.install(server, server.url());

    huginn::api::HttpClient client;
    huginn::api::DiscoveryResult discovery;
    bool discoveryDone = false;
    huginn::api::fetchDiscovery(client, server.url(), [&](huginn::api::DiscoveryResult value) {
        discovery = std::move(value);
        discoveryDone = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(discoveryDone, 5000);
    QVERIFY(discovery.discovery.has_value());

    MemoryStore store;
    huginn::api::NestAuth auth(client, *identity, store);
    huginn::api::AuthResult result;
    bool authDone = false;
    auth.authenticate(*discovery.discovery, QStringLiteral("ada"), {}, {}, [&](auto value) {
        result = std::move(value);
        authDone = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(authDone, 5000);
    QVERIFY(!result.tokens.has_value());
    QCOMPARE(result.error.code, QStringLiteral("registration_closed"));
    QVERIFY(!store.contains(huginn::api::NestAuth::secretNameFor(server.url())));
}

void AuthTest::connectServiceFlow() {
    QString error;
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    FakeHttpServer nestServer;
    QVERIFY(nestServer.ready());
    FakeNest nest;
    nest.publicKey = identity->publicKey();
    nest.registered = true;
    nest.install(nestServer, nestServer.url());

    MemoryStore store;
    huginn::api::ConnectService service(*identity, store, {});
    QSignalSpy connected(&service, &huginn::model::ConnectionService::connected);
    QSignalSpy failed(&service, &huginn::model::ConnectionService::failed);

    service.connectToNest(nestServer.url().toString(), {}, {});
    QTRY_VERIFY_WITH_TIMEOUT(connected.count() == 1 || failed.count() == 1, 5000);
    QCOMPARE(failed.count(), 0);
    const auto result = qvariant_cast<huginn::model::ConnectResult>(connected.at(0).at(0));
    QCOMPARE(result.nestName, QStringLiteral("Test Nest"));
    QCOMPARE(result.displayName, QStringLiteral("Ada"));
    QVERIFY(store.contains(huginn::api::NestAuth::secretNameFor(nestServer.url())));
}

void AuthTest::refreshesAndClearsTokens() {
    QString error;
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    FakeHttpServer server;
    QVERIFY(server.ready());
    FakeNest nest;
    nest.publicKey = identity->publicKey();
    nest.registered = true;
    nest.install(server, server.url());

    huginn::api::HttpClient client;
    huginn::api::DiscoveryResult discovery;
    bool discoveryDone = false;
    huginn::api::fetchDiscovery(client, server.url(), [&](huginn::api::DiscoveryResult value) {
        discovery = std::move(value);
        discoveryDone = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(discoveryDone, 5000);
    QVERIFY(discovery.discovery.has_value());

    MemoryStore store;
    huginn::api::NestAuth auth(client, *identity, store);
    huginn::api::AuthResult authenticated;
    bool authDone = false;
    auth.authenticate(*discovery.discovery, {}, {}, {}, [&](auto value) {
        authenticated = std::move(value);
        authDone = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(authDone, 5000);
    QVERIFY(authenticated.tokens.has_value());

    huginn::api::AuthResult refreshed;
    bool refreshDone = false;
    auth.refresh(discovery.discovery->apiBaseUrl, server.url(), authenticated.tokens->refreshToken,
                 [&](auto value) {
                     refreshed = std::move(value);
                     refreshDone = true;
                 });
    QTRY_VERIFY_WITH_TIMEOUT(refreshDone, 5000);
    QVERIFY2(refreshed.tokens.has_value(), qPrintable(refreshed.error.message));
    QVERIFY(store.contains(huginn::api::NestAuth::secretNameFor(server.url())));

    huginn::api::ApiError logoutError;
    bool logoutDone = false;
    auth.logout(discovery.discovery->apiBaseUrl, *refreshed.tokens, [&](auto error) {
        logoutError = error;
        logoutDone = true;
    });
    QTRY_VERIFY_WITH_TIMEOUT(logoutDone, 5000);
    QVERIFY2(!logoutError.isError(), qPrintable(logoutError.message));
    QVERIFY(!store.contains(huginn::api::NestAuth::secretNameFor(server.url())));
}

QTEST_GUILESS_MAIN(AuthTest)

#include "test_auth.moc"
