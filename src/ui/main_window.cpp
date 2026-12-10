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

#include "ui/main_window.h"

#include "model/channel_tree_model.h"
#include "model/chat_model.h"
#include "ui/chat/chat_delegate.h"
#include "ui/tree/channel_tree_delegate.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <utility>

namespace {

QFont titleFont(const QFont& base) {
    QFont font = base;
    font.setBold(true);
#if defined(Q_OS_MACOS)
    font.setPixelSize(22);
#else
    font.setPointSize(base.pointSize() + 7);
#endif
    return font;
}

QString lampColor(huginn::model::ConnectionState state) {
    switch (state) {
    case huginn::model::ConnectionState::Online:
        return QStringLiteral("#3fa34d");
    case huginn::model::ConnectionState::Connecting:
    case huginn::model::ConnectionState::Reconnecting:
        return QStringLiteral("#d19a00");
    case huginn::model::ConnectionState::Offline:
    case huginn::model::ConnectionState::Incompatible:
        return QStringLiteral("#b3261e");
    case huginn::model::ConnectionState::Disconnected:
        break;
    }
    return QStringLiteral("#808080");
}

QString stateText(huginn::model::ConnectionState state) {
    using huginn::model::ConnectionState;
    switch (state) {
    case ConnectionState::Connecting:
        return QCoreApplication::translate("MainWindow", "Connecting…");
    case ConnectionState::Online:
        return QCoreApplication::translate("MainWindow", "Connected");
    case ConnectionState::Reconnecting:
        return QCoreApplication::translate("MainWindow", "Reconnecting…");
    case ConnectionState::Offline:
        return QCoreApplication::translate("MainWindow", "Offline");
    case ConnectionState::Incompatible:
        return QCoreApplication::translate("MainWindow", "Incompatible");
    case ConnectionState::Disconnected:
        break;
    }
    return QCoreApplication::translate("MainWindow", "Not connected");
}

QString welcomeText(const huginn::model::ShellState& state) {
    using huginn::model::ConnectionState;
    switch (state.connection) {
    case ConnectionState::Connecting:
        return QCoreApplication::translate("MainWindow", "Connecting to %1…").arg(state.nestName);
    case ConnectionState::Reconnecting:
        return QCoreApplication::translate("MainWindow", "Connection lost. Reconnecting in %1s…")
            .arg(state.reconnectSeconds);
    case ConnectionState::Offline:
        return QCoreApplication::translate(
            "MainWindow", "Offline. Messages will be sent when the connection returns.");
    case ConnectionState::Incompatible:
        return QCoreApplication::translate("MainWindow",
                                           "This nest and this client share no supported version.");
    case ConnectionState::Online:
        return QCoreApplication::translate("MainWindow", "Connected to %1.").arg(state.nestName);
    case ConnectionState::Disconnected:
        break;
    }
    return QCoreApplication::translate("MainWindow", "Connect to a nest to get started.");
}

} // namespace

MainWindow::MainWindow(QString aboutText, QWidget* parent)
    : QMainWindow(parent), aboutText_(std::move(aboutText)) {
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(tr("Huginn"));
    resize(1024, 700);
    setMinimumSize(760, 500);

    buildMenus();
    buildToolbar();

    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* splitter = new QSplitter(Qt::Horizontal, central);
    splitter->setObjectName(QStringLiteral("mainSplitter"));
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(buildLeftPane());
    splitter->addWidget(buildRightPane());
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({300, 724});
    layout->addWidget(splitter);
    setCentralWidget(central);

    buildStatusBar();

    huginn::model::ShellState state;
    setShellState(state);
}

