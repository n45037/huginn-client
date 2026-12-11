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

#include "model/member_list_model.h"

#include <QCoreApplication>
#include <QPair>

#include <algorithm>

namespace huginn::model {
namespace {

QString translated(const char* text) {
    return QCoreApplication::translate("MemberListModel", text);
}

bool nameLess(const QPair<QString, const CommunityMember*>& left,
              const QPair<QString, const CommunityMember*>& right) {
    const int compare = left.first.compare(right.first, Qt::CaseInsensitive);
    if (compare != 0) {
        return compare < 0;
    }
    return left.second->userId < right.second->userId;
}

} // namespace

MemberListModel::MemberListModel(QObject* parent) : QAbstractListModel(parent) {}

void MemberListModel::setCommunity(const CommunityState& community) {
    community_ = community;
    rebuild();
}

void MemberListModel::setVoiceRoster(const QString& channelId, const VoiceRoster& roster) {
    rosters_[channelId] = roster;
    rebuild();
}

void MemberListModel::clearVoiceRosters() {
    if (rosters_.isEmpty()) {
        return;
    }
    rosters_.clear();
    rebuild();
}

int MemberListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(entries_.size());
}

QVariant MemberListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= entries_.size()) {
        return {};
    }
    const Entry& entry = entries_.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        if (entry.kind == Header) {
            return entry.name;
        }
        if (entry.voiceChannelId.isEmpty()) {
            return entry.displayName;
        }
        return tr("%1 · %2").arg(entry.displayName, entry.voiceChannelName);
    case Qt::ToolTipRole:
        if (entry.kind == Header) {
            return {};
        }
        if (!entry.voiceChannelId.isEmpty()) {
            return tr("%1 is in %2").arg(entry.name, entry.voiceChannelName);
        }
        return tr("Presence: %1").arg(entry.presence);
    case KindRole:
        return static_cast<int>(entry.kind);
    case UserIdRole:
        return entry.id;
    case NameRole:
        return entry.name;
    case GroupRole:
        return entry.group;
    case RoleColorRole:
        return entry.color;
    case PresenceRole:
        return entry.presence;
    case OwnerRole:
        return entry.owner;
    case VoiceChannelIdRole:
        return entry.voiceChannelId;
    case VoiceChannelNameRole:
        return entry.voiceChannelName;
    case SelfMuteRole:
        return entry.selfMute;
    case SelfDeafRole:
        return entry.selfDeaf;
    case ServerMuteRole:
        return entry.serverMute;
    case ServerDeafRole:
        return entry.serverDeaf;
    case SpeakingRole:
        return entry.speaking;
    default:
        return {};
    }
}

