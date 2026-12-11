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

#include "model/community_state.h"
#include "model/voice_state.h"

#include <QAbstractItemModel>
#include <QHash>
#include <QModelIndex>
#include <QVector>

namespace huginn::model {

/// A read-only tree: rooms → channels → voice participants.
class ChannelTreeModel final : public QAbstractItemModel {
    Q_OBJECT

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        ChannelIdRole,
        RoomIdRole,
        KindRole,
        TopicRole,
        UnreadCountRole,
        MentionedRole,
        NsfwRole,
        UserIdRole,
        SelfMuteRole,
        SelfDeafRole,
        ServerMuteRole,
        ServerDeafRole,
        SpeakingRole,
    };

    enum class Kind {
        Room,
        Text,
        Voice,
        Participant,
        Unknown,
    };

    explicit ChannelTreeModel(QObject* parent = nullptr);

    void setCommunity(const CommunityState& community);
    void setVoiceRoster(const QString& channelId, const VoiceRoster& roster);
    void clearVoiceRosters();
    void setChannelUnread(const QString& channelId, int count, bool mentioned);
    [[nodiscard]] QModelIndex indexForChannel(const QString& channelId) const;

    [[nodiscard]] QModelIndex index(int row, int column,
                                    const QModelIndex& parent = {}) const override;
    [[nodiscard]] QModelIndex parent(const QModelIndex& child) const override;
    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

private:
    struct Node {
        Kind kind = Kind::Unknown;
        QString id;
        QString name;
        QString topic;
        QString roomId;
        int unread = 0;
        bool mentioned = false;
        bool nsfw = false;
        QString userId;
        bool selfMute = false;
        bool selfDeaf = false;
        bool serverMute = false;
        bool serverDeaf = false;
        bool speaking = false;
        int parent = -1;
        QVector<int> children;
    };

    [[nodiscard]] int nodeId(const QModelIndex& index, bool* ok) const;
    [[nodiscard]] QModelIndex indexForNode(int id, int column = 0) const;
    void rebuild();
    void appendParticipants(int channelIndex, const QString& channelId);
    [[nodiscard]] QString memberName(const QString& userId) const;

    CommunityState community_;
    QHash<QString, VoiceRoster> rosters_;
    QHash<QString, QPair<int, bool>> unreadOverrides_;
    QVector<Node> nodes_;
    QVector<int> roots_;
};

} // namespace huginn::model
