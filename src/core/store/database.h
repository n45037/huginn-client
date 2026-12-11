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

#include <QByteArray>
#include <QDateTime>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

namespace huginn::store {

struct NestRecord {
    QString url;
    QString nestId;
    QString name;
    int apiMajor = 1;
    int gatewayVersion = 1;
    qint64 lastSequence = 0;
    QByteArray featuresJson;
    QString lastSeenAt;
};

struct MessageRecord {
    QString channelId;
    QString messageId;
    QString authorId;
    QByteArray canonicalJson;
    QString createdAt;
    QString editedAt;
};

struct OutboxRecord {
    QString nonce;
    QString channelId;
    QByteArray requestJson;
    int attempts = 0;
    QString nextRetryAt;
};

struct RoomRow {
    QString nestId;
    QString roomId;
    QString name;
    int position = 0;
};

struct ChannelRow {
    QString nestId;
    QString channelId;
    QString roomId;
    QString type;
    QString name;
    QString topic;
    int position = 0;
    bool nsfw = false;
    int slowmodeSeconds = 0;
};

struct JsonRow {
    QString id;
    QByteArray canonicalJson;
};

struct BookmarkRecord {
    QString url;
    QString displayName;
    QString lastConnectedAt;
};

/// The disposable SQLite cache. Schema version 1 is created on first open; the
/// connection is owned by one thread.
class Database final {
public:
    Database();
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    [[nodiscard]] bool open(const QString& path, QString* error = nullptr);
    void close();
    [[nodiscard]] bool isOpen() const;
    [[nodiscard]] int schemaVersion() const;

    bool saveNest(const NestRecord& nest, QString* error = nullptr);
    [[nodiscard]] QVector<NestRecord> nests(QString* error = nullptr) const;
    bool updateNestSequence(const QString& url, qint64 sequence, QString* error = nullptr);

    bool saveMessage(const MessageRecord& message, QString* error = nullptr);
    bool deleteMessage(const QString& channelId, const QString& messageId,
                       QString* error = nullptr);
    [[nodiscard]] QVector<MessageRecord> messages(const QString& channelId, int limit = 100,
                                                  QString* error = nullptr) const;

    bool saveDraft(const QString& channelId, const QString& text, QString* error = nullptr);
    [[nodiscard]] QString draft(const QString& channelId) const;
    bool saveReadState(const QString& channelId, const QString& messageId,
                       QString* error = nullptr);
    [[nodiscard]] QString lastReadMessage(const QString& channelId) const;

    bool setSetting(const QString& key, const QString& value, QString* error = nullptr);
    [[nodiscard]] QString setting(const QString& key, const QString& fallback = {}) const;

    bool saveBookmark(const BookmarkRecord& bookmark, QString* error = nullptr);
    bool removeBookmark(const QString& url, QString* error = nullptr);
    [[nodiscard]] QVector<BookmarkRecord> bookmarks(QString* error = nullptr) const;

    bool enqueueOutbox(const OutboxRecord& entry, QString* error = nullptr);
    [[nodiscard]] QVector<OutboxRecord> pendingOutbox(const QString& now, int limit = 20,
                                                      QString* error = nullptr) const;
    bool rescheduleOutbox(const QString& nonce, int attempts, const QString& nextRetryAt,
                          QString* error = nullptr);
    bool removeOutbox(const QString& nonce, QString* error = nullptr);

    /// Removes cached rooms, channels, members, roles, and messages for a nest.
    bool saveRoom(const RoomRow& room, QString* error = nullptr);
    [[nodiscard]] QVector<RoomRow> rooms(const QString& nestId, QString* error = nullptr) const;
    bool saveChannel(const ChannelRow& channel, QString* error = nullptr);
    [[nodiscard]] QVector<ChannelRow> channels(const QString& nestId,
                                               QString* error = nullptr) const;
    bool saveMember(const QString& nestId, const QString& userId, const QByteArray& json,
                    QString* error = nullptr);
    [[nodiscard]] QVector<JsonRow> members(const QString& nestId, QString* error = nullptr) const;
    bool deleteMember(const QString& nestId, const QString& userId, QString* error = nullptr);
    bool saveRole(const QString& nestId, const QString& roleId, const QByteArray& json,
                  QString* error = nullptr);
    [[nodiscard]] QVector<JsonRow> roles(const QString& nestId, QString* error = nullptr) const;
    bool deleteRole(const QString& nestId, const QString& roleId, QString* error = nullptr);
    bool deleteRoom(const QString& nestId, const QString& roomId, QString* error = nullptr);
    bool deleteChannel(const QString& nestId, const QString& channelId, QString* error = nullptr);

    bool clearNestData(const QString& nestId, QString* error = nullptr);

private:
    [[nodiscard]] bool migrate(QString* error);
    [[nodiscard]] bool exec(const QString& sql, QString* error) const;

    QString connectionName_;
    QSqlDatabase database_;
};

} // namespace huginn::store
