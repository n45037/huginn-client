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

#include "core/session/session_controller.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTimer>
#include <QUuid>

#include <algorithm>

namespace huginn::session {
namespace {

constexpr int kOutboxBaseDelayMs = 1000;
constexpr int kOutboxMaximumDelayMs = 60000;
constexpr quint64 kManageChannelsPermission = 1ULL << 3;
constexpr quint64 kManageRolesPermission = 1ULL << 4;
constexpr quint64 kSpeakPermission = 1ULL << 8;
constexpr quint64 kAdministratorPermission = 1ULL << 11;
constexpr const char* kVoiceTransmissionSetting = "voice.transmission_mode";
constexpr const char* kVoiceInputSetting = "voice.input_device";
constexpr const char* kVoiceOutputSetting = "voice.output_device";

QString transmissionModeName(voice::TransmissionMode mode) {
    switch (mode) {
    case voice::TransmissionMode::Continuous:
        return QStringLiteral("continuous");
    case voice::TransmissionMode::VoiceActivity:
        return QStringLiteral("voice_activity");
    case voice::TransmissionMode::PushToTalk:
        return QStringLiteral("push_to_talk");
    }
    return QStringLiteral("continuous");
}

voice::TransmissionMode transmissionModeFromName(const QString& name) {
    if (name == QStringLiteral("voice_activity")) {
        return voice::TransmissionMode::VoiceActivity;
    }
    if (name == QStringLiteral("push_to_talk")) {
        return voice::TransmissionMode::PushToTalk;
    }
    return voice::TransmissionMode::Continuous;
}

QString deviceSettingValue(const voice::VoiceDevice& device) {
    return device.guid.isEmpty() ? device.name : device.guid;
}

int findDeviceIndex(const QVector<model::VoiceDevice>& devices, const QString& value) {
    if (value.isEmpty()) {
        return -1;
    }
    for (int index = 0; index < devices.size(); ++index) {
        if (devices.at(index).guid == value || devices.at(index).name == value) {
            return index;
        }
    }
    return -1;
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

model::CommunityMember memberFromJson(const QJsonObject& data) {
    model::CommunityMember member;
    const QJsonObject user = data.value(QStringLiteral("user")).toObject();
    member.userId = user.isEmpty() ? data.value(QStringLiteral("user_id")).toString()
                                   : user.value(QStringLiteral("id")).toString();
    member.displayName = user.isEmpty() ? data.value(QStringLiteral("display_name")).toString()
                                        : user.value(QStringLiteral("display_name")).toString();
    member.nickname = data.value(QStringLiteral("nickname")).toString();
    const QJsonArray roles = data.value(QStringLiteral("roles")).toArray();
    for (const auto& role : roles) {
        if (role.isString()) {
            member.roleIds.append(role.toString());
        }
    }
    member.owner = data.value(QStringLiteral("is_owner")).toBool();
    const QString presence = data.value(QStringLiteral("presence")).toString();
    if (!presence.isEmpty()) {
        member.presence = presence;
    }
    return member;
}

model::CommunityRole roleFromJson(const QJsonObject& data) {
    model::CommunityRole role;
    role.id = data.value(QStringLiteral("id")).toString();
    role.name = data.value(QStringLiteral("name")).toString();
    role.color = data.value(QStringLiteral("color")).toString();
    const QJsonValue permissions = data.value(QStringLiteral("permissions"));
    role.permissions = permissions.isString() ? permissions.toString().toULongLong()
                                              : static_cast<quint64>(permissions.toDouble());
    role.position = data.value(QStringLiteral("position")).toInt();
    role.hoist = data.value(QStringLiteral("hoist")).toBool();
    role.mentionable = data.value(QStringLiteral("mentionable")).toBool();
    role.isDefault = data.value(QStringLiteral("is_default")).toBool();
    return role;
}

QJsonObject memberToJson(const model::CommunityMember& member, bool includePresence = false) {
    QJsonObject user;
    user[QStringLiteral("id")] = member.userId;
    user[QStringLiteral("display_name")] = member.displayName;
    QJsonObject object;
    object[QStringLiteral("user")] = user;
    object[QStringLiteral("nickname")] =
        member.nickname.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(member.nickname);
    object[QStringLiteral("roles")] = QJsonArray::fromStringList(member.roleIds);
    object[QStringLiteral("is_owner")] = member.owner;
    if (includePresence) {
        object[QStringLiteral("presence")] = member.presence;
    }
    return object;
}

QJsonObject roleToJson(const model::CommunityRole& role) {
    QJsonObject object;
    object[QStringLiteral("id")] = role.id;
    object[QStringLiteral("name")] = role.name;
    object[QStringLiteral("color")] =
        role.color.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(role.color);
    object[QStringLiteral("permissions")] = QString::number(role.permissions);
    object[QStringLiteral("position")] = role.position;
    object[QStringLiteral("hoist")] = role.hoist;
    object[QStringLiteral("mentionable")] = role.mentionable;
    object[QStringLiteral("is_default")] = role.isDefault;
    return object;
}

QJsonObject roomToJson(const api::ApiRoom& room) {
    QJsonObject object;
    object[QStringLiteral("id")] = room.id;
    object[QStringLiteral("name")] = room.name;
    object[QStringLiteral("position")] = room.position;
    return object;
}

QJsonObject channelToJson(const api::ApiChannel& channel) {
    QJsonObject object;
    object[QStringLiteral("id")] = channel.id;
    object[QStringLiteral("room_id")] = channel.roomId;
    object[QStringLiteral("type")] = channel.type;
    object[QStringLiteral("name")] = channel.name;
    object[QStringLiteral("topic")] = channel.topic;
    object[QStringLiteral("position")] = channel.position;
    object[QStringLiteral("nsfw")] = channel.nsfw;
    object[QStringLiteral("slowmode_seconds")] = channel.slowmodeSeconds;
    return object;
}

QJsonObject roleToJson(const api::ApiRole& role) {
    QJsonObject object;
    object[QStringLiteral("id")] = role.id;
    object[QStringLiteral("name")] = role.name;
    object[QStringLiteral("color")] =
        role.color.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(role.color);
    object[QStringLiteral("permissions")] = QString::number(role.permissions);
    object[QStringLiteral("position")] = role.position;
    object[QStringLiteral("hoist")] = role.hoist;
    object[QStringLiteral("mentionable")] = role.mentionable;
    object[QStringLiteral("is_default")] = role.isDefault;
    return object;
}

} // namespace

SessionController::SessionController(QString dataDir, QObject* parent)
    : QObject(parent), dataDir_(std::move(dataDir)), nestApi_(http_),
      outboxTimer_(new QTimer(this)), tokenRefreshTimer_(new QTimer(this)) {
    qRegisterMetaType<model::ConnectionState>("huginn::model::ConnectionState");
    qRegisterMetaType<model::CommunityState>("huginn::model::CommunityState");
    qRegisterMetaType<model::ChatMessage>("huginn::model::ChatMessage");
    qRegisterMetaType<QVector<model::ChatMessage>>("QVector<huginn::model::ChatMessage>");
    qRegisterMetaType<api::ApiVoiceSession>("huginn::api::ApiVoiceSession");
    qRegisterMetaType<api::AuthTokens>("huginn::api::AuthTokens");
    qRegisterMetaType<model::Bookmark>("huginn::model::Bookmark");
    qRegisterMetaType<model::BookmarkList>("huginn::model::BookmarkList");
    qRegisterMetaType<model::VoiceRoster>("huginn::model::VoiceRoster");
    qRegisterMetaType<model::VoiceDevice>("huginn::model::VoiceDevice");
    qRegisterMetaType<QVector<model::VoiceDevice>>("QVector<huginn::voice::VoiceDevice>");
    qRegisterMetaType<model::TransmissionMode>("huginn::model::TransmissionMode");
    outboxTimer_->setSingleShot(true);
    connect(outboxTimer_, &QTimer::timeout, this, &SessionController::flushOutbox);
    tokenRefreshTimer_->setSingleShot(true);
    connect(tokenRefreshTimer_, &QTimer::timeout, this, [this] {
        refreshTokens([this](bool refreshed) {
            const bool refreshUsable =
                !tokens_.refreshExpiresAt.isValid() ||
                tokens_.refreshExpiresAt.toUTC() > QDateTime::currentDateTimeUtc();
            if (!refreshed && started_ && refreshUsable && tokens_.refreshToken.size() >= 16) {
                tokenRefreshTimer_->start(60000);
            }
        });
    });

    connect(&gateway_, &gateway::GatewayClient::diagnostic, this, &SessionController::diagnostic);
    connect(&gateway_, &gateway::GatewayClient::stateChanged, this,
            [this](model::ConnectionState state) {
                emit stateChanged(state);
                if (state == model::ConnectionState::Online) {
                    flushOutbox();
                    // Run after the READY handlers so a fresh connection can
                    // finish its resync before the voice restore picks a role.
                    QTimer::singleShot(0, this, [this] { restoreVoiceIfNeeded(); });
                } else if (voiceSession_.has_value()) {
                    voiceRestore_ = VoiceRestore{voiceSession_->channelId, voiceSession_->selfMute,
                                                 voiceSession_->selfDeaf};
                    stopVoicePeer();
                    voiceSession_.reset();
                    clearVoiceRosters();
                    emit voiceLeft();
                }
            });
    connect(&gateway_, &gateway::GatewayClient::reconnecting, this,
            &SessionController::reconnecting);
    connect(&gateway_, &gateway::GatewayClient::dispatch, this,
            [this](qint64 sequence, const QString& event, const QJsonObject& data) {
                persistDispatch(sequence, event, data);
            });
    connect(&gateway_, &gateway::GatewayClient::resyncRequired, this, [this] {
        QString error;
        if (database_.isOpen() && !database_.clearNestData(discovery_.nestId, &error)) {
            emit errorOccurred(error);
            return;
        }
        communityResyncing_ = true;
        community_ = {};
        emit communityChanged(community_);
        emitManagementPermissions();
        emit resyncRequired();
        syncCommunity(true, [this] {
            communityResyncing_ = false;
            restoreVoiceIfNeeded();
        });
    });
    connect(&gateway_, &gateway::GatewayClient::voiceSignalReceived, this,
            [this](const QJsonObject& data) {
                if (!voiceSession_.has_value() ||
                    data.value(QStringLiteral("voice_session_id")).toString() !=
                        voiceSession_->sessionId) {
                    return;
                }
                handleVoiceSignal(data);
                emit voiceSignalReceived(data);
            });
    connect(&gateway_, &gateway::GatewayClient::authRejected, this, [this](const QString& reason) {
        refreshTokens([this, reason](bool refreshed) {
            if (!started_) {
                return;
            }
            if (refreshed) {
                gateway_.start(discovery_, tokens_);
                return;
            }
            emit errorOccurred(reason.isEmpty() ? QStringLiteral("The session is no longer valid.")
                                                : reason);
        });
    });
    connect(&gateway_, &gateway::GatewayClient::fatal, this, &SessionController::errorOccurred);
}

SessionController::~SessionController() {
    stop();
}

bool SessionController::cacheOpen() const {
    return database_.isOpen();
}

bool SessionController::ensureCacheOpen() {
    if (database_.isOpen()) {
        return true;
    }
    QDir().mkpath(dataDir_);
    QString error;
    if (!database_.open(dataDir_ + QStringLiteral("/cache.sqlite"), &error)) {
        emit errorOccurred(error);
        return false;
    }
    return true;
}

model::ConnectionState SessionController::state() const {
    return gateway_.state();
}

void SessionController::start(const api::NestDiscovery& discovery, const api::AuthTokens& tokens) {
    stop();
    discovery_ = discovery;
    tokens_ = tokens;
    nestUrl_ = discovery.origin.toString();

    if (!ensureCacheOpen()) {
        return;
    }
    QString error;
    transmissionMode_ = transmissionModeFromName(database_.setting(
        QString::fromLatin1(kVoiceTransmissionSetting), QStringLiteral("continuous")));
    emit voicePreferencesLoaded(transmissionMode_);

    store::NestRecord nest;
    nest.url = nestUrl_;
    nest.nestId = discovery.nestId;
    nest.name = discovery.nestName;
    nest.apiMajor = discovery.apiMajor;
    nest.gatewayVersion = discovery.gatewayVersion;
    QJsonObject features;
    for (auto it = discovery.features.constBegin(); it != discovery.features.constEnd(); ++it) {
        features.insert(it.key(), it.value());
    }
    nest.featuresJson = QJsonDocument(features).toJson(QJsonDocument::Compact);
    nest.lastSeenAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    if (!database_.saveNest(nest, &error)) {
        emit errorOccurred(error);
    }
    store::BookmarkRecord bookmark;
    bookmark.url = nestUrl_;
    bookmark.displayName = discovery.nestName;
    bookmark.lastConnectedAt = nest.lastSeenAt;
    if (!database_.saveBookmark(bookmark, &error)) {
        emit errorOccurred(error);
    }

    loadCachedCommunity();
    emit communityChanged(community_);
    emitManagementPermissions();
    started_ = true;
    gateway_.setAutoAck(false);
    gateway_.start(discovery_, tokens_);
    scheduleTokenRefresh();
}

void SessionController::relocateTo(QThread* thread) {
    gateway_.moveToThread(thread);
    http_.moveToThread(thread);
    QObject::moveToThread(thread);
}

void SessionController::stop() {
    if (!started_ && !database_.isOpen()) {
        return;
    }
    started_ = false;
    communityResyncing_ = false;
    stopMicrophoneTest();
    voiceRestore_.reset();
    stopVoicePeer();
    voiceSession_.reset();
    clearVoiceRosters();
    gateway_.stop();
    outboxTimer_->stop();
    tokenRefreshTimer_->stop();
    tokenRefreshInFlight_ = false;
    tokenRefreshWaiters_.clear();
    lastTokenRefreshAttempt_ = QDateTime();
    outboxBusy_ = false;
    database_.close();
    voiceEngine_.reset();
    devicesApplied_ = false;
    selectedInputIndex_ = -1;
    selectedOutputIndex_ = -1;
    emitManagementPermissions();
}

void SessionController::scheduleTokenRefresh() {
    tokenRefreshTimer_->stop();
    if (!started_ || tokens_.refreshToken.isEmpty() || !tokens_.accessExpiresAt.isValid()) {
        return;
    }
    if (tokens_.refreshExpiresAt.isValid() &&
        tokens_.refreshExpiresAt.toUTC() <= QDateTime::currentDateTimeUtc()) {
        return;
    }
    const QDateTime expires = tokens_.accessExpiresAt.toUTC();
    const qint64 remainingMs = QDateTime::currentDateTimeUtc().msecsTo(expires);
    // Refresh one minute before expiry. Very short-lived tokens refresh at
    // half their lifetime instead, so the timer never hot-loops against a
    // nest that issues second-scale access tokens.
    const qint64 leadMs = remainingMs >= 120000 ? remainingMs - 60000 : remainingMs / 2;
    tokenRefreshTimer_->start(
        static_cast<int>(std::clamp<qint64>(leadMs, 1000, 24LL * 60 * 60 * 1000)));
}

void SessionController::refreshTokens(std::function<void(bool)> done) {
    if (!started_ || tokens_.refreshToken.isEmpty() || discovery_.apiBaseUrl.isEmpty()) {
        done(false);
        return;
    }
    if (tokens_.refreshExpiresAt.isValid() &&
        tokens_.refreshExpiresAt.toUTC() <= QDateTime::currentDateTimeUtc()) {
        done(false);
        return;
    }
    if (tokenRefreshInFlight_) {
        tokenRefreshWaiters_.append(std::move(done));
        return;
    }
    tokenRefreshInFlight_ = true;
    lastTokenRefreshAttempt_ = QDateTime::currentDateTimeUtc();
    const QUrl origin = tokens_.origin.isValid() ? tokens_.origin : discovery_.origin;
    nestApi_.refreshAuth(
        discovery_.apiBaseUrl, origin, tokens_.refreshToken,
        [this, done = std::move(done), origin](api::AuthTokens refreshed,
                                               api::ApiError error) mutable {
            tokenRefreshInFlight_ = false;
            bool ok = !error.isError();
            if (ok) {
                refreshed.origin = origin;
                refreshed.publicKey = tokens_.publicKey;
                if (refreshed.displayName.isEmpty()) {
                    refreshed.displayName = tokens_.displayName;
                }
                tokens_ = std::move(refreshed);
                gateway_.updateTokens(tokens_);
                scheduleTokenRefresh();
                emit tokensRefreshed(tokens_);
            } else {
                const QString message =
                    error.message.isEmpty()
                        ? QStringLiteral("The session could not be renewed. Reconnect to continue.")
                        : error.message;
                emit errorOccurred(message);
                const bool refreshUsable =
                    !tokens_.refreshExpiresAt.isValid() ||
                    tokens_.refreshExpiresAt.toUTC() > QDateTime::currentDateTimeUtc();
                if (!tokenRefreshTimer_->isActive() && refreshUsable &&
                    tokens_.refreshToken.size() >= 16) {
                    tokenRefreshTimer_->start(60000);
                }
            }
            auto waiters = std::move(tokenRefreshWaiters_);
            tokenRefreshWaiters_.clear();
            done(ok);
            for (auto& waiter : waiters) {
                waiter(ok);
            }
        });
}

bool SessionController::retryAfterUnauthorized(const api::ApiError& error,
                                               std::function<void()> retry) {
    if (error.status != 401) {
        return false;
    }
    // Only an expired access token is refreshed. A revoked session or an
    // unknown 401 must reach the user instead of burning the refresh token.
    if (!error.code.isEmpty() && error.code != QStringLiteral("token_expired")) {
        return false;
    }
    refreshTokens([this, retry = std::move(retry)](bool refreshed) {
        if (refreshed) {
            retry();
        } else {
            emit errorOccurred(
                QStringLiteral("The nest rejected the renewed session. Reconnect to continue."));
        }
    });
    return true;
}

void SessionController::persistDispatch(qint64 sequence, const QString& event,
                                        const QJsonObject& data) {
    if (!database_.isOpen()) {
        return;
    }

    QString error;
    if (event == QStringLiteral("message.create") || event == QStringLiteral("message.update")) {
        store::MessageRecord message;
        message.channelId = data.value(QStringLiteral("channel_id")).toString();
        message.messageId = data.value(QStringLiteral("id")).toString();
        message.authorId =
            data.value(QStringLiteral("author")).toObject().value(QStringLiteral("id")).toString();
        message.createdAt = data.value(QStringLiteral("created_at")).toString();
        message.editedAt = data.value(QStringLiteral("edited_at")).toString();
        message.canonicalJson = QJsonDocument(data).toJson(QJsonDocument::Compact);
        if (!message.channelId.isEmpty() && !message.messageId.isEmpty() &&
            database_.saveMessage(message, &error)) {
            database_.updateNestSequence(nestUrl_, sequence);
            gateway_.acknowledge(sequence);
            emit messageCached(sequence, message.channelId, message.messageId);
            auto chat = model::ChatModel::fromJson(message.canonicalJson);
            chat.mentionedMe =
                chat.mentionEveryone || chat.mentionedUserIds.contains(tokens_.userId);
            if (!chat.id.isEmpty()) {
                emit messageAppended(chat);
            }
            return;
        }
    } else if (event == QStringLiteral("room.create") || event == QStringLiteral("room.update")) {
        applyRoomEvent(event, data.value(QStringLiteral("id")).toString(), data);
        gateway_.acknowledge(sequence);
        return;
    } else if (event == QStringLiteral("room.delete")) {
        applyRoomEvent(event, data.value(QStringLiteral("room_id")).toString(), data);
        gateway_.acknowledge(sequence);
        return;
    } else if (event == QStringLiteral("channel.create") ||
               event == QStringLiteral("channel.update")) {
        applyChannelEvent(event, data.value(QStringLiteral("id")).toString(), data);
        gateway_.acknowledge(sequence);
        return;
    } else if (event == QStringLiteral("channel.delete")) {
        applyChannelEvent(event, data.value(QStringLiteral("channel_id")).toString(), data);
        gateway_.acknowledge(sequence);
        return;
    } else if (event == QStringLiteral("member.add") || event == QStringLiteral("member.update")) {
        const QString userId =
            data.value(QStringLiteral("user")).toObject().value(QStringLiteral("id")).toString();
        applyMemberEvent(event, userId, data);
        database_.updateNestSequence(nestUrl_, sequence, &error);
        gateway_.acknowledge(sequence);
        return;
    } else if (event == QStringLiteral("member.remove")) {
        applyMemberEvent(event, data.value(QStringLiteral("user_id")).toString(), data);
        database_.updateNestSequence(nestUrl_, sequence, &error);
        gateway_.acknowledge(sequence);
        return;
    } else if (event == QStringLiteral("role.create") || event == QStringLiteral("role.update")) {
        applyRoleEvent(event, data.value(QStringLiteral("id")).toString(), data);
        database_.updateNestSequence(nestUrl_, sequence, &error);
        gateway_.acknowledge(sequence);
        return;
    } else if (event == QStringLiteral("role.delete")) {
        applyRoleEvent(event, data.value(QStringLiteral("role_id")).toString(), data);
        database_.updateNestSequence(nestUrl_, sequence, &error);
        gateway_.acknowledge(sequence);
        return;
    } else if (event == QStringLiteral("presence.update")) {
        applyPresenceEvent(data.value(QStringLiteral("user_id")).toString(),
                           data.value(QStringLiteral("status")).toString());
        database_.updateNestSequence(nestUrl_, sequence, &error);
        gateway_.acknowledge(sequence);
        return;
    } else if (event == QStringLiteral("voice.state")) {
        applyVoiceState(data);
        database_.updateNestSequence(nestUrl_, sequence, &error);
        gateway_.acknowledge(sequence);
        return;
    } else if (event == QStringLiteral("voice.speaking")) {
        applyVoiceSpeaking(data);
        database_.updateNestSequence(nestUrl_, sequence, &error);
        gateway_.acknowledge(sequence);
        return;
    } else if (event == QStringLiteral("message.delete")) {
        const QString channelId = data.value(QStringLiteral("channel_id")).toString();
        const QString messageId = data.value(QStringLiteral("message_id")).toString();
        if (!channelId.isEmpty() && !messageId.isEmpty() &&
            database_.deleteMessage(channelId, messageId, &error)) {
            database_.updateNestSequence(nestUrl_, sequence);
            gateway_.acknowledge(sequence);
            emit messageCached(sequence, channelId, messageId);
            return;
        }
    } else {
        database_.updateNestSequence(nestUrl_, sequence, &error);
        gateway_.acknowledge(sequence);
        return;
    }

    if (!error.isEmpty()) {
        emit errorOccurred(error);
    }
    // Do not acknowledge an event that could not be persisted. The resume
    // point stays behind and C07's reconnect path can refetch.
}

QString SessionController::enqueueMessage(const QString& channelId, const QString& content,
                                          QString* error) {
    if (channelId.isEmpty() || content.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("a message needs a channel and content");
        }
        return {};
    }
    const QString nonce =
        QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-'));
    QJsonObject request;
    request[QStringLiteral("content")] = content;
    request[QStringLiteral("nonce")] = nonce;

