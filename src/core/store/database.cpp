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

#include "core/store/database.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>

namespace huginn::store {
namespace {

constexpr int kSchemaVersion = 1;

QStringList schemaStatements() {
    return {
        QStringLiteral("CREATE TABLE IF NOT EXISTS nests ("
                       "url TEXT PRIMARY KEY, nest_id TEXT NOT NULL, name TEXT NOT NULL, "
                       "api_major INTEGER NOT NULL, gateway_version INTEGER NOT NULL, "
                       "last_seq INTEGER NOT NULL DEFAULT 0, features_json BLOB, "
                       "last_seen_at TEXT NOT NULL)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS rooms ("
                       "nest_id TEXT NOT NULL, room_id TEXT NOT NULL, name TEXT NOT NULL, "
                       "position INTEGER NOT NULL, PRIMARY KEY (nest_id, room_id))"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS channels ("
                       "nest_id TEXT NOT NULL, channel_id TEXT NOT NULL, room_id TEXT NOT NULL, "
                       "type TEXT NOT NULL, name TEXT NOT NULL, topic TEXT, "
                       "position INTEGER NOT NULL, nsfw INTEGER NOT NULL DEFAULT 0, "
                       "slowmode_ms INTEGER NOT NULL DEFAULT 0, "
                       "PRIMARY KEY (nest_id, channel_id))"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS messages ("
                       "channel_id TEXT NOT NULL, message_id TEXT NOT NULL, "
                       "author_id TEXT NOT NULL, canonical_json BLOB NOT NULL, "
                       "created_at TEXT NOT NULL, edited_at TEXT, "
                       "PRIMARY KEY (channel_id, message_id))"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS messages_by_time "
                       "ON messages (channel_id, created_at)"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS members ("
            "nest_id TEXT NOT NULL, user_id TEXT NOT NULL, canonical_json BLOB NOT NULL, "
            "PRIMARY KEY (nest_id, user_id))"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS roles ("
            "nest_id TEXT NOT NULL, role_id TEXT NOT NULL, canonical_json BLOB NOT NULL, "
            "PRIMARY KEY (nest_id, role_id))"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS read_states ("
            "channel_id TEXT PRIMARY KEY, last_read_message_id TEXT, last_read_at TEXT)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS unread_counts ("
                       "channel_id TEXT PRIMARY KEY, count INTEGER NOT NULL DEFAULT 0)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS outbox ("
                       "nonce TEXT PRIMARY KEY, channel_id TEXT NOT NULL, "
                       "request_json BLOB NOT NULL, attempts INTEGER NOT NULL DEFAULT 0, "
                       "next_retry_at TEXT NOT NULL, created_at TEXT NOT NULL)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS outbox_by_retry ON outbox (next_retry_at)"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS drafts ("
            "channel_id TEXT PRIMARY KEY, text TEXT NOT NULL, updated_at TEXT NOT NULL)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS settings ("
                       "key TEXT PRIMARY KEY, value TEXT NOT NULL)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS bookmarks ("
                       "url TEXT PRIMARY KEY, display_name TEXT NOT NULL, "
                       "last_connected_at TEXT NOT NULL)"),
    };
}

} // namespace

Database::Database() = default;

Database::~Database() {
    close();
}

bool Database::open(const QString& path, QString* error) {
    close();
    connectionName_ =
        QStringLiteral("huginn-cache-%1").arg(reinterpret_cast<quintptr>(this), 0, 16);
    database_ = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName_);
    database_.setDatabaseName(path);
    if (!database_.open()) {
        if (error != nullptr) {
            *error = QStringLiteral("the cache database cannot be opened: ") +
                     database_.lastError().text();
        }
        close();
        return false;
    }
    if (!exec(QStringLiteral("PRAGMA foreign_keys = ON"), error) ||
        !exec(QStringLiteral("PRAGMA journal_mode = WAL"), error) ||
        !exec(QStringLiteral("PRAGMA synchronous = NORMAL"), error)) {
        close();
        return false;
    }

    const int version = schemaVersion();
    if (version == 0) {
        return migrate(error);
    }
    if (version != kSchemaVersion) {
        if (error != nullptr) {
            *error = QStringLiteral("the cache schema version %1 is not supported").arg(version);
        }
        close();
        return false;
    }
    return true;
}

void Database::close() {
    if (database_.isValid()) {
        database_.close();
        database_ = QSqlDatabase();
        QSqlDatabase::removeDatabase(connectionName_);
    }
    connectionName_.clear();
}

bool Database::isOpen() const {
    return database_.isValid() && database_.isOpen();
}

int Database::schemaVersion() const {
    if (!isOpen()) {
        return 0;
    }
    QSqlQuery query(database_);
    if (!query.exec(QStringLiteral("PRAGMA user_version")) || !query.next()) {
        return 0;
    }
    return query.value(0).toInt();
}

bool Database::migrate(QString* error) {
    if (!database_.transaction()) {
        if (error != nullptr) {
            *error = QStringLiteral("the cache migration cannot start a transaction");
        }
        return false;
    }
    for (const QString& statement : schemaStatements()) {
        if (!exec(statement, error)) {
            database_.rollback();
            close();
            return false;
        }
    }
    if (!exec(QStringLiteral("PRAGMA user_version = 1"), error) || !database_.commit()) {
        database_.rollback();
        close();
        return false;
    }
    return true;
}

bool Database::exec(const QString& sql, QString* error) const {
    QSqlQuery query(database_);
    if (!query.exec(sql)) {
        if (error != nullptr) {
            *error = QStringLiteral("cache query failed: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

bool Database::saveNest(const NestRecord& nest, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral(
        "INSERT INTO nests (url, nest_id, name, api_major, gateway_version, last_seq, "
        "features_json, last_seen_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(url) DO UPDATE SET nest_id = excluded.nest_id, name = excluded.name, "
        "api_major = excluded.api_major, gateway_version = excluded.gateway_version, "
        "features_json = excluded.features_json, last_seen_at = excluded.last_seen_at"));
    query.addBindValue(nest.url);
    query.addBindValue(nest.nestId);
    query.addBindValue(nest.name);
    query.addBindValue(nest.apiMajor);
    query.addBindValue(nest.gatewayVersion);
    query.addBindValue(nest.lastSequence);
    query.addBindValue(nest.featuresJson);
    query.addBindValue(nest.lastSeenAt);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the nest could not be cached: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

QVector<NestRecord> Database::nests(QString* error) const {
    QVector<NestRecord> result;
    QSqlQuery query(database_);
    if (!query.exec(QStringLiteral("SELECT url, nest_id, name, api_major, gateway_version, "
                                   "last_seq, features_json, last_seen_at FROM nests "
                                   "ORDER BY last_seen_at DESC"))) {
        if (error != nullptr) {
            *error =
                QStringLiteral("the cached nests could not be read: ") + query.lastError().text();
        }
        return result;
    }
    while (query.next()) {
        NestRecord nest;
        nest.url = query.value(0).toString();
        nest.nestId = query.value(1).toString();
        nest.name = query.value(2).toString();
        nest.apiMajor = query.value(3).toInt();
        nest.gatewayVersion = query.value(4).toInt();
        nest.lastSequence = query.value(5).toLongLong();
        nest.featuresJson = query.value(6).toByteArray();
        nest.lastSeenAt = query.value(7).toString();
        result.append(std::move(nest));
    }
    return result;
}

bool Database::updateNestSequence(const QString& url, qint64 sequence, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("UPDATE nests SET last_seq = ? WHERE url = ?"));
    query.addBindValue(sequence);
    query.addBindValue(url);
    if (!query.exec()) {
        if (error != nullptr) {
            *error =
                QStringLiteral("the nest sequence could not be saved: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

bool Database::saveMessage(const MessageRecord& message, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral(
        "INSERT INTO messages (channel_id, message_id, author_id, canonical_json, created_at, "
        "edited_at) VALUES (?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(channel_id, message_id) DO UPDATE SET author_id = excluded.author_id, "
        "canonical_json = excluded.canonical_json, created_at = excluded.created_at, "
        "edited_at = excluded.edited_at"));
    query.addBindValue(message.channelId);
    query.addBindValue(message.messageId);
    query.addBindValue(message.authorId);
    query.addBindValue(message.canonicalJson);
    query.addBindValue(message.createdAt);
    query.addBindValue(message.editedAt);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the message could not be cached: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

bool Database::deleteMessage(const QString& channelId, const QString& messageId, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("DELETE FROM messages WHERE channel_id = ? AND message_id = ?"));
    query.addBindValue(channelId);
    query.addBindValue(messageId);
    if (!query.exec()) {
        if (error != nullptr) {
            *error =
                QStringLiteral("the message could not be removed: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

QVector<MessageRecord> Database::messages(const QString& channelId, int limit,
                                          QString* error) const {
    QVector<MessageRecord> result;
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("SELECT channel_id, message_id, author_id, canonical_json, "
                                 "created_at, edited_at FROM messages WHERE channel_id = ? "
                                 "ORDER BY created_at DESC LIMIT ?"));
    query.addBindValue(channelId);
    query.addBindValue(std::clamp(limit, 1, 1000));
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the cached messages could not be read: ") +
                     query.lastError().text();
        }
        return result;
    }
    while (query.next()) {
        MessageRecord message;
        message.channelId = query.value(0).toString();
        message.messageId = query.value(1).toString();
        message.authorId = query.value(2).toString();
        message.canonicalJson = query.value(3).toByteArray();
        message.createdAt = query.value(4).toString();
        message.editedAt = query.value(5).toString();
        result.append(std::move(message));
    }
    std::reverse(result.begin(), result.end());
    return result;
}

bool Database::saveDraft(const QString& channelId, const QString& text, QString* error) {
    QSqlQuery query(database_);
    query.prepare(
        QStringLiteral("INSERT INTO drafts (channel_id, text, updated_at) VALUES (?, ?, ?) "
                       "ON CONFLICT(channel_id) DO UPDATE SET text = excluded.text, "
                       "updated_at = excluded.updated_at"));
    query.addBindValue(channelId);
    query.addBindValue(text);
    query.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the draft could not be saved: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

QString Database::draft(const QString& channelId) const {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("SELECT text FROM drafts WHERE channel_id = ?"));
    query.addBindValue(channelId);
    if (!query.exec() || !query.next()) {
        return {};
    }
    return query.value(0).toString();
}

bool Database::saveReadState(const QString& channelId, const QString& messageId, QString* error) {
    QSqlQuery query(database_);
    query.prepare(
        QStringLiteral("INSERT INTO read_states (channel_id, last_read_message_id, last_read_at) "
                       "VALUES (?, ?, ?) ON CONFLICT(channel_id) DO UPDATE SET "
                       "last_read_message_id = excluded.last_read_message_id, last_read_at = "
                       "excluded.last_read_at"));
    query.addBindValue(channelId);
    query.addBindValue(messageId);
    query.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    if (!query.exec()) {
        if (error != nullptr) {
            *error =
                QStringLiteral("the read state could not be saved: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

QString Database::lastReadMessage(const QString& channelId) const {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("SELECT last_read_message_id FROM read_states "
                                 "WHERE channel_id = ?"));
    query.addBindValue(channelId);
    if (!query.exec() || !query.next()) {
        return {};
    }
    return query.value(0).toString();
}

bool Database::setSetting(const QString& key, const QString& value, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("INSERT INTO settings (key, value) VALUES (?, ?) "
                                 "ON CONFLICT(key) DO UPDATE SET value = excluded.value"));
    query.addBindValue(key);
    query.addBindValue(value);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the setting could not be saved: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

QString Database::setting(const QString& key, const QString& fallback) const {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("SELECT value FROM settings WHERE key = ?"));
    query.addBindValue(key);
    if (!query.exec() || !query.next()) {
        return fallback;
    }
    return query.value(0).toString();
}

bool Database::saveBookmark(const BookmarkRecord& bookmark, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral(
        "INSERT INTO bookmarks (url, display_name, last_connected_at) VALUES (?, ?, ?) "
        "ON CONFLICT(url) DO UPDATE SET display_name = excluded.display_name, "
        "last_connected_at = excluded.last_connected_at"));
    query.addBindValue(bookmark.url);
    query.addBindValue(bookmark.displayName);
    query.addBindValue(bookmark.lastConnectedAt);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the bookmark could not be saved: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

bool Database::removeBookmark(const QString& url, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("DELETE FROM bookmarks WHERE url = ?"));
    query.addBindValue(url);
    if (!query.exec()) {
        if (error != nullptr) {
            *error =
                QStringLiteral("the bookmark could not be removed: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

QVector<BookmarkRecord> Database::bookmarks(QString* error) const {
    QVector<BookmarkRecord> result;
    QSqlQuery query(database_);
    if (!query.exec(QStringLiteral("SELECT url, display_name, last_connected_at FROM bookmarks "
                                   "ORDER BY last_connected_at DESC"))) {
        if (error != nullptr) {
            *error = QStringLiteral("the bookmarks could not be read: ") + query.lastError().text();
        }
        return result;
    }
    while (query.next()) {
        BookmarkRecord bookmark;
        bookmark.url = query.value(0).toString();
        bookmark.displayName = query.value(1).toString();
        bookmark.lastConnectedAt = query.value(2).toString();
        result.append(std::move(bookmark));
    }
    return result;
}

bool Database::enqueueOutbox(const OutboxRecord& entry, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO outbox (nonce, channel_id, request_json, attempts, next_retry_at, "
        "created_at) VALUES (?, ?, ?, ?, ?, ?)"));
    query.addBindValue(entry.nonce);
    query.addBindValue(entry.channelId);
    query.addBindValue(entry.requestJson);
    query.addBindValue(entry.attempts);
    query.addBindValue(entry.nextRetryAt);
    query.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    if (!query.exec()) {
        if (error != nullptr) {
            *error =
                QStringLiteral("the outbox entry could not be saved: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

QVector<OutboxRecord> Database::pendingOutbox(const QString& now, int limit, QString* error) const {
    QVector<OutboxRecord> result;
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("SELECT nonce, channel_id, request_json, attempts, next_retry_at "
                                 "FROM outbox WHERE next_retry_at <= ? "
                                 "ORDER BY next_retry_at LIMIT ?"));
    query.addBindValue(now);
    query.addBindValue(std::clamp(limit, 1, 100));
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the outbox could not be read: ") + query.lastError().text();
        }
        return result;
    }
    while (query.next()) {
        OutboxRecord entry;
        entry.nonce = query.value(0).toString();
        entry.channelId = query.value(1).toString();
        entry.requestJson = query.value(2).toByteArray();
        entry.attempts = query.value(3).toInt();
        entry.nextRetryAt = query.value(4).toString();
        result.append(std::move(entry));
    }
    return result;
}

bool Database::rescheduleOutbox(const QString& nonce, int attempts, const QString& nextRetryAt,
                                QString* error) {
    QSqlQuery query(database_);
    query.prepare(
        QStringLiteral("UPDATE outbox SET attempts = ?, next_retry_at = ? WHERE nonce = ?"));
    query.addBindValue(attempts);
    query.addBindValue(nextRetryAt);
    query.addBindValue(nonce);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the outbox entry could not be rescheduled: ") +
                     query.lastError().text();
        }
        return false;
    }
    return true;
}

bool Database::removeOutbox(const QString& nonce, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("DELETE FROM outbox WHERE nonce = ?"));
    query.addBindValue(nonce);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the outbox entry could not be removed: ") +
                     query.lastError().text();
        }
        return false;
    }
    return true;
}

bool Database::saveRoom(const RoomRow& room, QString* error) {
    QSqlQuery query(database_);
    query.prepare(
        QStringLiteral("INSERT INTO rooms (nest_id, room_id, name, position) VALUES (?, ?, ?, ?) "
                       "ON CONFLICT(nest_id, room_id) DO UPDATE SET name = excluded.name, "
                       "position = excluded.position"));
    query.addBindValue(room.nestId);
    query.addBindValue(room.roomId);
    query.addBindValue(room.name);
    query.addBindValue(room.position);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the room could not be cached: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

QVector<RoomRow> Database::rooms(const QString& nestId, QString* error) const {
    QVector<RoomRow> result;
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("SELECT nest_id, room_id, name, position FROM rooms "
                                 "WHERE nest_id = ? ORDER BY position, room_id"));
    query.addBindValue(nestId);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the rooms could not be read: ") + query.lastError().text();
        }
        return result;
    }
    while (query.next()) {
        RoomRow room;
        room.nestId = query.value(0).toString();
        room.roomId = query.value(1).toString();
        room.name = query.value(2).toString();
        room.position = query.value(3).toInt();
        result.append(std::move(room));
    }
    return result;
}

bool Database::saveChannel(const ChannelRow& channel, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral(
        "INSERT INTO channels (nest_id, channel_id, room_id, type, name, topic, position, "
        "nsfw, slowmode_ms) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(nest_id, channel_id) DO UPDATE SET room_id = excluded.room_id, "
        "type = excluded.type, name = excluded.name, topic = excluded.topic, "
        "position = excluded.position, nsfw = excluded.nsfw, slowmode_ms = excluded.slowmode_ms"));
    query.addBindValue(channel.nestId);
    query.addBindValue(channel.channelId);
    query.addBindValue(channel.roomId);
    query.addBindValue(channel.type);
    query.addBindValue(channel.name);
    query.addBindValue(channel.topic);
    query.addBindValue(channel.position);
    query.addBindValue(channel.nsfw ? 1 : 0);
    query.addBindValue(channel.slowmodeSeconds);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the channel could not be cached: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

QVector<ChannelRow> Database::channels(const QString& nestId, QString* error) const {
    QVector<ChannelRow> result;
    QSqlQuery query(database_);
    query.prepare(QStringLiteral(
        "SELECT nest_id, channel_id, room_id, type, name, topic, position, nsfw, slowmode_ms "
        "FROM channels WHERE nest_id = ? ORDER BY room_id, position, channel_id"));
    query.addBindValue(nestId);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the channels could not be read: ") + query.lastError().text();
        }
        return result;
    }
    while (query.next()) {
        ChannelRow channel;
        channel.nestId = query.value(0).toString();
        channel.channelId = query.value(1).toString();
        channel.roomId = query.value(2).toString();
        channel.type = query.value(3).toString();
        channel.name = query.value(4).toString();
        channel.topic = query.value(5).toString();
        channel.position = query.value(6).toInt();
        channel.nsfw = query.value(7).toInt() != 0;
        channel.slowmodeSeconds = query.value(8).toInt();
        result.append(std::move(channel));
    }
    return result;
}

bool Database::saveMember(const QString& nestId, const QString& userId, const QByteArray& json,
                          QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral(
        "INSERT INTO members (nest_id, user_id, canonical_json) VALUES (?, ?, ?) "
        "ON CONFLICT(nest_id, user_id) DO UPDATE SET canonical_json = excluded.canonical_json"));
    query.addBindValue(nestId);
    query.addBindValue(userId);
    query.addBindValue(json);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the member could not be cached: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

QVector<JsonRow> Database::members(const QString& nestId, QString* error) const {
    QVector<JsonRow> result;
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("SELECT user_id, canonical_json FROM members WHERE nest_id = ? "
                                 "ORDER BY user_id"));
    query.addBindValue(nestId);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the members could not be read: ") + query.lastError().text();
        }
        return result;
    }
    while (query.next()) {
        result.append({query.value(0).toString(), query.value(1).toByteArray()});
    }
    return result;
}

bool Database::deleteMember(const QString& nestId, const QString& userId, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("DELETE FROM members WHERE nest_id = ? AND user_id = ?"));
    query.addBindValue(nestId);
    query.addBindValue(userId);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the member could not be removed: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

bool Database::saveRole(const QString& nestId, const QString& roleId, const QByteArray& json,
                        QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral(
        "INSERT INTO roles (nest_id, role_id, canonical_json) VALUES (?, ?, ?) "
        "ON CONFLICT(nest_id, role_id) DO UPDATE SET canonical_json = excluded.canonical_json"));
    query.addBindValue(nestId);
    query.addBindValue(roleId);
    query.addBindValue(json);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the role could not be cached: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

QVector<JsonRow> Database::roles(const QString& nestId, QString* error) const {
    QVector<JsonRow> result;
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("SELECT role_id, canonical_json FROM roles WHERE nest_id = ? "
                                 "ORDER BY role_id"));
    query.addBindValue(nestId);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the roles could not be read: ") + query.lastError().text();
        }
        return result;
    }
    while (query.next()) {
        result.append({query.value(0).toString(), query.value(1).toByteArray()});
    }
    return result;
}

bool Database::deleteRole(const QString& nestId, const QString& roleId, QString* error) {
    QSqlQuery query(database_);
    query.prepare(QStringLiteral("DELETE FROM roles WHERE nest_id = ? AND role_id = ?"));
    query.addBindValue(nestId);
    query.addBindValue(roleId);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the role could not be removed: ") + query.lastError().text();
        }
        return false;
    }
    return true;
}

bool Database::deleteRoom(const QString& nestId, const QString& roomId, QString* error) {
    if (!database_.transaction()) {
        return false;
    }
    QSqlQuery messages(database_);
    messages.prepare(
        QStringLiteral("DELETE FROM messages WHERE channel_id IN (SELECT channel_id FROM channels "
                       "WHERE nest_id = ? AND room_id = ?)"));
    messages.addBindValue(nestId);
    messages.addBindValue(roomId);
    QSqlQuery channels(database_);
    channels.prepare(QStringLiteral("DELETE FROM channels WHERE nest_id = ? AND room_id = ?"));
    channels.addBindValue(nestId);
    channels.addBindValue(roomId);
    QSqlQuery room(database_);
    room.prepare(QStringLiteral("DELETE FROM rooms WHERE nest_id = ? AND room_id = ?"));
    room.addBindValue(nestId);
    room.addBindValue(roomId);
    if (!messages.exec() || !channels.exec() || !room.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the cached room could not be removed");
        }
        database_.rollback();
        return false;
    }
    return database_.commit();
}

