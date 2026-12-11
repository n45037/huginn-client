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

#include "ui/dialogs/community_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace huginn::ui {
namespace {

QPushButton* makeButton(const QString& text, const QString& name, QWidget* parent) {
    auto* button = new QPushButton(text, parent);
    button->setObjectName(name);
    return button;
}

QLabel* makeHint(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setWordWrap(true);
    return label;
}

} // namespace

CommunityDialog::CommunityDialog(const huginn::model::CommunityState& community,
                                 bool canManageChannels, bool canManageRoles, QWidget* parent)
    : QDialog(parent), canManageChannels_(canManageChannels), canManageRoles_(canManageRoles) {
    setObjectName(QStringLiteral("communityDialog"));
    setWindowTitle(tr("Community management"));
    setModal(true);
    resize(720, 520);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 18, 18, 18);
    layout->setSpacing(10);

    auto* title = new QLabel(tr("Community management"), this);
    title->setObjectName(QStringLiteral("communityTitle"));
    layout->addWidget(title);

    tabs_ = new QTabWidget(this);
    tabs_->setObjectName(QStringLiteral("communityTabs"));
    tabs_->addTab(buildRoomsTab(), tr("Rooms"));
    tabs_->addTab(buildChannelsTab(), tr("Channels"));
    tabs_->addTab(buildRolesTab(), tr("Roles"));
    layout->addWidget(tabs_, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    setCommunity(community);
}

void CommunityDialog::setCommunity(const huginn::model::CommunityState& community) {
    const auto sameRoom = [](const auto& left, const auto& right) {
        return left.id == right.id && left.name == right.name && left.position == right.position;
    };
    const auto sameChannel = [](const auto& left, const auto& right) {
        return left.id == right.id && left.roomId == right.roomId && left.type == right.type &&
               left.name == right.name && left.topic == right.topic &&
               left.position == right.position && left.nsfw == right.nsfw &&
               left.slowmodeSeconds == right.slowmodeSeconds;
    };
    const auto sameRole = [](const auto& left, const auto& right) {
        return left.id == right.id && left.name == right.name && left.color == right.color &&
               left.permissions == right.permissions && left.position == right.position &&
               left.hoist == right.hoist && left.mentionable == right.mentionable &&
               left.isDefault == right.isDefault;
    };
    const bool unchanged = community_.rooms.size() == community.rooms.size() &&
                           std::equal(community_.rooms.cbegin(), community_.rooms.cend(),
                                      community.rooms.cbegin(), sameRoom) &&
                           community_.channels.size() == community.channels.size() &&
                           std::equal(community_.channels.cbegin(), community_.channels.cend(),
                                      community.channels.cbegin(), sameChannel) &&
                           community_.roles.size() == community.roles.size() &&
                           std::equal(community_.roles.cbegin(), community_.roles.cend(),
                                      community.roles.cbegin(), sameRole);
    community_ = community;
    if (unchanged) {
        // Presence and member events do not change the management tabs. Do not
        // reset a form the user is editing for an unrelated event.
        return;
    }
    rebuildRooms();
    rebuildChannels();
    rebuildRoles();
}

