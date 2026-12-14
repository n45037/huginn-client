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
#include "model/hotkeys.h"
#include "model/settings.h"
#include "model/shell_state.h"
#include "model/voice_state.h"

#include <QHash>
#include <QMainWindow>
#include <QString>

class QAction;
class QLabel;
class QListView;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSplitter;
class QTabWidget;
class QTextBrowser;
class QToolBar;
class QToolButton;
class QTreeView;

namespace huginn::model {
class ChannelTreeModel;
class MemberListModel;
} // namespace huginn::model

namespace huginn::ui {
class VoiceAudioDialog;
}

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QString aboutText, QWidget* parent = nullptr);
    ~MainWindow() override;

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

    /// Live voice presentation. The app forwards the session signals here.
    void setVoiceChannel(const QString& channelId, bool muted, bool deafened);
    void clearVoiceChannel();
    void setVoiceRoster(const QString& channelId, const huginn::model::VoiceRoster& roster);
    void setSelfVoiceState(bool muted, bool deafened);
    void setTransmissionMode(huginn::model::TransmissionMode mode);

    /// Applies a global hotkey by flipping the same checkable actions as the
    /// toolbar. It is ignored when no voice channel is joined.
    void triggerHotkey(huginn::model::HotkeyAction action);
    void setMicrophoneLevel(double level);
    void showError(const QString& message);
    void showStatusMessage(const QString& message, int timeoutMs = 8000);
    void noteMessage(const QString& channelId, bool mentioned);
    [[nodiscard]] QString currentChannelId() const;
    [[nodiscard]] QString channelName(const QString& channelId) const;
    void openVoiceAudioDialog(const QVector<huginn::model::VoiceDevice>& inputs,
                              const QVector<huginn::model::VoiceDevice>& outputs, int inputIndex,
                              int outputIndex, huginn::model::TransmissionMode mode);
    void openSettingsDialog(const QString& theme, bool desktopNotifications, bool mentionsOnly,
                            const huginn::model::HotkeysState& hotkeys, const QString& publicKey,
                            const QString& displayName);
    void openBookmarksDialog(const huginn::model::BookmarkList& bookmarks);

    /// Re-points the in-app mute and deafen shortcuts. Empty sequences disable
    /// the binding; global registration is the app's responsibility.
    void setHotkeyBindings(const huginn::model::HotkeyBindings& bindings);

    /// Enables the community management entry points when the effective
    /// permissions allow it. The nest still authorizes every mutation.
    void setManagementPermissions(bool canManageChannels, bool canManageRoles);

    /// The member pane is toggled from the View menu and the toolbar. Its
    /// visibility and width survive a restart through QSettings.
    [[nodiscard]] bool memberListVisible() const;
    void setMemberListVisible(bool visible);

signals:
    void connectRequested();
    void disconnectRequested();
    void identityRequested();
    void settingsRequested();
    void bookmarksRequested();
    void bookmarkConnectRequested(const QString& url);
    void bookmarkRemoveRequested(const QString& url);
    void openDataFolderRequested();
    void channelSelected(const QString& channelId);
    void messageSubmitted(const QString& channelId, const QString& text);
    void draftChanged(const QString& channelId, const QString& text);
    void voiceJoinRequested(const QString& channelId);
    void voiceLeaveRequested();
    void selfMuteRequested(bool muted);
    void selfDeafenRequested(bool deafened);
    void audioSettingsRequested();
    void themeChanged(const QString& theme);
    void notificationSettingsChanged(bool desktopNotifications, bool mentionsOnly);
    void hotkeyBindingsChanged(const huginn::model::HotkeyBindings& bindings);
    void systemWideHotkeysChanged(bool enabled);
    void inputDeviceSelected(int index);
    void outputDeviceSelected(int index);
    void transmissionModeChanged(huginn::model::TransmissionMode mode);
    void microphoneTestRequested(bool start);
    void pushToTalkActive(bool active);
    void manageCommunityRequested();

private:
    void buildMenus();
    void buildToolbar();
    QWidget* buildLeftPane();
    QWidget* buildRightPane();
    QWidget* buildMemberPane();
    QWidget* buildServerTab();
    QWidget* buildChannelTab();
    QWidget* buildVoiceStrip();
    void buildStatusBar();

    void renderStatus(const huginn::model::ShellState& state);
    void renderVoiceStrip();
    void updateVoiceActions();
    void requestVoiceJoin(const QString& channelId);
    void setPushToTalk(bool active);
    [[nodiscard]] QString voiceChannelNameFor(const QString& channelId) const;

    void showAbout();
    void showShortcuts();
    [[nodiscard]] QString hotkeyText(huginn::model::HotkeyAction action) const;

    QString aboutText_;

    QTreeView* channelTree_ = nullptr;
    huginn::model::ChannelTreeModel* channelModel_ = nullptr;
    QSplitter* mainSplitter_ = nullptr;
    QWidget* memberPane_ = nullptr;
    QListView* memberView_ = nullptr;
    huginn::model::MemberListModel* memberModel_ = nullptr;
    QAction* memberListAction_ = nullptr;
    QAction* manageCommunityAction_ = nullptr;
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
    QToolButton* pushToTalkButton_ = nullptr;
    QToolButton* leaveVoiceButton_ = nullptr;
    QProgressBar* voiceLevel_ = nullptr;
    QLabel* connectionLamp_ = nullptr;
    QLabel* connectionStateLabel_ = nullptr;
    QLabel* userLabel_ = nullptr;
    QLabel* onlineLabel_ = nullptr;
    QLabel* latencyLabel_ = nullptr;
    QLabel* versionLabel_ = nullptr;
    QLabel* nestBadge_ = nullptr;
    QAction* connectAction_ = nullptr;
    QAction* disconnectAction_ = nullptr;
    QAction* leaveVoiceAction_ = nullptr;
    QAction* muteAction_ = nullptr;
    QAction* deafenAction_ = nullptr;
    QAction* audioSettingsAction_ = nullptr;
    QString currentChannelId_;
    QString voiceChannelId_;
    QString voiceChannelName_;
    int voiceParticipantCount_ = 0;
    bool voiceMuted_ = false;
    bool voiceDeafened_ = false;
    bool pushToTalkActive_ = false;
    int memberWidth_ = 220;
    huginn::model::TransmissionMode transmissionMode_ = huginn::model::TransmissionMode::Continuous;
    huginn::model::CommunityState community_;
    QHash<QString, huginn::model::VoiceRoster> voiceRosters_;
    huginn::ui::VoiceAudioDialog* voiceAudioDialog_ = nullptr;
    huginn::model::ConnectionState state_ = huginn::model::ConnectionState::Disconnected;
    huginn::model::ShellState shellState_;
    int communityOnlineCount_ = -1;
    bool suppressDraftSignal_ = false;
    huginn::model::HotkeyBindings hotkeyBindings_ = huginn::model::defaultHotkeyBindings();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void submitComposer();
};