    store::OutboxRecord entry;
    entry.nonce = nonce;
    entry.channelId = channelId;
    entry.requestJson = QJsonDocument(request).toJson(QJsonDocument::Compact);
    entry.nextRetryAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    if (!database_.enqueueOutbox(entry, error)) {
        return {};
    }
    flushOutbox();
    return nonce;
}

void SessionController::loadChannel(const QString& channelId) {
    loadChannel(channelId, true);
}

void SessionController::loadChannel(const QString& channelId, bool allowTokenRetry) {
    if (channelId.isEmpty()) {
        return;
    }
    QVector<model::ChatMessage> cached;
    if (database_.isOpen()) {
        for (const auto& record : database_.messages(channelId, 100)) {
            const auto message = model::ChatModel::fromJson(record.canonicalJson);
            if (!message.id.isEmpty()) {
                cached.append(message);
            }
        }
        emit draftLoaded(channelId, database_.draft(channelId));
    }
    emit messagesLoaded(channelId, cached);

    if (gateway_.state() != model::ConnectionState::Online) {
        return;
    }
    nestApi_.fetchMessages(
        discovery_.apiBaseUrl, tokens_.accessToken, channelId, 50,
        [this, channelId, allowTokenRetry](QVector<api::ApiMessage> messages, api::ApiError error) {
            if (error.isError()) {
                if (allowTokenRetry && retryAfterUnauthorized(error, [this, channelId] {
                        loadChannel(channelId, false);
                    })) {
                    return;
                }
                emit errorOccurred(error.message.isEmpty()
                                       ? QStringLiteral("The messages could not be loaded.")
                                       : error.message);
                return;
            }
            QVector<model::ChatMessage> result;
            result.reserve(messages.size());
            for (const auto& message : messages) {
                store::MessageRecord record;
                record.channelId = message.channelId;
                record.messageId = message.id;
                record.authorId = message.authorId;
                record.createdAt = message.createdAt;
                record.editedAt = message.editedAt;
                QJsonObject author;
                author[QStringLiteral("id")] = message.authorId;
                author[QStringLiteral("display_name")] = message.authorName;
                QJsonObject object;
                object[QStringLiteral("id")] = message.id;
                object[QStringLiteral("channel_id")] = message.channelId;
                object[QStringLiteral("author")] = author;
                object[QStringLiteral("content")] = message.content;
                object[QStringLiteral("created_at")] = message.createdAt;
                object[QStringLiteral("edited_at")] =
                    message.editedAt.isEmpty() ? QJsonValue::Null : QJsonValue(message.editedAt);
                record.canonicalJson = QJsonDocument(object).toJson(QJsonDocument::Compact);
                if (database_.isOpen()) {
                    database_.saveMessage(record);
                }
                const auto chat = model::ChatModel::fromJson(record.canonicalJson);
                if (!chat.id.isEmpty()) {
                    result.append(chat);
                }
            }
            emit messagesLoaded(channelId, result);
        });
}

void SessionController::sendMessage(const QString& channelId, const QString& content) {
    QString error;
    if (enqueueMessage(channelId, content, &error).isEmpty() && !error.isEmpty()) {
        emit errorOccurred(error);
    }
}

void SessionController::saveDraft(const QString& channelId, const QString& text) {
    if (!database_.isOpen() || channelId.isEmpty()) {
        return;
    }
    QString error;
    database_.saveDraft(channelId, text, &error);
    if (!error.isEmpty()) {
        emit errorOccurred(error);
    }
}

void SessionController::joinVoice(const QString& channelId, bool selfMute, bool selfDeaf) {
    if (channelId.isEmpty()) {
        return;
    }
    if (!discovery_.feature(QStringLiteral("voice"))) {
        emit errorOccurred(QStringLiteral("Voice is not available on this nest."));
        return;
    }
    if (voiceSession_.has_value() && voiceSession_->channelId == channelId) {
        return;
    }
    leaveVoice();
    const auto self = std::find_if(community_.members.cbegin(), community_.members.cend(),
                                   [this](const model::CommunityMember& candidate) {
                                       return candidate.userId == tokens_.userId;
                                   });
    if (self != community_.members.cend() && !community_.roles.isEmpty()) {
        performVoiceJoin(channelId, selfMute, selfDeaf, true);
        return;
    }
    // Refresh the member directory and roles before the first peer is built.
    // A stale cache must not decide `SPEAK` for the whole session.
    syncCommunity(true, [this, channelId, selfMute, selfDeaf] {
        if (!started_) {
            return;
        }
        performVoiceJoin(channelId, selfMute, selfDeaf, true);
    });
}

void SessionController::performVoiceJoin(const QString& channelId, bool selfMute, bool selfDeaf,
                                         bool allowTokenRetry) {
    if (!started_) {
        return;
    }
    nestApi_.joinVoice(
        discovery_.apiBaseUrl, tokens_.accessToken, channelId, selfMute, selfDeaf,
        [this, channelId, selfMute, selfDeaf, allowTokenRetry](api::ApiVoiceSession session,
                                                               api::ApiError error) {
            if (error.isError()) {
                if (allowTokenRetry &&
                    retryAfterUnauthorized(error, [this, channelId, selfMute, selfDeaf] {
                        performVoiceJoin(channelId, selfMute, selfDeaf, false);
                    })) {
                    return;
                }
                if (!voiceSession_.has_value()) {
                    emit errorOccurred(error.message.isEmpty()
                                           ? QStringLiteral("Could not join the voice channel.")
                                           : error.message);
                }
                return;
            }
            if (!session.media.audioCodecs.contains(QStringLiteral("opus"))) {
                nestApi_.leaveVoice(discovery_.apiBaseUrl, tokens_.accessToken, session.channelId,
                                    [](api::ApiError) {});
                emit errorOccurred(
                    QStringLiteral("The nest did not offer a supported audio codec."));
                return;
            }
            if (session.media.sampleRateHz != 48000 || session.media.frameDurationMs != 20) {
                // libwebrtc's public factory API fixes the Opus
                // frame duration at 20 ms. Do not publish a
                // stream the nest did not ask for.
                nestApi_.leaveVoice(discovery_.apiBaseUrl, tokens_.accessToken, session.channelId,
                                    [](api::ApiError) {});
                emit errorOccurred(
                    QStringLiteral("The nest requested an unsupported Opus configuration."));
                return;
            }
            voiceSession_ = std::move(session);
            seedVoiceRoster(*voiceSession_);
            emit voiceJoined(*voiceSession_);
            startVoicePeer();
        });
}

void SessionController::leaveVoice() {
    voiceRestore_.reset();
    if (!voiceSession_.has_value()) {
        return;
    }
    const QString channelId = voiceSession_->channelId;
    nestApi_.leaveVoice(discovery_.apiBaseUrl, tokens_.accessToken, channelId,
                        [](api::ApiError) {});
    stopVoicePeer();
    voiceSession_.reset();
    clearVoiceRosters();
    emit voiceLeft();
}

void SessionController::setSelfMuted(bool muted) {
    updateSelfVoiceState(muted, std::nullopt);
}

void SessionController::setSelfDeafened(bool deafened) {
    updateSelfVoiceState(std::nullopt, deafened);
}

void SessionController::setTransmissionMode(model::TransmissionMode mode) {
    transmissionMode_ = mode;
    if (database_.isOpen()) {
        database_.setSetting(QString::fromLatin1(kVoiceTransmissionSetting),
                             transmissionModeName(mode));
    }
    if (voicePeer_) {
        voicePeer_->setTransmissionMode(mode);
    }
}

void SessionController::setPushToTalkActive(bool active) {
    pushToTalkActive_ = active;
    if (voicePeer_) {
        voicePeer_->setPushToTalkActive(active);
    }
}

QVector<model::VoiceDevice> SessionController::inputDevices() {
    auto* engine = voiceEngine();
    return engine != nullptr ? engine->inputDevices() : QVector<model::VoiceDevice>{};
}

QVector<model::VoiceDevice> SessionController::outputDevices() {
    auto* engine = voiceEngine();
    return engine != nullptr ? engine->outputDevices() : QVector<model::VoiceDevice>{};
}

bool SessionController::selectInputDevice(int index) {
    auto* engine = voiceEngine();
    if (engine == nullptr || !engine->selectInputDevice(index)) {
        return false;
    }
    selectedInputIndex_ = index;
    const auto devices = engine->inputDevices();
    if (index >= 0 && index < devices.size() && database_.isOpen()) {
        database_.setSetting(QString::fromLatin1(kVoiceInputSetting),
                             deviceSettingValue(devices.at(index)));
    }
    return true;
}

bool SessionController::selectOutputDevice(int index) {
    auto* engine = voiceEngine();
    if (engine == nullptr || !engine->selectOutputDevice(index)) {
        return false;
    }
    selectedOutputIndex_ = index;
    const auto devices = engine->outputDevices();
    if (index >= 0 && index < devices.size() && database_.isOpen()) {
        database_.setSetting(QString::fromLatin1(kVoiceOutputSetting),
                             deviceSettingValue(devices.at(index)));
    }
    return true;
}

void SessionController::setInputDevice(int index) {
    if (!selectInputDevice(index)) {
        emit errorOccurred(QStringLiteral("The input device could not be selected."));
    }
}

void SessionController::setOutputDevice(int index) {
    if (!selectOutputDevice(index)) {
        emit errorOccurred(QStringLiteral("The output device could not be selected."));
    }
}

void SessionController::requestVoiceDevices() {
    auto* engine = voiceEngine();
    if (engine == nullptr) {
        emit voiceAudioSettingsLoaded({}, {}, selectedInputIndex_, selectedOutputIndex_,
                                      transmissionMode_);
        return;
    }
    const auto inputs = engine->inputDevices();
    const auto outputs = engine->outputDevices();
    if (devicesApplied_) {
        selectedInputIndex_ = findDeviceIndex(
            inputs, database_.isOpen() ? database_.setting(QString::fromLatin1(kVoiceInputSetting))
                                       : QString());
        selectedOutputIndex_ = findDeviceIndex(
            outputs, database_.isOpen()
                         ? database_.setting(QString::fromLatin1(kVoiceOutputSetting))
                         : QString());
    }
    emit voiceAudioSettingsLoaded(inputs, outputs, selectedInputIndex_, selectedOutputIndex_,
                                  transmissionMode_);
}

void SessionController::startMicrophoneTest() {
    if (voiceSession_.has_value()) {
        emit errorOccurred(QStringLiteral("Leave voice before testing the microphone."));
        return;
    }
    stopMicrophoneTest();
    auto* engine = voiceEngine();
    if (engine == nullptr || !engine->available()) {
        emit errorOccurred(QStringLiteral("Voice is not available in this build."));
        return;
    }
    auto test = engine->createMicrophoneTest(
        [this](double level) {
            QMetaObject::invokeMethod(
                this, [this, level] { emit microphoneLevel(level); }, Qt::QueuedConnection);
        },
        [this](const QString& message) {
            QMetaObject::invokeMethod(
                this, [this, message] { emit errorOccurred(message); }, Qt::QueuedConnection);
        });
    if (!test) {
        emit errorOccurred(QStringLiteral("The microphone test could not be created."));
        return;
    }
    microphoneTest_ = std::move(test);
    if (!microphoneTest_->start()) {
        microphoneTest_.reset();
    }
}

void SessionController::stopMicrophoneTest() {
    if (microphoneTest_) {
        microphoneTest_->stop();
        microphoneTest_.reset();
    }
}

voice::VoiceEngine* SessionController::voiceEngine() {
    if (!voiceEngine_) {
        voiceEngine_ = voice::create_voice_engine();
        applySavedDevices();
    }
    return voiceEngine_.get();
}

void SessionController::applySavedDevices() {
    if (devicesApplied_ || voiceEngine_ == nullptr || !voiceEngine_->available()) {
        return;
    }
    devicesApplied_ = true;
    const auto inputs = voiceEngine_->inputDevices();
    const auto outputs = voiceEngine_->outputDevices();
    const QString inputValue =
        database_.isOpen() ? database_.setting(QString::fromLatin1(kVoiceInputSetting)) : QString();
    const QString outputValue = database_.isOpen()
                                    ? database_.setting(QString::fromLatin1(kVoiceOutputSetting))
                                    : QString();
    selectedInputIndex_ = findDeviceIndex(inputs, inputValue);
    selectedOutputIndex_ = findDeviceIndex(outputs, outputValue);
    if (selectedInputIndex_ >= 0) {
        voiceEngine_->selectInputDevice(selectedInputIndex_);
    }
    if (selectedOutputIndex_ >= 0) {
        voiceEngine_->selectOutputDevice(selectedOutputIndex_);
    }
}

void SessionController::startVoicePeer() {
    if (!voiceSession_.has_value() || voicePeer_ != nullptr) {
        return;
    }
    auto* engine = voiceEngine();
    if (engine == nullptr || !engine->available()) {
        emit errorOccurred(QStringLiteral("Voice is not available in this build."));
        return;
    }
    voice::VoicePeerConfig config;
    config.polite = voiceSession_->polite;
    config.canSpeak = canSpeak();
    config.selfMute = voiceSession_->selfMute;
    config.selfDeaf = voiceSession_->selfDeaf;
    config.serverMute = voiceSession_->serverMute;
    config.serverDeaf = voiceSession_->serverDeaf;
    config.transmissionMode = transmissionMode_;
    for (const auto& server : voiceSession_->iceServers) {
        config.iceUrls.append(server.urls);
        if (config.iceUsername.isEmpty() && !server.username.isEmpty()) {
            config.iceUsername = server.username;
            config.iceCredential = server.credential;
        }
    }
    config.maxBitrateBps = voiceSession_->media.maxBitrateBps;
    config.dtx = voiceSession_->media.dtx;
    config.fec = voiceSession_->media.fec;
    config.frameDurationMs = voiceSession_->media.frameDurationMs;

    voice::VoicePeerCallbacks callbacks;
    callbacks.localDescription = [this](const QString& type, const QString& negotiationId,
                                        const QString& sdp) {
        QMetaObject::invokeMethod(
            this,
            [this, type, negotiationId, sdp] {
                if (!voiceSession_.has_value()) {
                    return;
                }
                QJsonObject data;
                data[QStringLiteral("voice_session_id")] = voiceSession_->sessionId;
                data[QStringLiteral("type")] = type;
                data[QStringLiteral("negotiation_id")] = negotiationId;
                data[QStringLiteral("sdp")] = sdp;
                gateway_.sendVoiceSignal(data);
            },
            Qt::QueuedConnection);
    };
    callbacks.localCandidate = [this](const QString& negotiationId, const QJsonValue& candidate) {
        QMetaObject::invokeMethod(
            this,
            [this, negotiationId, candidate] {
                if (!voiceSession_.has_value()) {
                    return;
                }
                QJsonObject data;
                data[QStringLiteral("voice_session_id")] = voiceSession_->sessionId;
                data[QStringLiteral("type")] = QStringLiteral("ice");
                data[QStringLiteral("negotiation_id")] = negotiationId;
                data[QStringLiteral("candidate")] = candidate;
                gateway_.sendVoiceSignal(data);
            },
            Qt::QueuedConnection);
    };
    callbacks.error = [this](bool fatal, const QString& message) {
        QMetaObject::invokeMethod(
            this,
            [this, fatal, message] {
                emit errorOccurred(message);
                if (fatal) {
                    leaveVoice();
                }
            },
            Qt::QueuedConnection);
    };
    voicePeer_ = engine->createPeer(config, std::move(callbacks));
    if (!voicePeer_) {
        emit errorOccurred(QStringLiteral("The media peer could not be created."));
        return;
    }
    voicePeer_->setMicrophoneLevelCallback([this](double level) {
        QMetaObject::invokeMethod(
            this, [this, level] { emit microphoneLevel(level); }, Qt::QueuedConnection);
    });
    applyVoiceGates();
    voicePeer_->start();
}

void SessionController::stopVoicePeer() {
    if (voicePeer_) {
        voicePeer_->close();
        voicePeer_.reset();
    }
}

void SessionController::restoreVoiceIfNeeded() {
    if (!started_ || !voiceRestore_.has_value() || voiceSession_.has_value()) {
        return;
    }
    if (communityResyncing_) {
        // Wait for the community resync: the member roles decide `SPEAK`.
        return;
    }
    if (!discovery_.feature(QStringLiteral("voice"))) {
        voiceRestore_.reset();
        return;
    }
    const VoiceRestore restore = *voiceRestore_;
    voiceRestore_.reset();
    emit voiceReconnecting(restore.channelId);
    performVoiceJoin(restore.channelId, restore.selfMute, restore.selfDeaf, true);
}

void SessionController::applyVoiceGates() {
    if (!voicePeer_ || !voiceSession_.has_value()) {
        return;
    }
    voicePeer_->setMuted(voiceSession_->selfMute);
    voicePeer_->setDeafened(voiceSession_->selfDeaf);
    voicePeer_->setServerMuted(voiceSession_->serverMute);
    voicePeer_->setServerDeafened(voiceSession_->serverDeaf);
    voicePeer_->setCanSpeak(canSpeak());
    voicePeer_->setTransmissionMode(transmissionMode_);
    voicePeer_->setPushToTalkActive(pushToTalkActive_);
}

void SessionController::handleVoiceSignal(const QJsonObject& data) {
    const QString type = data.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("error")) {
        const bool fatal = data.value(QStringLiteral("fatal")).toBool();
        const QString message = data.value(QStringLiteral("message")).toString();
        if (!message.isEmpty()) {
            emit errorOccurred(message);
        }
        if (fatal) {
            leaveVoice();
        }
        return;
    }
    if (!voicePeer_) {
        return;
    }
    const QString negotiationId = data.value(QStringLiteral("negotiation_id")).toString();
    const QString sdp = data.value(QStringLiteral("sdp")).toString();
    if (type == QStringLiteral("offer")) {
        voicePeer_->setRemoteOffer(negotiationId, sdp);
    } else if (type == QStringLiteral("answer")) {
        voicePeer_->setRemoteAnswer(negotiationId, sdp);
    } else if (type == QStringLiteral("ice")) {
        const QJsonValue candidate = data.value(QStringLiteral("candidate"));
        voicePeer_->addRemoteCandidate(negotiationId,
                                       candidate.isObject() ? candidate.toObject() : QJsonObject{});
    }
}

