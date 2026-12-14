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
#include "model/chat_model.h"
#include "model/community_state.h"
#include "model/member_list_model.h"
#include "model/shell_state.h"
#include "ui/main_window.h"
#include "ui/theme.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QListView>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTest>
#include <QTextBrowser>
#include <QToolButton>
#include <QTreeView>

namespace {

#if defined(Q_OS_MACOS)
constexpr const char* kBaselinePlatform = "macos";
#elif defined(Q_OS_WIN)
constexpr const char* kBaselinePlatform = "windows";
#else
constexpr const char* kBaselinePlatform = "linux";
#endif

using huginn::model::ChannelRow;
using huginn::model::ChatTabRow;
using huginn::model::ConnectionState;
using huginn::model::MessageRow;
using huginn::model::RoomRow;
using huginn::model::ShellState;
using huginn::model::VoiceParticipantRow;

ShellState connectedState() {
    ShellState state;
    state.connection = ConnectionState::Online;
    state.nestName = QStringLiteral("Test Nest");
    state.userName = QStringLiteral("Ada");
    state.onlineCount = 12;
    state.latencyMs = 43;

    RoomRow general;
    general.name = QStringLiteral("General");
    ChannelRow text;
    text.name = QStringLiteral("# general");
    text.topic = QStringLiteral("Everything and anything");
    text.unreadCount = 3;
    text.mentioned = true;
    general.channels.append(text);
    ChannelRow offTopic;
    offTopic.name = QStringLiteral("# off-topic");
    offTopic.unreadCount = 2;
    general.channels.append(offTopic);

    RoomRow voice;
    voice.name = QStringLiteral("Voice");
    ChannelRow lounge;
    lounge.name = QStringLiteral("Lounge");
    lounge.voice = true;
    lounge.participants.append(VoiceParticipantRow{QStringLiteral("Ada"), false, false, true});
    lounge.participants.append(VoiceParticipantRow{QStringLiteral("Ben"), true, false, false});
    voice.channels.append(lounge);

    state.rooms = {general, voice};
    state.tabs = {ChatTabRow{QStringLiteral("# general"), 3, true}};
    state.messages = {
        MessageRow{QStringLiteral("[12:04]"), QStringLiteral("Ada"),
                   QStringLiteral("Welcome to the test nest.")},
        MessageRow{QStringLiteral("[12:05]"), QStringLiteral("Ben"),
                   QStringLiteral("This shell renders without any network access.")},
    };
    state.voiceChannelName = QStringLiteral("Lounge");
    state.voiceParticipantCount = 2;
    return state;
}

huginn::model::CommunityState communityForTest() {
    huginn::model::CommunityState community;
    community.nestId = QStringLiteral("nst_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    community.nestName = QStringLiteral("Test Nest");
    community.rooms = {
        {QStringLiteral("rm_01ARZ3NDEKTSV4RRFFQ69G5FAV"), QStringLiteral("General"), 0},
        {QStringLiteral("rm_01ARZ3NDEKTSV4RRFFQ69G5FBW"), QStringLiteral("Voice"), 1},
    };
    huginn::model::CommunityChannel general;
    general.id = QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    general.roomId = community.rooms.at(0).id;
    general.type = QStringLiteral("text");
    general.name = QStringLiteral("# general");
    general.topic = QStringLiteral("Everything and anything");
    general.unreadCount = 3;
    general.mentioned = true;
    huginn::model::CommunityChannel offTopic = general;
    offTopic.id = QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FBW");
    offTopic.name = QStringLiteral("# off-topic");
    offTopic.topic.clear();
    offTopic.unreadCount = 2;
    offTopic.mentioned = false;
    huginn::model::CommunityChannel lounge;
    lounge.id = QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FCX");
    lounge.roomId = community.rooms.at(1).id;
    lounge.type = QStringLiteral("voice");
    lounge.name = QStringLiteral("Lounge");
    community.channels = {general, offTopic, lounge};
    huginn::model::CommunityMember ada;
    ada.userId = QStringLiteral("usr_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    ada.displayName = QStringLiteral("Ada");
    huginn::model::CommunityMember ben;
    ben.userId = QStringLiteral("usr_01ARZ3NDEKTSV4RRFFQ69G5FBW");
    ben.displayName = QStringLiteral("Ben");
    ada.presence = QStringLiteral("online");
    ben.presence = QStringLiteral("idle");
    community.members = {ada, ben};
    return community;
}

QVector<huginn::model::ChatMessage> messagesForTest() {
    huginn::model::ChatMessage first;
    first.id = QStringLiteral("msg_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    first.channelId = QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    first.authorId = QStringLiteral("usr_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    first.authorName = QStringLiteral("Ada");
    first.content = QStringLiteral("Welcome to the test nest.");
    first.createdAt = QStringLiteral("2026-12-10T12:04:00.000Z");
    first.timeText = QStringLiteral("12:04");
    huginn::model::ChatMessage second;
    second.id = QStringLiteral("msg_01ARZ3NDEKTSV4RRFFQ69G5FBW");
    second.channelId = first.channelId;
    second.authorId = QStringLiteral("usr_01ARZ3NDEKTSV4RRFFQ69G5FBW");
    second.authorName = QStringLiteral("Ben");
    second.content = QStringLiteral("This shell renders without any network access.");
    second.createdAt = QStringLiteral("2026-12-10T12:05:00.000Z");
    second.timeText = QStringLiteral("12:05");
    return {first, second};
}

ShellState reconnectingState() {
    ShellState state = connectedState();
    state.connection = ConnectionState::Reconnecting;
    state.reconnectSeconds = 5;
    state.errorText = QStringLiteral("Connection lost. Reconnecting in 5s…");
    return state;
}

huginn::model::VoiceRoster voiceRosterForTest() {
    huginn::model::VoiceParticipant ada;
    ada.channelId = QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FCX");
    ada.userId = QStringLiteral("usr_01ARZ3NDEKTSV4RRFFQ69G5FAV");
    ada.speaking = true;
    huginn::model::VoiceParticipant ben;
    ben.channelId = ada.channelId;
    ben.userId = QStringLiteral("usr_01ARZ3NDEKTSV4RRFFQ69G5FBW");
    ben.serverMute = true;
    return {ada, ben};
}

QString baselinePath(const QString& name) {
    return QStringLiteral(HUGINN_TEST_SOURCE_DIR) + QStringLiteral("/baselines/") +
           QString::fromUtf8(kBaselinePlatform) + QStringLiteral("/") + name +
           QStringLiteral(".png");
}

void compareOrUpdate(QWidget& window, const QString& name) {
    const QString path = baselinePath(name);
    const QImage actual = window.grab().toImage();
    if (qEnvironmentVariableIsSet("HUGINN_UPDATE_BASELINES")) {
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QVERIFY2(actual.save(path), qPrintable(QStringLiteral("could not save ") + path));
        return;
    }

    const QImage expected(path);
    if (expected.isNull()) {
        QSKIP(qPrintable(QStringLiteral("missing baseline ") + path +
                         QStringLiteral("; rerun with HUGINN_UPDATE_BASELINES=1")));
    }
    QCOMPARE(actual.size(), expected.size());

    qint64 differing = 0;
    for (int y = 0; y < actual.height(); ++y) {
        const auto* left = reinterpret_cast<const QRgb*>(actual.constScanLine(y));
        const auto* right = reinterpret_cast<const QRgb*>(expected.constScanLine(y));
        for (int x = 0; x < actual.width(); ++x) {
            const int dr = qAbs(qRed(left[x]) - qRed(right[x]));
            const int dg = qAbs(qGreen(left[x]) - qGreen(right[x]));
            const int db = qAbs(qBlue(left[x]) - qBlue(right[x]));
            if (qMax(dr, qMax(dg, db)) > 8) {
                ++differing;
            }
        }
    }

    const double ratio = static_cast<double>(differing) / (actual.width() * actual.height());
    if (ratio > 0.002) {
        QString outputDir = qEnvironmentVariable("HUGINN_SCREENSHOT_OUTPUT");
        if (outputDir.isEmpty()) {
            outputDir = QDir::tempPath();
        }
        QDir().mkpath(outputDir);
        const QString actualPath =
            outputDir + QStringLiteral("/huginn-shot-") + name + QStringLiteral(".png");
        actual.save(actualPath);
        QFAIL(qPrintable(QStringLiteral("%1 differs from baseline: %2 px; actual saved to %3")
                             .arg(name)
                             .arg(differing)
                             .arg(actualPath)));
    }
}

} // namespace

class MainWindowTest final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void disconnectedShell();
    void connectedShell();
    void reconnectingShell();
    void composerSendsAndEmitsDrafts();
    void voiceControlsAndRoster();
    void incomingMessagesMarkUnread();
    void memberListPaneTogglesAndManages();
    void globalHotkeysToggleAndRebind();
    void screenshots_data();
    void screenshots();
};

void MainWindowTest::initTestCase() {
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));
}

