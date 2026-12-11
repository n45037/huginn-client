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
#include "core/api/auth.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include <QMetaType>

#include <functional>
#include <optional>

namespace huginn::api {

class HttpClient;

struct ApiRoom {
    QString id;
    QString name;
    int position = 0;
};

struct ApiChannel {
    QString id;
    QString roomId;
    QString type;
    QString name;
    QString topic;
    int position = 0;
    bool nsfw = false;
    int slowmodeSeconds = 0;
};

struct ApiMember {
    QString userId;
    QString displayName;
    QString nickname;
    QStringList roleIds;
    bool owner = false;
};

struct ApiMessage {
    QString id;
    QString channelId;
    QString authorId;
    QString authorName;
    QString content;
    QString createdAt;
    QString editedAt;
};

struct ApiIceServer {
    QStringList urls;
    QString username;
    QString credential;
};

struct ApiVoiceMediaPolicy {
    QStringList audioCodecs;
    QStringList videoCodecs;
    int sampleRateHz = 48000;
    int channels = 1;
    int frameDurationMs = 20;
    int maxBitrateBps = 64000;
    bool dtx = false;
    bool fec = true;
    int maxParticipants = 0;
};

struct ApiVoiceParticipant {
    QString channelId;
    QString userId;
    QString sessionId;
    bool selfMute = false;
    bool selfDeaf = false;
    bool serverMute = false;
    bool serverDeaf = false;
    bool selfVideo = false;
    bool selfStream = false;
};

struct ApiVoiceSession {
    QString sessionId;
    QString channelId;
    QString userId;
    bool selfMute = false;
    bool selfDeaf = false;
    bool selfVideo = false;
    bool selfStream = false;
    bool serverMute = false;
    bool serverDeaf = false;
    bool polite = false;
    QVector<ApiIceServer> iceServers;
    ApiVoiceMediaPolicy media;
    QVector<ApiVoiceParticipant> participants;
};

struct ApiRole {
    QString id;
    QString name;
    QString color;
    quint64 permissions = 0;
    int position = 0;
    bool hoist = false;
    bool mentionable = false;
    bool isDefault = false;
};

struct ApiCommunity {
    QVector<ApiRoom> rooms;
    QVector<ApiChannel> channels;
    QVector<ApiMember> members;
    QVector<ApiRole> roles;
};

/// Fetches the community state from the nest REST API, following opaque
/// cursors. All calls are asynchronous.
class NestApi final {
public:
    explicit NestApi(HttpClient& client);

    void fetchCommunity(const QUrl& apiBaseUrl, const QString& accessToken,
                        std::function<void(ApiCommunity, ApiError)> callback);

    /// Exchanges a refresh token. The caller persists the rotated pair and
    /// updates the gateway; this class never stores tokens.
    void refreshAuth(const QUrl& apiBaseUrl, const QUrl& origin, const QString& refreshToken,
                     std::function<void(AuthTokens, ApiError)> callback);

    using RoomCallback = std::function<void(ApiRoom, ApiError)>;
    using ChannelCallback = std::function<void(ApiChannel, ApiError)>;
    using RoleCallback = std::function<void(ApiRole, ApiError)>;
    using DoneCallback = std::function<void(ApiError)>;

    void createRoom(const QUrl& apiBaseUrl, const QString& accessToken, const QJsonObject& body,
                    RoomCallback callback);
    void updateRoom(const QUrl& apiBaseUrl, const QString& accessToken, const QString& roomId,
                    const QJsonObject& body, RoomCallback callback);
    void deleteRoom(const QUrl& apiBaseUrl, const QString& accessToken, const QString& roomId,
                    DoneCallback callback);

    void createChannel(const QUrl& apiBaseUrl, const QString& accessToken, const QJsonObject& body,
                       ChannelCallback callback);
    void updateChannel(const QUrl& apiBaseUrl, const QString& accessToken, const QString& channelId,
                       const QJsonObject& body, ChannelCallback callback);
    void deleteChannel(const QUrl& apiBaseUrl, const QString& accessToken, const QString& channelId,
                       DoneCallback callback);

    void createRole(const QUrl& apiBaseUrl, const QString& accessToken, const QJsonObject& body,
                    RoleCallback callback);
    void updateRole(const QUrl& apiBaseUrl, const QString& accessToken, const QString& roleId,
                    const QJsonObject& body, RoleCallback callback);
    void deleteRole(const QUrl& apiBaseUrl, const QString& accessToken, const QString& roleId,
                    DoneCallback callback);

    void fetchMessages(const QUrl& apiBaseUrl, const QString& accessToken, const QString& channelId,
                       int limit, std::function<void(QVector<ApiMessage>, ApiError)> callback);

    void joinVoice(const QUrl& apiBaseUrl, const QString& accessToken, const QString& channelId,
                   bool selfMute, bool selfDeaf,
                   std::function<void(ApiVoiceSession, ApiError)> callback);
    void updateVoice(const QUrl& apiBaseUrl, const QString& accessToken, const QString& channelId,
                     std::optional<bool> selfMute, std::optional<bool> selfDeaf,
                     std::function<void(ApiVoiceSession, ApiError)> callback);
    void leaveVoice(const QUrl& apiBaseUrl, const QString& accessToken, const QString& channelId,
                    std::function<void(ApiError)> callback);

private:
    HttpClient& client_;
};

} // namespace huginn::api

Q_DECLARE_METATYPE(huginn::api::ApiVoiceSession)
