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

#include "app/config.h"
#include "app/crash_handler.h"
#include "app/hotkeys/hotkey_service.h"
#include "app/logging.h"
#include "app/paths.h"
#include "app/preferences.h"
#include "core/api/connect_service.h"
#include "core/build_info.h"
#include "core/identity/identity_manager.h"
#include "core/identity/secure_store.h"
#include "core/session/session_controller.h"
#include "model/community_state.h"
#include "model/connection_service.h"
#include "model/shell_state.h"
#include "ui/dialogs/community_dialog.h"
#include "ui/dialogs/connect_dialog.h"
#include "ui/dialogs/identity_dialog.h"
#include "ui/dialogs/onboarding_dialog.h"
#include "ui/main_window.h"
#include "ui/notifier.h"
#include "ui/theme.h"

#include <QApplication>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QStringList>
#include <QThread>
#include <QTimer>
#include <QtGlobal>

#include <cstdio>
#include <memory>
#include <optional>
#include <utility>

namespace {

void printVersion() {
    const QByteArray qt = huginn::build_info::qtVersion().toUtf8();
    const QByteArray spec = huginn::build_info::specVersion().toUtf8();
    std::printf("huginn-client %s\nQt %s\nhuginn-protocol %s\n", HUGINN_CLIENT_VERSION,
                qt.constData(), spec.constData());
}

void printHelp(const char* program) {
    std::printf("Usage: %s [--version] [--help]\n"
                "\n"
                "Huginn Client %s, protocol %s.\n"
                "\n"
                "Options:\n"
                "  --version   print the client, Qt, and protocol versions and exit\n"
                "  --help      print this help and exit\n",
                program, HUGINN_CLIENT_VERSION, HUGINN_SPEC_VERSION);
}

} // namespace