void MainWindowTest::disconnectedShell() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    MainWindow window(QStringLiteral("about"));
    window.show();
    QCoreApplication::processEvents();

    QCOMPARE(window.windowTitle(), QStringLiteral("Huginn"));
    auto* prompt = window.findChild<QLabel*>(QStringLiteral("connectionPrompt"));
    auto* tree = window.findChild<QTreeView*>(QStringLiteral("channelTree"));
    auto* composer = window.findChild<QPlainTextEdit*>(QStringLiteral("composer"));
    auto* send = window.findChild<QPushButton*>(QStringLiteral("sendButton"));
    auto* connectAction = window.findChild<QAction*>(QStringLiteral("connectAction"));
    auto* disconnectAction = window.findChild<QAction*>(QStringLiteral("disconnectAction"));
    QVERIFY(connectAction);
    QVERIFY(disconnectAction);
    QVERIFY(connectAction->isEnabled());
    QVERIFY(!disconnectAction->isEnabled());
    QVERIFY(prompt != nullptr);
    QVERIFY(tree != nullptr);
    QVERIFY(prompt->isVisible());
    QVERIFY(!tree->isVisible());
    QVERIFY(!composer->isEnabled());
    QVERIFY(!send->isEnabled());

    auto* state = window.findChild<QLabel*>(QStringLiteral("connectionStateLabel"));
    QVERIFY(state != nullptr);
    QCOMPARE(state->text(), QStringLiteral("Not connected"));

    auto* welcome = window.findChild<QLabel*>(QStringLiteral("welcomeText"));
    QVERIFY(welcome != nullptr);
    QVERIFY(welcome->text().contains(QStringLiteral("Connect to a nest")));
}

