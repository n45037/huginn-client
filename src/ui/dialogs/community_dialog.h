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

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTabWidget;

namespace huginn::ui {

/// Edits rooms, channels, and roles. The dialog emits intents only; the
/// session controller validates permissions and performs the REST mutation.
/// Successful mutations come back through `setCommunity`.
class CommunityDialog final : public QDialog {
    Q_OBJECT

public:
    CommunityDialog(const huginn::model::CommunityState& community, bool canManageChannels,
                    bool canManageRoles, QWidget* parent = nullptr);

    /// Refreshes the three lists without discarding the current selection.
    void setCommunity(const huginn::model::CommunityState& community);

signals:
    void createRoomRequested(const QString& name, int position);
    void updateRoomRequested(const QString& roomId, const QString& name, int position);
    void deleteRoomRequested(const QString& roomId);

    void createChannelRequested(const QString& roomId, const QString& type, const QString& name,
                                const QString& topic, int position, bool nsfw, int slowmodeSeconds);
    void updateChannelRequested(const QString& channelId, const QString& name, const QString& topic,
                                int position, bool nsfw, int slowmodeSeconds);
    void deleteChannelRequested(const QString& channelId);

    void createRoleRequested(const QString& name, const QString& color, quint64 permissions,
                             int position, bool hoist, bool mentionable);
    void updateRoleRequested(const QString& roleId, const QString& name, const QString& color,
                             quint64 permissions, int position, bool hoist, bool mentionable);
    void deleteRoleRequested(const QString& roleId);

private:
    QWidget* buildRoomsTab();
    QWidget* buildChannelsTab();
    QWidget* buildRolesTab();

    void rebuildRooms();
    void rebuildChannels();
    void rebuildRoles();
    void selectRoom(int row);
    void selectChannel(int row);
    void selectRole(int row);
    [[nodiscard]] QString currentRoomId() const;
    [[nodiscard]] QString currentChannelId() const;
    [[nodiscard]] QString currentRoleId() const;

    huginn::model::CommunityState community_;
    bool canManageChannels_ = false;
    bool canManageRoles_ = false;
    bool updating_ = false;

    QTabWidget* tabs_ = nullptr;

    QListWidget* roomList_ = nullptr;
    QLineEdit* roomName_ = nullptr;
    QSpinBox* roomPosition_ = nullptr;
    QPushButton* roomAdd_ = nullptr;
    QPushButton* roomSave_ = nullptr;
    QPushButton* roomDelete_ = nullptr;

    QListWidget* channelList_ = nullptr;
    QComboBox* channelRoom_ = nullptr;
    QComboBox* channelType_ = nullptr;
    QLineEdit* channelName_ = nullptr;
    QLineEdit* channelTopic_ = nullptr;
    QSpinBox* channelPosition_ = nullptr;
    QCheckBox* channelNsfw_ = nullptr;
    QSpinBox* channelSlowmode_ = nullptr;
    QPushButton* channelAdd_ = nullptr;
    QPushButton* channelSave_ = nullptr;
    QPushButton* channelDelete_ = nullptr;

    QListWidget* roleList_ = nullptr;
    QLineEdit* roleName_ = nullptr;
    QLineEdit* roleColor_ = nullptr;
    QLineEdit* rolePermissions_ = nullptr;
    QSpinBox* rolePosition_ = nullptr;
    QCheckBox* roleHoist_ = nullptr;
    QCheckBox* roleMentionable_ = nullptr;
    QPushButton* roleAdd_ = nullptr;
    QPushButton* roleSave_ = nullptr;
    QPushButton* roleDelete_ = nullptr;
};

} // namespace huginn::ui
