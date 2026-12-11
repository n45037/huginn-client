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

#include "model/chat_model.h"

#include <QTest>

class ChatModelTest final : public QObject {
    Q_OBJECT

private slots:
    void parsesCanonicalMessages();
    void decidesWhenToNotify();
    void appendsAndDeduplicates();
};

void ChatModelTest::parsesCanonicalMessages() {
    const QByteArray json = R"({
  "id": "msg_01ARZ3NDEKTSV4RRFFQ69G5FAV",
  "channel_id": "chn_01ARZ3NDEKTSV4RRFFQ69G5FAV",
  "author": {"id": "usr_01ARZ3NDEKTSV4RRFFQ69G5FAV", "display_name": "Ada"},
  "content": "Hello",
  "mentions": [{"id": "usr_01ARZ3NDEKTSV4RRFFQ69G5FBW", "display_name": "Ben"}],
  "mention_everyone": true,
  "created_at": "2026-12-10T12:04:00.000Z",
  "edited_at": null
})";
    const auto message = huginn::model::ChatModel::fromJson(json);
    QCOMPARE(message.id, QStringLiteral("msg_01ARZ3NDEKTSV4RRFFQ69G5FAV"));
    QCOMPARE(message.authorName, QStringLiteral("Ada"));
    QCOMPARE(message.content, QStringLiteral("Hello"));
    QCOMPARE(message.mentionedUserIds.size(), 1);
    QCOMPARE(message.mentionedUserIds.constFirst(),
             QStringLiteral("usr_01ARZ3NDEKTSV4RRFFQ69G5FBW"));
    QVERIFY(message.mentionEveryone);
    QVERIFY(!message.timeText.isEmpty());

    huginn::model::ChatModel model;
    model.setMessages({message});
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.index(0, 0).data(huginn::model::ChatModel::AuthorRole).toString(),
             QStringLiteral("Ada"));
    QVERIFY(!model.index(0, 0).data(huginn::model::ChatModel::EditedRole).toBool());
}

void ChatModelTest::decidesWhenToNotify() {
    huginn::model::ChatMessage message;
    message.channelId = QStringLiteral("chn_b");
    message.authorId = QStringLiteral("usr_b");
    message.mentionedMe = false;
    QVERIFY(huginn::model::shouldNotifyMessage(message, QStringLiteral("usr_a"),
                                               QStringLiteral("chn_a"), false));
    QVERIFY(!huginn::model::shouldNotifyMessage(message, QStringLiteral("usr_b"),
                                                QStringLiteral("chn_a"), false));
    QVERIFY(!huginn::model::shouldNotifyMessage(message, QStringLiteral("usr_a"),
                                                QStringLiteral("chn_b"), false));
    QVERIFY(!huginn::model::shouldNotifyMessage(message, QStringLiteral("usr_a"),
                                                QStringLiteral("chn_a"), true));
    message.mentionedMe = true;
    QVERIFY(huginn::model::shouldNotifyMessage(message, QStringLiteral("usr_a"),
                                               QStringLiteral("chn_a"), true));
}

void ChatModelTest::appendsAndDeduplicates() {
    huginn::model::ChatModel model;
    huginn::model::ChatMessage message;
    message.id = QStringLiteral("msg_1");
    message.authorName = QStringLiteral("Ada");
    message.content = QStringLiteral("one");
    model.appendMessage(message);
    QCOMPARE(model.rowCount(), 1);

    message.content = QStringLiteral("two");
    model.appendMessage(message);
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.index(0, 0).data(huginn::model::ChatModel::ContentRole).toString(),
             QStringLiteral("two"));

    message.id = QStringLiteral("msg_2");
    model.appendMessage(message);
    QCOMPARE(model.rowCount(), 2);
}

QTEST_GUILESS_MAIN(ChatModelTest)

#include "test_chat_model.moc"