void MainWindowTest::connectedShell() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    MainWindow window(QStringLiteral("about"));
    window.setShellState(connectedState());
    window.setCommunity(communityForTest());
    window.openChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV"),
                       QStringLiteral("# general"));
    window.setMessages(messagesForTest());
    window.show();
    QCoreApplication::processEvents();

    QCOMPARE(window.windowTitle(), QStringLiteral("Huginn — Test Nest"));
    auto* tree = window.findChild<QTreeView*>(QStringLiteral("channelTree"));
    auto* tabs = window.findChild<QTabWidget*>(QStringLiteral("mainTabs"));
    auto* chat = window.findChild<QListView*>(QStringLiteral("chatView"));
    auto* composer = window.findChild<QPlainTextEdit*>(QStringLiteral("composer"));
    auto* voice = window.findChild<QLabel*>(QStringLiteral("voiceLabel"));
    auto* online = window.findChild<QLabel*>(QStringLiteral("onlineLabel"));
    auto* latency = window.findChild<QLabel*>(QStringLiteral("latencyLabel"));
    auto* user = window.findChild<QLabel*>(QStringLiteral("userLabel"));

    QVERIFY(tree);
    QVERIFY(tabs);
    QVERIFY(chat);
    QVERIFY(composer);
    QVERIFY(voice);
    QVERIFY(online);
    QVERIFY(latency);
    QVERIFY(user);
    QVERIFY(tree->isVisible());
    QCOMPARE(tree->model()->rowCount(), 2);
    QVERIFY(tree->model()->rowCount(tree->model()->index(0, 0)) == 2);
    QCOMPARE(tabs->count(), 2);
    QCOMPARE(tabs->tabText(1), QStringLiteral("# general"));
    auto* chatModel = qobject_cast<huginn::model::ChatModel*>(chat->model());
    QVERIFY(chatModel);
    QCOMPARE(chatModel->rowCount(), 2);
    QVERIFY(chatModel->index(0, 0)
                .data(huginn::model::ChatModel::ContentRole)
                .toString()
                .contains(QStringLiteral("Welcome")));
    QVERIFY(composer->isEnabled());
    QVERIFY(voice->text().contains(QStringLiteral("Lounge")));
    QCOMPARE(online->text(), QStringLiteral("2 online"));
    QCOMPARE(latency->text(), QStringLiteral("43 ms"));
    QCOMPARE(user->text(), QStringLiteral("Ada on Test Nest"));

    auto* connectAction = window.findChild<QAction*>(QStringLiteral("connectAction"));
    auto* disconnectAction = window.findChild<QAction*>(QStringLiteral("disconnectAction"));
    QVERIFY(connectAction);
    QVERIFY(disconnectAction);
    QVERIFY(!connectAction->isEnabled());
    QVERIFY(disconnectAction->isEnabled());
    QSignalSpy disconnectSpy(&window, &MainWindow::disconnectRequested);
    disconnectAction->trigger();
    QCOMPARE(disconnectSpy.count(), 1);
}

