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

#include "core/api/connect_service.h"

#include "core/api/flock.h"
#include "core/identity/identity.h"
#include "core/identity/secure_store.h"

#include <utility>

namespace huginn::api {

ConnectService::ConnectService(const identity::Identity& identity, identity::SecureStore& store,
                               QStringList flocks, QObject* parent)
    : model::ConnectionService(parent), client_(this), auth_(client_, identity, store),
      flocks_(std::move(flocks)) {
    qRegisterMetaType<model::ConnectResult>();
    qRegisterMetaType<QVector<model::DirectoryEntry>>();
}

QStringList ConnectService::directoryOrigins() const {
    return flocks_;
}

std::optional<NestDiscovery> ConnectService::lastDiscovery() const {
    return lastDiscovery_;
}

QString ConnectService::messageFor(const ApiError& error) {
    if (error.code == QStringLiteral("network_error")) {
        return QStringLiteral("The nest could not be reached. Check the address and TLS.");
    }
    if (error.code == QStringLiteral("invalid_url")) {
        return QStringLiteral("Use an HTTPS nest address, or a loopback address for development.");
    }
    if (error.code == QStringLiteral("registration_closed")) {
        return QStringLiteral("This nest requires an invite.");
    }
    if (error.code == QStringLiteral("invalid_invite")) {
        return QStringLiteral("This invite is invalid, expired, or already used.");
    }
    if (error.code == QStringLiteral("username_taken")) {
        return QStringLiteral("That username is already taken on this nest.");
    }
    if (error.code == QStringLiteral("not_registered")) {
        return QStringLiteral("This identity is not registered on this nest. Add a username to "
                              "register it.");
    }
    if (error.code == QStringLiteral("invalid_signature") ||
        error.code == QStringLiteral("challenge_expired")) {
        return QStringLiteral("The nest rejected the identity signature. Try again.");
    }
    if (error.code == QStringLiteral("incompatible") ||
        error.code == QStringLiteral("invalid_discovery") ||
        error.code == QStringLiteral("invalid_flock")) {
        return error.message.isEmpty() ? QStringLiteral("This nest is not compatible with this "
                                                        "client.")
                                       : error.message;
    }
    if (!error.message.isEmpty()) {
        return error.message;
    }
    return QStringLiteral("The connection failed.");
}

void ConnectService::connectToNest(const QString& address, const QString& username,
                                   const QString& inviteCode) {
    QString value = address.trimmed();
    if (value.isEmpty()) {
        emit failed(QStringLiteral("Enter a nest address."), QStringLiteral("invalid_url"));
        return;
    }
    if (!value.contains(QStringLiteral("://"))) {
        value.prepend(QStringLiteral("https://"));
    }
    const QUrl url(value);
    QString reason;
    if (!HttpClient::allowedUrl(url, &reason)) {
        emit failed(reason, QStringLiteral("invalid_url"));
        return;
    }
    const QUrl origin = originOf(url);
    emit connecting(origin.toString());

    fetchDiscovery(client_, origin, [this, username, inviteCode](DiscoveryResult discovery) {
        if (!discovery.discovery.has_value()) {
            emit failed(messageFor(discovery.error), discovery.error.code);
            return;
        }
        lastDiscovery_ = discovery.discovery;
        auth_.authenticate(*discovery.discovery, username.trimmed(), {}, inviteCode.trimmed(),
                           [this, discovery = *discovery.discovery](AuthResult result) mutable {
                               if (!result.tokens.has_value()) {
                                   lastDiscovery_.reset();
                                   emit failed(messageFor(result.error), result.error.code);
                                   return;
                               }
                               model::ConnectResult connected;
                               connected.nestId = discovery.nestId;
                               connected.nestName = discovery.nestName;
                               connected.userId = result.tokens->userId;
                               connected.displayName = result.tokens->displayName;
                               connected.address = discovery.origin.toString();
                               emit sessionEstablished(discovery, *result.tokens);
                               emit model::ConnectionService::connected(connected);
                           });
    });
}

void ConnectService::searchDirectory(const QString& query) {
    if (flocks_.isEmpty()) {
        emit directoryFailed(
            QStringLiteral("No directory is configured. Set HUGINN_FLOCKS to search."));
        return;
    }
    const QUrl flock(flocks_.constFirst());
    QString reason;
    if (!HttpClient::allowedUrl(flock, &reason)) {
        emit directoryFailed(reason);
        return;
    }
    searchFlock(client_, flock, query, [this](FlockSearchResult result) {
        if (result.error.isError()) {
            emit directoryFailed(messageFor(result.error));
            return;
        }
        QVector<model::DirectoryEntry> entries;
        entries.reserve(result.items.size());
        for (const auto& item : result.items) {
            model::DirectoryEntry entry;
            entry.name = item.name;
            entry.description = item.description;
            entry.url = item.url.toString();
            entry.tags = item.tags;
            entries.append(std::move(entry));
        }
        emit directoryResults(entries);
    });
}

} // namespace huginn::api
