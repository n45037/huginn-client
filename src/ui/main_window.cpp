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
#include "model/member_list_model.h"
#include "ui/chat/chat_delegate.h"
#include "ui/dialogs/bookmarks_dialog.h"
#include "ui/dialogs/settings_dialog.h"
#include "ui/dialogs/voice_audio_dialog.h"
#include "ui/tree/channel_tree_delegate.h"
#include "ui/tree/member_list_delegate.h"

#include <QAbstractItemView>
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
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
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

#include <algorithm>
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
    qApp->installEventFilter(this);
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
    mainSplitter_ = splitter;
    splitter->setObjectName(QStringLiteral("mainSplitter"));
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(buildLeftPane());
    splitter->addWidget(buildRightPane());
    splitter->addWidget(buildMemberPane());
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setStretchFactor(2, 0);
    layout->addWidget(splitter);
    setCentralWidget(central);

    QSettings settings;
    memberWidth_ =
        std::clamp(settings.value(QStringLiteral("window/memberListWidth"), 220).toInt(), 160, 420);
    const bool memberVisible =
        settings.value(QStringLiteral("window/memberListVisible"), true).toBool();
    splitter->setSizes(
        {300, 1024 - 300 - (memberVisible ? memberWidth_ : 0), memberVisible ? memberWidth_ : 0});
    setMemberListVisible(memberVisible);

    buildStatusBar();

    huginn::model::ShellState state;
    setShellState(state);
}

MainWindow::~MainWindow() {
    QSettings settings;
    settings.setValue(QStringLiteral("window/memberListVisible"), memberListVisible());
    if (memberPane_ != nullptr && !memberPane_->isHidden() && mainSplitter_ != nullptr) {
        const auto sizes = mainSplitter_->sizes();
        if (sizes.size() == 3 && sizes.at(2) > 0) {
            settings.setValue(QStringLiteral("window/memberListWidth"), sizes.at(2));
        }
    }
    qApp->removeEventFilter(this);
}

