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

#include <QAbstractListModel>
#include <QHash>
#include <QString>
#include <QVector>

namespace huginn::model {

/// Renders the member directory as a flat list of group headers and members.
/// Owners come first, then online members (online, idle, and dnd), then
/// offline or unknown presence. Voice membership is shown as a suffix.
class MemberListModel final : public QAbstractListModel {
    Q_OBJECT

public:
    enum Kind {
        Header = 0,
        Member = 1,
    };

    enum Role {
        KindRole = Qt::UserRole + 1,
        UserIdRole,
        NameRole,
        GroupRole,
        RoleColorRole,
        PresenceRole,
        OwnerRole,
        VoiceChannelIdRole,
        VoiceChannelNameRole,
        SelfMuteRole,
        SelfDeafRole,
        ServerMuteRole,
        ServerDeafRole,
        SpeakingRole,
    };

    explicit MemberListModel(QObject* parent = nullptr);

    void setCommunity(const CommunityState& community);
    void setVoiceRoster(const QString& channelId, const VoiceRoster& roster);
    void clearVoiceRosters();

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

private:
    struct Entry {
        Kind kind = Header;
        QString id;
        QString name;
        QString displayName;
        QString group;
        QString color;
        QString presence;
        QString voiceChannelId;
        QString voiceChannelName;
        bool owner = false;
        bool selfMute = false;
        bool selfDeaf = false;
        bool serverMute = false;
        bool serverDeaf = false;
        bool speaking = false;
    };

    void rebuild();
    [[nodiscard]] QString memberName(const CommunityMember& member) const;
    [[nodiscard]] QString voiceChannelName(const QString& channelId) const;
    [[nodiscard]] QString roleColor(const CommunityMember& member) const;
    [[nodiscard]] bool isOnline(const QString& presence) const;

    CommunityState community_;
    QHash<QString, VoiceRoster> rosters_;
    QVector<Entry> entries_;
};

} // namespace huginn::model
