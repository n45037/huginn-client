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

#include "core/api/auth.h"
#include "core/api/discovery.h"
#include "core/api/http_client.h"
#include "model/connection_service.h"

#include <QStringList>

#include <optional>

namespace huginn::identity {
class Identity;
class SecureStore;
} // namespace huginn::identity

namespace huginn::api {

/// Wires discovery, authentication, and the flock directory to the Connect
/// dialog. Every call is asynchronous; no method blocks the caller.
class ConnectService final : public model::ConnectionService {
    Q_OBJECT

public:
    ConnectService(const identity::Identity& identity, identity::SecureStore& store,
                   QStringList flocks, QObject* parent = nullptr);

    [[nodiscard]] QStringList directoryOrigins() const override;

    void connectToNest(const QString& address, const QString& username,
                       const QString& inviteCode) override;
    void searchDirectory(const QString& query) override;

    /// The discovery document from the last successful connection. C06 takes it
    /// over for the gateway.
    [[nodiscard]] std::optional<NestDiscovery> lastDiscovery() const;

signals:
    /// Emitted for the app after authentication. The Connect dialog only sees
    /// `connected`; tokens never enter the model layer.
    void sessionEstablished(const huginn::api::NestDiscovery& discovery,
                            const huginn::api::AuthTokens& tokens);

private:
    [[nodiscard]] static QString messageFor(const ApiError& error);

    HttpClient client_;
    NestAuth auth_;
    QStringList flocks_;
    std::optional<NestDiscovery> lastDiscovery_;
};

} // namespace huginn::api
