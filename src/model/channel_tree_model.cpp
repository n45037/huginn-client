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
    beginResetModel();
    nodes_.clear();
    roots_.clear();

    QVector<CommunityRoom> rooms = community.rooms;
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
        for (const auto& channel : community.channels) {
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
            channelNode.unread = channel.unreadCount;
            channelNode.mentioned = channel.mentioned;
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
        }
    }
    endResetModel();
}

QModelIndex ChannelTreeModel::indexForChannel(const QString& channelId) const {
    for (int index = 0; index < nodes_.size(); ++index) {
        if (nodes_.at(index).id == channelId && nodes_.at(index).kind != Kind::Room) {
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
            return node.kind != Kind::Room && node.unread > 0 ? QString::number(node.unread)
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
    return {{NameRole, "name"},           {ChannelIdRole, "channelId"},
            {RoomIdRole, "roomId"},       {KindRole, "kind"},
            {TopicRole, "topic"},         {UnreadCountRole, "unreadCount"},
            {MentionedRole, "mentioned"}, {NsfwRole, "nsfw"}};
}

} // namespace huginn::model
