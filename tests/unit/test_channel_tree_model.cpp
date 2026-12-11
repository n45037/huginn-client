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

#include <QSignalSpy>
#include <QTest>

using huginn::model::ChannelTreeModel;
using huginn::model::CommunityChannel;
using huginn::model::CommunityRoom;
using huginn::model::CommunityState;

namespace {

CommunityState sample() {
    CommunityState state;
    state.rooms = {{QStringLiteral("rm_b"), QStringLiteral("Second"), 1},
                   {QStringLiteral("rm_a"), QStringLiteral("First"), 0}};
    CommunityChannel text;
    text.id = QStringLiteral("chn_text");
    text.roomId = QStringLiteral("rm_a");
    text.type = QStringLiteral("text");
    text.name = QStringLiteral("# general");
    text.topic = QStringLiteral("Topic");
    text.position = 0;
    text.unreadCount = 4;
    text.mentioned = true;
    CommunityChannel voice = text;
    voice.id = QStringLiteral("chn_voice");
    voice.type = QStringLiteral("voice");
    voice.name = QStringLiteral("Lounge");
    voice.topic.clear();
    voice.unreadCount = 0;
    voice.mentioned = false;
    voice.position = 1;
    CommunityChannel unknown = voice;
    unknown.id = QStringLiteral("chn_unknown");
    unknown.type = QStringLiteral("stage");
    unknown.position = 2;
    state.channels = {voice, text, unknown};
    state.members = {
        {QStringLiteral("usr_a"), QStringLiteral("Ada"), {}, {}, false},
        {QStringLiteral("usr_b"), QStringLiteral("Ben"), {}, {}, false},
        {QStringLiteral("usr_c"), QStringLiteral("Cy"), {}, {}, false},
    };
    return state;
}

} // namespace

class ChannelTreeModelTest final : public QObject {
    Q_OBJECT

private slots:
    void buildsRoomsInPositionOrder();
    void exposesChannelRoles();
    void mapsChannelIds();
    void addsParticipantsToVoiceChannels();
    void updatesSpeakingWithoutReset();
    void rebuildsOnMembershipChange();
    void keepsRosterAcrossCommunityReset();
    void updatesChannelUnread();
};

void ChannelTreeModelTest::buildsRoomsInPositionOrder() {
    ChannelTreeModel model;
    model.setCommunity(sample());
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.index(0, 0).data(ChannelTreeModel::NameRole).toString(),
             QStringLiteral("First"));
    QCOMPARE(model.index(1, 0).data(ChannelTreeModel::NameRole).toString(),
             QStringLiteral("Second"));
    QCOMPARE(model.rowCount(model.index(0, 0)), 3);
    QCOMPARE(model.index(0, 0, model.index(0, 0)).data(ChannelTreeModel::NameRole).toString(),
             QStringLiteral("# general"));
}

void ChannelTreeModelTest::exposesChannelRoles() {
    ChannelTreeModel model;
    model.setCommunity(sample());
    const QModelIndex room = model.index(0, 0);
    const QModelIndex text = model.index(0, 0, room);
    QCOMPARE(text.data(ChannelTreeModel::TopicRole).toString(), QStringLiteral("Topic"));
    QCOMPARE(text.data(ChannelTreeModel::UnreadCountRole).toInt(), 4);
    QVERIFY(text.data(ChannelTreeModel::MentionedRole).toBool());
    QCOMPARE(text.data(Qt::DisplayRole).toString(), QStringLiteral("# general"));
    QCOMPARE(model.index(1, 0, room).data(ChannelTreeModel::ChannelIdRole).toString(),
             QStringLiteral("chn_voice"));
    QCOMPARE(static_cast<ChannelTreeModel::Kind>(
                 model.index(2, 0, room).data(ChannelTreeModel::KindRole).toInt()),
             ChannelTreeModel::Kind::Unknown);
}

void ChannelTreeModelTest::mapsChannelIds() {
    ChannelTreeModel model;
    model.setCommunity(sample());
    const QModelIndex index = model.indexForChannel(QStringLiteral("chn_voice"));
    QVERIFY(index.isValid());
    QCOMPARE(index.data(ChannelTreeModel::NameRole).toString(), QStringLiteral("Lounge"));
    QVERIFY(!model.indexForChannel(QStringLiteral("missing")).isValid());
}