void SessionController::applyVoiceState(const QJsonObject& data) {
    const QString userId = data.value(QStringLiteral("user_id")).toString();
    const QString channelId = data.value(QStringLiteral("channel_id")).toString();
    if (userId.isEmpty()) {
        return;
    }
    const QString sessionId = data.value(QStringLiteral("voice_session_id")).toString();
    const bool isSelf = userId == tokens_.userId;
    bool selfChanged = false;
    if (isSelf && voiceSession_.has_value()) {
        if (channelId.isEmpty() || channelId != voiceSession_->channelId ||
            (!sessionId.isEmpty() && sessionId != voiceSession_->sessionId)) {
            stopVoicePeer();
            voiceSession_.reset();
            clearVoiceRosters();
            emit voiceLeft();
            return;
        }
        selfChanged = voiceSession_->selfMute != data.value(QStringLiteral("self_mute")).toBool() ||
                      voiceSession_->selfDeaf != data.value(QStringLiteral("self_deaf")).toBool();
        voiceSession_->selfMute = data.value(QStringLiteral("self_mute")).toBool();
        voiceSession_->selfDeaf = data.value(QStringLiteral("self_deaf")).toBool();
        voiceSession_->serverMute = data.value(QStringLiteral("server_mute")).toBool();
        voiceSession_->serverDeaf = data.value(QStringLiteral("server_deaf")).toBool();
        applyVoiceGates();
    }

    if (channelId.isEmpty()) {
        QString removedChannel;
        for (auto it = voiceRosters_.begin(); it != voiceRosters_.end(); ++it) {
            auto& roster = it.value();
            const auto existing =
                std::find_if(roster.begin(), roster.end(), [&userId](const auto& participant) {
                    return participant.userId == userId;
                });
            if (existing != roster.end()) {
                roster.erase(existing);
                removedChannel = it.key();
            }
        }
        if (!removedChannel.isEmpty()) {
            publishVoiceRoster(removedChannel);
        }
        if (selfChanged) {
            emit selfVoiceStateChanged(voiceSession_->selfMute, voiceSession_->selfDeaf);
        }
        return;
    }

    auto& roster = voiceRosters_[channelId];
    auto existing = std::find_if(roster.begin(), roster.end(),
                                 [&userId](const model::VoiceParticipant& participant) {
                                     return participant.userId == userId;
                                 });
    model::VoiceParticipant participant;
    if (existing != roster.end()) {
        participant = *existing;
    }
    participant.channelId = channelId;
    participant.userId = userId;
    participant.sessionId = sessionId;
    participant.selfMute = data.value(QStringLiteral("self_mute")).toBool();
    participant.selfDeaf = data.value(QStringLiteral("self_deaf")).toBool();
    participant.serverMute = data.value(QStringLiteral("server_mute")).toBool();
    participant.serverDeaf = data.value(QStringLiteral("server_deaf")).toBool();
    participant.selfVideo = data.value(QStringLiteral("self_video")).toBool();
    participant.selfStream = data.value(QStringLiteral("self_stream")).toBool();
    if (existing == roster.end()) {
        roster.append(std::move(participant));
    } else {
        *existing = std::move(participant);
    }
    publishVoiceRoster(channelId);
    if (selfChanged) {
        emit selfVoiceStateChanged(voiceSession_->selfMute, voiceSession_->selfDeaf);
    }
}