bool Database::deleteChannel(const QString& nestId, const QString& channelId, QString* error) {
    if (!database_.transaction()) {
        return false;
    }
    QSqlQuery messages(database_);
    messages.prepare(QStringLiteral("DELETE FROM messages WHERE channel_id = ?"));
    messages.addBindValue(channelId);
    QSqlQuery channel(database_);
    channel.prepare(QStringLiteral("DELETE FROM channels WHERE nest_id = ? AND channel_id = ?"));
    channel.addBindValue(nestId);
    channel.addBindValue(channelId);
    if (!messages.exec() || !channel.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("the cached channel could not be removed");
        }
        database_.rollback();
        return false;
    }
    return database_.commit();
}

bool Database::clearNestData(const QString& nestId, QString* error) {
    if (!database_.transaction()) {
        if (error != nullptr) {
            *error = QStringLiteral("the cache clear cannot start a transaction");
        }
        return false;
    }
    const QStringList statements = {
        QStringLiteral("DELETE FROM messages WHERE channel_id IN "
                       "(SELECT channel_id FROM channels WHERE nest_id = ?)"),
        QStringLiteral("DELETE FROM channels WHERE nest_id = ?"),
        QStringLiteral("DELETE FROM rooms WHERE nest_id = ?"),
        QStringLiteral("DELETE FROM members WHERE nest_id = ?"),
        QStringLiteral("DELETE FROM roles WHERE nest_id = ?"),
    };
    for (const QString& sql : statements) {
        QSqlQuery query(database_);
        query.prepare(sql);
        query.addBindValue(nestId);
        if (!query.exec()) {
            if (error != nullptr) {
                *error = QStringLiteral("the nest cache could not be cleared: ") +
                         query.lastError().text();
            }
            database_.rollback();
            return false;
        }
    }
    if (!database_.commit()) {
        database_.rollback();
        return false;
    }
    return true;
}

} // namespace huginn::store