void MainWindow::buildMenus() {
    auto* huginnMenu = menuBar()->addMenu(tr("&Huginn"));
    auto* aboutAction = huginnMenu->addAction(tr("&About Huginn"));
    connect(aboutAction, &QAction::triggered, this, &MainWindow::showAbout);
    auto* settingsAction = huginnMenu->addAction(tr("&Settings…"));
    settingsAction->setShortcut(QKeySequence::Preferences);
    settingsAction->setToolTip(tr("Settings arrive in C12"));
    connect(settingsAction, &QAction::triggered, this, &MainWindow::settingsRequested);
    huginnMenu->addSeparator();
    auto* quitAction = huginnMenu->addAction(tr("&Quit"));
    quitAction->setShortcut(QKeySequence::Quit);
    connect(quitAction, &QAction::triggered, this, &QWidget::close);

    auto* connectionMenu = menuBar()->addMenu(tr("&Connection"));
    connectAction_ = connectionMenu->addAction(style()->standardIcon(QStyle::SP_DialogOpenButton),
                                               tr("&Connect…"));
    connectAction_->setObjectName(QStringLiteral("connectAction"));
    connectAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_O));
    connectAction_->setToolTip(tr("Connect to a nest"));
    connect(connectAction_, &QAction::triggered, this, &MainWindow::connectRequested);
    disconnectAction_ =
        connectionMenu->addAction(style()->standardIcon(QStyle::SP_BrowserStop), tr("&Disconnect"));
    disconnectAction_->setObjectName(QStringLiteral("disconnectAction"));
    disconnectAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
    disconnectAction_->setToolTip(tr("Disconnect from the current nest"));
    disconnectAction_->setEnabled(false);
    connect(disconnectAction_, &QAction::triggered, this, &MainWindow::disconnectRequested);
    connectionMenu->addSeparator();
    auto* bookmarksAction = connectionMenu->addAction(tr("&Bookmarks"));
    bookmarksAction->setEnabled(false);

    auto* nestMenu = menuBar()->addMenu(tr("&Nest"));
    auto* noNests = nestMenu->addAction(tr("No saved nests"));
    noNests->setEnabled(false);

    auto* toolsMenu = menuBar()->addMenu(tr("&Tools"));
    auto* identityAction = toolsMenu->addAction(tr("&Identity"));
    identityAction->setToolTip(tr("Show the public identity key"));
    connect(identityAction, &QAction::triggered, this, &MainWindow::identityRequested);
    auto* audioAction = toolsMenu->addAction(tr("&Audio settings"));
    audioAction->setEnabled(false);
    auto* dataAction = toolsMenu->addAction(tr("Open data &folder"));
    dataAction->setEnabled(false);

    auto* helpMenu = menuBar()->addMenu(tr("&Help"));
    auto* shortcutsAction = helpMenu->addAction(tr("&Keyboard shortcuts"));
    connect(shortcutsAction, &QAction::triggered, this, &MainWindow::showShortcuts);
    auto* issueAction = helpMenu->addAction(tr("Report an &issue"));
    connect(issueAction, &QAction::triggered, this, [] {
        QDesktopServices::openUrl(
            QUrl(QStringLiteral("https://github.com/n45037/huginn-client/issues")));
    });
    helpMenu->addSeparator();
    auto* aboutHelpAction = helpMenu->addAction(tr("&About Huginn"));
    connect(aboutHelpAction, &QAction::triggered, this, &MainWindow::showAbout);
}

void MainWindow::buildToolbar() {
    auto* toolbar = addToolBar(tr("Main toolbar"));
    toolbar->setObjectName(QStringLiteral("mainToolbar"));
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    toolbar->setIconSize(QSize(20, 20));

    toolbar->addAction(connectAction_);
    toolbar->addAction(disconnectAction_);

    auto* bookmarksAction =
        toolbar->addAction(style()->standardIcon(QStyle::SP_DirIcon), tr("Bookmarks"));
    bookmarksAction->setEnabled(false);
    bookmarksAction->setToolTip(tr("Bookmarks arrive in C12"));

    nestBadge_ = new QLabel(tr("No nest"), toolbar);
    nestBadge_->setObjectName(QStringLiteral("nestBadge"));
    nestBadge_->setAccessibleName(tr("Current nest"));
    toolbar->addWidget(nestBadge_);

    auto* spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);

    auto* muteAction =
        toolbar->addAction(style()->standardIcon(QStyle::SP_MediaVolumeMuted), tr("Mute"));
    muteAction->setEnabled(false);
    muteAction->setToolTip(tr("Join a voice channel to mute"));
    auto* deafenAction =
        toolbar->addAction(style()->standardIcon(QStyle::SP_MediaVolume), tr("Deafen"));
    deafenAction->setEnabled(false);
    deafenAction->setToolTip(tr("Join a voice channel to deafen"));

    auto* settingsAction = toolbar->addAction(
        style()->standardIcon(QStyle::SP_FileDialogDetailedView), tr("Settings"));
    settingsAction->setToolTip(tr("Settings arrive in C12"));
    connect(settingsAction, &QAction::triggered, this, &MainWindow::settingsRequested);
}