Qt::ItemFlags MemberListModel::flags(const QModelIndex& index) const {
    if (!index.isValid()) {
        return Qt::NoItemFlags;
    }
    if (entries_.at(index.row()).kind == Header) {
        return Qt::NoItemFlags;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

QHash<int, QByteArray> MemberListModel::roleNames() const {
    return {{KindRole, "kind"},
            {UserIdRole, "userId"},
            {NameRole, "name"},
            {GroupRole, "group"},
            {RoleColorRole, "roleColor"},
            {PresenceRole, "presence"},
            {OwnerRole, "owner"},
            {VoiceChannelIdRole, "voiceChannelId"},
            {VoiceChannelNameRole, "voiceChannelName"},
            {SelfMuteRole, "selfMute"},
            {SelfDeafRole, "selfDeaf"},
            {ServerMuteRole, "serverMute"},
            {ServerDeafRole, "serverDeaf"},
            {SpeakingRole, "speaking"}};
}

void MemberListModel::rebuild() {
    beginResetModel();
    entries_.clear();

    QVector<QPair<QString, const CommunityMember*>> owners;
    QVector<QPair<QString, const CommunityMember*>> online;
    QVector<QPair<QString, const CommunityMember*>> offline;
    owners.reserve(community_.members.size());
    for (const auto& member : community_.members) {
        const QString name = memberName(member);
        if (member.owner) {
            owners.append({name, &member});
        } else if (isOnline(member.presence)) {
            online.append({name, &member});
        } else {
            offline.append({name, &member});
        }
    }
    std::sort(owners.begin(), owners.end(), nameLess);
    std::sort(online.begin(), online.end(), nameLess);
    std::sort(offline.begin(), offline.end(), nameLess);

    const auto appendGroup = [this](const QString& group, const QString& label,
                                    const QVector<QPair<QString, const CommunityMember*>>& rows) {
        if (rows.isEmpty()) {
            return;
        }
        Entry header;
        header.kind = Header;
        header.group = group;
        header.name = label;
        entries_.append(std::move(header));
        for (const auto& row : rows) {
            const CommunityMember& member = *row.second;
            Entry entry;
            entry.kind = Member;
            entry.id = member.userId;
            entry.name = row.first;
            entry.group = group;
            entry.color = roleColor(member);
            entry.presence = member.presence;
            entry.owner = member.owner;

            const QString presence = member.presence;
            QString prefix;
            if (presence == QStringLiteral("online")) {
                prefix = QStringLiteral("● ");
            } else if (presence == QStringLiteral("idle")) {
                prefix = QStringLiteral("◐ ");
            } else if (presence == QStringLiteral("dnd")) {
                prefix = QStringLiteral("● ");
            } else {
                prefix = QStringLiteral("○ ");
            }

            for (auto it = rosters_.constBegin(); it != rosters_.constEnd(); ++it) {
                const auto participant = std::find_if(it.value().cbegin(), it.value().cend(),
                                                      [&member](const VoiceParticipant& candidate) {
                                                          return candidate.userId == member.userId;
                                                      });
                if (participant == it.value().cend()) {
                    continue;
                }
                entry.voiceChannelId = it.key();
                entry.voiceChannelName = voiceChannelName(it.key());
                if (entry.voiceChannelName.isEmpty()) {
                    entry.voiceChannelName = tr("Voice");
                }
                entry.selfMute = participant->selfMute;
                entry.selfDeaf = participant->selfDeaf;
                entry.serverMute = participant->serverMute;
                entry.serverDeaf = participant->serverDeaf;
                entry.speaking = participant->speaking;
                break;
            }

            entry.displayName = prefix + row.first;
            if (!entry.voiceChannelId.isEmpty() &&
                (entry.selfMute || entry.serverMute || entry.selfDeaf || entry.serverDeaf)) {
                entry.voiceChannelName +=
                    entry.selfDeaf || entry.serverDeaf ? tr(" (deafened)") : tr(" (muted)");
            }
            entries_.append(std::move(entry));
        }
    };

    appendGroup(QStringLiteral("owner"), translated("Owner"), owners);
    appendGroup(QStringLiteral("online"), translated("Online"), online);
    appendGroup(QStringLiteral("offline"), translated("Offline"), offline);
    endResetModel();
}

QString MemberListModel::memberName(const CommunityMember& member) const {
    if (!member.nickname.isEmpty()) {
        return member.nickname;
    }
    if (!member.displayName.isEmpty()) {
        return member.displayName;
    }
    return translated("Unknown member");
}

QString MemberListModel::voiceChannelName(const QString& channelId) const {
    const auto channel = std::find_if(
        community_.channels.cbegin(), community_.channels.cend(),
        [&channelId](const CommunityChannel& candidate) { return candidate.id == channelId; });
    return channel == community_.channels.cend() ? QString() : channel->name;
}

QString MemberListModel::roleColor(const CommunityMember& member) const {
    QString color;
    int position = -1;
    for (const auto& role : community_.roles) {
        if (role.color.isEmpty() || role.color == QStringLiteral("#000000")) {
            continue;
        }
        if (!role.isDefault && !member.roleIds.contains(role.id)) {
            continue;
        }
        if (role.position >= position) {
            position = role.position;
            color = role.color;
        }
    }
    return color;
}

bool MemberListModel::isOnline(const QString& presence) const {
    return presence == QStringLiteral("online") || presence == QStringLiteral("idle") ||
           presence == QStringLiteral("dnd");
}

} // namespace huginn::model
