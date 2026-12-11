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

#include "model/community_state.h"
#include "ui/dialogs/community_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTest>

namespace {

huginn::model::CommunityState sample() {
    huginn::model::CommunityState community;
    community.rooms = {
        {QStringLiteral("rm_general"), QStringLiteral("General"), 0},
        {QStringLiteral("rm_voice"), QStringLiteral("Voice"), 1},
    };

    huginn::model::CommunityChannel general;
    general.id = QStringLiteral("chn_general");
    general.roomId = QStringLiteral("rm_general");
    general.type = QStringLiteral("text");
    general.name = QStringLiteral("# general");
    general.topic = QStringLiteral("Everything");
    general.position = 0;
    general.nsfw = false;
    general.slowmodeSeconds = 0;

    huginn::model::CommunityChannel lounge;
    lounge.id = QStringLiteral("chn_lounge");
    lounge.roomId = QStringLiteral("rm_voice");
    lounge.type = QStringLiteral("voice");
    lounge.name = QStringLiteral("Lounge");
    lounge.topic = QStringLiteral("Hang out");
    lounge.position = 2;
    lounge.nsfw = true;
    lounge.slowmodeSeconds = 15;
    community.channels = {general, lounge};

    huginn::model::CommunityRole everyone;
    everyone.id = QStringLiteral("role_everyone");
    everyone.name = QStringLiteral("@everyone");
    everyone.color = QStringLiteral("#99AAB5");
    everyone.permissions = 899;
    everyone.position = 0;
    everyone.isDefault = true;

    huginn::model::CommunityRole moderator;
    moderator.id = QStringLiteral("role_mod");
    moderator.name = QStringLiteral("Moderator");
    moderator.color = QStringLiteral("#3BA55D");
    moderator.permissions = 1106;
    moderator.position = 10;
    moderator.hoist = true;
    moderator.mentionable = true;
    community.roles = {everyone, moderator};
    return community;
}

} // namespace

class CommunityDialogTest final : public QObject {
    Q_OBJECT

private slots:
    void listsRoomsChannelsAndRoles();
    void selectsAndUpdatesChannel();
    void createsRoomChannelAndRole();
    void deletesSelectedRows();
    void protectsTheDefaultRole();
    void preservesEditsForUnrelatedCommunityUpdates();
    void disablesManagementWithoutPermissions();
};

void CommunityDialogTest::listsRoomsChannelsAndRoles() {
    huginn::ui::CommunityDialog dialog(sample(), true, true);
    dialog.show();
    QCoreApplication::processEvents();

    auto* rooms = dialog.findChild<QListWidget*>(QStringLiteral("roomList"));
    auto* channels = dialog.findChild<QListWidget*>(QStringLiteral("channelList"));
    auto* roles = dialog.findChild<QListWidget*>(QStringLiteral("roleList"));
    auto* roomCombo = dialog.findChild<QComboBox*>(QStringLiteral("channelRoomCombo"));
    QVERIFY(rooms);
    QVERIFY(channels);
    QVERIFY(roles);
    QVERIFY(roomCombo);

    QCOMPARE(rooms->count(), 2);
    QCOMPARE(rooms->item(1)->text(), QStringLiteral("Voice"));
    QCOMPARE(channels->count(), 2);
    QCOMPARE(channels->item(0)->text(), QStringLiteral("text · # general"));
    QCOMPARE(channels->item(1)->text(), QStringLiteral("voice · Lounge"));
    QCOMPARE(roles->count(), 2);
    QCOMPARE(roles->item(0)->text(), QStringLiteral("@everyone (everyone)"));
    QCOMPARE(roles->item(1)->text(), QStringLiteral("Moderator"));
    QCOMPARE(roomCombo->count(), 2);
    QCOMPARE(roomCombo->itemData(1).toString(), QStringLiteral("rm_voice"));
}