void MainWindowTest::reconnectingShell() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    MainWindow window(QStringLiteral("about"));
    window.setShellState(reconnectingState());
    window.show();
    QCoreApplication::processEvents();

    auto* state = window.findChild<QLabel*>(QStringLiteral("connectionStateLabel"));
    auto* prompt = window.findChild<QLabel*>(QStringLiteral("connectionPrompt"));
    QCOMPARE(state->text(), QStringLiteral("Reconnecting…"));
    QVERIFY(prompt->isVisible());
}

void MainWindowTest::composerSendsAndEmitsDrafts() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    MainWindow window(QStringLiteral("about"));
    window.setShellState(connectedState());
    window.setCommunity(communityForTest());
    window.openChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV"),
                       QStringLiteral("# general"));
    window.show();
    QCoreApplication::processEvents();

    auto* composer = window.findChild<QPlainTextEdit*>(QStringLiteral("composer"));
    auto* send = window.findChild<QPushButton*>(QStringLiteral("sendButton"));
    QVERIFY(composer);
    QVERIFY(send);
    QVERIFY(composer->isEnabled());

    QSignalSpy submitted(&window, &MainWindow::messageSubmitted);
    QSignalSpy drafts(&window, &MainWindow::draftChanged);
    composer->setPlainText(QStringLiteral("hello"));
    QVERIFY(send->isEnabled());
    send->click();
    QCOMPARE(submitted.count(), 1);
    QCOMPARE(submitted.at(0).at(0).toString(), QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV"));
    QCOMPARE(submitted.at(0).at(1).toString(), QStringLiteral("hello"));
    QVERIFY(composer->toPlainText().isEmpty());
    QVERIFY(drafts.count() >= 1);
}