void MainWindow::buildMenus() {
    auto* huginnMenu = menuBar()->addMenu(tr("&Huginn"));
    auto* aboutAction = huginnMenu->addAction(tr("&About Huginn"));
    connect(aboutAction, &QAction::triggered, this, &MainWindow::showAbout);
    auto* settingsAction = huginnMenu->addAction(tr("&Settings…"));
    settingsAction->setObjectName(QStringLiteral("settingsAction"));
    settingsAction->setShortcut(QKeySequence::Preferences);
    settingsAction->setToolTip(tr("Open settings"));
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
    leaveVoiceAction_ = connectionMenu->addAction(tr("&Leave voice"));
    leaveVoiceAction_->setObjectName(QStringLiteral("leaveVoiceAction"));
    leaveVoiceAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L));
    leaveVoiceAction_->setEnabled(false);
    connect(leaveVoiceAction_, &QAction::triggered, this, &MainWindow::voiceLeaveRequested);
    connectionMenu->addSeparator();
    auto* bookmarksAction = connectionMenu->addAction(tr("&Bookmarks"));
    bookmarksAction->setObjectName(QStringLiteral("bookmarksAction"));
    connect(bookmarksAction, &QAction::triggered, this, &MainWindow::bookmarksRequested);

    auto* nestMenu = menuBar()->addMenu(tr("&Nest"));
    auto* bookmarksInNest = nestMenu->addAction(tr("&Bookmarks…"));
    bookmarksInNest->setObjectName(QStringLiteral("nestBookmarksAction"));
    connect(bookmarksInNest, &QAction::triggered, this, &MainWindow::bookmarksRequested);
    nestMenu->addSeparator();
    manageCommunityAction_ = nestMenu->addAction(tr("Manage &community…"));
    manageCommunityAction_->setObjectName(QStringLiteral("manageCommunityAction"));
    manageCommunityAction_->setEnabled(false);
    manageCommunityAction_->setToolTip(
        tr("Manage rooms, channels, and roles when the nest allows it"));
    connect(manageCommunityAction_, &QAction::triggered, this,
            &MainWindow::manageCommunityRequested);

    auto* viewMenu = menuBar()->addMenu(tr("&View"));
    memberListAction_ = viewMenu->addAction(tr("&Member list"));
    memberListAction_->setObjectName(QStringLiteral("memberListAction"));
    memberListAction_->setIcon(style()->standardIcon(QStyle::SP_FileDialogListView));
    memberListAction_->setCheckable(true);
    memberListAction_->setChecked(true);
    memberListAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    memberListAction_->setToolTip(tr("Show or hide the member list"));
    connect(memberListAction_, &QAction::toggled, this, &MainWindow::setMemberListVisible);

    auto* toolsMenu = menuBar()->addMenu(tr("&Tools"));
    auto* identityAction = toolsMenu->addAction(tr("&Identity"));
    identityAction->setToolTip(tr("Show the public identity key"));
    connect(identityAction, &QAction::triggered, this, &MainWindow::identityRequested);
    audioSettingsAction_ =
        toolsMenu->addAction(style()->standardIcon(QStyle::SP_MediaVolume), tr("&Audio settings"));
    audioSettingsAction_->setObjectName(QStringLiteral("audioSettingsAction"));
    connect(audioSettingsAction_, &QAction::triggered, this, &MainWindow::audioSettingsRequested);
    auto* dataAction = toolsMenu->addAction(tr("Open data &folder"));
    dataAction->setObjectName(QStringLiteral("openDataFolderAction"));
    connect(dataAction, &QAction::triggered, this, &MainWindow::openDataFolderRequested);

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
    bookmarksAction->setObjectName(QStringLiteral("bookmarksToolbarAction"));
    bookmarksAction->setToolTip(tr("Open saved nests"));
    connect(bookmarksAction, &QAction::triggered, this, &MainWindow::bookmarksRequested);
    toolbar->addAction(memberListAction_);

    nestBadge_ = new QLabel(tr("No nest"), toolbar);
    nestBadge_->setObjectName(QStringLiteral("nestBadge"));
    nestBadge_->setAccessibleName(tr("Current nest"));
    toolbar->addWidget(nestBadge_);

    auto* spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);

    muteAction_ =
        toolbar->addAction(style()->standardIcon(QStyle::SP_MediaVolumeMuted), tr("Mute"));
    muteAction_->setObjectName(QStringLiteral("muteAction"));
    muteAction_->setCheckable(true);
    muteAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_U));
    muteAction_->setEnabled(false);
    muteAction_->setToolTip(tr("Join a voice channel to mute"));
    connect(muteAction_, &QAction::toggled, this, [this](bool checked) {
        if (voiceChannelId_.isEmpty() || voiceMuted_ == checked) {
            return;
        }
        voiceMuted_ = checked;
        renderVoiceStrip();
        emit selfMuteRequested(checked);
    });

    deafenAction_ = toolbar->addAction(style()->standardIcon(QStyle::SP_MediaVolume), tr("Deafen"));
    deafenAction_->setObjectName(QStringLiteral("deafenAction"));
    deafenAction_->setCheckable(true);
    deafenAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D));
    deafenAction_->setEnabled(false);
    deafenAction_->setToolTip(tr("Join a voice channel to deafen"));
    connect(deafenAction_, &QAction::toggled, this, [this](bool checked) {
        if (voiceChannelId_.isEmpty() || voiceDeafened_ == checked) {
            return;
        }
        voiceDeafened_ = checked;
        renderVoiceStrip();
        emit selfDeafenRequested(checked);
    });

    auto* settingsAction = toolbar->addAction(
        style()->standardIcon(QStyle::SP_FileDialogDetailedView), tr("Settings"));
    settingsAction->setObjectName(QStringLiteral("settingsToolbarAction"));
    settingsAction->setToolTip(tr("Open settings"));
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
    const auto activateVoice = [this](const QModelIndex& index) {
        if (!index.isValid()) {
            return;
        }
        const auto kind = static_cast<huginn::model::ChannelTreeModel::Kind>(
            index.data(huginn::model::ChannelTreeModel::KindRole).toInt());
        if (kind == huginn::model::ChannelTreeModel::Kind::Voice) {
            requestVoiceJoin(index.data(huginn::model::ChannelTreeModel::ChannelIdRole).toString());
        }
    };
    connect(channelTree_, &QTreeView::clicked, this, activateVoice);
    connect(channelTree_, &QTreeView::activated, this, activateVoice);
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