void SessionController::applyVoiceSpeaking(const QJsonObject& data) {
    const QString channelId = data.value(QStringLiteral("channel_id")).toString();
    const QString userId = data.value(QStringLiteral("user_id")).toString();
    const bool speaking = data.value(QStringLiteral("speaking")).toBool();
    if (channelId.isEmpty() || userId.isEmpty()) {
        return;
    }
    if (voiceRosters_.contains(channelId)) {
        auto& roster = voiceRosters_[channelId];
        for (auto& participant : roster) {
            if (participant.userId == userId) {
                participant.speaking = speaking;
                break;
            }
        }
        publishVoiceRoster(channelId);
    }
    emit voiceSpeakingChanged(userId, speaking);
}

void SessionController::updateSelfVoiceState(std::optional<bool> mute, std::optional<bool> deafen) {
    if (!voiceSession_.has_value()) {
        return;
    }
    const bool newMute = mute.value_or(voiceSession_->selfMute);
    const bool newDeaf = deafen.value_or(voiceSession_->selfDeaf);
    if (newMute == voiceSession_->selfMute && newDeaf == voiceSession_->selfDeaf) {
        return;
    }
    voiceSession_->selfMute = newMute;
    voiceSession_->selfDeaf = newDeaf;
    applyVoiceGates();
    emit selfVoiceStateChanged(newMute, newDeaf);
    auto& roster = voiceRosters_[voiceSession_->channelId];
    for (auto& participant : roster) {
        if (participant.userId == tokens_.userId) {
            participant.selfMute = newMute;
            participant.selfDeaf = newDeaf;
        }
    }
    publishVoiceRoster(voiceSession_->channelId);

    nestApi_.updateVoice(
        discovery_.apiBaseUrl, tokens_.accessToken, voiceSession_->channelId, mute, deafen,
        [this](api::ApiVoiceSession session, api::ApiError error) {
            if (error.isError()) {
                emit errorOccurred(error.message.isEmpty()
                                       ? QStringLiteral("The voice state could not be updated.")
                                       : error.message);
                return;
            }
            if (!voiceSession_.has_value() || session.sessionId != voiceSession_->sessionId) {
                return;
            }
            const bool changed = voiceSession_->selfMute != session.selfMute ||
                                 voiceSession_->selfDeaf != session.selfDeaf;
            voiceSession_->selfMute = session.selfMute;
            voiceSession_->selfDeaf = session.selfDeaf;
            voiceSession_->serverMute = session.serverMute;
            voiceSession_->serverDeaf = session.serverDeaf;
            applyVoiceGates();
            if (changed) {
                emit selfVoiceStateChanged(voiceSession_->selfMute, voiceSession_->selfDeaf);
            }
        });
}

