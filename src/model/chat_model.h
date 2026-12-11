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

#include <QAbstractListModel>
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace huginn::model {

struct ChatMessage {
    QString id;
    QString channelId;
    QString authorId;
    QString authorName;
    QString content;
    QString createdAt;
    QString editedAt;
    QString timeText;
    QStringList mentionedUserIds;
    bool mentionEveryone = false;
    bool mentionedMe = false;
    bool pending = false;
    bool failed = false;
};

/// True when a newly appended message should raise a local desktop
/// notification. Self messages, the active channel, and (in mentions-only
/// mode) non-mentions are ignored.
[[nodiscard]] bool shouldNotifyMessage(const ChatMessage& message, const QString& selfUserId,
                                       const QString& activeChannelId, bool mentionsOnly);

/// A flat, append-only chat timeline. The session controller owns the message
/// cache; the model only renders value rows.
class ChatModel final : public QAbstractListModel {
    Q_OBJECT

public:
    enum Role {
        MessageIdRole = Qt::UserRole + 1,
        ChannelIdRole,
        AuthorRole,
        ContentRole,
        TimeRole,
        EditedRole,
        PendingRole,
        FailedRole,
    };

    explicit ChatModel(QObject* parent = nullptr);

    void setMessages(QVector<ChatMessage> messages);
    void appendMessage(const ChatMessage& message);
    void clear();

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    /// Parses a canonical `Message` JSON object from a dispatch or REST body.
    [[nodiscard]] static ChatMessage fromJson(const QByteArray& json);

private:
    QVector<ChatMessage> messages_;
};

} // namespace huginn::model
