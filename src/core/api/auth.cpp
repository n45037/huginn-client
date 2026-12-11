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

#include "core/api/discovery.h"
#include "core/api/http_client.h"
#include "core/identity/identity.h"
#include "core/identity/secure_store.h"

#include <nlohmann/json.hpp>

#include <QCryptographicHash>
#include <QRegularExpression>

#include <utility>

namespace huginn::api {
namespace {

void setError(ApiError& error, const QString& code, const QString& message) {
    error.status = 0;
    error.code = code;
    error.message = message;
}

QUrl endpoint(const QUrl& base, const QString& path) {
    QUrl url = base;
    QString basePath = url.path();
    while (basePath.endsWith(QLatin1Char('/'))) {
        basePath.chop(1);
    }
    url.setPath(basePath + path);
    url.setQuery(QString());
    url.setFragment(QString());
    return url;
}

QByteArray base64Url(const QByteArray& value) {
    return value.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

std::optional<AuthTokens> parseTokenPair(const QByteArray& body, const QUrl& origin,
                                         ApiError* error) {
    try {
        const auto document = nlohmann::json::parse(body.constData());
        if (document.value("token_type", std::string()) != "Bearer") {
            setError(*error, QStringLiteral("invalid_response"),
                     QStringLiteral("The nest returned an invalid token response."));
            return std::nullopt;
        }
        AuthTokens tokens;
        tokens.origin = originOf(origin);
        tokens.accessToken = QString::fromStdString(document.at("access_token").get<std::string>());
        tokens.refreshToken =
            QString::fromStdString(document.at("refresh_token").get<std::string>());
        const QString accessExpiry =
            QString::fromStdString(document.at("access_expires_at").get<std::string>());
        const QString refreshExpiry =
            QString::fromStdString(document.at("refresh_expires_at").get<std::string>());
        tokens.accessExpiresAt = QDateTime::fromString(accessExpiry, Qt::ISODateWithMs);
        tokens.refreshExpiresAt = QDateTime::fromString(refreshExpiry, Qt::ISODateWithMs);

        const auto& user = document.at("user");
        tokens.userId = QString::fromStdString(user.at("id").get<std::string>());
        tokens.displayName = QString::fromStdString(user.at("display_name").get<std::string>());

        static const QRegularExpression userIdPattern(
            QStringLiteral("^usr_[0-9A-HJKMNP-TV-Z]{26}$"));
        if (tokens.accessToken.size() < 16 || tokens.refreshToken.size() < 16 ||
            !tokens.accessExpiresAt.isValid() || !tokens.refreshExpiresAt.isValid() ||
            !userIdPattern.match(tokens.userId).hasMatch() || tokens.displayName.isEmpty()) {
            setError(*error, QStringLiteral("invalid_response"),
                     QStringLiteral("The nest returned an invalid token response."));
            return std::nullopt;
        }
        return tokens;
    } catch (const std::exception&) {
        setError(*error, QStringLiteral("invalid_response"),
                 QStringLiteral("The nest returned an unreadable token response."));
        return std::nullopt;
    }
}

QByteArray serializeTokens(const AuthTokens& tokens) {
    nlohmann::json document;
    document["access_token"] = tokens.accessToken.toStdString();
    document["refresh_token"] = tokens.refreshToken.toStdString();
    document["access_expires_at"] =
        tokens.accessExpiresAt.toUTC().toString(Qt::ISODateWithMs).toStdString();
    document["refresh_expires_at"] =
        tokens.refreshExpiresAt.toUTC().toString(Qt::ISODateWithMs).toStdString();
    document["user_id"] = tokens.userId.toStdString();
    document["display_name"] = tokens.displayName.toStdString();
    document["public_key"] = tokens.publicKey.toStdString();
    document["origin"] = tokens.origin.toString(QUrl::FullyEncoded).toStdString();
    return QByteArray::fromStdString(document.dump());
}

class AuthFlow final : public std::enable_shared_from_this<AuthFlow> {
public:
    AuthFlow(HttpClient& client, const identity::Identity& identity, identity::SecureStore& store,
             const NestDiscovery& discovery, QString username, QString displayName,
             QString inviteCode, NestAuth::Callback callback)
        : client_(client), identity_(identity), store_(store), discovery_(discovery),
          username_(std::move(username)), displayName_(std::move(displayName)),
          inviteCode_(std::move(inviteCode)), callback_(std::move(callback)) {}

    void start() { requestChallenge(false); }

private:
    void fail(ApiError error) {
        AuthResult result;
        result.error = std::move(error);
        callback_(std::move(result));
    }

    void requestChallenge(bool registration) {
        nlohmann::json request;
        request["public_key"] = identity_.publicKeyBase64Url().toStdString();
        auto self = shared_from_this();
        client_.postJson(
            endpoint(discovery_.apiBaseUrl, QStringLiteral("/auth/challenge")),
            QByteArray::fromStdString(request.dump()), {},
            [self, registration](HttpResponse response) {
                if (!response.ok()) {
                    self->fail(response.error);
                    return;
                }
                try {
                    const auto document = nlohmann::json::parse(response.body.constData());
                    const QString nestId =
                        QString::fromStdString(document.at("nest_id").get<std::string>());
                    const QString challenge =
                        QString::fromStdString(document.at("challenge").get<std::string>());
                    if (nestId != self->discovery_.nestId || challenge.size() != 43) {
                        ApiError error;
                        setError(error, QStringLiteral("invalid_response"),
                                 QStringLiteral("The nest returned an invalid "
                                                "challenge."));
                        self->fail(std::move(error));
                        return;
                    }
                    self->nestId_ = nestId;
                    self->challenge_ = challenge;
                    const QByteArray signature =
                        self->identity_.sign(canonicalAuthBytes(nestId, challenge));
                    if (signature.size() != 64) {
                        ApiError error;
                        setError(error, QStringLiteral("signing_failed"),
                                 QStringLiteral("The identity could not sign the "
                                                "challenge."));
                        self->fail(std::move(error));
                        return;
                    }
                    self->signature_ = base64Url(signature);
                    if (registration) {
                        self->registerAccount();
                    } else {
                        self->verifyAccount();
                    }
                } catch (const std::exception&) {
                    ApiError error;
                    setError(error, QStringLiteral("invalid_response"),
                             QStringLiteral("The nest returned an unreadable "
                                            "challenge."));
                    self->fail(std::move(error));
                }
            });
    }

    void verifyAccount() {
        nlohmann::json request;
        request["public_key"] = identity_.publicKeyBase64Url().toStdString();
        request["challenge"] = challenge_.toStdString();
        request["signature"] = signature_.toStdString();
        auto self = shared_from_this();
        client_.postJson(endpoint(discovery_.apiBaseUrl, QStringLiteral("/auth/verify")),
                         QByteArray::fromStdString(request.dump()), {},
                         [self](HttpResponse response) {
                             if (response.ok()) {
                                 self->finish(response);
                                 return;
                             }
                             if (response.error.code == QStringLiteral("not_registered") &&
                                 !self->username_.isEmpty()) {
                                 self->requestChallenge(true);
                                 return;
                             }
                             self->fail(response.error);
                         });
    }

    void registerAccount() {
        nlohmann::json request;
        request["public_key"] = identity_.publicKeyBase64Url().toStdString();
        request["challenge"] = challenge_.toStdString();
        request["signature"] = signature_.toStdString();
        request["username"] = username_.toStdString();
        if (!displayName_.isEmpty()) {
            request["display_name"] = displayName_.toStdString();
        }
        if (!inviteCode_.isEmpty()) {
            request["invite_code"] = inviteCode_.toStdString();
        }
        auto self = shared_from_this();
        client_.postJson(endpoint(discovery_.apiBaseUrl, QStringLiteral("/auth/register")),
                         QByteArray::fromStdString(request.dump()), {},
                         [self](HttpResponse response) {
                             if (!response.ok()) {
                                 self->fail(response.error);
                                 return;
                             }
                             self->finish(response);
                         });
    }

    void finish(const HttpResponse& response) {
        ApiError error;
        auto tokens = parseTokenPair(response.body, discovery_.origin, &error);
        if (!tokens.has_value()) {
            fail(std::move(error));
            return;
        }
        tokens->publicKey = identity_.publicKeyBase64Url();
        QByteArray secret = serializeTokens(*tokens);
        QString storageError;
        const bool saved =
            store_.save(NestAuth::secretNameFor(tokens->origin), secret, &storageError);
        secret.fill('\0');
        if (!saved) {
            ApiError storage;
            setError(storage, QStringLiteral("storage_error"), storageError);
            fail(std::move(storage));
            return;
        }
        AuthResult result;
        result.tokens = std::move(tokens);
        callback_(std::move(result));
    }

    HttpClient& client_;
    const identity::Identity& identity_;
    identity::SecureStore& store_;
    NestDiscovery discovery_;
    QString username_;
    QString displayName_;
    QString inviteCode_;
    NestAuth::Callback callback_;
    QString nestId_;
    QString challenge_;
    QByteArray signature_;
};

} // namespace

bool AuthTokens::isValid() const {
    return !accessToken.isEmpty() && !refreshToken.isEmpty() && !userId.isEmpty() &&
           !publicKey.isEmpty() && origin.isValid();
}

QByteArray canonicalAuthBytes(const QString& nestId, const QString& challenge) {
    return (QStringLiteral("HUGINN-AUTH-V1\n") + nestId + QLatin1Char('\n') + challenge).toUtf8();
}

std::optional<AuthTokens> parseTokenPairJson(const QByteArray& body, const QUrl& origin,
                                             ApiError* error) {
    try {
        const auto document = nlohmann::json::parse(body.constData());
        if (document.contains("token_type")) {
            return parseTokenPair(body, origin, error);
        }
        // The secure store keeps the token pair without the HTTP envelope,
        // bound to the origin and public key that produced it.
        AuthTokens tokens;
        tokens.origin = QUrl(QString::fromStdString(document.at("origin").get<std::string>()));
        tokens.accessToken = QString::fromStdString(document.at("access_token").get<std::string>());
        tokens.refreshToken =
            QString::fromStdString(document.at("refresh_token").get<std::string>());
        tokens.accessExpiresAt = QDateTime::fromString(
            QString::fromStdString(document.at("access_expires_at").get<std::string>()),
            Qt::ISODateWithMs);
        tokens.refreshExpiresAt = QDateTime::fromString(
            QString::fromStdString(document.at("refresh_expires_at").get<std::string>()),
            Qt::ISODateWithMs);
        tokens.userId = QString::fromStdString(document.at("user_id").get<std::string>());
        if (document.contains("display_name") && document["display_name"].is_string()) {
            tokens.displayName =
                QString::fromStdString(document["display_name"].get<std::string>());
        }
        tokens.publicKey = QString::fromStdString(document.at("public_key").get<std::string>());
        if (!tokens.isValid() || !sameOrigin(tokens.origin, origin)) {
            setError(*error, QStringLiteral("invalid_response"),
                     QStringLiteral("The stored token pair is invalid."));
            return std::nullopt;
        }
        return tokens;
    } catch (const std::exception&) {
        setError(*error, QStringLiteral("invalid_response"),
                 QStringLiteral("The nest returned an invalid token response."));
        return std::nullopt;
    }
}

QByteArray serializeTokenPairJson(const AuthTokens& tokens) {
    return serializeTokens(tokens);
}

NestAuth::NestAuth(HttpClient& client, const identity::Identity& identity,
                   identity::SecureStore& store)
    : client_(client), identity_(identity), store_(store) {}

QString NestAuth::secretNameFor(const QUrl& origin) {
    const QByteArray digest =
        QCryptographicHash::hash(originOf(origin).toString(QUrl::FullyEncoded).toUtf8(),
                                 QCryptographicHash::Sha256)
            .toHex()
            .left(32);
    return QStringLiteral("session.") + QString::fromLatin1(digest);
}

void NestAuth::authenticate(const NestDiscovery& discovery, const QString& username,
                            const QString& displayName, const QString& inviteCode,
                            Callback callback) {
    std::make_shared<AuthFlow>(client_, identity_, store_, discovery, username, displayName,
                               inviteCode, std::move(callback))
        ->start();
}

void NestAuth::refresh(const QUrl& apiBaseUrl, const QUrl& origin, const QString& refreshToken,
                       Callback callback) {
    nlohmann::json request;
    request["refresh_token"] = refreshToken.toStdString();
    client_.postJson(endpoint(apiBaseUrl, QStringLiteral("/auth/refresh")),
                     QByteArray::fromStdString(request.dump()), {},
                     [this, origin, callback = std::move(callback)](HttpResponse response) {
                         if (!response.ok()) {
                             if (response.error.status == 401) {
                                 QString ignored;
                                 clear(origin, &ignored);
                             }
                             AuthResult result;
                             result.error = response.error;
                             callback(std::move(result));
                             return;
                         }
                         ApiError error;
                         auto tokens = parseTokenPair(response.body, origin, &error);
                         if (!tokens.has_value()) {
                             AuthResult result;
                             result.error = std::move(error);
                             callback(std::move(result));
                             return;
                         }
                         tokens->publicKey = identity_.publicKeyBase64Url();
                         QByteArray secret = serializeTokens(*tokens);
                         QString storageError;
                         const bool saved =
                             store_.save(secretNameFor(tokens->origin), secret, &storageError);
                         secret.fill('\0');
                         if (!saved) {
                             ApiError storage;
                             setError(storage, QStringLiteral("storage_error"), storageError);
                             AuthResult result;
                             result.error = std::move(storage);
                             callback(std::move(result));
                             return;
                         }
                         AuthResult result;
                         result.tokens = std::move(tokens);
                         callback(std::move(result));
                     });
}

void NestAuth::logout(const QUrl& apiBaseUrl, const AuthTokens& tokens,
                      std::function<void(ApiError)> callback) {
    QString ignored;
    clear(tokens.origin, &ignored);
    nlohmann::json request;
    request["refresh_token"] = tokens.refreshToken.toStdString();
    client_.postJson(endpoint(apiBaseUrl, QStringLiteral("/auth/logout")),
                     QByteArray::fromStdString(request.dump()), tokens.accessToken.toUtf8(),
                     [callback = std::move(callback)](HttpResponse response) {
                         callback(response.ok() ? ApiError{} : response.error);
                     });
}

std::optional<AuthTokens> NestAuth::load(const QUrl& origin, QString* error) {
    auto secret = store_.load(secretNameFor(origin), error);
    if (!secret.has_value()) {
        return std::nullopt;
    }
    std::optional<AuthTokens> tokens;
    try {
        const auto document = nlohmann::json::parse(secret->constData());
        AuthTokens value;
        value.origin = QUrl(QString::fromStdString(document.at("origin").get<std::string>()));
        value.accessToken = QString::fromStdString(document.at("access_token").get<std::string>());
        value.refreshToken =
            QString::fromStdString(document.at("refresh_token").get<std::string>());
        value.accessExpiresAt = QDateTime::fromString(
            QString::fromStdString(document.at("access_expires_at").get<std::string>()),
            Qt::ISODateWithMs);
        value.refreshExpiresAt = QDateTime::fromString(
            QString::fromStdString(document.at("refresh_expires_at").get<std::string>()),
            Qt::ISODateWithMs);
        value.userId = QString::fromStdString(document.at("user_id").get<std::string>());
        value.displayName = QString::fromStdString(document.at("display_name").get<std::string>());
        value.publicKey = QString::fromStdString(document.at("public_key").get<std::string>());

        if (!sameOrigin(value.origin, origin) ||
            value.publicKey != identity_.publicKeyBase64Url() || !value.isValid()) {
            secret->fill('\0');
            if (error != nullptr) {
                *error = QStringLiteral("the stored session does not belong to this identity");
            }
            return std::nullopt;
        }
        tokens = std::move(value);
    } catch (const std::exception&) {
        secret->fill('\0');
        if (error != nullptr) {
            *error = QStringLiteral("the stored session is unreadable");
        }
        return std::nullopt;
    }
    secret->fill('\0');
    return tokens;
}

bool NestAuth::clear(const QUrl& origin, QString* error) {
    return store_.remove(secretNameFor(origin), error);
}

} // namespace huginn::api