QWidget* CommunityDialog::buildRoomsTab() {
    auto* page = new QWidget(this);
    auto* layout = new QHBoxLayout(page);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(12);

    roomList_ = new QListWidget(page);
    roomList_->setObjectName(QStringLiteral("roomList"));
    roomList_->setAlternatingRowColors(true);
    layout->addWidget(roomList_, 1);

    auto* form = new QWidget(page);
    auto* formLayout = new QFormLayout(form);
    formLayout->setContentsMargins(0, 0, 0, 0);
    formLayout->setSpacing(8);

    roomName_ = new QLineEdit(form);
    roomName_->setObjectName(QStringLiteral("roomNameEdit"));
    roomName_->setMaxLength(100);
    formLayout->addRow(tr("Name"), roomName_);

    roomPosition_ = new QSpinBox(form);
    roomPosition_->setObjectName(QStringLiteral("roomPositionSpin"));
    roomPosition_->setRange(0, 1000);
    formLayout->addRow(tr("Position"), roomPosition_);

    auto* actions = new QHBoxLayout();
    roomAdd_ = makeButton(tr("Add"), QStringLiteral("roomAddButton"), form);
    roomSave_ = makeButton(tr("Save"), QStringLiteral("roomSaveButton"), form);
    roomDelete_ = makeButton(tr("Delete"), QStringLiteral("roomDeleteButton"), form);
    actions->addWidget(roomAdd_);
    actions->addWidget(roomSave_);
    actions->addWidget(roomDelete_);
    formLayout->addRow(actions);
    formLayout->addRow(makeHint(tr("Rooms group channels. Deleting a room also removes its "
                                   "channels."),
                                form));
    layout->addWidget(form, 1);

    const auto setEnabled = [this](bool enabled) {
        roomName_->setEnabled(enabled);
        roomPosition_->setEnabled(enabled);
        roomAdd_->setEnabled(enabled);
        roomSave_->setEnabled(enabled);
        roomDelete_->setEnabled(enabled);
    };
    setEnabled(canManageChannels_);
    if (!canManageChannels_) {
        page->setToolTip(tr("You do not have permission to manage rooms."));
    }

    connect(roomList_, &QListWidget::currentRowChanged, this, &CommunityDialog::selectRoom);
    connect(roomAdd_, &QPushButton::clicked, this, [this] {
        if (roomName_->text().trimmed().isEmpty()) {
            return;
        }
        emit createRoomRequested(roomName_->text().trimmed(), roomPosition_->value());
    });
    connect(roomSave_, &QPushButton::clicked, this, [this] {
        const QString id = currentRoomId();
        if (id.isEmpty() || roomName_->text().trimmed().isEmpty()) {
            return;
        }
        emit updateRoomRequested(id, roomName_->text().trimmed(), roomPosition_->value());
    });
    connect(roomDelete_, &QPushButton::clicked, this, [this] {
        const QString id = currentRoomId();
        if (!id.isEmpty()) {
            emit deleteRoomRequested(id);
        }
    });
    return page;
}

QWidget* CommunityDialog::buildChannelsTab() {
    auto* page = new QWidget(this);
    auto* layout = new QHBoxLayout(page);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(12);

    channelList_ = new QListWidget(page);
    channelList_->setObjectName(QStringLiteral("channelList"));
    channelList_->setAlternatingRowColors(true);
    layout->addWidget(channelList_, 1);

    auto* form = new QWidget(page);
    auto* formLayout = new QFormLayout(form);
    formLayout->setContentsMargins(0, 0, 0, 0);
    formLayout->setSpacing(8);

    channelRoom_ = new QComboBox(form);
    channelRoom_->setObjectName(QStringLiteral("channelRoomCombo"));
    formLayout->addRow(tr("Room"), channelRoom_);

    channelType_ = new QComboBox(form);
    channelType_->setObjectName(QStringLiteral("channelTypeCombo"));
    channelType_->setEditable(true);
    channelType_->addItems(
        {QStringLiteral("text"), QStringLiteral("voice"), QStringLiteral("video")});
    formLayout->addRow(tr("Type"), channelType_);

    channelName_ = new QLineEdit(form);
    channelName_->setObjectName(QStringLiteral("channelNameEdit"));
    channelName_->setMaxLength(100);
    formLayout->addRow(tr("Name"), channelName_);

    channelTopic_ = new QLineEdit(form);
    channelTopic_->setObjectName(QStringLiteral("channelTopicEdit"));
    channelTopic_->setMaxLength(1024);
    formLayout->addRow(tr("Topic"), channelTopic_);

    channelPosition_ = new QSpinBox(form);
    channelPosition_->setObjectName(QStringLiteral("channelPositionSpin"));
    channelPosition_->setRange(0, 1000);
    formLayout->addRow(tr("Position"), channelPosition_);

    channelNsfw_ = new QCheckBox(tr("Age-restricted"), form);
    channelNsfw_->setObjectName(QStringLiteral("channelNsfwCheck"));
    formLayout->addRow(QString(), channelNsfw_);

    channelSlowmode_ = new QSpinBox(form);
    channelSlowmode_->setObjectName(QStringLiteral("channelSlowmodeSpin"));
    channelSlowmode_->setRange(0, 21600);
    channelSlowmode_->setSuffix(tr(" s"));
    formLayout->addRow(tr("Slowmode"), channelSlowmode_);

    auto* actions = new QHBoxLayout();
    channelAdd_ = makeButton(tr("Add"), QStringLiteral("channelAddButton"), form);
    channelSave_ = makeButton(tr("Save"), QStringLiteral("channelSaveButton"), form);
    channelDelete_ = makeButton(tr("Delete"), QStringLiteral("channelDeleteButton"), form);
    actions->addWidget(channelAdd_);
    actions->addWidget(channelSave_);
    actions->addWidget(channelDelete_);
    formLayout->addRow(actions);
    formLayout->addRow(makeHint(tr("Text, voice, and video channels are supported. A custom "
                                   "type is sent as typed."),
                                form));
    layout->addWidget(form, 1);

    const auto setEnabled = [this](bool enabled) {
        channelRoom_->setEnabled(enabled);
        channelType_->setEnabled(enabled);
        channelName_->setEnabled(enabled);
        channelTopic_->setEnabled(enabled);
        channelPosition_->setEnabled(enabled);
        channelNsfw_->setEnabled(enabled);
        channelSlowmode_->setEnabled(enabled);
        channelAdd_->setEnabled(enabled);
        channelSave_->setEnabled(enabled);
        channelDelete_->setEnabled(enabled);
    };
    setEnabled(canManageChannels_);
    if (!canManageChannels_) {
        page->setToolTip(tr("You do not have permission to manage channels."));
    }

    connect(channelList_, &QListWidget::currentRowChanged, this, &CommunityDialog::selectChannel);
    connect(channelAdd_, &QPushButton::clicked, this, [this] {
        const QString roomId = channelRoom_->currentData().toString();
        const QString type = channelType_->currentText().trimmed();
        if (roomId.isEmpty() || type.isEmpty() || channelName_->text().trimmed().isEmpty()) {
            return;
        }
        emit createChannelRequested(roomId, type, channelName_->text().trimmed(),
                                    channelTopic_->text().trimmed(), channelPosition_->value(),
                                    channelNsfw_->isChecked(), channelSlowmode_->value());
    });
    connect(channelSave_, &QPushButton::clicked, this, [this] {
        const QString id = currentChannelId();
        if (id.isEmpty() || channelName_->text().trimmed().isEmpty()) {
            return;
        }
        emit updateChannelRequested(id, channelName_->text().trimmed(),
                                    channelTopic_->text().trimmed(), channelPosition_->value(),
                                    channelNsfw_->isChecked(), channelSlowmode_->value());
    });
    connect(channelDelete_, &QPushButton::clicked, this, [this] {
        const QString id = currentChannelId();
        if (!id.isEmpty()) {
            emit deleteChannelRequested(id);
        }
    });
    return page;
}

