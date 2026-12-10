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
#include <QVector>

namespace huginn::model {

/// UI-facing connection state. C06 replaces the manual transitions with the
/// gateway-driven session state; the values stay the same.
enum class ConnectionState {
    Disconnected,
    Connecting,
    Online,
    Reconnecting,
    Offline,
    Incompatible,
};

struct VoiceParticipantRow {
    QString name;
    bool muted = false;
    bool deafened = false;
    bool speaking = false;
};

struct ChannelRow {
    QString name;
    QString topic;
    int unreadCount = 0;
    bool mentioned = false;
    bool voice = false;
    QVector<VoiceParticipantRow> participants;
};

struct RoomRow {
    QString name;
    QVector<ChannelRow> channels;
};

struct ChatTabRow {
    QString title;
    int unreadCount = 0;
    bool mentioned = false;
};

struct MessageRow {
    QString time;
    QString author;
    QString text;
};

/// A plain value snapshot for the static shell. Widgets render it and never
/// fetch, persist, or decode protocol payloads.
struct ShellState {
    ConnectionState connection = ConnectionState::Disconnected;
    QString nestName;
    QString userName;
    int onlineCount = 0;
    int latencyMs = -1;

    QVector<RoomRow> rooms;
    QVector<ChatTabRow> tabs;
    QVector<MessageRow> messages;

    QString voiceChannelName;
    int voiceParticipantCount = 0;
    bool voiceMuted = false;
    bool voiceDeafened = false;

    int reconnectSeconds = 0;
    QString errorText;
};

} // namespace huginn::model
