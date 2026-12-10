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

#include "core/store/database.h"

#include <QTemporaryDir>
#include <QTest>

using huginn::store::BookmarkRecord;
using huginn::store::Database;
using huginn::store::MessageRecord;
using huginn::store::NestRecord;
using huginn::store::OutboxRecord;

class StoreTest final : public QObject {
    Q_OBJECT

private slots:
    void schemaAndNests();
    void messagesUpsertAndOrder();
    void draftsReadStateSettingsBookmarks();
    void outboxLifecycle();
};

void StoreTest::schemaAndNests() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Database database;
    QString error;
    QVERIFY2(database.open(dir.path() + QStringLiteral("/cache.sqlite"), &error),
             qPrintable(error));
    QCOMPARE(database.schemaVersion(), 1);

    NestRecord nest;
    nest.url = QStringLiteral("https://nest.example");
    nest.nestId = QStringLiteral("nst_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    nest.name = QStringLiteral("Test Nest");
    nest.lastSeenAt = QStringLiteral("2026-12-10T12:00:00.000Z");
    QVERIFY(database.saveNest(nest, &error));
    const auto nests = database.nests(&error);
    QCOMPARE(nests.size(), 1);
    QCOMPARE(nests.at(0).nestId, nest.nestId);

    QVERIFY(database.updateNestSequence(nest.url, 42, &error));
    QCOMPARE(database.nests().at(0).lastSequence, 42);
    database.close();
    QVERIFY(database.open(dir.path() + QStringLiteral("/cache.sqlite"), &error));
    QCOMPARE(database.nests().at(0).lastSequence, 42);
}

void StoreTest::messagesUpsertAndOrder() {
    QTemporaryDir dir;
    Database database;
    QVERIFY(database.open(dir.path() + QStringLiteral("/cache.sqlite")));
    const QString channel = QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV");

    MessageRecord first;
    first.channelId = channel;
    first.messageId = QStringLiteral("msg_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    first.authorId = QStringLiteral("usr_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    first.canonicalJson = QByteArrayLiteral(R"({"content":"one"})");
    first.createdAt = QStringLiteral("2026-12-10T12:00:00.000Z");
    QVERIFY(database.saveMessage(first));

    MessageRecord second = first;
    second.messageId = QStringLiteral("msg_01ARZ3NDEKTSV4RRFFQ69G5FBW");
    second.canonicalJson = QByteArrayLiteral(R"({"content":"two"})");
    second.createdAt = QStringLiteral("2026-12-10T12:01:00.000Z");
    QVERIFY(database.saveMessage(second));

    auto messages = database.messages(channel);
    QCOMPARE(messages.size(), 2);
    QCOMPARE(messages.at(0).messageId, first.messageId);
    QCOMPARE(messages.at(1).messageId, second.messageId);

    first.canonicalJson = QByteArrayLiteral(R"({"content":"edited"})");
    QVERIFY(database.saveMessage(first));
    QCOMPARE(database.messages(channel).size(), 2);
    QVERIFY(database.messages(channel).at(0).canonicalJson.contains("edited"));

    QVERIFY(database.deleteMessage(channel, first.messageId));
    QCOMPARE(database.messages(channel).size(), 1);
}

void StoreTest::draftsReadStateSettingsBookmarks() {
    QTemporaryDir dir;
    Database database;
    QVERIFY(database.open(dir.path() + QStringLiteral("/cache.sqlite")));
    const QString channel = QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV");

    QVERIFY(database.saveDraft(channel, QStringLiteral("unsent")));
    QCOMPARE(database.draft(channel), QStringLiteral("unsent"));
    QVERIFY(database.saveReadState(channel, QStringLiteral("msg_01ARZ3NDEKTSV4RRFFQ69G5FAV")));
    QCOMPARE(database.lastReadMessage(channel), QStringLiteral("msg_01ARZ3NDEKTSV4RRFFQ69G5FAV"));

    QVERIFY(database.setSetting(QStringLiteral("theme"), QStringLiteral("dark")));
    QCOMPARE(database.setting(QStringLiteral("theme")), QStringLiteral("dark"));
    QCOMPARE(database.setting(QStringLiteral("missing"), QStringLiteral("x")), QStringLiteral("x"));

    BookmarkRecord bookmark;
    bookmark.url = QStringLiteral("https://nest.example");
    bookmark.displayName = QStringLiteral("Nest");
    bookmark.lastConnectedAt = QStringLiteral("2026-12-10T12:00:00.000Z");
    QVERIFY(database.saveBookmark(bookmark));
    QCOMPARE(database.bookmarks().size(), 1);
    QVERIFY(database.removeBookmark(bookmark.url));
    QVERIFY(database.bookmarks().isEmpty());
}

void StoreTest::outboxLifecycle() {
    QTemporaryDir dir;
    Database database;
    QVERIFY(database.open(dir.path() + QStringLiteral("/cache.sqlite")));

    OutboxRecord entry;
    entry.nonce = QStringLiteral("0123456789abcdef0123456789abcdef");
    entry.channelId = QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    entry.requestJson = QByteArrayLiteral(R"({"content":"hello"})");
    entry.nextRetryAt = QStringLiteral("2026-12-10T12:00:00.000Z");
    QVERIFY(database.enqueueOutbox(entry));
    QVERIFY(database.enqueueOutbox(entry)); // INSERT OR IGNORE is idempotent
    auto pending = database.pendingOutbox(QStringLiteral("2026-12-10T12:00:00.000Z"));
    QCOMPARE(pending.size(), 1);
    QCOMPARE(pending.at(0).nonce, entry.nonce);

    QVERIFY(database.rescheduleOutbox(entry.nonce, 1, QStringLiteral("2026-12-10T12:00:05.000Z")));
    QVERIFY(database.pendingOutbox(QStringLiteral("2026-12-10T12:00:01.000Z")).isEmpty());
    QCOMPARE(database.pendingOutbox(QStringLiteral("2026-12-10T12:00:06.000Z")).size(), 1);
    QVERIFY(database.removeOutbox(entry.nonce));
    QVERIFY(database.pendingOutbox(QStringLiteral("2026-12-10T12:00:06.000Z")).isEmpty());
}

QTEST_GUILESS_MAIN(StoreTest)

#include "test_store.moc"