QWidget* CommunityDialog::buildRolesTab() {
    auto* page = new QWidget(this);
    auto* layout = new QHBoxLayout(page);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(12);

    roleList_ = new QListWidget(page);
    roleList_->setObjectName(QStringLiteral("roleList"));
    roleList_->setAlternatingRowColors(true);
    layout->addWidget(roleList_, 1);

    auto* form = new QWidget(page);
    auto* formLayout = new QFormLayout(form);
    formLayout->setContentsMargins(0, 0, 0, 0);
    formLayout->setSpacing(8);

    roleName_ = new QLineEdit(form);
    roleName_->setObjectName(QStringLiteral("roleNameEdit"));
    roleName_->setMaxLength(100);
    formLayout->addRow(tr("Name"), roleName_);

    roleColor_ = new QLineEdit(form);
    roleColor_->setObjectName(QStringLiteral("roleColorEdit"));
    roleColor_->setPlaceholderText(QStringLiteral("#57F287"));
    roleColor_->setMaxLength(9);
    formLayout->addRow(tr("Color"), roleColor_);

    rolePermissions_ = new QLineEdit(form);
    rolePermissions_->setObjectName(QStringLiteral("rolePermissionsEdit"));
    rolePermissions_->setPlaceholderText(QStringLiteral("1024"));
    formLayout->addRow(tr("Permissions"), rolePermissions_);

    rolePosition_ = new QSpinBox(form);
    rolePosition_->setObjectName(QStringLiteral("rolePositionSpin"));
    rolePosition_->setRange(0, 1000);
    formLayout->addRow(tr("Position"), rolePosition_);

    roleHoist_ = new QCheckBox(tr("Show separately"), form);
    roleHoist_->setObjectName(QStringLiteral("roleHoistCheck"));
    formLayout->addRow(QString(), roleHoist_);

    roleMentionable_ = new QCheckBox(tr("Mentionable"), form);
    roleMentionable_->setObjectName(QStringLiteral("roleMentionableCheck"));
    formLayout->addRow(QString(), roleMentionable_);

    auto* actions = new QHBoxLayout();
    roleAdd_ = makeButton(tr("Add"), QStringLiteral("roleAddButton"), form);
    roleSave_ = makeButton(tr("Save"), QStringLiteral("roleSaveButton"), form);
    roleDelete_ = makeButton(tr("Delete"), QStringLiteral("roleDeleteButton"), form);
    actions->addWidget(roleAdd_);
    actions->addWidget(roleSave_);
    actions->addWidget(roleDelete_);
    formLayout->addRow(actions);
    formLayout->addRow(makeHint(tr("Permissions are a decimal bitfield. The nest checks them "
                                   "again for every change."),
                                form));
    layout->addWidget(form, 1);

    const auto setEnabled = [this](bool enabled) {
        roleName_->setEnabled(enabled);
        roleColor_->setEnabled(enabled);
        rolePermissions_->setEnabled(enabled);
        rolePosition_->setEnabled(enabled);
        roleHoist_->setEnabled(enabled);
        roleMentionable_->setEnabled(enabled);
        roleAdd_->setEnabled(enabled);
        roleSave_->setEnabled(enabled);
        roleDelete_->setEnabled(enabled);
    };
    setEnabled(canManageRoles_);
    if (!canManageRoles_) {
        page->setToolTip(tr("You do not have permission to manage roles."));
    }

    connect(roleList_, &QListWidget::currentRowChanged, this, &CommunityDialog::selectRole);
    connect(roleAdd_, &QPushButton::clicked, this, [this] {
        if (roleName_->text().trimmed().isEmpty()) {
            return;
        }
        bool ok = false;
        const quint64 permissions = rolePermissions_->text().trimmed().toULongLong(&ok);
        emit createRoleRequested(roleName_->text().trimmed(), roleColor_->text().trimmed(),
                                 ok ? permissions : 0, rolePosition_->value(),
                                 roleHoist_->isChecked(), roleMentionable_->isChecked());
    });
    connect(roleSave_, &QPushButton::clicked, this, [this] {
        const QString id = currentRoleId();
        if (id.isEmpty() || roleName_->text().trimmed().isEmpty()) {
            return;
        }
        bool ok = false;
        const quint64 permissions = rolePermissions_->text().trimmed().toULongLong(&ok);
        emit updateRoleRequested(id, roleName_->text().trimmed(), roleColor_->text().trimmed(),
                                 ok ? permissions : 0, rolePosition_->value(),
                                 roleHoist_->isChecked(), roleMentionable_->isChecked());
    });
    connect(roleDelete_, &QPushButton::clicked, this, [this] {
        const QString id = currentRoleId();
        if (!id.isEmpty()) {
            emit deleteRoleRequested(id);
        }
    });
    return page;
}

