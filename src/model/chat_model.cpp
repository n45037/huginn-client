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

#include "model/chat_model.h"

#include <nlohmann/json.hpp>

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>

#include <utility>

namespace huginn::model {
namespace {

QString clockText(const QString& timestamp) {
    const QDateTime parsed = QDateTime::fromString(timestamp, Qt::ISODateWithMs);
    return parsed.isValid() ? parsed.toLocalTime().toString(QStringLiteral("HH:mm")) : QString();
}

} // namespace

ChatModel::ChatModel(QObject* parent) : QAbstractListModel(parent) {}

void ChatModel::setMessages(QVector<ChatMessage> messages) {
    beginResetModel();
    messages_ = std::move(messages);
    endResetModel();
}

void ChatModel::appendMessage(const ChatMessage& message) {
    for (int row = 0; row < messages_.size(); ++row) {
        if (!message.id.isEmpty() && messages_.at(row).id == message.id) {
            messages_[row] = message;
            const QModelIndex index = createIndex(row, 0);
            emit dataChanged(index, index);
            return;
        }
    }
    const int row = static_cast<int>(messages_.size());
    beginInsertRows({}, row, row);
    messages_.append(message);
    endInsertRows();
}

void ChatModel::clear() {
    beginResetModel();
    messages_.clear();
    endResetModel();
}

int ChatModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(messages_.size());
}

QVariant ChatModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= messages_.size()) {
        return {};
    }
    const ChatMessage& message = messages_.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return message.content;
    case Qt::ToolTipRole:
        return QStringLiteral("%1 %2").arg(message.timeText, message.authorName);
    case MessageIdRole:
        return message.id;
    case ChannelIdRole:
        return message.channelId;
    case AuthorRole:
        return message.authorName;
    case ContentRole:
        return message.content;
    case TimeRole:
        return message.timeText;
    case EditedRole:
        return !message.editedAt.isEmpty();
    case PendingRole:
        return message.pending;
    case FailedRole:
        return message.failed;
    default:
        return {};
    }
}

QHash<int, QByteArray> ChatModel::roleNames() const {
    return {{MessageIdRole, "messageId"}, {ChannelIdRole, "channelId"}, {AuthorRole, "author"},
            {ContentRole, "content"},     {TimeRole, "time"},           {EditedRole, "edited"},
            {PendingRole, "pending"},     {FailedRole, "failed"}};
}

bool shouldNotifyMessage(const ChatMessage& message, const QString& selfUserId,
                         const QString& activeChannelId, bool mentionsOnly) {
    if (message.authorId == selfUserId || message.channelId == activeChannelId) {
        return false;
    }
    return !mentionsOnly || message.mentionedMe;
}

ChatMessage ChatModel::fromJson(const QByteArray& json) {
    ChatMessage message;
    try {
        const auto document = nlohmann::json::parse(json.constData());
        message.id = QString::fromStdString(document.at("id").get<std::string>());
        message.channelId = QString::fromStdString(document.at("channel_id").get<std::string>());
        const auto& author = document.at("author");
        message.authorId = QString::fromStdString(author.at("id").get<std::string>());
        message.authorName = QString::fromStdString(author.at("display_name").get<std::string>());
        message.content = QString::fromStdString(document.at("content").get<std::string>());
        message.createdAt = QString::fromStdString(document.at("created_at").get<std::string>());
        if (document.contains("edited_at") && document["edited_at"].is_string()) {
            message.editedAt = QString::fromStdString(document["edited_at"].get<std::string>());
        }
        if (document.contains("mentions") && document["mentions"].is_array()) {
            for (const auto& mention : document["mentions"]) {
                if (mention.contains("id") && mention["id"].is_string()) {
                    message.mentionedUserIds.append(
                        QString::fromStdString(mention["id"].get<std::string>()));
                }
            }
        }
        message.mentionEveryone = document.value("mention_everyone", false);
        message.timeText = clockText(message.createdAt);
    } catch (const std::exception&) {
        return {};
    }
    return message;
}

} // namespace huginn::model
