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

#include "model/connection_service.h"
#include "ui/dialogs/connect_dialog.h"
#include "ui/theme.h"

#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTest>

namespace {

class FakeConnectionService final : public huginn::model::ConnectionService {
public:
    [[nodiscard]] QStringList directoryOrigins() const override {
        return {QStringLiteral("https://flock.example")};
    }

    void connectToNest(const QString& address, const QString& username,
                       const QString& inviteCode) override {
        address_ = address;
        username_ = username;
        inviteCode_ = inviteCode;
        ++connectCalls;
    }

    void searchDirectory(const QString& query) override {
        query_ = query;
        ++searchCalls;
    }

    QString address_;
    QString username_;
    QString inviteCode_;
    QString query_;
    int connectCalls = 0;
    int searchCalls = 0;
};

} // namespace

class ConnectDialogTest final : public QObject {
    Q_OBJECT

private slots:
    void emptyAddressStaysLocal();
    void successfulConnectAccepts();
    void failureShowsMessage();
    void directoryResultsPopulateAndApply();
};

void ConnectDialogTest::emptyAddressStaysLocal() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    FakeConnectionService service;
    huginn::ui::ConnectDialog dialog(service);
    dialog.show();
    QCoreApplication::processEvents();

    dialog.findChild<QPushButton*>(QStringLiteral("connectButton"))->click();
    QCoreApplication::processEvents();

    QCOMPARE(service.connectCalls, 0);
    auto* status = dialog.findChild<QLabel*>(QStringLiteral("connectStatus"));
    QVERIFY(status);
    QVERIFY(status->text().contains(QStringLiteral("Enter a nest address")));
}

void ConnectDialogTest::successfulConnectAccepts() {
    FakeConnectionService service;
    huginn::ui::ConnectDialog dialog(service);
    dialog.show();
    QCoreApplication::processEvents();

    auto* address = dialog.findChild<QLineEdit*>(QStringLiteral("nestAddress"));
    address->setText(QStringLiteral("https://nest.example"));
    dialog.findChild<QPushButton*>(QStringLiteral("connectButton"))->click();
    QCOMPARE(service.connectCalls, 1);
    QCOMPARE(service.address_, QStringLiteral("https://nest.example"));

    emit service.connecting(QStringLiteral("https://nest.example"));
    auto* status = dialog.findChild<QLabel*>(QStringLiteral("connectStatus"));
    QVERIFY(status->text().contains(QStringLiteral("Connecting to")));

    huginn::model::ConnectResult result;
    result.nestId = QStringLiteral("nst_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    result.nestName = QStringLiteral("Test Nest");
    result.userId = QStringLiteral("usr_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    result.displayName = QStringLiteral("Ada");
    emit service.connected(result);
    QCoreApplication::processEvents();
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
}

void ConnectDialogTest::failureShowsMessage() {
    FakeConnectionService service;
    huginn::ui::ConnectDialog dialog(service);
    dialog.show();
    QCoreApplication::processEvents();

    dialog.findChild<QLineEdit*>(QStringLiteral("nestAddress"))
        ->setText(QStringLiteral("https://nest.example"));
    dialog.findChild<QPushButton*>(QStringLiteral("connectButton"))->click();
    emit service.failed(QStringLiteral("This nest requires an invite."),
                        QStringLiteral("registration_closed"));
    QCoreApplication::processEvents();

    auto* status = dialog.findChild<QLabel*>(QStringLiteral("connectStatus"));
    QVERIFY(status->text().contains(QStringLiteral("requires an invite")));
    QVERIFY(dialog.findChild<QPushButton*>(QStringLiteral("connectButton"))->isEnabled());
}

void ConnectDialogTest::directoryResultsPopulateAndApply() {
    FakeConnectionService service;
    huginn::ui::ConnectDialog dialog(service);
    dialog.show();
    QCoreApplication::processEvents();

    auto* query = dialog.findChild<QLineEdit*>(QStringLiteral("directoryQuery"));
    query->setText(QStringLiteral("test"));
    dialog.findChild<QPushButton*>(QStringLiteral("directorySearchButton"))->click();
    QCOMPARE(service.searchCalls, 1);
    QCOMPARE(service.query_, QStringLiteral("test"));

    huginn::model::DirectoryEntry entry;
    entry.name = QStringLiteral("Test Nest");
    entry.description = QStringLiteral("A directory result.");
    entry.url = QStringLiteral("https://nest.example");
    entry.tags = {QStringLiteral("test")};
    emit service.directoryResults({entry});
    QCoreApplication::processEvents();

    auto* results = dialog.findChild<QListWidget*>(QStringLiteral("directoryResults"));
    QCOMPARE(results->count(), 1);
    emit results->itemDoubleClicked(results->item(0));
    QCOMPARE(dialog.findChild<QLineEdit*>(QStringLiteral("nestAddress"))->text(),
             QStringLiteral("https://nest.example"));
}

QTEST_MAIN(ConnectDialogTest)

#include "test_connect_dialog.moc"