void MainWindowTest::voiceControlsAndRoster() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    MainWindow window(QStringLiteral("about"));
    window.setShellState(connectedState());
    window.setCommunity(communityForTest());
    window.openChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV"),
                       QStringLiteral("# general"));
    window.show();
    QCoreApplication::processEvents();

    auto* tree = window.findChild<QTreeView*>(QStringLiteral("channelTree"));
    auto* label = window.findChild<QLabel*>(QStringLiteral("voiceLabel"));
    auto* mic = window.findChild<QToolButton*>(QStringLiteral("micButton"));
    auto* leave = window.findChild<QToolButton*>(QStringLiteral("leaveVoiceButton"));
    auto* muteAction = window.findChild<QAction*>(QStringLiteral("muteAction"));
    auto* voice = qobject_cast<huginn::model::ChannelTreeModel*>(tree->model());
    QVERIFY(tree);
    QVERIFY(label);
    QVERIFY(mic);
    QVERIFY(leave);
    QVERIFY(muteAction);
    QVERIFY(voice);

    QSignalSpy joinSpy(&window, &MainWindow::voiceJoinRequested);
    const QModelIndex lounge =
        voice->indexForChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FCX"));
    QVERIFY(lounge.isValid());
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualRect(lounge).center());
    QCOMPARE(joinSpy.count(), 1);
    QCOMPARE(joinSpy.at(0).at(0).toString(), QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FCX"));

    window.setVoiceChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FCX"), false, false);
    window.setVoiceRoster(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FCX"), voiceRosterForTest());
    QVERIFY(label->text().contains(QStringLiteral("Lounge")));
    QVERIFY(label->text().contains(QStringLiteral("2")));
    QVERIFY(mic->isEnabled());
    QVERIFY(leave->isEnabled());
    QVERIFY(muteAction->isEnabled());
    QCOMPARE(voice->rowCount(lounge), 2);
    QVERIFY(
        voice->index(0, 0, lounge).data(huginn::model::ChannelTreeModel::SpeakingRole).toBool());
    QVERIFY(
        voice->index(1, 0, lounge).data(huginn::model::ChannelTreeModel::ServerMuteRole).toBool());

    QSignalSpy muteSpy(&window, &MainWindow::selfMuteRequested);
    QSignalSpy deafenSpy(&window, &MainWindow::selfDeafenRequested);
    QSignalSpy leaveSpy(&window, &MainWindow::voiceLeaveRequested);
    mic->setChecked(true);
    QCOMPARE(muteSpy.count(), 1);
    QCOMPARE(muteSpy.at(0).at(0).toBool(), true);
    window.setSelfVoiceState(true, true);
    auto* deafen = window.findChild<QToolButton*>(QStringLiteral("deafenButton"));
    QVERIFY(deafen);
    QVERIFY(deafen->isChecked());
    deafen->setChecked(false);
    QCOMPARE(deafenSpy.count(), 1);
    QCOMPARE(deafenSpy.at(0).at(0).toBool(), false);
    leave->click();
    QCOMPARE(leaveSpy.count(), 1);

    QSignalSpy pttSpy(&window, &MainWindow::pushToTalkActive);
    window.setTransmissionMode(huginn::model::TransmissionMode::PushToTalk);
    auto* pushToTalk = window.findChild<QToolButton*>(QStringLiteral("pushToTalkButton"));
    QVERIFY(pushToTalk);
    QVERIFY(pushToTalk->isVisible());
    QTest::mousePress(pushToTalk, Qt::LeftButton);
    QCOMPARE(pttSpy.count(), 1);
    QCOMPARE(pttSpy.at(0).at(0).toBool(), true);
    QTest::mouseRelease(pushToTalk, Qt::LeftButton);
    QCOMPARE(pttSpy.count(), 2);
    QCOMPARE(pttSpy.at(1).at(0).toBool(), false);

    QTest::keyPress(&window, Qt::Key_Space, Qt::ControlModifier);
    QCOMPARE(pttSpy.count(), 3);
    QCOMPARE(pttSpy.at(2).at(0).toBool(), true);
    QTest::keyRelease(&window, Qt::Key_Space, Qt::ControlModifier);
    QCOMPARE(pttSpy.count(), 4);
    QCOMPARE(pttSpy.at(3).at(0).toBool(), false);

    auto* settingsAction = window.findChild<QAction*>(QStringLiteral("settingsAction"));
    QVERIFY(settingsAction);
    QSignalSpy settingsSpy(&window, &MainWindow::settingsRequested);
    settingsAction->trigger();
    QCOMPARE(settingsSpy.count(), 1);

    auto* audioAction = window.findChild<QAction*>(QStringLiteral("audioSettingsAction"));
    QVERIFY(audioAction);
    QSignalSpy audioSpy(&window, &MainWindow::audioSettingsRequested);
    audioAction->trigger();
    QCOMPARE(audioSpy.count(), 1);

    window.clearVoiceChannel();
    QCOMPARE(label->text(), QStringLiteral("Voice: not connected"));
    QVERIFY(!mic->isEnabled());
}

void MainWindowTest::incomingMessagesMarkUnread() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    MainWindow window(QStringLiteral("about"));
    window.setShellState(connectedState());
    window.setCommunity(communityForTest());
    window.openChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV"),
                       QStringLiteral("# general"));
    window.show();
    QCoreApplication::processEvents();

    auto* tree = window.findChild<QTreeView*>(QStringLiteral("channelTree"));
    QVERIFY(tree);
    auto* model = qobject_cast<huginn::model::ChannelTreeModel*>(tree->model());
    QVERIFY(model);
    const QModelIndex offTopic =
        model->indexForChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FBW"));
    QVERIFY(offTopic.isValid());
    QCOMPARE(offTopic.data(huginn::model::ChannelTreeModel::UnreadCountRole).toInt(), 2);
    const QModelIndex generalRow =
        model->indexForChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV"));
    QCOMPARE(generalRow.data(huginn::model::ChannelTreeModel::UnreadCountRole).toInt(), 0);

    window.noteMessage(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FBW"), false);
    QCOMPARE(offTopic.data(huginn::model::ChannelTreeModel::UnreadCountRole).toInt(), 3);
    window.noteMessage(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FBW"), true);
    QCOMPARE(offTopic.data(huginn::model::ChannelTreeModel::UnreadCountRole).toInt(), 4);
    QVERIFY(offTopic.data(huginn::model::ChannelTreeModel::MentionedRole).toBool());

    window.noteMessage(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV"), true);
    const QModelIndex general =
        model->indexForChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV"));
    QCOMPARE(general.data(huginn::model::ChannelTreeModel::UnreadCountRole).toInt(), 0);

    auto* chat = window.findChild<QListView*>(QStringLiteral("chatView"));
    QVERIFY(chat);
    auto* chatModel = qobject_cast<huginn::model::ChatModel*>(chat->model());
    QVERIFY(chatModel);
    QCOMPARE(chatModel->rowCount(), 0);
    huginn::model::ChatMessage other;
    other.id = QStringLiteral("msg_other");
    other.channelId = QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FBW");
    other.authorName = QStringLiteral("Ben");
    other.content = QStringLiteral("elsewhere");
    window.appendMessage(other);
    QCOMPARE(chatModel->rowCount(), 0);

    window.openChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FBW"),
                       QStringLiteral("# off-topic"));
    QCOMPARE(offTopic.data(huginn::model::ChannelTreeModel::UnreadCountRole).toInt(), 0);
    QVERIFY(!offTopic.data(huginn::model::ChannelTreeModel::MentionedRole).toBool());
}

void MainWindowTest::memberListPaneTogglesAndManages() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    QSettings settings;
    settings.clear();
    MainWindow window(QStringLiteral("about"));
    window.setShellState(connectedState());
    window.setCommunity(communityForTest());
    window.show();
    QCoreApplication::processEvents();

    auto* pane = window.findChild<QWidget*>(QStringLiteral("memberPane"));
    auto* view = window.findChild<QListView*>(QStringLiteral("memberList"));
    auto* toggle = window.findChild<QAction*>(QStringLiteral("memberListAction"));
    auto* manage = window.findChild<QAction*>(QStringLiteral("manageCommunityAction"));
    auto* mute = window.findChild<QAction*>(QStringLiteral("muteAction"));
    QVERIFY(pane);
    QVERIFY(view);
    QVERIFY(toggle);
    QVERIFY(manage);
    QVERIFY(mute);
    QVERIFY(window.memberListVisible());
    QVERIFY(pane->isVisible());
    QCOMPARE(view->model()->rowCount(), 3);
    QCOMPARE(view->model()->index(1, 0).data(huginn::model::MemberListModel::NameRole).toString(),
             QStringLiteral("Ada"));
    QCOMPARE(toggle->shortcut(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    QCOMPARE(mute->shortcut(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_U));

    toggle->trigger();
    QVERIFY(!window.memberListVisible());
    QVERIFY(!pane->isVisible());
    QVERIFY(!toggle->isChecked());

    toggle->trigger();
    QVERIFY(window.memberListVisible());
    QVERIFY(pane->isVisible());
    QVERIFY(toggle->isChecked());

    QVERIFY(!manage->isEnabled());
    window.setManagementPermissions(true, false);
    QVERIFY(manage->isEnabled());
    window.setManagementPermissions(false, true);
    QVERIFY(manage->isEnabled());
    window.setManagementPermissions(false, false);
    QVERIFY(!manage->isEnabled());
    window.setManagementPermissions(true, true);
    QSignalSpy manageSpy(&window, &MainWindow::manageCommunityRequested);
    manage->trigger();
    QCOMPARE(manageSpy.count(), 1);
}

void MainWindowTest::globalHotkeysToggleAndRebind() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    MainWindow window(QStringLiteral("about"));
    window.setShellState(connectedState());
    window.setCommunity(communityForTest());
    window.show();
    QCoreApplication::processEvents();

    auto* mute = window.findChild<QAction*>(QStringLiteral("muteAction"));
    auto* deafen = window.findChild<QAction*>(QStringLiteral("deafenAction"));
    QVERIFY(mute);
    QVERIFY(deafen);
    QSignalSpy muteSpy(&window, &MainWindow::selfMuteRequested);
    QSignalSpy deafenSpy(&window, &MainWindow::selfDeafenRequested);

    // Outside voice the toolbar actions are disabled and the hotkey is inert.
    window.triggerHotkey(huginn::model::HotkeyAction::ToggleMute);
    QCOMPARE(muteSpy.count(), 0);

    window.setVoiceChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FCX"), false, false);
    window.triggerHotkey(huginn::model::HotkeyAction::ToggleMute);
    QCOMPARE(muteSpy.count(), 1);
    QCOMPARE(muteSpy.at(0).at(0).toBool(), true);
    QVERIFY(mute->isChecked());

    window.triggerHotkey(huginn::model::HotkeyAction::ToggleDeafen);
    QCOMPARE(deafenSpy.count(), 1);
    QCOMPARE(deafenSpy.at(0).at(0).toBool(), true);
    QVERIFY(deafen->isChecked());

    huginn::model::HotkeyBindings bindings = huginn::model::defaultHotkeyBindings();
    auto* muteBinding =
        huginn::model::findHotkeyBinding(bindings, huginn::model::HotkeyAction::ToggleMute);
    auto* deafenBinding =
        huginn::model::findHotkeyBinding(bindings, huginn::model::HotkeyAction::ToggleDeafen);
    QVERIFY(muteBinding != nullptr);
    QVERIFY(deafenBinding != nullptr);
    muteBinding->sequence = QStringLiteral("Ctrl+Alt+M");
    deafenBinding->sequence.clear();
    window.setHotkeyBindings(bindings);
    QCOMPARE(mute->shortcut(), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_M));
    QVERIFY(deafen->shortcut().isEmpty());

    // The system-wide action still uses the action, not the QAction shortcut.
    window.triggerHotkey(huginn::model::HotkeyAction::ToggleDeafen);
    QCOMPARE(deafenSpy.count(), 2);
    QCOMPARE(deafenSpy.at(1).at(0).toBool(), false);

    window.clearVoiceChannel();
    window.triggerHotkey(huginn::model::HotkeyAction::ToggleMute);
    QCOMPARE(muteSpy.count(), 1);
}

