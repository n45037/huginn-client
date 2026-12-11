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

#include "ui/dialogs/bookmarks_dialog.h"

#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

namespace {

huginn::model::BookmarkList bookmarks() {
    return {{QStringLiteral("https://one.example"), QStringLiteral("One"), QString()},
            {QStringLiteral("https://two.example"), QStringLiteral("Two"), QString()}};
}

} // namespace

class BookmarksDialogTest final : public QObject {
    Q_OBJECT

private slots:
    void listsBookmarks();
    void connectsTheSelectedBookmark();
    void removesTheSelectedBookmark();
    void disablesActionsWhenEmpty();
};

void BookmarksDialogTest::listsBookmarks() {
    huginn::ui::BookmarksDialog dialog(bookmarks());
    dialog.show();
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("bookmarkList"));
    QVERIFY(list);
    QCOMPARE(list->count(), 2);
    QCOMPARE(list->item(0)->text(), QStringLiteral("One"));
    QCOMPARE(list->item(1)->text(), QStringLiteral("Two"));
}

void BookmarksDialogTest::connectsTheSelectedBookmark() {
    huginn::ui::BookmarksDialog dialog(bookmarks());
    dialog.show();
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("bookmarkList"));
    auto* connectButton = dialog.findChild<QPushButton*>(QStringLiteral("bookmarkConnectButton"));
    QVERIFY(list);
    QVERIFY(connectButton);
    list->setCurrentRow(1);
    QSignalSpy spy(&dialog, &huginn::ui::BookmarksDialog::connectRequested);
    connectButton->click();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("https://two.example"));
}

void BookmarksDialogTest::removesTheSelectedBookmark() {
    huginn::ui::BookmarksDialog dialog(bookmarks());
    dialog.show();
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("bookmarkList"));
    auto* removeButton = dialog.findChild<QPushButton*>(QStringLiteral("bookmarkRemoveButton"));
    QVERIFY(list);
    QVERIFY(removeButton);
    list->setCurrentRow(0);
    QSignalSpy spy(&dialog, &huginn::ui::BookmarksDialog::removeRequested);
    removeButton->click();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("https://one.example"));
    QCOMPARE(list->count(), 1);
}

void BookmarksDialogTest::disablesActionsWhenEmpty() {
    huginn::ui::BookmarksDialog dialog({});
    auto* connectButton = dialog.findChild<QPushButton*>(QStringLiteral("bookmarkConnectButton"));
    auto* removeButton = dialog.findChild<QPushButton*>(QStringLiteral("bookmarkRemoveButton"));
    QVERIFY(connectButton);
    QVERIFY(removeButton);
    QVERIFY(!connectButton->isEnabled());
    QVERIFY(!removeButton->isEnabled());
}

QTEST_MAIN(BookmarksDialogTest)

#include "test_bookmarks_dialog.moc"
