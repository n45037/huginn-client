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

#include "core/api/discovery.h"
#include "core/api/http_client.h"

#include <nlohmann/json.hpp>

#include <QRegularExpression>
#include <QUrlQuery>

#include <algorithm>
#include <utility>

namespace huginn::api {
namespace {

FlockDiscoveryResult discoveryFailure(const QString& code, const QString& message) {
    FlockDiscoveryResult result;
    result.error.code = code;
    result.error.message = message;
    return result;
}

void searchFailure(FlockSearchResult& result, const QString& code, const QString& message) {
    result.error.code = code;
    result.error.message = message;
}

} // namespace

void fetchFlockDiscovery(HttpClient& client, const QUrl& flockOrigin,
                         std::function<void(FlockDiscoveryResult)> callback) {
    if (!HttpClient::allowedUrl(flockOrigin)) {
        callback(discoveryFailure(QStringLiteral("invalid_url"),
                                  QStringLiteral("Use an HTTPS flock address.")));
        return;
    }
    QUrl url = flockOrigin;
    url.setPath(QStringLiteral("/.well-known/huginn-flock.json"));
    client.get(
        url, {}, [flockOrigin, callback = std::move(callback)](HttpResponse response) mutable {
            if (!response.ok()) {
                FlockDiscoveryResult result;
                result.error = response.error;
                callback(std::move(result));
                return;
            }
            try {
                const auto document = nlohmann::json::parse(response.body.constData());
                FlockDiscoveryResult result;
                result.origin = originOf(flockOrigin);
                result.name =
                    QString::fromStdString(document.at("flock").at("name").get<std::string>());
                result.apiBaseUrl = QUrl(
                    QString::fromStdString(document.at("api").at("base_url").get<std::string>()));
                if (!sameOrigin(result.apiBaseUrl, result.origin) ||
                    !HttpClient::allowedUrl(result.apiBaseUrl)) {
                    callback(discoveryFailure(
                        QStringLiteral("invalid_flock"),
                        QStringLiteral("The flock advertises an API on another origin.")));
                    return;
                }
                bool supported = false;
                for (const auto& version : document.at("api").at("versions")) {
                    const QString value = QString::fromStdString(version.get<std::string>());
                    if (value == QStringLiteral("v1")) {
                        supported = true;
                    }
                }
                if (!supported) {
                    callback(discoveryFailure(
                        QStringLiteral("incompatible"),
                        QStringLiteral("This flock and this client share no supported version.")));
                    return;
                }
                callback(std::move(result));
            } catch (const std::exception&) {
                callback(
                    discoveryFailure(QStringLiteral("invalid_flock"),
                                     QStringLiteral("The flock discovery document is invalid.")));
            }
        });
}

void searchFlock(HttpClient& client, const QUrl& flockOrigin, const QString& query,
                 std::function<void(FlockSearchResult)> callback) {
    fetchFlockDiscovery(
        client, flockOrigin,
        [&client, query, callback = std::move(callback)](FlockDiscoveryResult discovery) mutable {
            if (discovery.error.isError()) {
                FlockSearchResult result;
                result.error = discovery.error;
                callback(std::move(result));
                return;
            }
            QUrl url = discovery.apiBaseUrl;
            QString path = url.path();
            while (path.endsWith(QLatin1Char('/'))) {
                path.chop(1);
            }
            url.setPath(path + QStringLiteral("/nests"));
            QUrlQuery parameters;
            if (!query.trimmed().isEmpty()) {
                parameters.addQueryItem(QStringLiteral("q"), query.trimmed());
            }
            parameters.addQueryItem(QStringLiteral("limit"), QStringLiteral("20"));
            url.setQuery(parameters);
            client.get(url, {}, [callback = std::move(callback)](HttpResponse response) mutable {
                if (!response.ok()) {
                    FlockSearchResult result;
                    result.error = response.error;
                    callback(std::move(result));
                    return;
                }
                try {
                    const auto document = nlohmann::json::parse(response.body.constData());
                    FlockSearchResult result;
                    for (const auto& item : document.at("items")) {
                        FlockListing listing;
                        listing.nestId =
                            QString::fromStdString(item.at("nest_id").get<std::string>());
                        listing.name = QString::fromStdString(item.at("name").get<std::string>());
                        if (item.contains("description") && item["description"].is_string()) {
                            listing.description =
                                QString::fromStdString(item["description"].get<std::string>());
                        }
                        listing.url =
                            QUrl(QString::fromStdString(item.at("url").get<std::string>()));
                        listing.status =
                            QString::fromStdString(item.at("status").get<std::string>());
                        for (const auto& tag : item.at("tags")) {
                            listing.tags.append(QString::fromStdString(tag.get<std::string>()));
                        }
                        if (listing.status == QStringLiteral("delisted") ||
                            !HttpClient::allowedUrl(listing.url) || listing.nestId.isEmpty()) {
                            continue;
                        }
                        result.items.append(std::move(listing));
                    }
                    if (document.contains("page") && document["page"].contains("next") &&
                        document["page"]["next"].is_string()) {
                        result.nextCursor =
                            QString::fromStdString(document["page"]["next"].get<std::string>());
                    }
                    callback(std::move(result));
                } catch (const std::exception&) {
                    FlockSearchResult result;
                    searchFailure(result, QStringLiteral("invalid_flock"),
                                  QStringLiteral("The flock returned an unreadable listing."));
                    callback(std::move(result));
                }
            });
        });
}

} // namespace huginn::api