QWidget* MainWindow::buildMemberPane() {
    memberPane_ = new QWidget(this);
    memberPane_->setObjectName(QStringLiteral("memberPane"));
    memberPane_->setMinimumWidth(160);
    auto* layout = new QVBoxLayout(memberPane_);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(4);

    auto* title = new QLabel(tr("Members"), memberPane_);
    title->setObjectName(QStringLiteral("memberPaneTitle"));
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);

    memberView_ = new QListView(memberPane_);
    memberView_->setObjectName(QStringLiteral("memberList"));
    memberView_->setAccessibleName(tr("Member list"));
    memberModel_ = new huginn::model::MemberListModel(memberView_);
    memberView_->setModel(memberModel_);
    memberView_->setItemDelegate(new huginn::ui::MemberListDelegate(memberView_));
    memberView_->setAlternatingRowColors(true);
    memberView_->setUniformItemSizes(false);
    memberView_->setSelectionMode(QAbstractItemView::SingleSelection);
    memberView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(memberView_, 1);
    return memberPane_;
}

bool MainWindow::memberListVisible() const {
    return memberPane_ != nullptr && !memberPane_->isHidden();
}

void MainWindow::setMemberListVisible(bool visible) {
    if (memberPane_ == nullptr) {
        return;
    }
    if (!visible && mainSplitter_ != nullptr) {
        const auto sizes = mainSplitter_->sizes();
        if (sizes.size() == 3 && sizes.at(2) > 0) {
            memberWidth_ = sizes.at(2);
        }
    }
    memberPane_->setVisible(visible);
    if (memberListAction_ != nullptr && memberListAction_->isChecked() != visible) {
        const QSignalBlocker blocker(memberListAction_);
        memberListAction_->setChecked(visible);
    }
    if (visible && mainSplitter_ != nullptr) {
        auto sizes = mainSplitter_->sizes();
        if (sizes.size() == 3) {
            sizes[2] = std::clamp(memberWidth_, 160, 420);
            mainSplitter_->setSizes(sizes);
        }
    }
    QSettings settings;
    settings.setValue(QStringLiteral("window/memberListVisible"), visible);
}

