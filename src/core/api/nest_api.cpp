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

#include "core/api/nest_api.h"

#include "core/api/http_client.h"

#include <nlohmann/json.hpp>

#include <QJsonDocument>
#include <QJsonObject>

#include <QUrlQuery>

#include <algorithm>

#include <memory>
#include <utility>

namespace huginn::api {
namespace {

constexpr int kPageLimit = 100;
constexpr int kMaxPages = 20;

QUrl endpoint(const QUrl& base, const QString& path, const QString& cursor) {
    QUrl url = base;
    QString basePath = url.path();
    while (basePath.endsWith(QLatin1Char('/'))) {
        basePath.chop(1);
    }
    url.setPath(basePath + path);
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("limit"), QString::number(kPageLimit));
    if (!cursor.isEmpty()) {
        query.addQueryItem(QStringLiteral("cursor"), cursor);
    }
    url.setQuery(query);
    return url;
}

QUrl mutationUrl(const QUrl& base, const QString& path) {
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

struct Pager {
    HttpClient* client = nullptr;
    QUrl base;
    QString path;
    QString token;
    int pages = 0;
    nlohmann::json items = nlohmann::json::array();
    std::function<void(ApiError)> done;

    void fetch(const QString& cursor) {
        client->get(endpoint(base, path, cursor), token.toUtf8(), [this](HttpResponse response) {
            if (!response.ok()) {
                done(response.error);
                return;
            }
            try {
                const auto document = nlohmann::json::parse(response.body.constData());
                for (const auto& item : document.at("items")) {
                    items.push_back(item);
                }
                ++pages;
                std::string next;
                if (document.contains("page") && document["page"].contains("next") &&
                    document["page"]["next"].is_string()) {
                    next = document["page"]["next"].get<std::string>();
                }
                if (!next.empty() && pages < kMaxPages) {
                    fetch(QString::fromStdString(next));
                    return;
                }
                done(ApiError{});
            } catch (const std::exception&) {
                ApiError error;
                error.code = QStringLiteral("invalid_response");
                error.message = QStringLiteral("The nest returned an unreadable list.");
                done(error);
            }
        });
    }
};

void fetchAll(HttpClient& client, const QUrl& base, const QString& path, const QString& token,
              std::function<void(nlohmann::json, ApiError)> callback) {
    auto pager = std::make_shared<Pager>();
    pager->client = &client;
    pager->base = base;
    pager->path = path;
    pager->token = token;
    pager->done = [pager, callback = std::move(callback)](ApiError error) mutable {
        callback(std::move(pager->items), std::move(error));
    };
    pager->fetch({});
}

} // namespace

NestApi::NestApi(HttpClient& client) : client_(client) {}

void NestApi::fetchMessages(const QUrl& apiBaseUrl, const QString& accessToken,
                            const QString& channelId, int limit,
                            std::function<void(QVector<ApiMessage>, ApiError)> callback) {
    QUrl url = apiBaseUrl;
    QString path = url.path();
    while (path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    url.setPath(path + QStringLiteral("/channels/") + channelId + QStringLiteral("/messages"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("limit"), QString::number(std::clamp(limit, 1, 100)));
    url.setQuery(query);

    client_.get(
        url, accessToken.toUtf8(), [callback = std::move(callback)](HttpResponse response) mutable {
            if (!response.ok()) {
                callback({}, response.error);
                return;
            }
            try {
                const auto document = nlohmann::json::parse(response.body.constData());
                QVector<ApiMessage> messages;
                for (const auto& item : document.at("items")) {
                    ApiMessage message;
                    message.id = QString::fromStdString(item.at("id").get<std::string>());
                    message.channelId =
                        QString::fromStdString(item.at("channel_id").get<std::string>());
                    const auto& author = item.at("author");
                    message.authorId = QString::fromStdString(author.at("id").get<std::string>());
                    message.authorName =
                        QString::fromStdString(author.at("display_name").get<std::string>());
                    message.content = QString::fromStdString(item.at("content").get<std::string>());
                    message.createdAt =
                        QString::fromStdString(item.at("created_at").get<std::string>());
                    if (item.contains("edited_at") && item["edited_at"].is_string()) {
                        message.editedAt =
                            QString::fromStdString(item["edited_at"].get<std::string>());
                    }
                    messages.append(std::move(message));
                }
                callback(std::move(messages), ApiError{});
            } catch (const std::exception&) {
                ApiError error;
                error.code = QStringLiteral("invalid_response");
                error.message = QStringLiteral("The nest returned an unreadable message list.");
                callback({}, std::move(error));
            }
        });
}

namespace {

ApiRoom parseRoom(const nlohmann::json& item) {
    ApiRoom room;
    room.id = QString::fromStdString(item.at("id").get<std::string>());
    room.name = QString::fromStdString(item.at("name").get<std::string>());
    room.position = item.value("position", 0);
    return room;
}

ApiChannel parseChannel(const nlohmann::json& item) {
    ApiChannel channel;
    channel.id = QString::fromStdString(item.at("id").get<std::string>());
    channel.roomId = QString::fromStdString(item.at("room_id").get<std::string>());
    channel.type = QString::fromStdString(item.at("type").get<std::string>());
    channel.name = QString::fromStdString(item.at("name").get<std::string>());
    if (item.contains("topic") && item["topic"].is_string()) {
        channel.topic = QString::fromStdString(item["topic"].get<std::string>());
    }
    channel.position = item.value("position", 0);
    channel.nsfw = item.value("nsfw", false);
    channel.slowmodeSeconds = item.value("slowmode_seconds", 0);
    return channel;
}

ApiRole parseRole(const nlohmann::json& item) {
    ApiRole role;
    role.id = QString::fromStdString(item.at("id").get<std::string>());
    role.name = QString::fromStdString(item.at("name").get<std::string>());
    if (item.contains("color") && item["color"].is_string()) {
        role.color = QString::fromStdString(item["color"].get<std::string>());
    }
    role.permissions =
        QString::fromStdString(item.at("permissions").get<std::string>()).toULongLong();
    role.position = item.value("position", 0);
    role.hoist = item.value("hoist", false);
    role.mentionable = item.value("mentionable", false);
    role.isDefault = item.value("is_default", false);
    return role;
}

ApiVoiceSession parseVoiceSession(const nlohmann::json& document) {
    ApiVoiceSession session;
    session.sessionId = QString::fromStdString(document.at("voice_session_id").get<std::string>());
    session.channelId = QString::fromStdString(document.at("channel_id").get<std::string>());
    session.userId = QString::fromStdString(document.at("user_id").get<std::string>());
    session.selfMute = document.value("self_mute", false);
    session.selfDeaf = document.value("self_deaf", false);
    session.selfVideo = document.value("self_video", false);
    session.selfStream = document.value("self_stream", false);
    session.serverMute = document.value("server_mute", false);
    session.serverDeaf = document.value("server_deaf", false);
    session.polite = document.value("polite", true);

    if (document.contains("media")) {
        const auto& media = document["media"];
        if (media.contains("audio_codecs")) {
            for (const auto& codec : media["audio_codecs"]) {
                session.media.audioCodecs.append(QString::fromStdString(codec.get<std::string>()));
            }
        }
        if (media.contains("video_codecs")) {
            for (const auto& codec : media["video_codecs"]) {
                session.media.videoCodecs.append(QString::fromStdString(codec.get<std::string>()));
            }
        }
        if (media.contains("opus")) {
            const auto& opus = media["opus"];
            session.media.sampleRateHz = opus.value("sample_rate_hz", 48000);
            session.media.channels = opus.value("channels", 1);
            session.media.frameDurationMs = opus.value("frame_duration_ms", 20);
            session.media.maxBitrateBps = opus.value("max_bitrate_bps", 64000);
            session.media.dtx = opus.value("dtx", false);
            session.media.fec = opus.value("fec", true);
        }
        session.media.maxParticipants = media.value("max_participants", 0);
    }

    if (document.contains("ice_servers")) {
        for (const auto& item : document["ice_servers"]) {
            ApiIceServer server;
            for (const auto& entry : item.at("urls")) {
                server.urls.append(QString::fromStdString(entry.get<std::string>()));
            }
            if (item.contains("username")) {
                server.username = QString::fromStdString(item["username"].get<std::string>());
            }
            if (item.contains("credential")) {
                server.credential = QString::fromStdString(item["credential"].get<std::string>());
            }
            session.iceServers.append(std::move(server));
        }
    }

    if (document.contains("participants")) {
        for (const auto& item : document["participants"]) {
            ApiVoiceParticipant participant;
            participant.channelId =
                QString::fromStdString(item.at("channel_id").get<std::string>());
            participant.userId = QString::fromStdString(item.at("user_id").get<std::string>());
            if (item.contains("voice_session_id") && item["voice_session_id"].is_string()) {
                participant.sessionId =
                    QString::fromStdString(item["voice_session_id"].get<std::string>());
            }
            participant.selfMute = item.value("self_mute", false);
            participant.selfDeaf = item.value("self_deaf", false);
            participant.serverMute = item.value("server_mute", false);
            participant.serverDeaf = item.value("server_deaf", false);
            participant.selfVideo = item.value("self_video", false);
            participant.selfStream = item.value("self_stream", false);
            session.participants.append(std::move(participant));
        }
    }
    return session;
}

} // namespace

void NestApi::joinVoice(const QUrl& apiBaseUrl, const QString& accessToken,
                        const QString& channelId, bool selfMute, bool selfDeaf,
                        std::function<void(ApiVoiceSession, ApiError)> callback) {
    QUrl url = apiBaseUrl;
    QString path = url.path();
    while (path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    url.setPath(path + QStringLiteral("/channels/") + channelId + QStringLiteral("/voice"));
    QJsonObject body;
    body[QStringLiteral("self_mute")] = selfMute;
    body[QStringLiteral("self_deaf")] = selfDeaf;
    client_.postJson(
        url, QJsonDocument(body).toJson(QJsonDocument::Compact), accessToken.toUtf8(),
        [callback = std::move(callback)](HttpResponse response) mutable {
            if (!response.ok()) {
                callback({}, response.error);
                return;
            }
            try {
                callback(parseVoiceSession(nlohmann::json::parse(response.body.constData())),
                         ApiError{});
            } catch (const std::exception&) {
                ApiError error;
                error.code = QStringLiteral("invalid_response");
                error.message = QStringLiteral("The nest returned an unreadable voice session.");
                callback({}, std::move(error));
            }
        });
}

void NestApi::updateVoice(const QUrl& apiBaseUrl, const QString& accessToken,
                          const QString& channelId, std::optional<bool> selfMute,
                          std::optional<bool> selfDeaf,
                          std::function<void(ApiVoiceSession, ApiError)> callback) {
    QUrl url = apiBaseUrl;
    QString path = url.path();
    while (path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    url.setPath(path + QStringLiteral("/channels/") + channelId + QStringLiteral("/voice"));
    QJsonObject body;
    if (selfMute.has_value()) {
        body[QStringLiteral("self_mute")] = *selfMute;
    }
    if (selfDeaf.has_value()) {
        body[QStringLiteral("self_deaf")] = *selfDeaf;
    }
    client_.patchJson(
        url, QJsonDocument(body).toJson(QJsonDocument::Compact), accessToken.toUtf8(),
        [callback = std::move(callback)](HttpResponse response) mutable {
            if (!response.ok()) {
                callback({}, response.error);
                return;
            }
            try {
                callback(parseVoiceSession(nlohmann::json::parse(response.body.constData())),
                         ApiError{});
            } catch (const std::exception&) {
                ApiError error;
                error.code = QStringLiteral("invalid_response");
                error.message = QStringLiteral("The nest returned an unreadable voice session.");
                callback({}, std::move(error));
            }
        });
}

void NestApi::leaveVoice(const QUrl& apiBaseUrl, const QString& accessToken,
                         const QString& channelId, std::function<void(ApiError)> callback) {
    QUrl url = apiBaseUrl;
    QString path = url.path();
    while (path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    url.setPath(path + QStringLiteral("/channels/") + channelId + QStringLiteral("/voice"));
    client_.deleteResource(
        url, accessToken.toUtf8(), [callback = std::move(callback)](HttpResponse response) mutable {
            callback(response.ok() || response.status == 204 ? ApiError{} : response.error);
        });
}

void NestApi::fetchCommunity(const QUrl& apiBaseUrl, const QString& accessToken,
                             std::function<void(ApiCommunity, ApiError)> callback) {
    auto community = std::make_shared<ApiCommunity>();
    auto error = std::make_shared<ApiError>();

    auto finish = [community, error, callback = std::move(callback)]() mutable {
        callback(std::move(*community), *error);
    };

    fetchAll(
        client_, apiBaseUrl, QStringLiteral("/nest/rooms"), accessToken,
        [this, apiBaseUrl, accessToken, community, error, finish](nlohmann::json items,
                                                                  ApiError failure) mutable {
            if (failure.isError()) {
                *error = failure;
                finish();
                return;
            }
            try {
                for (const auto& item : items) {
                    ApiRoom room;
                    room.id = QString::fromStdString(item.at("id").get<std::string>());
                    room.name = QString::fromStdString(item.at("name").get<std::string>());
                    room.position = item.value("position", 0);
                    community->rooms.append(std::move(room));
                }
            } catch (const std::exception&) {
                error->code = QStringLiteral("invalid_response");
                finish();
                return;
            }

            fetchAll(
                client_, apiBaseUrl, QStringLiteral("/nest/channels"), accessToken,
                [this, apiBaseUrl, accessToken, community, error,
                 finish](nlohmann::json channels, ApiError failure) mutable {
                    if (failure.isError()) {
                        *error = failure;
                        finish();
                        return;
                    }
                    try {
                        for (const auto& item : channels) {
                            ApiChannel channel;
                            channel.id = QString::fromStdString(item.at("id").get<std::string>());
                            channel.roomId =
                                QString::fromStdString(item.at("room_id").get<std::string>());
                            channel.type =
                                QString::fromStdString(item.at("type").get<std::string>());
                            channel.name =
                                QString::fromStdString(item.at("name").get<std::string>());
                            if (item.contains("topic") && item["topic"].is_string()) {
                                channel.topic =
                                    QString::fromStdString(item["topic"].get<std::string>());
                            }
                            channel.position = item.value("position", 0);
                            channel.nsfw = item.value("nsfw", false);
                            channel.slowmodeSeconds = item.value("slowmode_seconds", 0);
                            community->channels.append(std::move(channel));
                        }
                    } catch (const std::exception&) {
                        error->code = QStringLiteral("invalid_response");
                        finish();
                        return;
                    }

                    fetchAll(
                        client_, apiBaseUrl, QStringLiteral("/nest/members"), accessToken,
                        [this, apiBaseUrl, accessToken, community, error,
                         finish](nlohmann::json members, ApiError failure) mutable {
                            if (failure.isError()) {
                                *error = failure;
                                finish();
                                return;
                            }
                            try {
                                for (const auto& item : members) {
                                    const auto& user = item.at("user");
                                    ApiMember member;
                                    member.userId =
                                        QString::fromStdString(user.at("id").get<std::string>());
                                    member.displayName = QString::fromStdString(
                                        user.at("display_name").get<std::string>());
                                    if (item.contains("nickname") && item["nickname"].is_string()) {
                                        member.nickname = QString::fromStdString(
                                            item["nickname"].get<std::string>());
                                    }
                                    for (const auto& role : item.at("roles")) {
                                        member.roleIds.append(
                                            QString::fromStdString(role.get<std::string>()));
                                    }
                                    member.owner = item.value("is_owner", false);
                                    community->members.append(std::move(member));
                                }
                            } catch (const std::exception&) {
                                error->code = QStringLiteral("invalid_response");
                                finish();
                                return;
                            }

                            fetchAll(
                                client_, apiBaseUrl, QStringLiteral("/nest/roles"), accessToken,
                                [community, error, finish](nlohmann::json roles,
                                                           ApiError failure) mutable {
                                    if (failure.isError()) {
                                        *error = failure;
                                        finish();
                                        return;
                                    }
                                    try {
                                        for (const auto& item : roles) {
                                            ApiRole role;
                                            role.id = QString::fromStdString(
                                                item.at("id").get<std::string>());
                                            role.name = QString::fromStdString(
                                                item.at("name").get<std::string>());
                                            if (item.contains("color") &&
                                                item["color"].is_string()) {
                                                role.color = QString::fromStdString(
                                                    item["color"].get<std::string>());
                                            }
                                            const QString permissions = QString::fromStdString(
                                                item.at("permissions").get<std::string>());
                                            role.permissions = permissions.toULongLong();
                                            role.position = item.value("position", 0);
                                            role.hoist = item.value("hoist", false);
                                            role.mentionable = item.value("mentionable", false);
                                            role.isDefault = item.value("is_default", false);
                                            community->roles.append(std::move(role));
                                        }
                                    } catch (const std::exception&) {
                                        error->code = QStringLiteral("invalid_response");
                                    }
                                    finish();
                                });
                        });
                });
        });
}

void NestApi::refreshAuth(const QUrl& apiBaseUrl, const QUrl& origin, const QString& refreshToken,
                          std::function<void(AuthTokens, ApiError)> callback) {
    QJsonObject body;
    body[QStringLiteral("refresh_token")] = refreshToken;
    client_.postJson(mutationUrl(apiBaseUrl, QStringLiteral("/auth/refresh")),
                     QJsonDocument(body).toJson(QJsonDocument::Compact), {},
                     [callback = std::move(callback), origin](HttpResponse response) mutable {
                         if (!response.ok()) {
                             callback({}, response.error);
                             return;
                         }
                         ApiError error;
                         auto tokens = parseTokenPairJson(response.body, origin, &error);
                         if (!tokens.has_value()) {
                             callback({}, std::move(error));
                             return;
                         }
                         callback(std::move(*tokens), ApiError{});
                     });
}

void NestApi::createRoom(const QUrl& apiBaseUrl, const QString& accessToken,
                         const QJsonObject& body, RoomCallback callback) {
    client_.postJson(
        mutationUrl(apiBaseUrl, QStringLiteral("/nest/rooms")),
        QJsonDocument(body).toJson(QJsonDocument::Compact), accessToken.toUtf8(),
        [callback = std::move(callback)](HttpResponse response) mutable {
            if (!response.ok()) {
                callback({}, response.error);
                return;
            }
            try {
                callback(parseRoom(nlohmann::json::parse(response.body.constData())), ApiError{});
            } catch (const std::exception&) {
                ApiError error;
                error.code = QStringLiteral("invalid_response");
                error.message = QStringLiteral("The nest returned an unreadable room.");
                callback({}, std::move(error));
            }
        });
}

void NestApi::updateRoom(const QUrl& apiBaseUrl, const QString& accessToken, const QString& roomId,
                         const QJsonObject& body, RoomCallback callback) {
    client_.patchJson(
        mutationUrl(apiBaseUrl, QStringLiteral("/nest/rooms/") + roomId),
        QJsonDocument(body).toJson(QJsonDocument::Compact), accessToken.toUtf8(),
        [callback = std::move(callback)](HttpResponse response) mutable {
            if (!response.ok()) {
                callback({}, response.error);
                return;
            }
            try {
                callback(parseRoom(nlohmann::json::parse(response.body.constData())), ApiError{});
            } catch (const std::exception&) {
                ApiError error;
                error.code = QStringLiteral("invalid_response");
                error.message = QStringLiteral("The nest returned an unreadable room.");
                callback({}, std::move(error));
            }
        });
}

void NestApi::deleteRoom(const QUrl& apiBaseUrl, const QString& accessToken, const QString& roomId,
                         DoneCallback callback) {
    client_.deleteResource(
        mutationUrl(apiBaseUrl, QStringLiteral("/nest/rooms/") + roomId), accessToken.toUtf8(),
        [callback = std::move(callback)](HttpResponse response) mutable {
            callback(response.ok() || response.status == 204 ? ApiError{} : response.error);
        });
}

void NestApi::createChannel(const QUrl& apiBaseUrl, const QString& accessToken,
                            const QJsonObject& body, ChannelCallback callback) {
    client_.postJson(
        mutationUrl(apiBaseUrl, QStringLiteral("/nest/channels")),
        QJsonDocument(body).toJson(QJsonDocument::Compact), accessToken.toUtf8(),
        [callback = std::move(callback)](HttpResponse response) mutable {
            if (!response.ok()) {
                callback({}, response.error);
                return;
            }
            try {
                callback(parseChannel(nlohmann::json::parse(response.body.constData())),
                         ApiError{});
            } catch (const std::exception&) {
                ApiError error;
                error.code = QStringLiteral("invalid_response");
                error.message = QStringLiteral("The nest returned an unreadable channel.");
                callback({}, std::move(error));
            }
        });
}

void NestApi::updateChannel(const QUrl& apiBaseUrl, const QString& accessToken,
                            const QString& channelId, const QJsonObject& body,
                            ChannelCallback callback) {
    client_.patchJson(
        mutationUrl(apiBaseUrl, QStringLiteral("/nest/channels/") + channelId),
        QJsonDocument(body).toJson(QJsonDocument::Compact), accessToken.toUtf8(),
        [callback = std::move(callback)](HttpResponse response) mutable {
            if (!response.ok()) {
                callback({}, response.error);
                return;
            }
            try {
                callback(parseChannel(nlohmann::json::parse(response.body.constData())),
                         ApiError{});
            } catch (const std::exception&) {
                ApiError error;
                error.code = QStringLiteral("invalid_response");
                error.message = QStringLiteral("The nest returned an unreadable channel.");
                callback({}, std::move(error));
            }
        });
}

void NestApi::deleteChannel(const QUrl& apiBaseUrl, const QString& accessToken,
                            const QString& channelId, DoneCallback callback) {
    client_.deleteResource(
        mutationUrl(apiBaseUrl, QStringLiteral("/nest/channels/") + channelId),
        accessToken.toUtf8(), [callback = std::move(callback)](HttpResponse response) mutable {
            callback(response.ok() || response.status == 204 ? ApiError{} : response.error);
        });
}

void NestApi::createRole(const QUrl& apiBaseUrl, const QString& accessToken,
                         const QJsonObject& body, RoleCallback callback) {
    client_.postJson(
        mutationUrl(apiBaseUrl, QStringLiteral("/nest/roles")),
        QJsonDocument(body).toJson(QJsonDocument::Compact), accessToken.toUtf8(),
        [callback = std::move(callback)](HttpResponse response) mutable {
            if (!response.ok()) {
                callback({}, response.error);
                return;
            }
            try {
                callback(parseRole(nlohmann::json::parse(response.body.constData())), ApiError{});
            } catch (const std::exception&) {
                ApiError error;
                error.code = QStringLiteral("invalid_response");
                error.message = QStringLiteral("The nest returned an unreadable role.");
                callback({}, std::move(error));
            }
        });
}

void NestApi::updateRole(const QUrl& apiBaseUrl, const QString& accessToken, const QString& roleId,
                         const QJsonObject& body, RoleCallback callback) {
    client_.patchJson(
        mutationUrl(apiBaseUrl, QStringLiteral("/nest/roles/") + roleId),
        QJsonDocument(body).toJson(QJsonDocument::Compact), accessToken.toUtf8(),
        [callback = std::move(callback)](HttpResponse response) mutable {
            if (!response.ok()) {
                callback({}, response.error);
                return;
            }
            try {
                callback(parseRole(nlohmann::json::parse(response.body.constData())), ApiError{});
            } catch (const std::exception&) {
                ApiError error;
                error.code = QStringLiteral("invalid_response");
                error.message = QStringLiteral("The nest returned an unreadable role.");
                callback({}, std::move(error));
            }
        });
}

void NestApi::deleteRole(const QUrl& apiBaseUrl, const QString& accessToken, const QString& roleId,
                         DoneCallback callback) {
    client_.deleteResource(
        mutationUrl(apiBaseUrl, QStringLiteral("/nest/roles/") + roleId), accessToken.toUtf8(),
        [callback = std::move(callback)](HttpResponse response) mutable {
            callback(response.ok() || response.status == 204 ? ApiError{} : response.error);
        });
}

} // namespace huginn::api