QWidget* MainWindow::buildLeftPane() {
    auto* pane = new QWidget(this);
    pane->setObjectName(QStringLiteral("leftPane"));
    auto* layout = new QVBoxLayout(pane);
    layout->setContentsMargins(0, 0, 1, 0);
    layout->setSpacing(0);

    connectionPrompt_ = new QLabel(tr("Connect to a nest to get started."), pane);
    connectionPrompt_->setObjectName(QStringLiteral("connectionPrompt"));
    connectionPrompt_->setAlignment(Qt::AlignCenter);
    connectionPrompt_->setWordWrap(true);
    connectionPrompt_->setAccessibleName(tr("Connection prompt"));
    layout->addWidget(connectionPrompt_, 1);

    channelTree_ = new QTreeView(pane);
    channelTree_->setObjectName(QStringLiteral("channelTree"));
    channelTree_->setAccessibleName(tr("Channel tree"));
    channelModel_ = new huginn::model::ChannelTreeModel(channelTree_);
    channelTree_->setModel(channelModel_);
    channelTree_->setItemDelegate(new huginn::ui::ChannelTreeDelegate(channelTree_));
    channelTree_->setHeaderHidden(true);
    channelTree_->setRootIsDecorated(true);
    channelTree_->setUniformRowHeights(false);
    channelTree_->setAllColumnsShowFocus(true);
    channelTree_->setColumnWidth(0, 240);
    channelTree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    channelTree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    channelTree_->setVisible(false);
    connect(channelTree_->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex& current, const QModelIndex&) {
                if (!current.isValid()) {
                    return;
                }
                const auto kind = static_cast<huginn::model::ChannelTreeModel::Kind>(
                    current.data(huginn::model::ChannelTreeModel::KindRole).toInt());
                if (kind != huginn::model::ChannelTreeModel::Kind::Text) {
                    return;
                }
                openChannel(current.data(huginn::model::ChannelTreeModel::ChannelIdRole).toString(),
                            current.data(huginn::model::ChannelTreeModel::NameRole).toString());
                emit channelSelected(currentChannelId_);
            });
    layout->addWidget(channelTree_, 1);

    layout->addWidget(buildVoiceStrip());
    return pane;
}

QWidget* MainWindow::buildRightPane() {
    auto* pane = new QWidget(this);
    pane->setObjectName(QStringLiteral("rightPane"));
    auto* layout = new QVBoxLayout(pane);
    layout->setContentsMargins(1, 0, 0, 0);
    layout->setSpacing(0);

    tabs_ = new QTabWidget(pane);
    tabs_->setObjectName(QStringLiteral("mainTabs"));
    tabs_->setAccessibleName(tr("Community tabs"));
    tabs_->setTabsClosable(false);
    tabs_->setMovable(false);

    serverTab_ = buildServerTab();
    channelTab_ = buildChannelTab();
    tabs_->addTab(serverTab_, tr("Server"));
    tabs_->addTab(channelTab_, tr("Channel"));
    layout->addWidget(tabs_);
    return pane;
}