void MainWindow::setManagementPermissions(bool canManageChannels, bool canManageRoles) {
    if (manageCommunityAction_ != nullptr) {
        manageCommunityAction_->setEnabled(canManageChannels || canManageRoles);
    }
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
    connect(micButton_, &QToolButton::toggled, this, [this](bool checked) {
        if (voiceChannelId_.isEmpty() || voiceMuted_ == checked) {
            return;
        }
        voiceMuted_ = checked;
        renderVoiceStrip();
        emit selfMuteRequested(checked);
    });
    layout->addWidget(micButton_);

    deafenButton_ = new QToolButton(strip);
    deafenButton_->setObjectName(QStringLiteral("deafenButton"));
    deafenButton_->setText(tr("Deafen"));
    deafenButton_->setCheckable(true);
    deafenButton_->setAccessibleName(tr("Toggle deafen"));
    deafenButton_->setEnabled(false);
    connect(deafenButton_, &QToolButton::toggled, this, [this](bool checked) {
        if (voiceChannelId_.isEmpty() || voiceDeafened_ == checked) {
            return;
        }
        voiceDeafened_ = checked;
        renderVoiceStrip();
        emit selfDeafenRequested(checked);
    });
    layout->addWidget(deafenButton_);

    pushToTalkButton_ = new QToolButton(strip);
    pushToTalkButton_->setObjectName(QStringLiteral("pushToTalkButton"));
    pushToTalkButton_->setText(tr("Talk"));
    pushToTalkButton_->setAccessibleName(tr("Push to talk"));
    pushToTalkButton_->setToolTip(tr("Hold to transmit (Ctrl/Cmd+Space)"));
    pushToTalkButton_->setEnabled(false);
    pushToTalkButton_->setVisible(false);
    connect(pushToTalkButton_, &QToolButton::pressed, this, [this] { setPushToTalk(true); });
    connect(pushToTalkButton_, &QToolButton::released, this, [this] { setPushToTalk(false); });
    layout->addWidget(pushToTalkButton_);

    voiceLevel_ = new QProgressBar(strip);
    voiceLevel_->setObjectName(QStringLiteral("voiceLevel"));
    voiceLevel_->setRange(0, 100);
    voiceLevel_->setValue(0);
    voiceLevel_->setTextVisible(false);
    voiceLevel_->setFixedWidth(54);
    voiceLevel_->setFixedHeight(8);
    voiceLevel_->setAccessibleName(tr("Microphone level"));
    voiceLevel_->setVisible(false);
    layout->addWidget(voiceLevel_);

    leaveVoiceButton_ = new QToolButton(strip);
    leaveVoiceButton_->setObjectName(QStringLiteral("leaveVoiceButton"));
    leaveVoiceButton_->setText(tr("Leave"));
    leaveVoiceButton_->setAccessibleName(tr("Leave voice channel"));
    leaveVoiceButton_->setEnabled(false);
    connect(leaveVoiceButton_, &QToolButton::clicked, this, &MainWindow::voiceLeaveRequested);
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
    shellState_ = state;
    using huginn::model::ConnectionState;

    state_ = state.connection;
    const bool active = state.connection != ConnectionState::Disconnected;
    connectAction_->setEnabled(!active);
    disconnectAction_->setEnabled(active);
    if (!active) {
        channelModel_->setCommunity({});
        channelModel_->clearVoiceRosters();
        if (memberModel_ != nullptr) {
            memberModel_->clearVoiceRosters();
            memberModel_->setCommunity({});
        }
        clearVoiceChannel();
        voiceRosters_.clear();
    } else if (!state.voiceChannelName.isEmpty()) {
        // Static shell fixtures and early smoke tests can seed the strip.
        voiceChannelName_ = state.voiceChannelName;
        voiceParticipantCount_ = state.voiceParticipantCount;
        voiceMuted_ = state.voiceMuted;
        voiceDeafened_ = state.voiceDeafened;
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
    renderVoiceStrip();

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
    community_ = community;
    communityOnlineCount_ = -1;
    if (!community.members.isEmpty()) {
        communityOnlineCount_ = static_cast<int>(std::count_if(
            community.members.cbegin(), community.members.cend(), [](const auto& member) {
                return member.presence == QStringLiteral("online") ||
                       member.presence == QStringLiteral("idle") ||
                       member.presence == QStringLiteral("dnd");
            }));
    }
    if (memberModel_ != nullptr) {
        memberModel_->setCommunity(community);
    }
    if (channelModel_ != nullptr) {
        channelModel_->setCommunity(community);
        channelTree_->expandAll();
        const QSignalBlocker blocker(channelTree_);
        if (!voiceChannelId_.isEmpty()) {
            const auto voice = channelModel_->indexForChannel(voiceChannelId_);
            if (voice.isValid()) {
                channelTree_->expand(voice.parent());
                channelTree_->setCurrentIndex(voice);
            }
            voiceChannelName_ = voiceChannelNameFor(voiceChannelId_);
            const auto roster = voiceRosters_.constFind(voiceChannelId_);
            voiceParticipantCount_ = roster == voiceRosters_.cend() ? 0 : roster->size();
            renderVoiceStrip();
        }
    }
    if (onlineLabel_ != nullptr &&
        shellState_.connection == huginn::model::ConnectionState::Online &&
        communityOnlineCount_ >= 0) {
        onlineLabel_->setText(tr("%n online", nullptr, communityOnlineCount_));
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
        const int online = communityOnlineCount_ >= 0 ? communityOnlineCount_ : state.onlineCount;
        onlineLabel_->setText(tr("%n online", nullptr, online));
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

void MainWindow::renderVoiceStrip() {
    const bool inVoice = !voiceChannelId_.isEmpty() || !voiceChannelName_.isEmpty();
    if (inVoice) {
        const QString name = voiceChannelName_.isEmpty() ? tr("Voice channel") : voiceChannelName_;
        voiceLabel_->setText(tr("Voice: %1 (%2)").arg(name).arg(voiceParticipantCount_));
    } else {
        voiceLabel_->setText(tr("Voice: not connected"));
    }

    {
        const QSignalBlocker micBlocker(micButton_);
        const QSignalBlocker deafenBlocker(deafenButton_);
        const QSignalBlocker muteBlocker(muteAction_);
        const QSignalBlocker deafenActionBlocker(deafenAction_);
        micButton_->setChecked(voiceMuted_);
        deafenButton_->setChecked(voiceDeafened_);
        muteAction_->setChecked(voiceMuted_);
        deafenAction_->setChecked(voiceDeafened_);
    }

    micButton_->setEnabled(inVoice);
    deafenButton_->setEnabled(inVoice);
    leaveVoiceButton_->setEnabled(inVoice);
    leaveVoiceAction_->setEnabled(inVoice);
    voiceLevel_->setVisible(inVoice);
    const bool pushToTalk = transmissionMode_ == huginn::model::TransmissionMode::PushToTalk;
    pushToTalkButton_->setVisible(inVoice && pushToTalk);
    pushToTalkButton_->setEnabled(inVoice && pushToTalk);
    pushToTalkButton_->setChecked(pushToTalkActive_);

    updateVoiceActions();
}

void MainWindow::updateVoiceActions() {
    const bool inVoice = !voiceChannelId_.isEmpty() || !voiceChannelName_.isEmpty();
    muteAction_->setEnabled(inVoice);
    deafenAction_->setEnabled(inVoice);
    muteAction_->setText(voiceMuted_ ? tr("Unmute") : tr("Mute"));
    deafenAction_->setText(voiceDeafened_ ? tr("Undeafen") : tr("Deafen"));
    muteAction_->setIcon(
        style()->standardIcon(voiceMuted_ ? QStyle::SP_MediaVolumeMuted : QStyle::SP_MediaVolume));
    deafenAction_->setIcon(style()->standardIcon(voiceDeafened_ ? QStyle::SP_MediaVolumeMuted
                                                                : QStyle::SP_MediaVolume));
    muteAction_->setToolTip(
        inVoice ? (voiceMuted_ ? tr("Unmute the microphone") : tr("Mute the microphone"))
                : tr("Join a voice channel to mute"));
    deafenAction_->setToolTip(inVoice ? (voiceDeafened_ ? tr("Undeafen") : tr("Deafen"))
                                      : tr("Join a voice channel to deafen"));
}

void MainWindow::requestVoiceJoin(const QString& channelId) {
    if (channelId.isEmpty() || channelId == voiceChannelId_) {
        return;
    }
    emit voiceJoinRequested(channelId);
}

void MainWindow::setVoiceChannel(const QString& channelId, bool muted, bool deafened) {
    voiceChannelId_ = channelId;
    voiceChannelName_ = voiceChannelNameFor(channelId);
    voiceMuted_ = muted;
    voiceDeafened_ = deafened;
    const auto roster = voiceRosters_.constFind(channelId);
    voiceParticipantCount_ = roster == voiceRosters_.cend() ? 0 : roster->size();
    if (channelModel_ != nullptr) {
        const auto index = channelModel_->indexForChannel(channelId);
        if (index.isValid()) {
            channelTree_->expand(index.parent());
            channelTree_->expand(index);
            const QSignalBlocker blocker(channelTree_);
            channelTree_->setCurrentIndex(index);
        }
    }
    renderVoiceStrip();
}

void MainWindow::clearVoiceChannel() {
    voiceChannelId_.clear();
    voiceChannelName_.clear();
    voiceParticipantCount_ = 0;
    voiceMuted_ = false;
    voiceDeafened_ = false;
    pushToTalkActive_ = false;
    voiceRosters_.clear();
    if (memberModel_ != nullptr) {
        memberModel_->clearVoiceRosters();
    }
    if (voiceLevel_ != nullptr) {
        voiceLevel_->setValue(0);
    }
    renderVoiceStrip();
}

void MainWindow::setVoiceRoster(const QString& channelId,
                                const huginn::model::VoiceRoster& roster) {
    voiceRosters_[channelId] = roster;
    if (memberModel_ != nullptr) {
        memberModel_->setVoiceRoster(channelId, roster);
    }
    if (channelModel_ != nullptr) {
        const auto before = channelModel_->indexForChannel(channelId);
        const int previousCount = before.isValid() ? channelModel_->rowCount(before) : -1;
        channelModel_->setVoiceRoster(channelId, roster);
        const auto after = channelModel_->indexForChannel(channelId);
        const int currentCount = after.isValid() ? channelModel_->rowCount(after) : -1;
        if (previousCount != currentCount) {
            channelTree_->expandAll();
        }
    }
    if (channelId == voiceChannelId_) {
        voiceParticipantCount_ = roster.size();
        renderVoiceStrip();
    }
}

void MainWindow::setSelfVoiceState(bool muted, bool deafened) {
    voiceMuted_ = muted;
    voiceDeafened_ = deafened;
    renderVoiceStrip();
}

void MainWindow::triggerHotkey(huginn::model::HotkeyAction action) {
    if (voiceChannelId_.isEmpty() && voiceChannelName_.isEmpty()) {
        return;
    }
    switch (action) {
    case huginn::model::HotkeyAction::ToggleMute:
        muteAction_->trigger();
        break;
    case huginn::model::HotkeyAction::ToggleDeafen:
        deafenAction_->trigger();
        break;
    }
}

void MainWindow::setTransmissionMode(huginn::model::TransmissionMode mode) {
    transmissionMode_ = mode;
    if (mode != huginn::model::TransmissionMode::PushToTalk && pushToTalkActive_) {
        setPushToTalk(false);
    }
    renderVoiceStrip();
}

void MainWindow::openBookmarksDialog(const huginn::model::BookmarkList& bookmarks) {
    huginn::ui::BookmarksDialog dialog(bookmarks, this);
    connect(&dialog, &huginn::ui::BookmarksDialog::connectRequested, this,
            &MainWindow::bookmarkConnectRequested);
    connect(&dialog, &huginn::ui::BookmarksDialog::removeRequested, this,
            &MainWindow::bookmarkRemoveRequested);
    dialog.exec();
}

void MainWindow::openSettingsDialog(const QString& theme, bool desktopNotifications,
                                    bool mentionsOnly, const huginn::model::HotkeysState& hotkeys,
                                    const QString& publicKey, const QString& displayName) {
    if (voiceAudioDialog_ != nullptr) {
        return;
    }
    huginn::ui::SettingsDialog dialog(theme, desktopNotifications, mentionsOnly, hotkeys, publicKey,
                                      displayName, aboutText_, transmissionMode_, this);
    connect(&dialog, &huginn::ui::SettingsDialog::themeChanged, this, &MainWindow::themeChanged);
    connect(&dialog, &huginn::ui::SettingsDialog::notificationSettingsChanged, this,
            &MainWindow::notificationSettingsChanged);
    connect(&dialog, &huginn::ui::SettingsDialog::hotkeyBindingsChanged, this,
            &MainWindow::hotkeyBindingsChanged);
    connect(&dialog, &huginn::ui::SettingsDialog::systemWideHotkeysChanged, this,
            &MainWindow::systemWideHotkeysChanged);
    connect(&dialog, &huginn::ui::SettingsDialog::audioSettingsRequested, this,
            &MainWindow::audioSettingsRequested);
    dialog.exec();
}

void MainWindow::setHotkeyBindings(const huginn::model::HotkeyBindings& bindings) {
    hotkeyBindings_ = bindings;
    const auto* mute =
        huginn::model::findHotkeyBinding(bindings, huginn::model::HotkeyAction::ToggleMute);
    muteAction_->setShortcut(
        mute == nullptr ? QKeySequence()
                        : QKeySequence::fromString(mute->sequence, QKeySequence::PortableText));
    const auto* deafen =
        huginn::model::findHotkeyBinding(bindings, huginn::model::HotkeyAction::ToggleDeafen);
    deafenAction_->setShortcut(
        deafen == nullptr ? QKeySequence()
                          : QKeySequence::fromString(deafen->sequence, QKeySequence::PortableText));
}

void MainWindow::setMicrophoneLevel(double level) {
    if (voiceLevel_ != nullptr) {
        voiceLevel_->setValue(qBound(0, qRound(level * 400.0), 100));
    }
    if (voiceAudioDialog_ != nullptr) {
        voiceAudioDialog_->setMicrophoneLevel(level);
    }
}

void MainWindow::openVoiceAudioDialog(const QVector<huginn::model::VoiceDevice>& inputs,
                                      const QVector<huginn::model::VoiceDevice>& outputs,
                                      int inputIndex, int outputIndex,
                                      huginn::model::TransmissionMode mode) {
    if (voiceAudioDialog_ != nullptr) {
        return;
    }
    setTransmissionMode(mode);
    huginn::ui::VoiceAudioDialog dialog(inputs, outputs, inputIndex, outputIndex, mode,
                                        !voiceChannelId_.isEmpty(), this);
    voiceAudioDialog_ = &dialog;
    connect(&dialog, &huginn::ui::VoiceAudioDialog::inputDeviceSelected, this,
            &MainWindow::inputDeviceSelected);
    connect(&dialog, &huginn::ui::VoiceAudioDialog::outputDeviceSelected, this,
            &MainWindow::outputDeviceSelected);
    connect(&dialog, &huginn::ui::VoiceAudioDialog::microphoneTestRequested, this,
            &MainWindow::microphoneTestRequested);
    connect(&dialog, &huginn::ui::VoiceAudioDialog::transmissionModeChanged, this,
            [this](huginn::model::TransmissionMode selected) {
                if (transmissionMode_ != selected) {
                    setTransmissionMode(selected);
                    emit transmissionModeChanged(selected);
                }
            });
    dialog.exec();
    voiceAudioDialog_ = nullptr;
}

void MainWindow::showError(const QString& message) {
    showStatusMessage(message);
}

void MainWindow::showStatusMessage(const QString& message, int timeoutMs) {
    statusBar()->showMessage(message, timeoutMs);
}

void MainWindow::setPushToTalk(bool active) {
    if (pushToTalkActive_ == active) {
        return;
    }
    pushToTalkActive_ = active;
    {
        const QSignalBlocker blocker(pushToTalkButton_);
        pushToTalkButton_->setChecked(active);
    }
    emit pushToTalkActive(active);
}

QString MainWindow::voiceChannelNameFor(const QString& channelId) const {
    for (const auto& channel : community_.channels) {
        if (channel.id == channelId) {
            return channel.name;
        }
    }
    return channelId;
}

void MainWindow::openChannel(const QString& channelId, const QString& title) {
    currentChannelId_ = channelId;
    if (channelModel_ != nullptr) {
        channelModel_->setChannelUnread(channelId, 0, false);
    }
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
    if (message.channelId != currentChannelId_) {
        return;
    }
    chatModel_->appendMessage(message);
    chatView_->scrollToBottom();
}

void MainWindow::noteMessage(const QString& channelId, bool mentioned) {
    if (channelId.isEmpty() || channelId == currentChannelId_ || channelModel_ == nullptr) {
        return;
    }
    const QModelIndex index = channelModel_->indexForChannel(channelId);
    if (!index.isValid()) {
        return;
    }
    const int unread = index.data(huginn::model::ChannelTreeModel::UnreadCountRole).toInt();
    const bool alreadyMentioned =
        index.data(huginn::model::ChannelTreeModel::MentionedRole).toBool();
    channelModel_->setChannelUnread(channelId, unread + 1, alreadyMentioned || mentioned);
}

QString MainWindow::currentChannelId() const {
    return currentChannelId_;
}

QString MainWindow::channelName(const QString& channelId) const {
    return voiceChannelNameFor(channelId);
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
    if (event->type() == QEvent::WindowDeactivate && pushToTalkActive_) {
        setPushToTalk(false);
    }
    if (watched == composer_ && event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) &&
            (key->modifiers() & Qt::ShiftModifier) == 0) {
            submitComposer();
            return true;
        }
    }
    if ((event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) &&
        transmissionMode_ == huginn::model::TransmissionMode::PushToTalk &&
        !voiceChannelId_.isEmpty() && isVisible() && QApplication::activeModalWidget() == nullptr) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Space && key->modifiers() == Qt::ControlModifier) {
            if (!key->isAutoRepeat()) {
                setPushToTalk(event->type() == QEvent::KeyPress);
            }
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::showAbout() {
    QMessageBox::about(this, tr("About Huginn"), aboutText_);
}

QString MainWindow::hotkeyText(huginn::model::HotkeyAction action) const {
    const auto* binding = huginn::model::findHotkeyBinding(hotkeyBindings_, action);
    if (binding == nullptr || binding->sequence.isEmpty()) {
        return tr("not bound");
    }
    const QKeySequence sequence =
        QKeySequence::fromString(binding->sequence, QKeySequence::PortableText);
    return sequence.isEmpty() ? binding->sequence : sequence.toString(QKeySequence::NativeText);
}

void MainWindow::showShortcuts() {
    QString text = tr("Connect: Ctrl/Cmd+O\n"
                      "Disconnect: Ctrl/Cmd+D\n"
                      "Settings: Ctrl/Cmd+,\n"
                      "Toggle microphone mute: %1\n"
                      "Toggle deafen: %2\n"
                      "Toggle member list: Ctrl/Cmd+Shift+M\n"
                      "Push to talk: hold Ctrl/Cmd+Space\n"
                      "Next tab: Ctrl+Tab\n"
                      "Previous tab: Ctrl+Shift+Tab\n"
                      "Focus composer: Ctrl/Cmd+T\n"
                      "Leave voice: Ctrl/Cmd+Shift+L")
                       .arg(hotkeyText(huginn::model::HotkeyAction::ToggleMute),
                            hotkeyText(huginn::model::HotkeyAction::ToggleDeafen));
#if defined(Q_OS_WIN)
    text += tr("\n\nSystem-wide: mute and deafen also work while another application has focus "
               "during a voice call. Rebind them in Settings → Hotkeys.");
#endif
    QMessageBox::information(this, tr("Keyboard shortcuts"), text);
}
