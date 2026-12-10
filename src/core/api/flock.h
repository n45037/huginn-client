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

#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include <functional>

namespace huginn::api {

class HttpClient;

/// One public directory listing from a flock.
struct FlockListing {
    QString nestId;
    QString name;
    QString description;
    QUrl url;
    QStringList tags;
    QString status;
};

struct FlockSearchResult {
    QVector<FlockListing> items;
    QString nextCursor;
    ApiError error;
};

struct FlockDiscoveryResult {
    QUrl origin;
    QUrl apiBaseUrl;
    QString name;
    ApiError error;
};

/// Fetches and validates the flock well-known document. The flock API base URL
/// must stay on the flock origin and advertise `v1`.
void fetchFlockDiscovery(HttpClient& client, const QUrl& flockOrigin,
                         std::function<void(FlockDiscoveryResult)> callback);

/// Searches a flock after validating its discovery document. `query` may be
/// empty. Results exclude delisted records and preserve the server order.
void searchFlock(HttpClient& client, const QUrl& flockOrigin, const QString& query,
                 std::function<void(FlockSearchResult)> callback);

} // namespace huginn::api
