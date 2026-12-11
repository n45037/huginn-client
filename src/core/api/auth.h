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

#include "core/api/api_error.h"

#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>
#include <optional>

namespace huginn::identity {
class Identity;
class SecureStore;
} // namespace huginn::identity

namespace huginn::api {

class HttpClient;
struct NestDiscovery;

/// The per-nest session tokens and the public user profile returned with them.
/// Never log or print an AuthTokens value.
struct AuthTokens {
    QString accessToken;
    QString refreshToken;
    QDateTime accessExpiresAt;
    QDateTime refreshExpiresAt;
    QString userId;
    QString displayName;
    QString publicKey;
    QUrl origin;

    [[nodiscard]] bool isValid() const;
};

struct AuthResult {
    std::optional<AuthTokens> tokens;
    ApiError error;
};

/// Challenge-response authentication and token persistence. Tokens are stored
/// in the secure store under a per-origin name and are bound to the identity's
/// public key.
class NestAuth final {
public:
    using Callback = std::function<void(AuthResult)>;

    NestAuth(HttpClient& client, const identity::Identity& identity, identity::SecureStore& store);

    /// Verifies an existing account, or registers it when `username` is set and
    /// the nest reports `not_registered`. `inviteCode` is required only when the
    /// nest closes registration.
    void authenticate(const NestDiscovery& discovery, const QString& username,
                      const QString& displayName, const QString& inviteCode, Callback callback);

    void refresh(const QUrl& apiBaseUrl, const QUrl& origin, const QString& refreshToken,
                 Callback callback);

    /// Clears the stored session regardless of the server response.
    void logout(const QUrl& apiBaseUrl, const AuthTokens& tokens,
                std::function<void(ApiError)> callback);

    [[nodiscard]] std::optional<AuthTokens> load(const QUrl& origin, QString* error);
    bool clear(const QUrl& origin, QString* error);

    [[nodiscard]] static QString secretNameFor(const QUrl& origin);

private:
    HttpClient& client_;
    const identity::Identity& identity_;
    identity::SecureStore& store_;
};

/// Builds the canonical auth bytes exactly as `spec/docs/conventions.md` 7.2:
/// `HUGINN-AUTH-V1\n<nest_id>\n<challenge>` with LF separators and no trailing
/// newline.
[[nodiscard]] QByteArray canonicalAuthBytes(const QString& nestId, const QString& challenge);

/// Parses the `token-pair` response used by verify, register, and refresh.
/// The caller owns the public key; this helper validates everything else.
[[nodiscard]] std::optional<AuthTokens> parseTokenPairJson(const QByteArray& body,
                                                           const QUrl& origin, ApiError* error);

/// Serializes a token pair for the secure store. The caller must zero the
/// returned bytes after saving them.
[[nodiscard]] QByteArray serializeTokenPairJson(const AuthTokens& tokens);

} // namespace huginn::api

Q_DECLARE_METATYPE(huginn::api::AuthTokens)
