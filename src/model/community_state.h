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

#include <QString>
#include <QStringList>
#include <QVector>

namespace huginn::model {

struct CommunityRoom {
    QString id;
    QString name;
    int position = 0;
};

struct CommunityChannel {
    QString id;
    QString roomId;
    QString type;
    QString name;
    QString topic;
    int position = 0;
    bool nsfw = false;
    int slowmodeSeconds = 0;
    int unreadCount = 0;
    bool mentioned = false;
};

struct CommunityMember {
    QString userId;
    QString displayName;
    QString nickname;
    QStringList roleIds;
    bool owner = false;
    /// Ephemeral presence: `online`, `idle`, `dnd`, `offline`, or a future
    /// value. It is never written to the cache.
    QString presence = QStringLiteral("offline");
};

struct CommunityRole {
    QString id;
    QString name;
    QString color;
    quint64 permissions = 0;
    int position = 0;
    bool hoist = false;
    bool mentionable = false;
    bool isDefault = false;
};

/// A plain snapshot of the nest's public community state. Widgets render it;
/// the session controller owns the live copy.
struct CommunityState {
    QString nestId;
    QString nestName;
    QVector<CommunityRoom> rooms;
    QVector<CommunityChannel> channels;
    QVector<CommunityMember> members;
    QVector<CommunityRole> roles;
};

} // namespace huginn::model