void MainWindowTest::screenshots_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<int>("theme");
    QTest::addColumn<int>("state");
    QTest::newRow("disconnected-dark") << QStringLiteral("disconnected-dark")
                                       << static_cast<int>(huginn::ui::ThemeMode::Dark) << 0;
    QTest::newRow("connected-dark")
        << QStringLiteral("connected-dark") << static_cast<int>(huginn::ui::ThemeMode::Dark) << 1;
    QTest::newRow("connected-light")
        << QStringLiteral("connected-light") << static_cast<int>(huginn::ui::ThemeMode::Light) << 1;
    QTest::newRow("reconnecting-dark") << QStringLiteral("reconnecting-dark")
                                       << static_cast<int>(huginn::ui::ThemeMode::Dark) << 2;
    QTest::newRow("voice-dark") << QStringLiteral("voice-dark")
                                << static_cast<int>(huginn::ui::ThemeMode::Dark) << 3;
}

void MainWindowTest::screenshots() {
    QFETCH(QString, name);
    QFETCH(int, theme);
    QFETCH(int, state);

    huginn::ui::applyTheme(*qApp, static_cast<huginn::ui::ThemeMode>(theme));
    MainWindow window(QStringLiteral("about"));
    if (state == 1) {
        window.setShellState(connectedState());
        window.setCommunity(communityForTest());
        window.openChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV"),
                           QStringLiteral("# general"));
        window.setMessages(messagesForTest());
    } else if (state == 2) {
        window.setShellState(reconnectingState());
    } else if (state == 3) {
        window.setShellState(connectedState());
        window.setCommunity(communityForTest());
        window.openChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FAV"),
                           QStringLiteral("# general"));
        window.setMessages(messagesForTest());
        window.setVoiceRoster(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FCX"),
                              voiceRosterForTest());
        window.setVoiceChannel(QStringLiteral("chn_01ARZ3NDEKTSV4RRFFQ69G5FCX"), false, false);
    }
    window.show();
    QCoreApplication::processEvents();
    compareOrUpdate(window, name);
}

QTEST_MAIN(MainWindowTest)

#include "test_main_window.moc"