void SessionController::seedVoiceRoster(const api::ApiVoiceSession& session) {
    voiceRosters_.clear();
    auto& roster = voiceRosters_[session.channelId];
    for (const auto& item : session.participants) {
        model::VoiceParticipant participant;
        participant.channelId = item.channelId.isEmpty() ? session.channelId : item.channelId;
        participant.userId = item.userId;
        participant.sessionId = item.sessionId;
        participant.selfMute = item.selfMute;
        participant.selfDeaf = item.selfDeaf;
        participant.serverMute = item.serverMute;
        participant.serverDeaf = item.serverDeaf;
        participant.selfVideo = item.selfVideo;
        participant.selfStream = item.selfStream;
        roster.append(std::move(participant));
    }
    publishVoiceRoster(session.channelId);
}

void SessionController::clearVoiceRosters() {
    if (voiceRosters_.isEmpty()) {
        return;
    }
    const auto channels = voiceRosters_.keys();
    voiceRosters_.clear();
    for (const auto& channelId : channels) {
        emit voiceRosterChanged(channelId, {});
    }
}

void SessionController::publishVoiceRoster(const QString& channelId) {
    emit voiceRosterChanged(channelId, voiceRosters_.value(channelId));
}

bool SessionController::canSpeak() const {
    if (!voiceSession_.has_value() || tokens_.userId.isEmpty()) {
        return true;
    }
    const auto member = std::find_if(community_.members.cbegin(), community_.members.cend(),
                                     [this](const model::CommunityMember& candidate) {
                                         return candidate.userId == tokens_.userId;
                                     });
    if (member == community_.members.cend()) {
        // Without a member snapshot, SPEAK is unknown. Fail closed: keep the
        // session listen-only until a community sync proves the permission.
        // The nest and SFU remain authoritative either way.
        return false;
    }
    if (member->owner) {
        return true;
    }
    quint64 permissions = 0;
    for (const auto& role : community_.roles) {
        if (role.isDefault || member->roleIds.contains(role.id)) {
            permissions |= role.permissions;
        }
    }
    if ((permissions & kAdministratorPermission) != 0) {
        return true;
    }
    return (permissions & kSpeakPermission) != 0;
}