void CommunityDialog::rebuildRooms() {
    const QString selected = currentRoomId();
    updating_ = true;
    roomList_->clear();
    for (const auto& room : community_.rooms) {
        auto* item = new QListWidgetItem(room.name, roomList_);
        item->setData(Qt::UserRole, room.id);
    }
    updating_ = false;
    roomSave_->setEnabled(canManageChannels_ && !selected.isEmpty());
    roomDelete_->setEnabled(canManageChannels_ && !selected.isEmpty());
    for (int row = 0; row < roomList_->count(); ++row) {
        if (roomList_->item(row)->data(Qt::UserRole).toString() == selected) {
            roomList_->setCurrentRow(row);
            return;
        }
    }
    if (roomList_->count() > 0) {
        roomList_->setCurrentRow(0);
    } else {
        selectRoom(-1);
    }
}

void CommunityDialog::rebuildChannels() {
    const QString selected = currentChannelId();
    const QString selectedRoom = channelRoom_->currentData().toString();
    updating_ = true;
    channelList_->clear();
    channelRoom_->clear();
    for (const auto& room : community_.rooms) {
        channelRoom_->addItem(room.name, room.id);
    }
    for (const auto& channel : community_.channels) {
        const QString label = channel.name.isEmpty() ? channel.id : channel.name;
        auto* item =
            new QListWidgetItem(QStringLiteral("%1 · %2").arg(channel.type, label), channelList_);
        item->setData(Qt::UserRole, channel.id);
    }
    int roomIndex = channelRoom_->findData(selectedRoom);
    if (roomIndex < 0 && !community_.rooms.isEmpty()) {
        roomIndex = 0;
    }
    if (roomIndex >= 0) {
        channelRoom_->setCurrentIndex(roomIndex);
    }
    updating_ = false;
    channelSave_->setEnabled(canManageChannels_ && !selected.isEmpty());
    channelDelete_->setEnabled(canManageChannels_ && !selected.isEmpty());
    for (int row = 0; row < channelList_->count(); ++row) {
        if (channelList_->item(row)->data(Qt::UserRole).toString() == selected) {
            channelList_->setCurrentRow(row);
            return;
        }
    }
    if (channelList_->count() > 0) {
        channelList_->setCurrentRow(0);
    } else {
        selectChannel(-1);
    }
}

