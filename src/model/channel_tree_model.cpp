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

#include "model/channel_tree_model.h"

#include <QCoreApplication>

#include <algorithm>

namespace huginn::model {
namespace {

bool channelLess(const CommunityChannel& left, const CommunityChannel& right) {
    if (left.position != right.position) {
        return left.position < right.position;
    }
    return left.id < right.id;
}

} // namespace

ChannelTreeModel::ChannelTreeModel(QObject* parent) : QAbstractItemModel(parent) {}

void ChannelTreeModel::setCommunity(const CommunityState& community) {
    community_ = community;
    unreadOverrides_.clear();
    rebuild();
}

void ChannelTreeModel::setVoiceRoster(const QString& channelId, const VoiceRoster& roster) {
    const auto current = rosters_.constFind(channelId);
    QStringList currentIds;
    QStringList nextIds;
    if (current != rosters_.cend()) {
        for (const auto& participant : *current) {
            currentIds.append(participant.userId);
        }
    }
    for (const auto& participant : roster) {
        nextIds.append(participant.userId);
    }
    currentIds.sort();
    nextIds.sort();
    const bool membershipChanged = current == rosters_.cend() || currentIds != nextIds;
    rosters_[channelId] = roster;
    if (membershipChanged) {
        rebuild();
        return;
    }

    const auto roles =
        QVector<int>{SelfMuteRole, SelfDeafRole, ServerMuteRole, ServerDeafRole, SpeakingRole};
    for (int index = 0; index < nodes_.size(); ++index) {
        Node& node = nodes_[index];
        if (node.kind != Kind::Participant || node.id != channelId) {
            continue;
        }
        const auto participant =
            std::find_if(roster.cbegin(), roster.cend(), [&node](const auto& candidate) {
                return candidate.userId == node.userId;
            });
        if (participant == roster.cend()) {
            continue;
        }
        node.selfMute = participant->selfMute;
        node.selfDeaf = participant->selfDeaf;
        node.serverMute = participant->serverMute;
        node.serverDeaf = participant->serverDeaf;
        node.speaking = participant->speaking;
        emit dataChanged(indexForNode(index, 0), indexForNode(index, 1), roles);
    }
}

void ChannelTreeModel::setChannelUnread(const QString& channelId, int count, bool mentioned) {
    for (int index = 0; index < nodes_.size(); ++index) {
        Node& node = nodes_[index];
        if (node.kind != Kind::Text || node.id != channelId) {
            continue;
        }
        if (node.unread == count && node.mentioned == mentioned) {
            return;
        }
        node.unread = qMax(0, count);
        node.mentioned = mentioned;
        unreadOverrides_.insert(channelId, {node.unread, node.mentioned});
        emit dataChanged(indexForNode(index, 0), indexForNode(index, 1),
                         {UnreadCountRole, MentionedRole});
        return;
    }
}

void ChannelTreeModel::clearVoiceRosters() {
    if (rosters_.isEmpty()) {
        return;
    }
    rosters_.clear();
    rebuild();
}

void ChannelTreeModel::rebuild() {
    beginResetModel();
    nodes_.clear();
    roots_.clear();

    QVector<CommunityRoom> rooms = community_.rooms;
    std::sort(rooms.begin(), rooms.end(),
              [](const CommunityRoom& left, const CommunityRoom& right) {
                  if (left.position != right.position) {
                      return left.position < right.position;
                  }
                  return left.id < right.id;
              });

    for (const auto& room : rooms) {
        Node roomNode;
        roomNode.kind = Kind::Room;
        roomNode.id = room.id;
        roomNode.name = room.name;
        const int roomIndex = static_cast<int>(nodes_.size());
        nodes_.append(roomNode);
        roots_.append(roomIndex);

        QVector<CommunityChannel> channels;
        for (const auto& channel : community_.channels) {
            if (channel.roomId == room.id) {
                channels.append(channel);
            }
        }
        std::sort(channels.begin(), channels.end(), channelLess);
        for (const auto& channel : channels) {
            Node channelNode;
            channelNode.id = channel.id;
            channelNode.name = channel.name;
            channelNode.topic = channel.topic;
            channelNode.roomId = channel.roomId;
            const auto override = unreadOverrides_.constFind(channel.id);
            channelNode.unread =
                override == unreadOverrides_.cend() ? channel.unreadCount : override->first;
            channelNode.mentioned =
                override == unreadOverrides_.cend() ? channel.mentioned : override->second;
            channelNode.nsfw = channel.nsfw;
            channelNode.parent = roomIndex;
            if (channel.type == QStringLiteral("text")) {
                channelNode.kind = Kind::Text;
            } else if (channel.type == QStringLiteral("voice")) {
                channelNode.kind = Kind::Voice;
            } else {
                channelNode.kind = Kind::Unknown;
            }
            const int channelIndex = static_cast<int>(nodes_.size());
            nodes_.append(channelNode);
            nodes_[roomIndex].children.append(channelIndex);
            if (channelNode.kind == Kind::Voice) {
                appendParticipants(channelIndex, channel.id);
            }
        }
    }
    endResetModel();
}

void ChannelTreeModel::appendParticipants(int channelIndex, const QString& channelId) {
    VoiceRoster roster = rosters_.value(channelId);
    std::sort(roster.begin(), roster.end(),
              [this](const VoiceParticipant& left, const VoiceParticipant& right) {
                  const QString leftName = memberName(left.userId);
                  const QString rightName = memberName(right.userId);
                  const int compare = leftName.compare(rightName, Qt::CaseInsensitive);
                  if (compare != 0) {
                      return compare < 0;
                  }
                  return left.userId < right.userId;
              });
    for (const auto& participant : roster) {
        Node node;
        node.kind = Kind::Participant;
        node.id = channelId;
        node.roomId = nodes_.at(channelIndex).roomId;
        node.userId = participant.userId;
        node.name = memberName(participant.userId);
        node.selfMute = participant.selfMute;
        node.selfDeaf = participant.selfDeaf;
        node.serverMute = participant.serverMute;
        node.serverDeaf = participant.serverDeaf;
        node.speaking = participant.speaking;
        node.parent = channelIndex;
        const int participantIndex = static_cast<int>(nodes_.size());
        nodes_.append(node);
        nodes_[channelIndex].children.append(participantIndex);
    }
}

QString ChannelTreeModel::memberName(const QString& userId) const {
    const auto member = std::find_if(
        community_.members.cbegin(), community_.members.cend(),
        [&userId](const CommunityMember& candidate) { return candidate.userId == userId; });
    if (member == community_.members.cend()) {
        return QCoreApplication::translate("ChannelTreeModel", "Unknown member");
    }
    return member->nickname.isEmpty() ? member->displayName : member->nickname;
}

QModelIndex ChannelTreeModel::indexForChannel(const QString& channelId) const {
    for (int index = 0; index < nodes_.size(); ++index) {
        if (nodes_.at(index).id == channelId && nodes_.at(index).kind != Kind::Room &&
            nodes_.at(index).kind != Kind::Participant) {
            return indexForNode(index);
        }
    }
    return {};
}

int ChannelTreeModel::nodeId(const QModelIndex& index, bool* ok) const {
    if (!index.isValid() || index.internalId() == 0) {
        if (ok != nullptr) {
            *ok = false;
        }
        return -1;
    }
    if (ok != nullptr) {
        *ok = true;
    }
    return static_cast<int>(index.internalId() - 1);
}

QModelIndex ChannelTreeModel::indexForNode(int id, int column) const {
    if (id < 0 || id >= nodes_.size()) {
        return {};
    }
    const int parent = nodes_.at(id).parent;
    int row = 0;
    if (parent < 0) {
        row = static_cast<int>(roots_.indexOf(id));
    } else {
        row = static_cast<int>(nodes_.at(parent).children.indexOf(id));
    }
    return createIndex(row, column, static_cast<quintptr>(id + 1));
}

QModelIndex ChannelTreeModel::index(int row, int column, const QModelIndex& parent) const {
    if (column < 0 || column >= columnCount(parent) || row < 0) {
        return {};
    }
    if (!parent.isValid()) {
        if (row >= roots_.size()) {
            return {};
        }
        return createIndex(row, column, static_cast<quintptr>(roots_.at(row) + 1));
    }
    bool ok = false;
    const int parentId = nodeId(parent, &ok);
    if (!ok || parentId >= nodes_.size()) {
        return {};
    }
    const auto& children = nodes_.at(parentId).children;
    if (row >= children.size()) {
        return {};
    }
    return createIndex(row, column, static_cast<quintptr>(children.at(row) + 1));
}

QModelIndex ChannelTreeModel::parent(const QModelIndex& child) const {
    bool ok = false;
    const int id = nodeId(child, &ok);
    if (!ok || id >= nodes_.size()) {
        return {};
    }
    const int parentId = nodes_.at(id).parent;
    return parentId < 0 ? QModelIndex() : indexForNode(parentId);
}

int ChannelTreeModel::rowCount(const QModelIndex& parent) const {
    if (!parent.isValid()) {
        return static_cast<int>(roots_.size());
    }
    bool ok = false;
    const int id = nodeId(parent, &ok);
    if (!ok || id >= nodes_.size()) {
        return 0;
    }
    return static_cast<int>(nodes_.at(id).children.size());
}

int ChannelTreeModel::columnCount(const QModelIndex& parent) const {
    Q_UNUSED(parent);
    return 2;
}

QVariant ChannelTreeModel::data(const QModelIndex& index, int role) const {
    bool ok = false;
    const int id = nodeId(index, &ok);
    if (!ok || id >= nodes_.size()) {
        return {};
    }
    const Node& node = nodes_.at(id);
    switch (role) {
    case Qt::DisplayRole:
        if (index.column() == 1) {
            return node.kind != Kind::Room && node.kind != Kind::Participant && node.unread > 0
                       ? QString::number(node.unread)
                       : QString();
        }
        return node.name;
    case Qt::ToolTipRole:
        return node.topic.isEmpty() ? QVariant() : node.topic;
    case Qt::TextAlignmentRole:
        return index.column() == 1 ? QVariant(Qt::AlignRight | Qt::AlignVCenter)
                                   : QVariant(Qt::AlignLeft | Qt::AlignVCenter);
    case NameRole:
        return node.name;
    case ChannelIdRole:
        return node.id;
    case RoomIdRole:
        return node.roomId;
    case KindRole:
        return static_cast<int>(node.kind);
    case TopicRole:
        return node.topic;
    case UnreadCountRole:
        return node.unread;
    case MentionedRole:
        return node.mentioned;
    case NsfwRole:
        return node.nsfw;
    case UserIdRole:
        return node.userId;
    case SelfMuteRole:
        return node.selfMute;
    case SelfDeafRole:
        return node.selfDeaf;
    case ServerMuteRole:
        return node.serverMute;
    case ServerDeafRole:
        return node.serverDeaf;
    case SpeakingRole:
        return node.speaking;
    default:
        return {};
    }
}

Qt::ItemFlags ChannelTreeModel::flags(const QModelIndex& index) const {
    if (!index.isValid()) {
        return Qt::NoItemFlags;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

QHash<int, QByteArray> ChannelTreeModel::roleNames() const {
    return {{NameRole, "name"},
            {ChannelIdRole, "channelId"},
            {RoomIdRole, "roomId"},
            {KindRole, "kind"},
            {TopicRole, "topic"},
            {UnreadCountRole, "unreadCount"},
            {MentionedRole, "mentioned"},
            {NsfwRole, "nsfw"},
            {UserIdRole, "userId"},
            {SelfMuteRole, "selfMute"},
            {SelfDeafRole, "selfDeaf"},
            {ServerMuteRole, "serverMute"},
            {ServerDeafRole, "serverDeaf"},
            {SpeakingRole, "speaking"}};
}

} // namespace huginn::model
