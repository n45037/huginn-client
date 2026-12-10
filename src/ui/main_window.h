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

#pragma once

#include "model/chat_model.h"
#include "model/community_state.h"
#include "model/shell_state.h"

#include <QMainWindow>
#include <QString>

class QAction;
class QLabel;
class QListView;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class QTextBrowser;
class QToolBar;
class QToolButton;
class QTreeView;

namespace huginn::model {
class ChannelTreeModel;
}

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QString aboutText, QWidget* parent = nullptr);

    /// Renders a plain value snapshot. The session controller will call this
    /// with real data from C06 onward; tests call it with fixtures.
    void setShellState(const huginn::model::ShellState& state);

    /// Renders the live community snapshot. The session controller owns the
    /// data; the view never fetches it.
    void setCommunity(const huginn::model::CommunityState& community);

    /// Selects a text channel and prepares the composer. The app loads the
    /// history and draft and calls the setters below.
    void openChannel(const QString& channelId, const QString& title);
    void setMessages(QVector<huginn::model::ChatMessage> messages);
    void appendMessage(const huginn::model::ChatMessage& message);
    void setDraft(const QString& text);

signals:
    void connectRequested();
    void disconnectRequested();
    void identityRequested();
    void settingsRequested();
    void channelSelected(const QString& channelId);
    void messageSubmitted(const QString& channelId, const QString& text);
    void draftChanged(const QString& channelId, const QString& text);

private:
    void buildMenus();
    void buildToolbar();
    QWidget* buildLeftPane();
    QWidget* buildRightPane();
    QWidget* buildServerTab();
    QWidget* buildChannelTab();
    QWidget* buildVoiceStrip();
    void buildStatusBar();

    void renderStatus(const huginn::model::ShellState& state);
    void renderVoiceStrip(const huginn::model::ShellState& state);

    void showAbout();
    void showShortcuts();

    QString aboutText_;

    QTreeView* channelTree_ = nullptr;
    huginn::model::ChannelTreeModel* channelModel_ = nullptr;
    QLabel* connectionPrompt_ = nullptr;
    QTabWidget* tabs_ = nullptr;
    QWidget* serverTab_ = nullptr;
    QWidget* channelTab_ = nullptr;
    QLabel* welcomeTitle_ = nullptr;
    QLabel* welcomeText_ = nullptr;
    QListView* chatView_ = nullptr;
    huginn::model::ChatModel* chatModel_ = nullptr;
    QLabel* typingLine_ = nullptr;
    QPlainTextEdit* composer_ = nullptr;
    QPushButton* sendButton_ = nullptr;
    QLabel* voiceLabel_ = nullptr;
    QToolButton* micButton_ = nullptr;
    QToolButton* deafenButton_ = nullptr;
    QToolButton* leaveVoiceButton_ = nullptr;
    QLabel* connectionLamp_ = nullptr;
    QLabel* connectionStateLabel_ = nullptr;
    QLabel* userLabel_ = nullptr;
    QLabel* onlineLabel_ = nullptr;
    QLabel* latencyLabel_ = nullptr;
    QLabel* versionLabel_ = nullptr;
    QLabel* nestBadge_ = nullptr;
    QAction* connectAction_ = nullptr;
    QAction* disconnectAction_ = nullptr;
    QString currentChannelId_;
    huginn::model::ConnectionState state_ = huginn::model::ConnectionState::Disconnected;
    bool suppressDraftSignal_ = false;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void submitComposer();
};
