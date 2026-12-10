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
    return state;
}

} // namespace

class ChannelTreeModelTest final : public QObject {
    Q_OBJECT

private slots:
    void buildsRoomsInPositionOrder();
    void exposesChannelRoles();
    void mapsChannelIds();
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

QTEST_GUILESS_MAIN(ChannelTreeModelTest)

#include "test_channel_tree_model.moc"