QWidget* MainWindow::buildServerTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("welcomePage"));
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(48, 48, 48, 48);
    layout->setSpacing(12);
    layout->addStretch(1);

    welcomeTitle_ = new QLabel(tr("Welcome to Huginn"), page);
    welcomeTitle_->setObjectName(QStringLiteral("welcomeTitle"));
    welcomeTitle_->setFont(titleFont(font()));
    welcomeTitle_->setAlignment(Qt::AlignCenter);
    layout->addWidget(welcomeTitle_);

    welcomeText_ = new QLabel(page);
    welcomeText_->setObjectName(QStringLiteral("welcomeText"));
    welcomeText_->setAlignment(Qt::AlignCenter);
    welcomeText_->setWordWrap(true);
    welcomeText_->setMinimumWidth(420);
    welcomeText_->setMaximumWidth(520);
    welcomeText_->setMinimumHeight(64);
    layout->addWidget(welcomeText_, 0, Qt::AlignHCenter);
    layout->addStretch(2);
    return page;
}

QWidget* MainWindow::buildChannelTab() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("channelPage"));
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    chatView_ = new QListView(page);
    chatView_->setObjectName(QStringLiteral("chatView"));
    chatView_->setAccessibleName(tr("Chat timeline"));
    chatModel_ = new huginn::model::ChatModel(chatView_);
    chatView_->setModel(chatModel_);
    chatView_->setItemDelegate(new huginn::ui::ChatDelegate(chatView_));
    chatView_->setSelectionMode(QAbstractItemView::NoSelection);
    chatView_->setWordWrap(true);
    layout->addWidget(chatView_, 1);

    typingLine_ = new QLabel(page);
    typingLine_->setObjectName(QStringLiteral("typingLine"));
    typingLine_->setVisible(false);
    layout->addWidget(typingLine_);

    auto* composerRow = new QHBoxLayout();
    composerRow->setSpacing(6);
    composer_ = new QPlainTextEdit(page);
    composer_->setObjectName(QStringLiteral("composer"));
    composer_->setAccessibleName(tr("Message composer"));
    composer_->setPlaceholderText(tr("Type a message..."));
    composer_->setFixedHeight(74);
    composer_->setEnabled(false);
    composer_->installEventFilter(this);
    composerRow->addWidget(composer_, 1);

    sendButton_ = new QPushButton(tr("Send"), page);
    sendButton_->setObjectName(QStringLiteral("sendButton"));
    sendButton_->setAccessibleName(tr("Send message"));
    sendButton_->setEnabled(false);
    connect(sendButton_, &QPushButton::clicked, this, &MainWindow::submitComposer);
    connect(composer_, &QPlainTextEdit::textChanged, this, [this] {
        if (suppressDraftSignal_ || currentChannelId_.isEmpty()) {
            return;
        }
        emit draftChanged(currentChannelId_, composer_->toPlainText());
        sendButton_->setEnabled(!composer_->toPlainText().isEmpty());
    });
    composerRow->addWidget(sendButton_, 0, Qt::AlignBottom);
    layout->addLayout(composerRow);
    return page;
}

QWidget* MainWindow::buildVoiceStrip() {
    auto* strip = new QFrame(this);
    strip->setObjectName(QStringLiteral("voiceStrip"));
    auto* layout = new QHBoxLayout(strip);
    layout->setContentsMargins(8, 5, 8, 5);
    layout->setSpacing(6);

    voiceLabel_ = new QLabel(tr("Voice: not connected"), strip);
    voiceLabel_->setObjectName(QStringLiteral("voiceLabel"));
    layout->addWidget(voiceLabel_);
    layout->addStretch(1);

    micButton_ = new QToolButton(strip);
    micButton_->setObjectName(QStringLiteral("micButton"));
    micButton_->setText(tr("Mic"));
    micButton_->setCheckable(true);
    micButton_->setAccessibleName(tr("Toggle microphone mute"));
    micButton_->setEnabled(false);
    layout->addWidget(micButton_);

    deafenButton_ = new QToolButton(strip);
    deafenButton_->setObjectName(QStringLiteral("deafenButton"));
    deafenButton_->setText(tr("Deafen"));
    deafenButton_->setCheckable(true);
    deafenButton_->setAccessibleName(tr("Toggle deafen"));
    deafenButton_->setEnabled(false);
    layout->addWidget(deafenButton_);

    leaveVoiceButton_ = new QToolButton(strip);
    leaveVoiceButton_->setObjectName(QStringLiteral("leaveVoiceButton"));
    leaveVoiceButton_->setText(tr("Leave"));
    leaveVoiceButton_->setAccessibleName(tr("Leave voice channel"));
    leaveVoiceButton_->setEnabled(false);
    layout->addWidget(leaveVoiceButton_);

    return strip;
}