void CommunityDialogTest::selectsAndUpdatesChannel() {
    huginn::ui::CommunityDialog dialog(sample(), true, true);
    dialog.show();
    QCoreApplication::processEvents();

    auto* channels = dialog.findChild<QListWidget*>(QStringLiteral("channelList"));
    auto* name = dialog.findChild<QLineEdit*>(QStringLiteral("channelNameEdit"));
    auto* topic = dialog.findChild<QLineEdit*>(QStringLiteral("channelTopicEdit"));
    auto* type = dialog.findChild<QComboBox*>(QStringLiteral("channelTypeCombo"));
    auto* position = dialog.findChild<QSpinBox*>(QStringLiteral("channelPositionSpin"));
    auto* nsfw = dialog.findChild<QCheckBox*>(QStringLiteral("channelNsfwCheck"));
    auto* slowmode = dialog.findChild<QSpinBox*>(QStringLiteral("channelSlowmodeSpin"));
    auto* save = dialog.findChild<QPushButton*>(QStringLiteral("channelSaveButton"));
    QVERIFY(channels);
    QVERIFY(name);
    QVERIFY(topic);
    QVERIFY(type);
    QVERIFY(position);
    QVERIFY(nsfw);
    QVERIFY(slowmode);
    QVERIFY(save);

    channels->setCurrentRow(1);
    QCOMPARE(name->text(), QStringLiteral("Lounge"));
    QCOMPARE(topic->text(), QStringLiteral("Hang out"));
    QCOMPARE(type->currentText(), QStringLiteral("voice"));
    QCOMPARE(position->value(), 2);
    QVERIFY(nsfw->isChecked());
    QCOMPARE(slowmode->value(), 15);

    QSignalSpy updated(&dialog, &huginn::ui::CommunityDialog::updateChannelRequested);
    name->setText(QStringLiteral("Lounge two"));
    slowmode->setValue(30);
    save->click();
    QCOMPARE(updated.count(), 1);
    QCOMPARE(updated.at(0).at(0).toString(), QStringLiteral("chn_lounge"));
    QCOMPARE(updated.at(0).at(1).toString(), QStringLiteral("Lounge two"));
    QCOMPARE(updated.at(0).at(2).toString(), QStringLiteral("Hang out"));
    QCOMPARE(updated.at(0).at(3).toInt(), 2);
    QCOMPARE(updated.at(0).at(4).toBool(), true);
    QCOMPARE(updated.at(0).at(5).toInt(), 30);
}