void SessionController::sendVoiceSignal(const QJsonObject& data) {
    if (!voiceSession_.has_value()) {
        return;
    }
    const QString type = data.value(QStringLiteral("type")).toString();
    if (type.isEmpty() || type == QStringLiteral("error")) {
        return;
    }
    QJsonObject signal = data;
    signal[QStringLiteral("voice_session_id")] = voiceSession_->sessionId;
    gateway_.sendVoiceSignal(signal);
}

void SessionController::requestBookmarks() {
    model::BookmarkList bookmarks;
    if (ensureCacheOpen()) {
        QString error;
        const auto records = database_.bookmarks(&error);
        if (!error.isEmpty()) {
            emit errorOccurred(error);
        }
        for (const auto& record : records) {
            model::Bookmark bookmark;
            bookmark.url = record.url;
            bookmark.displayName = record.displayName;
            bookmark.lastConnectedAt = record.lastConnectedAt;
            bookmarks.append(std::move(bookmark));
        }
    }
    emit bookmarksLoaded(bookmarks);
}

void SessionController::removeBookmark(const QString& url) {
    if (url.isEmpty()) {
        return;
    }
    if (!ensureCacheOpen()) {
        return;
    }
    QString error;
    if (!database_.removeBookmark(url, &error)) {
        emit errorOccurred(error);
        return;
    }
    requestBookmarks();
}

void SessionController::flushOutbox() {
    if (outboxBusy_ || !database_.isOpen() || gateway_.state() != model::ConnectionState::Online) {
        return;
    }
    QString error;
    const auto entries = database_.pendingOutbox(
        QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs), 1, &error);
    if (!error.isEmpty()) {
        emit errorOccurred(error);
        return;
    }
    if (entries.isEmpty()) {
        return;
    }
    outboxBusy_ = true;
    sendOutboxEntry(entries.constFirst());
}

void SessionController::sendOutboxEntry(const store::OutboxRecord& entry, bool allowTokenRetry) {
    const QUrl url =
        endpoint(discovery_.apiBaseUrl,
                 QStringLiteral("/channels/") + entry.channelId + QStringLiteral("/messages"));
    http_.postJson(
        url, entry.requestJson, tokens_.accessToken.toUtf8(),
        [this, entry, allowTokenRetry](api::HttpResponse response) {
            outboxBusy_ = false;
            if (response.ok()) {
                QString error;
                database_.removeOutbox(entry.nonce, &error);
                emit outboxSent(entry.nonce);
                flushOutbox();
                return;
            }
            const int status = response.error.status;
            if (status == 401 && allowTokenRetry) {
                if (retryAfterUnauthorized(response.error,
                                           [this, entry] { sendOutboxEntry(entry, false); })) {
                    return;
                }
            }
            if (status == 400 || status == 403 || status == 404 || status == 409) {
                QString error;
                database_.removeOutbox(entry.nonce, &error);
                emit errorOccurred(response.error.message.isEmpty()
                                       ? QStringLiteral("A queued message failed.")
                                       : response.error.message);
                flushOutbox();
                return;
            }
            const int attempts = entry.attempts + 1;
            const int delay =
                std::min(kOutboxBaseDelayMs * (1 << std::min(attempts, 6)), kOutboxMaximumDelayMs);
            QString error;
            database_.rescheduleOutbox(
                entry.nonce, attempts,
                QDateTime::currentDateTimeUtc().addMSecs(delay).toString(Qt::ISODateWithMs),
                &error);
            scheduleOutboxRetry(delay);
        });
}

void SessionController::loadCachedCommunity() {
    community_ = {};
    community_.nestId = discovery_.nestId;
    community_.nestName = discovery_.nestName;
    if (!database_.isOpen()) {
        return;
    }
    for (const auto& room : database_.rooms(discovery_.nestId)) {
        community_.rooms.append({room.roomId, room.name, room.position});
    }
    for (const auto& channel : database_.channels(discovery_.nestId)) {
        model::CommunityChannel row;
        row.id = channel.channelId;
        row.roomId = channel.roomId;
        row.type = channel.type;
        row.name = channel.name;
        row.topic = channel.topic;
        row.position = channel.position;
        row.nsfw = channel.nsfw;
        row.slowmodeSeconds = channel.slowmodeSeconds;
        community_.channels.append(std::move(row));
    }
    for (const auto& member : database_.members(discovery_.nestId)) {
        const auto data = QJsonDocument::fromJson(member.canonicalJson).object();
        auto row = memberFromJson(data);
        if (row.userId.isEmpty()) {
            row.userId = member.id;
        }
        if (!row.userId.isEmpty()) {
            community_.members.append(std::move(row));
        }
    }
    for (const auto& role : database_.roles(discovery_.nestId)) {
        const auto data = QJsonDocument::fromJson(role.canonicalJson).object();
        auto row = roleFromJson(data);
        if (row.id.isEmpty()) {
            row.id = role.id;
        }
        if (!row.id.isEmpty()) {
            community_.roles.append(std::move(row));
        }
    }
}

void SessionController::saveCommunityToCache() {
    if (!database_.isOpen()) {
        return;
    }
    QSet<QString> roomIds;
    QSet<QString> channelIds;
    QSet<QString> memberIds;
    QSet<QString> roleIds;
    for (const auto& room : community_.rooms) {
        roomIds.insert(room.id);
        store::RoomRow row;
        row.nestId = discovery_.nestId;
        row.roomId = room.id;
        row.name = room.name;
        row.position = room.position;
        database_.saveRoom(row);
    }
    for (const auto& channel : community_.channels) {
        channelIds.insert(channel.id);
        store::ChannelRow row;
        row.nestId = discovery_.nestId;
        row.channelId = channel.id;
        row.roomId = channel.roomId;
        row.type = channel.type;
        row.name = channel.name;
        row.topic = channel.topic;
        row.position = channel.position;
        row.nsfw = channel.nsfw;
        row.slowmodeSeconds = channel.slowmodeSeconds;
        database_.saveChannel(row);
    }
    for (const auto& member : community_.members) {
        memberIds.insert(member.userId);
        saveMemberToCache(member);
    }
    for (const auto& role : community_.roles) {
        roleIds.insert(role.id);
        saveRoleToCache(role);
    }
    // A full sync is authoritative. Drop rows that disappeared while this
    // client was offline so stale members and roles do not survive a restart.
    QString error;
    for (const auto& room : database_.rooms(discovery_.nestId)) {
        if (!roomIds.contains(room.roomId)) {
            database_.deleteRoom(discovery_.nestId, room.roomId, &error);
        }
    }
    for (const auto& channel : database_.channels(discovery_.nestId)) {
        if (!channelIds.contains(channel.channelId)) {
            database_.deleteChannel(discovery_.nestId, channel.channelId, &error);
        }
    }
    for (const auto& member : database_.members(discovery_.nestId)) {
        if (!memberIds.contains(member.id)) {
            database_.deleteMember(discovery_.nestId, member.id, &error);
        }
    }
    for (const auto& role : database_.roles(discovery_.nestId)) {
        if (!roleIds.contains(role.id)) {
            database_.deleteRole(discovery_.nestId, role.id, &error);
        }
    }
    if (!error.isEmpty()) {
        emit errorOccurred(error);
    }
}

void SessionController::saveMemberToCache(const model::CommunityMember& member) {
    if (!database_.isOpen() || member.userId.isEmpty()) {
        return;
    }
    QString error;
    database_.saveMember(discovery_.nestId, member.userId,
                         QJsonDocument(memberToJson(member)).toJson(QJsonDocument::Compact),
                         &error);
    if (!error.isEmpty()) {
        emit errorOccurred(error);
    }
}

void SessionController::saveRoleToCache(const model::CommunityRole& role) {
    if (!database_.isOpen() || role.id.isEmpty()) {
        return;
    }
    QString error;
    database_.saveRole(discovery_.nestId, role.id,
                       QJsonDocument(roleToJson(role)).toJson(QJsonDocument::Compact), &error);
    if (!error.isEmpty()) {
        emit errorOccurred(error);
    }
}

void SessionController::publishCommunity() {
    emit communityChanged(community_);
    emitManagementPermissions();
}

void SessionController::emitManagementPermissions() {
    emit managementPermissionsChanged(canManageChannels(), canManageRoles());
}

bool SessionController::hasPermission(quint64 permission) const {
    if (tokens_.userId.isEmpty()) {
        return false;
    }
    const auto member = std::find_if(community_.members.cbegin(), community_.members.cend(),
                                     [this](const model::CommunityMember& candidate) {
                                         return candidate.userId == tokens_.userId;
                                     });
    if (member == community_.members.cend()) {
        return false;
    }
    if (member->owner) {
        return true;
    }
    quint64 effective = 0;
    for (const auto& role : community_.roles) {
        if (role.isDefault || member->roleIds.contains(role.id)) {
            effective |= role.permissions;
        }
    }
    if ((effective & kAdministratorPermission) != 0) {
        return true;
    }
    return (effective & permission) == permission;
}