void MainWindow::buildStatusBar() {
    connectionLamp_ = new QLabel(QStringLiteral("●"), this);
    connectionLamp_->setObjectName(QStringLiteral("connectionLamp"));
    connectionLamp_->setStyleSheet(QStringLiteral("color: #808080;"));
    connectionLamp_->setAccessibleName(tr("Connection status"));
    statusBar()->addWidget(connectionLamp_);

    connectionStateLabel_ = new QLabel(tr("Not connected"), this);
    connectionStateLabel_->setObjectName(QStringLiteral("connectionStateLabel"));
    statusBar()->addWidget(connectionStateLabel_);

    userLabel_ = new QLabel(this);
    userLabel_->setObjectName(QStringLiteral("userLabel"));
    statusBar()->addWidget(userLabel_, 1);

    onlineLabel_ = new QLabel(this);
    onlineLabel_->setObjectName(QStringLiteral("onlineLabel"));
    statusBar()->addPermanentWidget(onlineLabel_);

    latencyLabel_ = new QLabel(this);
    latencyLabel_->setObjectName(QStringLiteral("latencyLabel"));
    statusBar()->addPermanentWidget(latencyLabel_);

    versionLabel_ = new QLabel(tr("Huginn %1").arg(QCoreApplication::applicationVersion()), this);
    versionLabel_->setObjectName(QStringLiteral("versionLabel"));
    statusBar()->addPermanentWidget(versionLabel_);
}

void MainWindow::setShellState(const huginn::model::ShellState& state) {
    using huginn::model::ConnectionState;

    state_ = state.connection;
    const bool active = state.connection != ConnectionState::Disconnected;
    connectAction_->setEnabled(!active);
    disconnectAction_->setEnabled(active);
    if (!active) {
        channelModel_->setCommunity({});
    }
    const bool connected = state.connection == ConnectionState::Online;
    const bool hasNest = !state.nestName.isEmpty();
    setWindowTitle(hasNest ? tr("Huginn — %1").arg(state.nestName) : tr("Huginn"));

    connectionPrompt_->setVisible(!connected);
    channelTree_->setVisible(connected);
    if (!connected) {
        connectionPrompt_->setText(welcomeText(state));
    }

    nestBadge_->setText(hasNest ? state.nestName : tr("No nest"));
    welcomeText_->setText(welcomeText(state));
    welcomeTitle_->setText(state.connection == ConnectionState::Disconnected
                               ? tr("Welcome to Huginn")
                               : state.nestName);

    renderStatus(state);
    renderVoiceStrip(state);

    composer_->setEnabled(connected && !currentChannelId_.isEmpty());
    sendButton_->setEnabled(connected && !currentChannelId_.isEmpty() &&
                            !composer_->toPlainText().isEmpty());
    if (!connected) {
        currentChannelId_.clear();
        chatModel_->clear();
        tabs_->setTabText(1, tr("Channel"));
        suppressDraftSignal_ = true;
        composer_->clear();
        suppressDraftSignal_ = false;
        tabs_->setCurrentWidget(serverTab_);
    } else if (!currentChannelId_.isEmpty()) {
        tabs_->setCurrentWidget(channelTab_);
    } else {
        tabs_->setCurrentWidget(serverTab_);
    }
}

void MainWindow::setCommunity(const huginn::model::CommunityState& community) {
    if (channelModel_ != nullptr) {
        channelModel_->setCommunity(community);
        channelTree_->expandAll();
        channelTree_->clearSelection();
        channelTree_->setCurrentIndex({});
    }
}