void CommunityDialogTest::createsRoomChannelAndRole() {
    huginn::ui::CommunityDialog dialog(sample(), true, true);
    dialog.show();
    QCoreApplication::processEvents();

    auto* roomName = dialog.findChild<QLineEdit*>(QStringLiteral("roomNameEdit"));
    auto* roomPosition = dialog.findChild<QSpinBox*>(QStringLiteral("roomPositionSpin"));
    auto* roomAdd = dialog.findChild<QPushButton*>(QStringLiteral("roomAddButton"));
    auto* channelRoom = dialog.findChild<QComboBox*>(QStringLiteral("channelRoomCombo"));
    auto* channelType = dialog.findChild<QComboBox*>(QStringLiteral("channelTypeCombo"));
    auto* channelName = dialog.findChild<QLineEdit*>(QStringLiteral("channelNameEdit"));
    auto* channelTopic = dialog.findChild<QLineEdit*>(QStringLiteral("channelTopicEdit"));
    auto* channelPosition = dialog.findChild<QSpinBox*>(QStringLiteral("channelPositionSpin"));
    auto* channelNsfw = dialog.findChild<QCheckBox*>(QStringLiteral("channelNsfwCheck"));
    auto* channelSlowmode = dialog.findChild<QSpinBox*>(QStringLiteral("channelSlowmodeSpin"));
    auto* channelAdd = dialog.findChild<QPushButton*>(QStringLiteral("channelAddButton"));
    auto* roleName = dialog.findChild<QLineEdit*>(QStringLiteral("roleNameEdit"));
    auto* roleColor = dialog.findChild<QLineEdit*>(QStringLiteral("roleColorEdit"));
    auto* rolePermissions = dialog.findChild<QLineEdit*>(QStringLiteral("rolePermissionsEdit"));
    auto* rolePosition = dialog.findChild<QSpinBox*>(QStringLiteral("rolePositionSpin"));
    auto* roleHoist = dialog.findChild<QCheckBox*>(QStringLiteral("roleHoistCheck"));
    auto* roleMentionable = dialog.findChild<QCheckBox*>(QStringLiteral("roleMentionableCheck"));
    auto* roleAdd = dialog.findChild<QPushButton*>(QStringLiteral("roleAddButton"));
    QVERIFY(roomName);
    QVERIFY(roomPosition);
    QVERIFY(roomAdd);
    QVERIFY(channelRoom);
    QVERIFY(channelType);
    QVERIFY(channelName);
    QVERIFY(channelTopic);
    QVERIFY(channelPosition);
    QVERIFY(channelNsfw);
    QVERIFY(channelSlowmode);
    QVERIFY(channelAdd);
    QVERIFY(roleName);
    QVERIFY(roleColor);
    QVERIFY(rolePermissions);
    QVERIFY(rolePosition);
    QVERIFY(roleHoist);
    QVERIFY(roleMentionable);
    QVERIFY(roleAdd);

    QSignalSpy rooms(&dialog, &huginn::ui::CommunityDialog::createRoomRequested);
    roomName->setText(QStringLiteral("Ops"));
    roomPosition->setValue(4);
    roomAdd->click();
    QCOMPARE(rooms.count(), 1);
    QCOMPARE(rooms.at(0).at(0).toString(), QStringLiteral("Ops"));
    QCOMPARE(rooms.at(0).at(1).toInt(), 4);

    QSignalSpy channels(&dialog, &huginn::ui::CommunityDialog::createChannelRequested);
    channelRoom->setCurrentIndex(channelRoom->findData(QStringLiteral("rm_voice")));
    channelType->setCurrentText(QStringLiteral("video"));
    channelName->setText(QStringLiteral("Camera"));
    channelTopic->setText(QStringLiteral("Share a screen"));
    channelPosition->setValue(3);
    channelNsfw->setChecked(false);
    channelSlowmode->setValue(5);
    channelAdd->click();
    QCOMPARE(channels.count(), 1);
    QCOMPARE(channels.at(0).at(0).toString(), QStringLiteral("rm_voice"));
    QCOMPARE(channels.at(0).at(1).toString(), QStringLiteral("video"));
    QCOMPARE(channels.at(0).at(2).toString(), QStringLiteral("Camera"));
    QCOMPARE(channels.at(0).at(3).toString(), QStringLiteral("Share a screen"));
    QCOMPARE(channels.at(0).at(4).toInt(), 3);
    QCOMPARE(channels.at(0).at(5).toBool(), false);
    QCOMPARE(channels.at(0).at(6).toInt(), 5);

    QSignalSpy roles(&dialog, &huginn::ui::CommunityDialog::createRoleRequested);
    roleName->setText(QStringLiteral("Admin"));
    roleColor->setText(QStringLiteral("#EB459E"));
    rolePermissions->setText(QStringLiteral("2048"));
    rolePosition->setValue(5);
    roleHoist->setChecked(true);
    roleMentionable->setChecked(false);
    roleAdd->click();
    QCOMPARE(roles.count(), 1);
    QCOMPARE(roles.at(0).at(0).toString(), QStringLiteral("Admin"));
    QCOMPARE(roles.at(0).at(1).toString(), QStringLiteral("#EB459E"));
    QCOMPARE(roles.at(0).at(2).toULongLong(), quint64(2048));
    QCOMPARE(roles.at(0).at(3).toInt(), 5);
    QCOMPARE(roles.at(0).at(4).toBool(), true);
    QCOMPARE(roles.at(0).at(5).toBool(), false);
}

void CommunityDialogTest::deletesSelectedRows() {
    huginn::ui::CommunityDialog dialog(sample(), true, true);
    dialog.show();
    QCoreApplication::processEvents();

    auto* rooms = dialog.findChild<QListWidget*>(QStringLiteral("roomList"));
    auto* channels = dialog.findChild<QListWidget*>(QStringLiteral("channelList"));
    auto* roles = dialog.findChild<QListWidget*>(QStringLiteral("roleList"));
    auto* roomDelete = dialog.findChild<QPushButton*>(QStringLiteral("roomDeleteButton"));
    auto* channelDelete = dialog.findChild<QPushButton*>(QStringLiteral("channelDeleteButton"));
    auto* roleDelete = dialog.findChild<QPushButton*>(QStringLiteral("roleDeleteButton"));
    QVERIFY(rooms);
    QVERIFY(channels);
    QVERIFY(roles);
    QVERIFY(roomDelete);
    QVERIFY(channelDelete);
    QVERIFY(roleDelete);

    rooms->setCurrentRow(1);
    channels->setCurrentRow(0);
    roles->setCurrentRow(1);

    QSignalSpy deletedRooms(&dialog, &huginn::ui::CommunityDialog::deleteRoomRequested);
    QSignalSpy deletedChannels(&dialog, &huginn::ui::CommunityDialog::deleteChannelRequested);
    QSignalSpy deletedRoles(&dialog, &huginn::ui::CommunityDialog::deleteRoleRequested);
    roomDelete->click();
    channelDelete->click();
    roleDelete->click();
    QCOMPARE(deletedRooms.count(), 1);
    QCOMPARE(deletedRooms.at(0).at(0).toString(), QStringLiteral("rm_voice"));
    QCOMPARE(deletedChannels.count(), 1);
    QCOMPARE(deletedChannels.at(0).at(0).toString(), QStringLiteral("chn_general"));
    QCOMPARE(deletedRoles.count(), 1);
    QCOMPARE(deletedRoles.at(0).at(0).toString(), QStringLiteral("role_mod"));
}