bool SessionController::canManageChannels() const {
    return started_ && hasPermission(kManageChannelsPermission);
}

bool SessionController::canManageRoles() const {
    return started_ && hasPermission(kManageRolesPermission);
}

void SessionController::applyMemberEvent(const QString& event, const QString& userId,
                                         const QJsonObject& data) {
    if (userId.isEmpty()) {
        return;
    }
    if (event == QStringLiteral("member.remove")) {
        community_.members.erase(
            std::remove_if(community_.members.begin(), community_.members.end(),
                           [&userId](const auto& member) { return member.userId == userId; }),
            community_.members.end());
        if (database_.isOpen()) {
            QString error;
            database_.deleteMember(discovery_.nestId, userId, &error);
            if (!error.isEmpty()) {
                emit errorOccurred(error);
            }
        }
        removeMemberFromVoiceRosters(userId);
        publishCommunity();
        updateVoicePermission();
        return;
    }

    model::CommunityMember member = memberFromJson(data);
    if (member.userId.isEmpty()) {
        member.userId = userId;
    }
    auto existing =
        std::find_if(community_.members.begin(), community_.members.end(),
                     [&userId](const auto& candidate) { return candidate.userId == userId; });
    if (existing != community_.members.end()) {
        member.presence = existing->presence;
        *existing = member;
    } else {
        community_.members.append(member);
    }
    saveMemberToCache(member);
    publishCommunity();
    updateVoicePermission();
}

void SessionController::applyRoleEvent(const QString& event, const QString& roleId,
                                       const QJsonObject& data) {
    if (roleId.isEmpty()) {
        return;
    }
    if (event == QStringLiteral("role.delete")) {
        community_.roles.erase(
            std::remove_if(community_.roles.begin(), community_.roles.end(),
                           [&roleId](const auto& role) { return role.id == roleId; }),
            community_.roles.end());
        if (database_.isOpen()) {
            QString error;
            database_.deleteRole(discovery_.nestId, roleId, &error);
            if (!error.isEmpty()) {
                emit errorOccurred(error);
            }
        }
        for (auto& member : community_.members) {
            if (member.roleIds.removeAll(roleId) > 0) {
                saveMemberToCache(member);
            }
        }
        publishCommunity();
        updateVoicePermission();
        return;
    }

    model::CommunityRole role = roleFromJson(data);
    if (role.id.isEmpty()) {
        role.id = roleId;
    }
    auto existing =
        std::find_if(community_.roles.begin(), community_.roles.end(),
                     [&roleId](const auto& candidate) { return candidate.id == roleId; });
    if (existing != community_.roles.end()) {
        *existing = role;
    } else {
        community_.roles.append(role);
    }
    saveRoleToCache(role);
    publishCommunity();
    updateVoicePermission();
}

void SessionController::applyPresenceEvent(const QString& userId, const QString& status) {
    if (userId.isEmpty() || status.isEmpty()) {
        return;
    }
    const auto member =
        std::find_if(community_.members.begin(), community_.members.end(),
                     [&userId](const auto& candidate) { return candidate.userId == userId; });
    if (member == community_.members.end() || member->presence == status) {
        return;
    }
    member->presence = status;
    publishCommunity();
}

void SessionController::updateVoicePermission() {
    if (voicePeer_) {
        voicePeer_->setCanSpeak(canSpeak());
    }
}

void SessionController::removeMemberFromVoiceRosters(const QString& userId) {
    QStringList changed;
    for (auto it = voiceRosters_.begin(); it != voiceRosters_.end(); ++it) {
        auto& roster = it.value();
        const auto before = roster.size();
        roster.erase(std::remove_if(roster.begin(), roster.end(),
                                    [&userId](const auto& participant) {
                                        return participant.userId == userId;
                                    }),
                     roster.end());
        if (roster.size() != before) {
            changed.append(it.key());
        }
    }
    for (const auto& channelId : changed) {
        publishVoiceRoster(channelId);
    }
}

void SessionController::syncCommunity(bool allowTokenRetry, std::function<void()> done) {
    if (!started_ || discovery_.apiBaseUrl.isEmpty() ||
        gateway_.state() != model::ConnectionState::Online) {
        if (done) {
            done();
        }
        return;
    }
    nestApi_.fetchCommunity(
        discovery_.apiBaseUrl, tokens_.accessToken,
        [this, allowTokenRetry, done = std::move(done)](api::ApiCommunity api,
                                                        api::ApiError error) mutable {
            if (error.isError()) {
                if (allowTokenRetry && retryAfterUnauthorized(error, [this, done]() mutable {
                        syncCommunity(false, std::move(done));
                    })) {
                    return;
                }
                handleCommunityError(error,
                                     QStringLiteral("The community list could not be loaded."));
                if (done) {
                    done();
                }
                return;
            }
            QHash<QString, QString> presence;
            presence.reserve(community_.members.size());
            for (const auto& existing : community_.members) {
                presence.insert(existing.userId, existing.presence);
            }

            community_.nestId = discovery_.nestId;
            community_.nestName = discovery_.nestName;
            community_.rooms.clear();
            community_.channels.clear();
            community_.members.clear();
            community_.roles.clear();
            for (const auto& room : api.rooms) {
                community_.rooms.append({room.id, room.name, room.position});
            }
            for (const auto& channel : api.channels) {
                model::CommunityChannel row;
                row.id = channel.id;
                row.roomId = channel.roomId;
                row.type = channel.type;
                row.name = channel.name;
                row.topic = channel.topic;
                row.position = channel.position;
                row.nsfw = channel.nsfw;
                row.slowmodeSeconds = channel.slowmodeSeconds;
                community_.channels.append(std::move(row));
            }
            for (const auto& member : api.members) {
                model::CommunityMember value;
                value.userId = member.userId;
                value.displayName = member.displayName;
                value.nickname = member.nickname;
                value.roleIds = member.roleIds;
                value.owner = member.owner;
                value.presence = presence.value(member.userId, QStringLiteral("offline"));
                community_.members.append(std::move(value));
            }
            for (const auto& role : api.roles) {
                model::CommunityRole value;
                value.id = role.id;
                value.name = role.name;
                value.color = role.color;
                value.permissions = role.permissions;
                value.position = role.position;
                value.hoist = role.hoist;
                value.mentionable = role.mentionable;
                value.isDefault = role.isDefault;
                community_.roles.append(std::move(value));
            }
            saveCommunityToCache();
            publishCommunity();
            updateVoicePermission();
            restoreVoiceIfNeeded();
            if (done) {
                done();
            }
        });
}

void SessionController::handleCommunityError(const api::ApiError& error, const QString& fallback) {
    emit errorOccurred(error.message.isEmpty() ? fallback : error.message);
}

void SessionController::applyRoomEvent(const QString& event, const QString& roomId,
                                       const QJsonObject& data) {
    if (roomId.isEmpty()) {
        return;
    }
    if (event == QStringLiteral("room.delete")) {
        community_.rooms.erase(
            std::remove_if(community_.rooms.begin(), community_.rooms.end(),
                           [&roomId](const auto& room) { return room.id == roomId; }),
            community_.rooms.end());
        community_.channels.erase(
            std::remove_if(community_.channels.begin(), community_.channels.end(),
                           [&roomId](const auto& channel) { return channel.roomId == roomId; }),
            community_.channels.end());
        if (database_.isOpen()) {
            database_.deleteRoom(discovery_.nestId, roomId);
        }
        publishCommunity();
        return;
    }
    model::CommunityRoom room;
    room.id = roomId;
    room.name = data.value(QStringLiteral("name")).toString();
    room.position = data.value(QStringLiteral("position")).toInt();
    bool found = false;
    for (auto& existing : community_.rooms) {
        if (existing.id == roomId) {
            existing = room;
            found = true;
            break;
        }
    }
    if (!found) {
        community_.rooms.append(room);
    }
    if (database_.isOpen()) {
        store::RoomRow row;
        row.nestId = discovery_.nestId;
        row.roomId = roomId;
        row.name = room.name;
        row.position = room.position;
        database_.saveRoom(row);
    }
    publishCommunity();
}

void SessionController::applyChannelEvent(const QString& event, const QString& channelId,
                                          const QJsonObject& data) {
    if (channelId.isEmpty()) {
        return;
    }
    if (event == QStringLiteral("channel.delete")) {
        community_.channels.erase(
            std::remove_if(community_.channels.begin(), community_.channels.end(),
                           [&channelId](const auto& channel) { return channel.id == channelId; }),
            community_.channels.end());
        if (database_.isOpen()) {
            database_.deleteChannel(discovery_.nestId, channelId);
        }
        publishCommunity();
        return;
    }
    model::CommunityChannel channel;
    channel.id = channelId;
    channel.roomId = data.value(QStringLiteral("room_id")).toString();
    channel.type = data.value(QStringLiteral("type")).toString();
    channel.name = data.value(QStringLiteral("name")).toString();
    channel.topic = data.value(QStringLiteral("topic")).toString();
    channel.position = data.value(QStringLiteral("position")).toInt();
    channel.nsfw = data.value(QStringLiteral("nsfw")).toBool();
    channel.slowmodeSeconds = data.value(QStringLiteral("slowmode_seconds")).toInt();
    bool found = false;
    for (auto& existing : community_.channels) {
        if (existing.id == channelId) {
            existing = channel;
            found = true;
            break;
        }
    }
    if (!found) {
        community_.channels.append(channel);
    }
    if (database_.isOpen()) {
        store::ChannelRow row;
        row.nestId = discovery_.nestId;
        row.channelId = channelId;
        row.roomId = channel.roomId;
        row.type = channel.type;
        row.name = channel.name;
        row.topic = channel.topic;
        row.position = channel.position;
        row.nsfw = channel.nsfw;
        row.slowmodeSeconds = channel.slowmodeSeconds;
        database_.saveChannel(row);
    }
    publishCommunity();
}

