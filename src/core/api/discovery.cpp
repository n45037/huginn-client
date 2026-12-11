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

#include <nlohmann/json.hpp>

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <stdexcept>

namespace huginn::api {
namespace {

constexpr int kSupportedApiMajor = 1;
constexpr int kSupportedGatewayVersion = 1;

QUrl normalizeOrigin(const QUrl& url) {
    QUrl result = url;
    result.setPath(QString());
    result.setQuery(QString());
    result.setFragment(QString());
    return result;
}

QUrl withTransportScheme(QUrl url) {
    if (url.scheme() == QStringLiteral("wss")) {
        url.setScheme(QStringLiteral("https"));
    } else if (url.scheme() == QStringLiteral("ws")) {
        url.setScheme(QStringLiteral("http"));
    }
    return url;
}

DiscoveryResult failure(ApiError error) {
    DiscoveryResult result;
    result.error = std::move(error);
    return result;
}

ApiError makeError(const QString& code, const QString& message) {
    ApiError error;
    error.status = 0;
    error.code = code;
    error.message = message;
    return error;
}

bool parseMajor(const QString& version, int* major) {
    static const QRegularExpression pattern(QStringLiteral("^v([1-9][0-9]*)$"));
    const auto match = pattern.match(version);
    if (!match.hasMatch()) {
        return false;
    }
    *major = match.captured(1).toInt();
    return true;
}

} // namespace

bool NestDiscovery::feature(const QString& name) const {
    if (features.contains(name)) {
        return features.value(name);
    }
    // v1 media flags are additive: an absent `voice` or `video` inherits the
    // umbrella `media` flag.
    if (name == QStringLiteral("voice") || name == QStringLiteral("video")) {
        return features.value(QStringLiteral("media"), false);
    }
    return false;
}

int supportedApiMajor() {
    return kSupportedApiMajor;
}

int supportedGatewayVersion() {
    return kSupportedGatewayVersion;
}

QUrl originOf(const QUrl& address) {
    return normalizeOrigin(address);
}

bool sameOrigin(const QUrl& left, const QUrl& right) {
    const QUrl a = normalizeOrigin(withTransportScheme(left));
    const QUrl b = normalizeOrigin(withTransportScheme(right));
    return a.scheme() == b.scheme() && a.host().compare(b.host(), Qt::CaseInsensitive) == 0 &&
           a.port() == b.port();
}

void fetchDiscovery(HttpClient& client, const QUrl& origin,
                    std::function<void(DiscoveryResult)> callback) {
    if (!HttpClient::allowedUrl(origin)) {
        callback(failure(makeError(QStringLiteral("invalid_url"),
                                   QStringLiteral("Use an HTTPS nest address or a loopback "
                                                  "development address."))));
        return;
    }

    QUrl url = origin;
    url.setPath(QStringLiteral("/.well-known/huginn"));
    client.get(url, {}, [origin, callback = std::move(callback)](HttpResponse response) mutable {
        if (!response.ok()) {
            callback(failure(response.error));
            return;
        }

        nlohmann::json document;
        try {
            document = nlohmann::json::parse(response.body.constData());
        } catch (const std::exception&) {
            callback(failure(makeError(QStringLiteral("invalid_discovery"),
                                       QStringLiteral("The nest returned an unreadable discovery "
                                                      "document."))));
            return;
        }

        try {
            NestDiscovery discovery;
            discovery.origin = normalizeOrigin(origin);
            discovery.specVersion =
                QString::fromStdString(document.at("spec_version").get<std::string>());
            static const QRegularExpression specPattern(
                QStringLiteral("^[0-9]+\\.[0-9]+\\.[0-9]+(?:-[0-9A-Za-z.-]+)?$"));
            if (!specPattern.match(discovery.specVersion).hasMatch()) {
                throw std::runtime_error("spec_version is malformed");
            }

            const auto& nest = document.at("nest");
            discovery.nestId = QString::fromStdString(nest.at("id").get<std::string>());
            static const QRegularExpression nestIdPattern(
                QStringLiteral("^nst_[0-9A-HJKMNP-TV-Z]{26}$"));
            if (!nestIdPattern.match(discovery.nestId).hasMatch()) {
                throw std::runtime_error("nest.id is malformed");
            }
            discovery.nestName = QString::fromStdString(nest.at("name").get<std::string>());
            if (nest.contains("description") && nest["description"].is_string()) {
                discovery.nestDescription =
                    QString::fromStdString(nest["description"].get<std::string>());
            }
            discovery.publicUrl =
                QUrl(QString::fromStdString(nest.at("public_url").get<std::string>()));
            if (!sameOrigin(discovery.publicUrl, discovery.origin)) {
                throw std::runtime_error("public_url is not same-origin");
            }

            const auto& api = document.at("api");
            discovery.apiBaseUrl =
                QUrl(QString::fromStdString(api.at("base_url").get<std::string>()));
            if (!sameOrigin(discovery.apiBaseUrl, discovery.origin) ||
                !HttpClient::allowedUrl(discovery.apiBaseUrl)) {
                throw std::runtime_error("api.base_url is not same-origin or not allowed");
            }
            int bestApi = 0;
            for (const auto& version : api.at("versions")) {
                const QString value = QString::fromStdString(version.get<std::string>());
                int major = 0;
                if (parseMajor(value, &major)) {
                    discovery.apiVersions.append(value);
                    bestApi = std::max(bestApi, major);
                }
            }
            if (bestApi != kSupportedApiMajor) {
                callback(failure(makeError(
                    QStringLiteral("incompatible"),
                    QStringLiteral("This nest and this client share no supported REST version."))));
                return;
            }
            discovery.apiMajor = bestApi;

            const auto& gateway = document.at("gateway");
            discovery.gatewayUrl =
                QUrl(QString::fromStdString(gateway.at("url").get<std::string>()));
            if (!sameOrigin(discovery.gatewayUrl, discovery.origin)) {
                throw std::runtime_error("gateway.url is not same-origin");
            }
            int bestGateway = 0;
            for (const auto& version : gateway.at("versions")) {
                bestGateway = std::max(bestGateway,
                                       QString::fromStdString(version.get<std::string>()).toInt());
            }
            if (bestGateway < kSupportedGatewayVersion) {
                callback(failure(
                    makeError(QStringLiteral("incompatible"),
                              QStringLiteral("This nest and this client share no supported gateway "
                                             "version."))));
                return;
            }
            discovery.gatewayVersion = kSupportedGatewayVersion;

            const auto& features = document.at("features");
            for (auto it = features.begin(); it != features.end(); ++it) {
                if (it.value().is_boolean()) {
                    discovery.features.insert(QString::fromStdString(it.key()),
                                              it.value().get<bool>());
                }
            }

            if (document.contains("limits")) {
                const auto& limits = document["limits"];
                if (limits.contains("message_length")) {
                    discovery.messageLength = limits["message_length"].get<int>();
                }
                if (limits.contains("attachment_mb")) {
                    discovery.attachmentMb = limits["attachment_mb"].get<int>();
                }
            }

            DiscoveryResult result;
            result.discovery = std::move(discovery);
            callback(std::move(result));
        } catch (const std::exception&) {
            callback(failure(makeError(QStringLiteral("invalid_discovery"),
                                       QStringLiteral("The nest discovery document is invalid."))));
        }
    });
}

} // namespace huginn::api