int main(int argc, char* argv[]) {
    QElapsedTimer startupTimer;
    startupTimer.start();

    bool startupProbe = false;
    for (int index = 1; index < argc; ++index) {
        const char* argument = argv[index];
        if (argument == nullptr) {
            continue;
        }
        const QString value = QString::fromLocal8Bit(argument);
        if (value == QStringLiteral("--version")) {
            printVersion();
            return 0;
        }
        if (value == QStringLiteral("--help") || value == QStringLiteral("-h")) {
            printHelp(argv[0] != nullptr ? argv[0] : "huginn-client");
            return 0;
        }
        if (value == QStringLiteral("--startup-probe")) {
            startupProbe = true;
            continue;
        }
        if (value.startsWith(QLatin1Char('-'))) {
            std::fprintf(stderr, "huginn-client: unknown option '%s'\nUse --help.\n", argument);
            return 2;
        }
    }

    QApplication application(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Huginn"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("huginn.dev"));
    QCoreApplication::setApplicationName(QStringLiteral("HuginnClient"));
    QCoreApplication::setApplicationVersion(huginn::build_info::clientVersion());
    QApplication::setApplicationDisplayName(QStringLiteral("Huginn Client"));

    QString warning;
    const huginn::Config config = huginn::Config::load(&warning);
    if (!warning.isEmpty()) {
        const QByteArray text = warning.toUtf8();
        std::fprintf(stderr, "huginn-client: %s\n", text.constData());
    }

    QString error;
    if (!huginn::paths::ensureDataDir(config.dataDir, &error)) {
        QMessageBox::critical(nullptr, QObject::tr("Huginn Client"), error);
        return 1;
    }

    huginn::logging::initialize(config.logFilter);
    if (!huginn::crash_handler::install(config.dataDir)) {
        qWarning("crash handler could not open the crash log");
    }

    huginn::AppPreferences preferences = huginn::loadPreferences(config);
    huginn::ui::applyTheme(application, huginn::ui::themeModeFromString(preferences.theme));

    auto* hotkeyService = new huginn::hotkeys::HotkeyService(&application);
    hotkeyService->setBindings(preferences.hotkeyBindings);
    hotkeyService->setSystemWideEnabled(preferences.systemWideHotkeys);

    const QString aboutText =
        QStringLiteral("Huginn Client %1\nQt %2\nhuginn-protocol %3\n\nAGPL-3.0-or-later")
            .arg(huginn::build_info::clientVersion(), huginn::build_info::qtVersion(),
                 huginn::build_info::specVersion());
    MainWindow window(aboutText);
    window.setHotkeyBindings(preferences.hotkeyBindings);
    window.show();
    application.processEvents(QEventLoop::ExcludeUserInputEvents);
    if (startupProbe) {
        std::printf("startup_ms=%lld\n", static_cast<long long>(startupTimer.elapsed()));
        std::fflush(stdout);
        huginn::logging::shutdown();
        return 0;
    }

    const auto passphraseProvider = [](bool creating) -> std::optional<QString> {
        bool accepted = false;
        const QString passphrase = QInputDialog::getText(
            nullptr,
            creating ? QObject::tr("Choose identity passphrase") : QObject::tr("Unlock identity"),
            QObject::tr("Passphrase:"), QLineEdit::Password, QString(), &accepted);
        if (!accepted || passphrase.isEmpty()) {
            return std::nullopt;
        }
        return passphrase;
    };

    QString storeError;
    std::unique_ptr<huginn::identity::SecureStore> store;
    if (config.keyStore == QStringLiteral("file")) {
        store = huginn::identity::createVaultStore(config.dataDir + QStringLiteral("/secure"),
                                                   passphraseProvider, &storeError);
    } else {
        store = huginn::identity::createKeychainStore(&storeError);
        if (!store) {
            qWarning("keychain unavailable: %s; using the encrypted vault", qPrintable(storeError));
            store = huginn::identity::createVaultStore(config.dataDir +
                                                           QStringLiteral("/identity.vault"),
                                                       passphraseProvider, &storeError);
        }
    }
    if (!store) {
        QMessageBox::critical(nullptr, QObject::tr("Huginn Client"), storeError);
        return 1;
    }

    QString identityError;
    const auto identityManager =
        huginn::identity::IdentityManager::load(std::move(store), &identityError);
    if (!identityError.isEmpty()) {
        qWarning("identity store: %s", qPrintable(identityError));
    }
    if (!identityManager->hasIdentity()) {
        huginn::ui::OnboardingDialog onboarding(*identityManager);
        if (onboarding.exec() != QDialog::Accepted) {
            return 0;
        }
    }

    auto* connectService = new huginn::api::ConnectService(
        *identityManager->identity(), identityManager->secureStore(), config.flocks, &application);
    auto sessionNestName = QString();
    auto sessionUserName = QString();
    auto sessionUserId = QString();
    auto* session = new huginn::session::SessionController(config.dataDir);
    QThread sessionThread;
    session->relocateTo(&sessionThread);
    QObject::connect(&sessionThread, &QThread::finished, session, &QObject::deleteLater);
    sessionThread.start();
    qRegisterMetaType<huginn::api::NestDiscovery>("huginn::api::NestDiscovery");
    qRegisterMetaType<huginn::api::AuthTokens>("huginn::api::AuthTokens");

    huginn::model::CommunityState currentCommunity;
    bool canManageChannels = false;
    bool canManageRoles = false;
    QPointer<huginn::ui::CommunityDialog> communityDialog;

    qInfo().noquote() << huginn::build_info::summary();
    QObject::connect(session, &huginn::session::SessionController::diagnostic, session,
                     [](const QString& message) { qWarning().noquote() << "session:" << message; });

    huginn::ui::Notifier notifier(&application);
    QObject::connect(&window, &MainWindow::identityRequested, &window, [&window, &identityManager] {
        huginn::ui::IdentityDialog dialog(*identityManager, &window);
        dialog.exec();
    });
    QObject::connect(
        &window, &MainWindow::settingsRequested, &window,
        [&window, &preferences, &identityManager, &sessionUserName, hotkeyService] {
            // The dialog captures keys; registered global hotkeys
            // would steal them from the capture field.
            hotkeyService->suspend();
            window.openSettingsDialog(
                preferences.theme, preferences.desktopNotifications, preferences.mentionsOnly,
                hotkeyService->state(), identityManager->publicKeyBase64Url(),
                sessionUserName.isEmpty() ? QObject::tr("Local identity") : sessionUserName);
            hotkeyService->resume();
        });
    QObject::connect(
        &window, &MainWindow::hotkeyBindingsChanged, &application,
        [&preferences, &window, hotkeyService](const huginn::model::HotkeyBindings& bindings) {
            preferences.hotkeyBindings = bindings;
            huginn::savePreferences(preferences);
            window.setHotkeyBindings(bindings);
            hotkeyService->setBindings(bindings);
        });
    QObject::connect(&window, &MainWindow::systemWideHotkeysChanged, &application,
                     [&preferences, hotkeyService](bool enabled) {
                         preferences.systemWideHotkeys = enabled;
                         huginn::savePreferences(preferences);
                         hotkeyService->setSystemWideEnabled(enabled);
                     });
    QObject::connect(&window, &MainWindow::themeChanged, &application,
                     [&application, &preferences](const QString& theme) {
                         preferences.theme = theme;
                         huginn::ui::applyTheme(application,
                                                huginn::ui::themeModeFromString(theme));
                         huginn::savePreferences(preferences);
                     });
    QObject::connect(&window, &MainWindow::notificationSettingsChanged, &application,
                     [&preferences](bool desktop, bool mentionsOnly) {
                         preferences.desktopNotifications = desktop;
                         preferences.mentionsOnly = mentionsOnly;
                         huginn::savePreferences(preferences);
                     });
    QObject::connect(&window, &MainWindow::connectRequested, &window, [&window, connectService] {
        huginn::ui::ConnectDialog dialog(*connectService, &window);
        dialog.exec();
    });
    QObject::connect(&window, &MainWindow::bookmarksRequested, session,
                     [session] { session->requestBookmarks(); });
    QObject::connect(session, &huginn::session::SessionController::bookmarksLoaded, &window,
                     &MainWindow::openBookmarksDialog);
    QObject::connect(&window, &MainWindow::bookmarkRemoveRequested, session,
                     [session](const QString& url) { session->removeBookmark(url); });
    QObject::connect(&window, &MainWindow::bookmarkConnectRequested, &window,
                     [&window, connectService](const QString& url) {
                         huginn::ui::ConnectDialog dialog(*connectService, &window);
                         dialog.setAddress(url);
                         dialog.exec();
                     });
    QObject::connect(&window, &MainWindow::openDataFolderRequested, &window,
                     [&config] { QDesktopServices::openUrl(QUrl::fromLocalFile(config.dataDir)); });
    QObject::connect(&window, &MainWindow::disconnectRequested, session,
                     [session] { session->stop(); });
    const auto applyState = [&window, &sessionNestName, &sessionUserName, &communityDialog](
                                huginn::model::ConnectionState state, int reconnectSeconds = 0,
                                const QString& error = {}) {
        huginn::model::ShellState shell;
        shell.connection = state;
        shell.nestName = sessionNestName;
        shell.userName = sessionUserName;
        shell.reconnectSeconds = reconnectSeconds;
        shell.errorText = error;
        window.setShellState(shell);
        if (communityDialog && (state == huginn::model::ConnectionState::Disconnected ||
                                state == huginn::model::ConnectionState::Offline ||
                                state == huginn::model::ConnectionState::Incompatible)) {
            communityDialog->close();
        }
    };

    QObject::connect(connectService, &huginn::model::ConnectionService::connected, &window,
                     [&applyState, &sessionNestName, &sessionUserName,
                      &sessionUserId](const huginn::model::ConnectResult& result) {
                         sessionNestName = result.nestName;
                         sessionUserName = result.displayName;
                         sessionUserId = result.userId;
                         applyState(huginn::model::ConnectionState::Online);
                     });
    QObject::connect(
        connectService, &huginn::api::ConnectService::sessionEstablished, session,
        [session](const huginn::api::NestDiscovery& discovery,
                  const huginn::api::AuthTokens& tokens) { session->start(discovery, tokens); });
    QObject::connect(session, &huginn::session::SessionController::stateChanged, &window,
                     [&applyState](huginn::model::ConnectionState state) { applyState(state); });
    QObject::connect(session, &huginn::session::SessionController::reconnecting, &window,
                     [&applyState](int seconds) {
                         applyState(
                             huginn::model::ConnectionState::Reconnecting, seconds,
                             QStringLiteral("Connection lost. Reconnecting in %1s…").arg(seconds));
                     });
    QObject::connect(session, &huginn::session::SessionController::communityChanged, &window,
                     [&window, &currentCommunity,
                      &communityDialog](const huginn::model::CommunityState& community) {
                         currentCommunity = community;
                         window.setCommunity(community);
                         if (communityDialog) {
                             communityDialog->setCommunity(community);
                         }
                     });
    QObject::connect(session, &huginn::session::SessionController::managementPermissionsChanged,
                     &window,
                     [&window, &canManageChannels, &canManageRoles](bool channels, bool roles) {
                         canManageChannels = channels;
                         canManageRoles = roles;
                         window.setManagementPermissions(channels, roles);
                     });
    QObject::connect(
        session, &huginn::session::SessionController::tokensRefreshed, &application,
        [&identityManager](const huginn::api::AuthTokens& tokens) {
            QByteArray secret = huginn::api::serializeTokenPairJson(tokens);
            QString error;
            if (!identityManager->secureStore().save(
                    huginn::api::NestAuth::secretNameFor(tokens.origin), secret, &error)) {
                qWarning("the refreshed session could not be stored: %s", qPrintable(error));
            }
            secret.fill('\0');
        });
    QObject::connect(
        &window, &MainWindow::manageCommunityRequested, &window,
        [&window, &currentCommunity, &communityDialog, &canManageChannels, &canManageRoles,
         session] {
            if (communityDialog) {
                communityDialog->raise();
                communityDialog->activateWindow();
                return;
            }
            auto* dialog = new huginn::ui::CommunityDialog(currentCommunity, canManageChannels,
                                                           canManageRoles, &window);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            communityDialog = dialog;
            QObject::connect(dialog, &huginn::ui::CommunityDialog::createRoomRequested, session,
                             [session](const QString& name, int position) {
                                 session->createRoom(name, position);
                             });
            QObject::connect(dialog, &huginn::ui::CommunityDialog::updateRoomRequested, session,
                             [session](const QString& roomId, const QString& name, int position) {
                                 session->updateRoom(roomId, name, position);
                             });
            QObject::connect(dialog, &huginn::ui::CommunityDialog::deleteRoomRequested, session,
                             [session](const QString& roomId) { session->deleteRoom(roomId); });
            QObject::connect(dialog, &huginn::ui::CommunityDialog::createChannelRequested, session,
                             [session](const QString& roomId, const QString& type,
                                       const QString& name, const QString& topic, int position,
                                       bool nsfw, int slowmodeSeconds) {
                                 session->createChannel(roomId, type, name, topic, position, nsfw,
                                                        slowmodeSeconds);
                             });
            QObject::connect(
                dialog, &huginn::ui::CommunityDialog::updateChannelRequested, session,
                [session](const QString& channelId, const QString& name, const QString& topic,
                          int position, bool nsfw, int slowmodeSeconds) {
                    session->updateChannel(channelId, name, topic, position, nsfw, slowmodeSeconds);
                });
            QObject::connect(
                dialog, &huginn::ui::CommunityDialog::deleteChannelRequested, session,
                [session](const QString& channelId) { session->deleteChannel(channelId); });
            QObject::connect(
                dialog, &huginn::ui::CommunityDialog::createRoleRequested, session,
                [session](const QString& name, const QString& color, quint64 permissions,
                          int position, bool hoist, bool mentionable) {
                    session->createRole(name, color, permissions, position, hoist, mentionable);
                });
            QObject::connect(dialog, &huginn::ui::CommunityDialog::updateRoleRequested, session,
                             [session](const QString& roleId, const QString& name,
                                       const QString& color, quint64 permissions, int position,
                                       bool hoist, bool mentionable) {
                                 session->updateRole(roleId, name, color, permissions, position,
                                                     hoist, mentionable);
                             });
            QObject::connect(dialog, &huginn::ui::CommunityDialog::deleteRoleRequested, session,
                             [session](const QString& roleId) { session->deleteRole(roleId); });
            dialog->open();
        });
    QObject::connect(&window, &MainWindow::channelSelected, session,
                     [session](const QString& channelId) { session->loadChannel(channelId); });
    QObject::connect(&window, &MainWindow::messageSubmitted, session,
                     [session](const QString& channelId, const QString& text) {
                         session->sendMessage(channelId, text);
                     });
    QObject::connect(&window, &MainWindow::draftChanged, session,
                     [session](const QString& channelId, const QString& text) {
                         session->saveDraft(channelId, text);
                     });
    QObject::connect(session, &huginn::session::SessionController::messagesLoaded, &window,
                     [&window](const QString&, QVector<huginn::model::ChatMessage> messages) {
                         window.setMessages(std::move(messages));
                     });
    QObject::connect(session, &huginn::session::SessionController::messageAppended, &window,
                     &MainWindow::appendMessage);
    QObject::connect(
        session, &huginn::session::SessionController::messageAppended, &window,
        [&window, &preferences, &notifier,
         &sessionUserId](const huginn::model::ChatMessage& message) {
            window.noteMessage(message.channelId, message.mentionedMe);
            if (!preferences.desktopNotifications || message.authorId == sessionUserId ||
                message.channelId == window.currentChannelId()) {
                return;
            }
            if (preferences.mentionsOnly && !message.mentionedMe) {
                return;
            }
            const QString channel = window.channelName(message.channelId);
            const QString content = message.content.simplified().left(160);
            notifier.show(
                QStringLiteral("Huginn — %1").arg(channel),
                QStringLiteral("%1: %2").arg(
                    message.authorName, content.isEmpty() ? QObject::tr("New message") : content));
        });
    QObject::connect(session, &huginn::session::SessionController::draftLoaded, &window,
                     [&window](const QString&, const QString& text) { window.setDraft(text); });
    QObject::connect(session, &huginn::session::SessionController::errorOccurred, &window,
                     &MainWindow::showError);
    QObject::connect(session, &huginn::session::SessionController::voicePreferencesLoaded, &window,
                     &MainWindow::setTransmissionMode);
    QObject::connect(session, &huginn::session::SessionController::voiceJoined, &window,
                     [&window](const huginn::api::ApiVoiceSession& joined) {
                         window.setVoiceChannel(joined.channelId, joined.selfMute, joined.selfDeaf);
                     });
    QObject::connect(
        session, &huginn::session::SessionController::voiceJoined, hotkeyService,
        [hotkeyService](const huginn::api::ApiVoiceSession&) { hotkeyService->setActive(true); });
    QObject::connect(session, &huginn::session::SessionController::voiceLeft, &window,
                     &MainWindow::clearVoiceChannel);
    QObject::connect(session, &huginn::session::SessionController::voiceReconnecting, &window,
                     [&window](const QString&) {
                         window.showStatusMessage(QStringLiteral("Voice reconnecting…"));
                     });
    QObject::connect(session, &huginn::session::SessionController::voiceLeft, hotkeyService,
                     [hotkeyService] { hotkeyService->setActive(false); });
    QObject::connect(hotkeyService, &huginn::hotkeys::HotkeyService::activated, &window,
                     &MainWindow::triggerHotkey);
    QObject::connect(hotkeyService, &huginn::hotkeys::HotkeyService::registrationFailed, &window,
                     [&window](huginn::model::HotkeyAction action, const QString& reason) {
                         const QString label = action == huginn::model::HotkeyAction::ToggleMute
                                                   ? QObject::tr("Mute shortcut")
                                                   : QObject::tr("Deafen shortcut");
                         window.showError(QObject::tr("%1: %2").arg(label, reason));
                     });
    QObject::connect(session, &huginn::session::SessionController::voiceRosterChanged, &window,
                     &MainWindow::setVoiceRoster);
    QObject::connect(session, &huginn::session::SessionController::selfVoiceStateChanged, &window,
                     &MainWindow::setSelfVoiceState);
    QObject::connect(session, &huginn::session::SessionController::microphoneLevel, &window,
                     &MainWindow::setMicrophoneLevel);
    QObject::connect(session, &huginn::session::SessionController::voiceAudioSettingsLoaded,
                     &window, &MainWindow::openVoiceAudioDialog);
    QObject::connect(
        &window, &MainWindow::voiceJoinRequested, session,
        [session](const QString& channelId) { session->joinVoice(channelId, false, false); });
    QObject::connect(&window, &MainWindow::voiceLeaveRequested, session,
                     [session] { session->leaveVoice(); });
    QObject::connect(&window, &MainWindow::selfMuteRequested, session,
                     [session](bool muted) { session->setSelfMuted(muted); });
    QObject::connect(&window, &MainWindow::selfDeafenRequested, session,
                     [session](bool deafened) { session->setSelfDeafened(deafened); });
    QObject::connect(&window, &MainWindow::pushToTalkActive, session,
                     [session](bool active) { session->setPushToTalkActive(active); });
    QObject::connect(&window, &MainWindow::audioSettingsRequested, session,
                     [session] { session->requestVoiceDevices(); });
    QObject::connect(&window, &MainWindow::inputDeviceSelected, session,
                     [session](int index) { session->setInputDevice(index); });
    QObject::connect(&window, &MainWindow::outputDeviceSelected, session,
                     [session](int index) { session->setOutputDevice(index); });
    QObject::connect(
        &window, &MainWindow::transmissionModeChanged, session,
        [session](huginn::model::TransmissionMode mode) { session->setTransmissionMode(mode); });
    QObject::connect(&window, &MainWindow::microphoneTestRequested, session, [session](bool start) {
        if (start) {
            session->startMicrophoneTest();
        } else {
            session->stopMicrophoneTest();
        }
    });
    const int result = application.exec();
    QMetaObject::invokeMethod(session, &huginn::session::SessionController::stop,
                              Qt::BlockingQueuedConnection);
    sessionThread.quit();
    sessionThread.wait();
    huginn::logging::shutdown();
    return result;
}