void CommunityDialog::rebuildRoles() {
    const QString selected = currentRoleId();
    updating_ = true;
    roleList_->clear();
    for (const auto& role : community_.roles) {
        const QString label = role.isDefault ? tr("%1 (everyone)").arg(role.name) : role.name;
        auto* item = new QListWidgetItem(label, roleList_);
        item->setData(Qt::UserRole, role.id);
    }
    updating_ = false;
    roleSave_->setEnabled(canManageRoles_ && !selected.isEmpty());
    roleDelete_->setEnabled(canManageRoles_ && !selected.isEmpty());
    for (int row = 0; row < roleList_->count(); ++row) {
        if (roleList_->item(row)->data(Qt::UserRole).toString() == selected) {
            roleList_->setCurrentRow(row);
            return;
        }
    }
    if (roleList_->count() > 0) {
        roleList_->setCurrentRow(0);
    } else {
        selectRole(-1);
    }
}

void CommunityDialog::selectRoom(int row) {
    if (updating_) {
        return;
    }
    if (row < 0 || row >= roomList_->count()) {
        roomSave_->setEnabled(false);
        roomDelete_->setEnabled(false);
        return;
    }
    const QString id = roomList_->item(row)->data(Qt::UserRole).toString();
    const auto room = std::find_if(community_.rooms.cbegin(), community_.rooms.cend(),
                                   [&id](const auto& candidate) { return candidate.id == id; });
    if (room == community_.rooms.cend()) {
        return;
    }
    roomName_->setText(room->name);
    roomPosition_->setValue(room->position);
    roomSave_->setEnabled(canManageChannels_);
    roomDelete_->setEnabled(canManageChannels_);
}

void CommunityDialog::selectChannel(int row) {
    if (updating_) {
        return;
    }
    if (row < 0 || row >= channelList_->count()) {
        channelSave_->setEnabled(false);
        channelDelete_->setEnabled(false);
        return;
    }
    const QString id = channelList_->item(row)->data(Qt::UserRole).toString();
    const auto channel = std::find_if(community_.channels.cbegin(), community_.channels.cend(),
                                      [&id](const auto& candidate) { return candidate.id == id; });
    if (channel == community_.channels.cend()) {
        return;
    }
    const int roomIndex = channelRoom_->findData(channel->roomId);
    if (roomIndex >= 0) {
        channelRoom_->setCurrentIndex(roomIndex);
    }
    const int typeIndex = channelType_->findText(channel->type);
    if (typeIndex >= 0) {
        channelType_->setCurrentIndex(typeIndex);
    } else {
        channelType_->setEditText(channel->type);
    }
    channelName_->setText(channel->name);
    channelTopic_->setText(channel->topic);
    channelPosition_->setValue(channel->position);
    channelNsfw_->setChecked(channel->nsfw);
    channelSlowmode_->setValue(channel->slowmodeSeconds);
    channelSave_->setEnabled(canManageChannels_);
    channelDelete_->setEnabled(canManageChannels_);
}

void CommunityDialog::selectRole(int row) {
    if (updating_) {
        return;
    }
    if (row < 0 || row >= roleList_->count()) {
        roleSave_->setEnabled(false);
        roleDelete_->setEnabled(false);
        return;
    }
    const QString id = roleList_->item(row)->data(Qt::UserRole).toString();
    const auto role = std::find_if(community_.roles.cbegin(), community_.roles.cend(),
                                   [&id](const auto& candidate) { return candidate.id == id; });
    if (role == community_.roles.cend()) {
        return;
    }
    roleName_->setText(role->name);
    roleColor_->setText(role->color);
    rolePermissions_->setText(QString::number(role->permissions));
    rolePosition_->setValue(role->position);
    roleHoist_->setChecked(role->hoist);
    roleMentionable_->setChecked(role->mentionable);
    roleSave_->setEnabled(canManageRoles_ && !role->isDefault);
    roleDelete_->setEnabled(canManageRoles_ && !role->isDefault);
}

QString CommunityDialog::currentRoomId() const {
    const auto* item = roomList_ == nullptr ? nullptr : roomList_->currentItem();
    return item == nullptr ? QString() : item->data(Qt::UserRole).toString();
}

QString CommunityDialog::currentChannelId() const {
    const auto* item = channelList_ == nullptr ? nullptr : channelList_->currentItem();
    return item == nullptr ? QString() : item->data(Qt::UserRole).toString();
}

QString CommunityDialog::currentRoleId() const {
    const auto* item = roleList_ == nullptr ? nullptr : roleList_->currentItem();
    return item == nullptr ? QString() : item->data(Qt::UserRole).toString();
}

} // namespace huginn::ui