void ChannelTreeModelTest::addsParticipantsToVoiceChannels() {
    ChannelTreeModel model;
    model.setCommunity(sample());
    huginn::model::VoiceRoster roster;
    huginn::model::VoiceParticipant ben;
    ben.channelId = QStringLiteral("chn_voice");
    ben.userId = QStringLiteral("usr_b");
    ben.selfMute = true;
    huginn::model::VoiceParticipant ada;
    ada.channelId = QStringLiteral("chn_voice");
    ada.userId = QStringLiteral("usr_a");
    ada.speaking = true;
    roster = {ben, ada};
    model.setVoiceRoster(QStringLiteral("chn_voice"), roster);

    const QModelIndex voice = model.indexForChannel(QStringLiteral("chn_voice"));
    QVERIFY(voice.isValid());
    QCOMPARE(voice.data(ChannelTreeModel::KindRole).toInt(),
             static_cast<int>(ChannelTreeModel::Kind::Voice));
    QCOMPARE(model.rowCount(voice), 2);
    const QModelIndex first = model.index(0, 0, voice);
    const QModelIndex second = model.index(1, 0, voice);
    QCOMPARE(first.data(ChannelTreeModel::NameRole).toString(), QStringLiteral("Ada"));
    QCOMPARE(second.data(ChannelTreeModel::NameRole).toString(), QStringLiteral("Ben"));
    QVERIFY(first.data(ChannelTreeModel::SpeakingRole).toBool());
    QVERIFY(second.data(ChannelTreeModel::SelfMuteRole).toBool());
    QCOMPARE(first.data(ChannelTreeModel::UserIdRole).toString(), QStringLiteral("usr_a"));
    QCOMPARE(first.data(ChannelTreeModel::ChannelIdRole).toString(), QStringLiteral("chn_voice"));
    QCOMPARE(static_cast<ChannelTreeModel::Kind>(first.data(ChannelTreeModel::KindRole).toInt()),
             ChannelTreeModel::Kind::Participant);
}

void ChannelTreeModelTest::updatesSpeakingWithoutReset() {
    ChannelTreeModel model;
    model.setCommunity(sample());
    huginn::model::VoiceParticipant ada;
    ada.channelId = QStringLiteral("chn_voice");
    ada.userId = QStringLiteral("usr_a");
    huginn::model::VoiceParticipant ben;
    ben.channelId = QStringLiteral("chn_voice");
    ben.userId = QStringLiteral("usr_b");
    model.setVoiceRoster(QStringLiteral("chn_voice"), {ada, ben});

    QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
    QSignalSpy changes(&model, &QAbstractItemModel::dataChanged);
    ada.speaking = true;
    ben.serverMute = true;
    model.setVoiceRoster(QStringLiteral("chn_voice"), {ada, ben});
    QCOMPARE(resets.count(), 0);
    QVERIFY(changes.count() >= 2);
    const QModelIndex voice = model.indexForChannel(QStringLiteral("chn_voice"));
    QVERIFY(model.index(0, 0, voice).data(ChannelTreeModel::SpeakingRole).toBool());
    QVERIFY(model.index(1, 0, voice).data(ChannelTreeModel::ServerMuteRole).toBool());
}

void ChannelTreeModelTest::rebuildsOnMembershipChange() {
    ChannelTreeModel model;
    model.setCommunity(sample());
    huginn::model::VoiceParticipant ada;
    ada.channelId = QStringLiteral("chn_voice");
    ada.userId = QStringLiteral("usr_a");
    model.setVoiceRoster(QStringLiteral("chn_voice"), {ada});

    QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
    huginn::model::VoiceParticipant cy;
    cy.channelId = QStringLiteral("chn_voice");
    cy.userId = QStringLiteral("usr_c");
    model.setVoiceRoster(QStringLiteral("chn_voice"), {ada, cy});
    QCOMPARE(resets.count(), 1);
    const QModelIndex voice = model.indexForChannel(QStringLiteral("chn_voice"));
    QCOMPARE(model.rowCount(voice), 2);
}

void ChannelTreeModelTest::keepsRosterAcrossCommunityReset() {
    ChannelTreeModel model;
    model.setCommunity(sample());
    huginn::model::VoiceParticipant ada;
    ada.channelId = QStringLiteral("chn_voice");
    ada.userId = QStringLiteral("usr_a");
    ada.selfDeaf = true;
    model.setVoiceRoster(QStringLiteral("chn_voice"), {ada});
    model.setCommunity(sample());
    const QModelIndex voice = model.indexForChannel(QStringLiteral("chn_voice"));
    QCOMPARE(model.rowCount(voice), 1);
    QVERIFY(model.index(0, 0, voice).data(ChannelTreeModel::SelfDeafRole).toBool());
}

void ChannelTreeModelTest::updatesChannelUnread() {
    ChannelTreeModel model;
    model.setCommunity(sample());
    const QModelIndex text = model.indexForChannel(QStringLiteral("chn_text"));
    QVERIFY(text.isValid());
    QSignalSpy changes(&model, &QAbstractItemModel::dataChanged);
    model.setChannelUnread(QStringLiteral("chn_text"), 9, true);
    QCOMPARE(text.data(ChannelTreeModel::UnreadCountRole).toInt(), 9);
    QVERIFY(text.data(ChannelTreeModel::MentionedRole).toBool());
    QVERIFY(changes.count() >= 1);
    model.setChannelUnread(QStringLiteral("chn_text"), 0, false);
    QCOMPARE(text.data(ChannelTreeModel::UnreadCountRole).toInt(), 0);
    QVERIFY(!text.data(ChannelTreeModel::MentionedRole).toBool());
}

QTEST_GUILESS_MAIN(ChannelTreeModelTest)

#include "test_channel_tree_model.moc"
