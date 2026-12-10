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

#include <QHash>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>
#include <optional>

namespace huginn::api {

class HttpClient;

/// A validated `/.well-known/huginn` document. Unknown fields and feature flags
/// are ignored; the API and gateway URLs are guaranteed same-origin with the
/// address the user entered.
struct NestDiscovery {
    QUrl origin;
    QString specVersion;
    QString nestId;
    QString nestName;
    QString nestDescription;
    QUrl publicUrl;
    QUrl apiBaseUrl;
    QUrl gatewayUrl;
    QStringList apiVersions;
    int apiMajor = 0;
    int gatewayVersion = 0;
    QHash<QString, bool> features;
    int messageLength = 2000;
    int attachmentMb = 10;

    [[nodiscard]] bool feature(const QString& name) const;
};

struct DiscoveryResult {
    std::optional<NestDiscovery> discovery;
    ApiError error;
};

/// The client's highest supported REST and gateway majors (v1 and 1 in C05).
[[nodiscard]] int supportedApiMajor();
[[nodiscard]] int supportedGatewayVersion();

/// `https://host[:port]` with no path, query, or fragment.
[[nodiscard]] QUrl originOf(const QUrl& address);

[[nodiscard]] bool sameOrigin(const QUrl& left, const QUrl& right);

/// Fetches and validates the discovery document. The callback always runs once.
void fetchDiscovery(HttpClient& client, const QUrl& origin,
                    std::function<void(DiscoveryResult)> callback);

} // namespace huginn::api
