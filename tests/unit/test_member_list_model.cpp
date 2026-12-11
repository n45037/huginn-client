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
#include <QSignalSpy>
#include <QTest>

using huginn::model::CommunityChannel;
using huginn::model::CommunityMember;
using huginn::model::CommunityRole;
using huginn::model::CommunityState;
using huginn::model::MemberListModel;
using huginn::model::VoiceParticipant;

namespace {

CommunityState sample() {
    CommunityState community;
    CommunityRole everyone;
    everyone.id = QStringLiteral("role_everyone");
    everyone.name = QStringLiteral("@everyone");
    everyone.color = QStringLiteral("#99AAB5");
    everyone.position = 0;
    everyone.isDefault = true;
    CommunityRole moderator;
    moderator.id = QStringLiteral("role_mod");
    moderator.name = QStringLiteral("Moderator");
    moderator.color = QStringLiteral("#3BA55D");
    moderator.position = 10;
    community.roles = {everyone, moderator};

    CommunityMember owner;
    owner.userId = QStringLiteral("usr_owner");
    owner.displayName = QStringLiteral("Zoe Owner");
    owner.owner = true;
    owner.presence = QStringLiteral("online");

    CommunityMember ada;
    ada.userId = QStringLiteral("usr_ada");
    ada.displayName = QStringLiteral("Ada");
    ada.nickname = QStringLiteral("Ada Lovelace");
    ada.roleIds = {QStringLiteral("role_mod")};
    ada.presence = QStringLiteral("idle");

    CommunityMember ben;
    ben.userId = QStringLiteral("usr_ben");
    ben.displayName = QStringLiteral("Ben");
    ben.presence = QStringLiteral("dnd");

    CommunityMember cy;
    cy.userId = QStringLiteral("usr_cy");
    cy.displayName = QStringLiteral("Cy");
    cy.presence = QStringLiteral("offline");

    community.members = {cy, ben, owner, ada};

    CommunityChannel lounge;
    lounge.id = QStringLiteral("chn_lounge");
    lounge.roomId = QStringLiteral("rm_voice");
    lounge.type = QStringLiteral("voice");
    lounge.name = QStringLiteral("Lounge");
    community.channels = {lounge};
    return community;
}

} // namespace

class MemberListModelTest final : public QObject {
    Q_OBJECT

private slots:
    void groupsOwnersOnlineAndOffline();
    void exposesRoleColorAndPresence();
    void showsVoiceStatus();
    void usesUnknownNameWithoutRawId();
};

void MemberListModelTest::groupsOwnersOnlineAndOffline() {
    MemberListModel model;
    model.setCommunity(sample());

    QCOMPARE(model.rowCount(), 7);
    QCOMPARE(model.index(0, 0).data(MemberListModel::KindRole).toInt(),
             static_cast<int>(MemberListModel::Header));
    QCOMPARE(model.index(0, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Owner"));
    QCOMPARE(model.index(1, 0).data(MemberListModel::UserIdRole).toString(),
             QStringLiteral("usr_owner"));

    QCOMPARE(model.index(2, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Online"));
    QCOMPARE(model.index(3, 0).data(MemberListModel::NameRole).toString(),
             QStringLiteral("Ada Lovelace"));
    QCOMPARE(model.index(4, 0).data(MemberListModel::NameRole).toString(), QStringLiteral("Ben"));
    QCOMPARE(model.index(5, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Offline"));
    QCOMPARE(model.index(6, 0).data(MemberListModel::NameRole).toString(), QStringLiteral("Cy"));
}

void MemberListModelTest::exposesRoleColorAndPresence() {
    MemberListModel model;
    model.setCommunity(sample());

    QCOMPARE(model.index(1, 0).data(MemberListModel::RoleColorRole).toString(),
             QStringLiteral("#99AAB5"));
    QCOMPARE(model.index(3, 0).data(MemberListModel::RoleColorRole).toString(),
             QStringLiteral("#3BA55D"));
    QCOMPARE(model.index(3, 0).data(MemberListModel::PresenceRole).toString(),
             QStringLiteral("idle"));
    QVERIFY(model.index(3, 0).data(MemberListModel::OwnerRole).toBool() == false);
}

void MemberListModelTest::showsVoiceStatus() {
    MemberListModel model;
    model.setCommunity(sample());

    huginn::model::VoiceRoster roster;
    VoiceParticipant participant;
    participant.userId = QStringLiteral("usr_ada");
    participant.channelId = QStringLiteral("chn_lounge");
    participant.selfMute = true;
    roster.append(participant);
    model.setVoiceRoster(QStringLiteral("chn_lounge"), roster);

    const QModelIndex ada = model.index(3, 0);
    QCOMPARE(ada.data(MemberListModel::VoiceChannelIdRole).toString(),
             QStringLiteral("chn_lounge"));
    QCOMPARE(ada.data(MemberListModel::VoiceChannelNameRole).toString(),
             QStringLiteral("Lounge (muted)"));
    QVERIFY(ada.data(MemberListModel::SelfMuteRole).toBool());
    QCOMPARE(ada.data(Qt::DisplayRole).toString(),
             QStringLiteral("◐ Ada Lovelace · Lounge (muted)"));

    model.clearVoiceRosters();
    QVERIFY(model.index(3, 0).data(MemberListModel::VoiceChannelIdRole).toString().isEmpty());
}

void MemberListModelTest::usesUnknownNameWithoutRawId() {
    CommunityState community;
    CommunityMember unknown;
    unknown.userId = QStringLiteral("usr_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    unknown.presence = QStringLiteral("online");
    community.members = {unknown};

    MemberListModel model;
    model.setCommunity(community);
    const QString name = model.index(1, 0).data(MemberListModel::NameRole).toString();
    QVERIFY(!name.contains(QStringLiteral("usr_")));
    QCOMPARE(name, QCoreApplication::translate("MemberListModel", "Unknown member"));
}

QTEST_MAIN(MemberListModelTest)
#include "test_member_list_model.moc"