void SessionController::createRoom(const QString& name, int position) {
    if (!canManageChannels()) {
        emit errorOccurred(QStringLiteral("You do not have permission to manage channels."));
        return;
    }
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        emit errorOccurred(QStringLiteral("A room needs a name."));
        return;
    }
    QJsonObject body;
    body[QStringLiteral("name")] = trimmed;
    body[QStringLiteral("position")] = std::clamp(position, 0, 1000);
    nestApi_.createRoom(
        discovery_.apiBaseUrl, tokens_.accessToken, body,
        [this](api::ApiRoom room, api::ApiError error) {
            if (error.isError()) {
                emit errorOccurred(error.message.isEmpty() ? QStringLiteral("The room could not be "
                                                                            "created.")
                                                           : error.message);
                return;
            }
            applyRoomEvent(QStringLiteral("room.create"), room.id, roomToJson(room));
        });
}

void SessionController::updateRoom(const QString& roomId, const QString& name, int position) {
    if (!canManageChannels()) {
        emit errorOccurred(QStringLiteral("You do not have permission to manage channels."));
        return;
    }
    if (roomId.isEmpty() || name.trimmed().isEmpty()) {
        emit errorOccurred(QStringLiteral("The room change is incomplete."));
        return;
    }
    QJsonObject body;
    body[QStringLiteral("name")] = name.trimmed();
    body[QStringLiteral("position")] = std::clamp(position, 0, 1000);
    nestApi_.updateRoom(
        discovery_.apiBaseUrl, tokens_.accessToken, roomId, body,
        [this](api::ApiRoom room, api::ApiError error) {
            if (error.isError()) {
                emit errorOccurred(error.message.isEmpty() ? QStringLiteral("The room could not be "
                                                                            "updated.")
                                                           : error.message);
                return;
            }
            applyRoomEvent(QStringLiteral("room.update"), room.id, roomToJson(room));
        });
}

void SessionController::deleteRoom(const QString& roomId) {
    if (!canManageChannels()) {
        emit errorOccurred(QStringLiteral("You do not have permission to manage channels."));
        return;
    }
    if (roomId.isEmpty()) {
        return;
    }
    nestApi_.deleteRoom(
        discovery_.apiBaseUrl, tokens_.accessToken, roomId, [this, roomId](api::ApiError error) {
            if (error.isError()) {
                emit errorOccurred(error.message.isEmpty() ? QStringLiteral("The room could not be "
                                                                            "deleted.")
                                                           : error.message);
                return;
            }
            applyRoomEvent(QStringLiteral("room.delete"), roomId, {});
        });
}

void SessionController::createChannel(const QString& roomId, const QString& type,
                                      const QString& name, const QString& topic, int position,
                                      bool nsfw, int slowmodeSeconds) {
    if (!canManageChannels()) {
        emit errorOccurred(QStringLiteral("You do not have permission to manage channels."));
        return;
    }
    if (roomId.isEmpty() || type.isEmpty() || name.trimmed().isEmpty()) {
        emit errorOccurred(QStringLiteral("The channel needs a room, a type, and a name."));
        return;
    }
    QJsonObject body;
    body[QStringLiteral("room_id")] = roomId;
    body[QStringLiteral("type")] = type;
    body[QStringLiteral("name")] = name.trimmed();
    body[QStringLiteral("topic")] =
        topic.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(topic);
    body[QStringLiteral("position")] = std::clamp(position, 0, 1000);
    body[QStringLiteral("nsfw")] = nsfw;
    body[QStringLiteral("slowmode_seconds")] = std::clamp(slowmodeSeconds, 0, 21600);
    nestApi_.createChannel(
        discovery_.apiBaseUrl, tokens_.accessToken, body,
        [this](api::ApiChannel channel, api::ApiError error) {
            if (error.isError()) {
                emit errorOccurred(error.message.isEmpty()
                                       ? QStringLiteral("The channel could not be created.")
                                       : error.message);
                return;
            }
            applyChannelEvent(QStringLiteral("channel.create"), channel.id, channelToJson(channel));
        });
}

void SessionController::updateChannel(const QString& channelId, const QString& name,
                                      const QString& topic, int position, bool nsfw,
                                      int slowmodeSeconds) {
    if (!canManageChannels()) {
        emit errorOccurred(QStringLiteral("You do not have permission to manage channels."));
        return;
    }
    if (channelId.isEmpty() || name.trimmed().isEmpty()) {
        emit errorOccurred(QStringLiteral("The channel change is incomplete."));
        return;
    }
    QJsonObject body;
    body[QStringLiteral("name")] = name.trimmed();
    body[QStringLiteral("topic")] =
        topic.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(topic);
    body[QStringLiteral("position")] = std::clamp(position, 0, 1000);
    body[QStringLiteral("nsfw")] = nsfw;
    body[QStringLiteral("slowmode_seconds")] = std::clamp(slowmodeSeconds, 0, 21600);
    nestApi_.updateChannel(
        discovery_.apiBaseUrl, tokens_.accessToken, channelId, body,
        [this](api::ApiChannel channel, api::ApiError error) {
            if (error.isError()) {
                emit errorOccurred(error.message.isEmpty()
                                       ? QStringLiteral("The channel could not be updated.")
                                       : error.message);
                return;
            }
            applyChannelEvent(QStringLiteral("channel.update"), channel.id, channelToJson(channel));
        });
}

void SessionController::deleteChannel(const QString& channelId) {
    if (!canManageChannels()) {
        emit errorOccurred(QStringLiteral("You do not have permission to manage channels."));
        return;
    }
    if (channelId.isEmpty()) {
        return;
    }
    nestApi_.deleteChannel(discovery_.apiBaseUrl, tokens_.accessToken, channelId,
                           [this, channelId](api::ApiError error) {
                               if (error.isError()) {
                                   emit errorOccurred(
                                       error.message.isEmpty()
                                           ? QStringLiteral("The channel could not be deleted.")
                                           : error.message);
                                   return;
                               }
                               applyChannelEvent(QStringLiteral("channel.delete"), channelId, {});
                           });
}

void SessionController::createRole(const QString& name, const QString& color, quint64 permissions,
                                   int position, bool hoist, bool mentionable) {
    if (!canManageRoles()) {
        emit errorOccurred(QStringLiteral("You do not have permission to manage roles."));
        return;
    }
    if (name.trimmed().isEmpty()) {
        emit errorOccurred(QStringLiteral("A role needs a name."));
        return;
    }
    QJsonObject body;
    body[QStringLiteral("name")] = name.trimmed();
    body[QStringLiteral("color")] =
        color.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(color);
    body[QStringLiteral("permissions")] = QString::number(permissions);
    body[QStringLiteral("position")] = std::clamp(position, 0, 1000);
    body[QStringLiteral("hoist")] = hoist;
    body[QStringLiteral("mentionable")] = mentionable;
    nestApi_.createRole(
        discovery_.apiBaseUrl, tokens_.accessToken, body,
        [this](api::ApiRole role, api::ApiError error) {
            if (error.isError()) {
                emit errorOccurred(error.message.isEmpty() ? QStringLiteral("The role could not be "
                                                                            "created.")
                                                           : error.message);
                return;
            }
            applyRoleEvent(QStringLiteral("role.create"), role.id, roleToJson(role));
        });
}

void SessionController::updateRole(const QString& roleId, const QString& name, const QString& color,
                                   quint64 permissions, int position, bool hoist,
                                   bool mentionable) {
    if (!canManageRoles()) {
        emit errorOccurred(QStringLiteral("You do not have permission to manage roles."));
        return;
    }
    if (roleId.isEmpty() || name.trimmed().isEmpty()) {
        emit errorOccurred(QStringLiteral("The role change is incomplete."));
        return;
    }
    QJsonObject body;
    body[QStringLiteral("name")] = name.trimmed();
    body[QStringLiteral("color")] =
        color.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(color);
    body[QStringLiteral("permissions")] = QString::number(permissions);
    body[QStringLiteral("position")] = std::clamp(position, 0, 1000);
    body[QStringLiteral("hoist")] = hoist;
    body[QStringLiteral("mentionable")] = mentionable;
    nestApi_.updateRole(
        discovery_.apiBaseUrl, tokens_.accessToken, roleId, body,
        [this](api::ApiRole role, api::ApiError error) {
            if (error.isError()) {
                emit errorOccurred(error.message.isEmpty() ? QStringLiteral("The role could not be "
                                                                            "updated.")
                                                           : error.message);
                return;
            }
            applyRoleEvent(QStringLiteral("role.update"), role.id, roleToJson(role));
        });
}

void SessionController::deleteRole(const QString& roleId) {
    if (!canManageRoles()) {
        emit errorOccurred(QStringLiteral("You do not have permission to manage roles."));
        return;
    }
    if (roleId.isEmpty()) {
        return;
    }
    const auto role =
        std::find_if(community_.roles.cbegin(), community_.roles.cend(),
                     [&roleId](const auto& candidate) { return candidate.id == roleId; });
    if (role != community_.roles.cend() && role->isDefault) {
        emit errorOccurred(QStringLiteral("The @everyone role cannot be deleted."));
        return;
    }
    nestApi_.deleteRole(
        discovery_.apiBaseUrl, tokens_.accessToken, roleId, [this, roleId](api::ApiError error) {
            if (error.isError()) {
                emit errorOccurred(error.message.isEmpty() ? QStringLiteral("The role could not be "
                                                                            "deleted.")
                                                           : error.message);
                return;
            }
            applyRoleEvent(QStringLiteral("role.delete"), roleId, {});
        });
}

void SessionController::scheduleOutboxRetry(int delayMs) {
    if (outboxTimer_->isActive()) {
        return;
    }
    outboxTimer_->start(std::max(1, delayMs));
}

} // namespace huginn::session