void CommunityDialogTest::protectsTheDefaultRole() {
    huginn::ui::CommunityDialog dialog(sample(), true, true);
    dialog.show();
    QCoreApplication::processEvents();

    auto* roles = dialog.findChild<QListWidget*>(QStringLiteral("roleList"));
    auto* save = dialog.findChild<QPushButton*>(QStringLiteral("roleSaveButton"));
    auto* remove = dialog.findChild<QPushButton*>(QStringLiteral("roleDeleteButton"));
    QVERIFY(roles);
    QVERIFY(save);
    QVERIFY(remove);

    roles->setCurrentRow(0);
    QVERIFY(!save->isEnabled());
    QVERIFY(!remove->isEnabled());
    roles->setCurrentRow(1);
    QVERIFY(save->isEnabled());
    QVERIFY(remove->isEnabled());
}

void CommunityDialogTest::preservesEditsForUnrelatedCommunityUpdates() {
    huginn::ui::CommunityDialog dialog(sample(), true, true);
    dialog.show();
    QCoreApplication::processEvents();

    auto* channels = dialog.findChild<QListWidget*>(QStringLiteral("channelList"));
    auto* name = dialog.findChild<QLineEdit*>(QStringLiteral("channelNameEdit"));
    QVERIFY(channels);
    QVERIFY(name);
    channels->setCurrentRow(1);
    name->setText(QStringLiteral("Editing"));

    auto community = sample();
    huginn::model::CommunityMember member;
    member.userId = QStringLiteral("usr_ada");
    member.displayName = QStringLiteral("Ada");
    member.presence = QStringLiteral("online");
    community.members = {member};
    dialog.setCommunity(community);
    QCOMPARE(channels->currentRow(), 1);
    QCOMPARE(name->text(), QStringLiteral("Editing"));

    community.channels[1].topic = QStringLiteral("A new topic");
    dialog.setCommunity(community);
    QCOMPARE(channels->currentRow(), 1);
    QCOMPARE(name->text(), QStringLiteral("Lounge"));
    auto* topic = dialog.findChild<QLineEdit*>(QStringLiteral("channelTopicEdit"));
    QVERIFY(topic);
    QCOMPARE(topic->text(), QStringLiteral("A new topic"));
}

void CommunityDialogTest::disablesManagementWithoutPermissions() {
    huginn::ui::CommunityDialog dialog(sample(), false, false);
    dialog.show();
    QCoreApplication::processEvents();

    const QStringList disabledInputs = {
        QStringLiteral("roomNameEdit"),        QStringLiteral("roomAddButton"),
        QStringLiteral("roomSaveButton"),      QStringLiteral("roomDeleteButton"),
        QStringLiteral("channelRoomCombo"),    QStringLiteral("channelTypeCombo"),
        QStringLiteral("channelNameEdit"),     QStringLiteral("channelTopicEdit"),
        QStringLiteral("channelAddButton"),    QStringLiteral("channelSaveButton"),
        QStringLiteral("channelDeleteButton"), QStringLiteral("roleNameEdit"),
        QStringLiteral("roleColorEdit"),       QStringLiteral("rolePermissionsEdit"),
        QStringLiteral("roleAddButton"),       QStringLiteral("roleSaveButton"),
        QStringLiteral("roleDeleteButton"),
    };
    for (const auto& name : disabledInputs) {
        auto* widget = dialog.findChild<QWidget*>(name);
        QVERIFY2(widget != nullptr, qPrintable(name));
        QVERIFY2(!widget->isEnabled(), qPrintable(name));
    }
}

QTEST_MAIN(CommunityDialogTest)

#include "test_community_dialog.moc"