void MainWindow::renderStatus(const huginn::model::ShellState& state) {
    using huginn::model::ConnectionState;

    connectionLamp_->setStyleSheet(QStringLiteral("color: %1;").arg(lampColor(state.connection)));
    connectionStateLabel_->setText(stateText(state.connection));
    connectionStateLabel_->setAccessibleName(
        tr("Connection status: %1").arg(stateText(state.connection)));

    if (state.connection == ConnectionState::Online) {
        userLabel_->setText(tr("%1 on %2").arg(state.userName, state.nestName));
        onlineLabel_->setText(tr("%n online", nullptr, state.onlineCount));
        latencyLabel_->setText(state.latencyMs >= 0 ? tr("%1 ms").arg(state.latencyMs) : QString());
    } else {
        userLabel_->clear();
        onlineLabel_->clear();
        latencyLabel_->clear();
    }

    if (state.errorText.isEmpty()) {
        statusBar()->clearMessage();
    } else {
        statusBar()->showMessage(state.errorText);
    }
}

void MainWindow::renderVoiceStrip(const huginn::model::ShellState& state) {
    const bool inVoice = !state.voiceChannelName.isEmpty();
    if (inVoice) {
        voiceLabel_->setText(
            tr("Voice: %1 (%2)").arg(state.voiceChannelName).arg(state.voiceParticipantCount));
    } else {
        voiceLabel_->setText(tr("Voice: not connected"));
    }

    micButton_->setEnabled(inVoice);
    deafenButton_->setEnabled(inVoice);
    leaveVoiceButton_->setEnabled(inVoice);
    micButton_->setChecked(state.voiceMuted);
    deafenButton_->setChecked(state.voiceDeafened);
}

void MainWindow::openChannel(const QString& channelId, const QString& title) {
    currentChannelId_ = channelId;
    tabs_->setTabText(1, title.isEmpty() ? tr("Channel") : title);
    chatModel_->clear();
    composer_->setEnabled(!channelId.isEmpty() && state_ == huginn::model::ConnectionState::Online);
    sendButton_->setEnabled(false);
    suppressDraftSignal_ = true;
    composer_->clear();
    suppressDraftSignal_ = false;
    tabs_->setCurrentWidget(channelTab_);
}

void MainWindow::setMessages(QVector<huginn::model::ChatMessage> messages) {
    chatModel_->setMessages(std::move(messages));
    chatView_->scrollToBottom();
}

void MainWindow::appendMessage(const huginn::model::ChatMessage& message) {
    chatModel_->appendMessage(message);
    chatView_->scrollToBottom();
}

void MainWindow::setDraft(const QString& text) {
    suppressDraftSignal_ = true;
    composer_->setPlainText(text);
    suppressDraftSignal_ = false;
    sendButton_->setEnabled(!text.isEmpty() && !currentChannelId_.isEmpty());
}

void MainWindow::submitComposer() {
    const QString text = composer_->toPlainText().trimmed();
    if (text.isEmpty() || currentChannelId_.isEmpty()) {
        return;
    }
    emit messageSubmitted(currentChannelId_, text);
    suppressDraftSignal_ = true;
    composer_->clear();
    suppressDraftSignal_ = false;
    sendButton_->setEnabled(false);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == composer_ && event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) &&
            (key->modifiers() & Qt::ShiftModifier) == 0) {
            submitComposer();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::showAbout() {
    QMessageBox::about(this, tr("About Huginn"), aboutText_);
}

void MainWindow::showShortcuts() {
    QMessageBox::information(this, tr("Keyboard shortcuts"),
                             tr("Connect: Ctrl/Cmd+O\n"
                                "Disconnect: Ctrl/Cmd+D\n"
                                "Settings: Ctrl/Cmd+,\n"
                                "Toggle microphone mute: Ctrl/Cmd+Shift+M\n"
                                "Toggle deafen: Ctrl/Cmd+Shift+D\n"
                                "Next tab: Ctrl+Tab\n"
                                "Previous tab: Ctrl+Shift+Tab\n"
                                "Focus composer: Ctrl/Cmd+T\n"
                                "Leave voice: Ctrl/Cmd+Shift+L"));
}
