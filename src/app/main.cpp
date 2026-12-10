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
#include "app/logging.h"
#include "app/paths.h"
#include "core/api/connect_service.h"
#include "core/build_info.h"
#include "core/identity/identity_manager.h"
#include "core/identity/secure_store.h"
#include "core/session/session_controller.h"
#include "core/voice/voice_engine.h"
#include "model/community_state.h"
#include "model/connection_service.h"
#include "model/shell_state.h"
#include "ui/dialogs/connect_dialog.h"
#include "ui/dialogs/identity_dialog.h"
#include "ui/dialogs/onboarding_dialog.h"
#include "ui/main_window.h"
#include "ui/theme.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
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

    huginn::ui::applyTheme(application, huginn::ui::themeModeFromString(config.theme));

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
    auto* session = new huginn::session::SessionController(config.dataDir);
    QThread sessionThread;
    session->relocateTo(&sessionThread);
    QObject::connect(&sessionThread, &QThread::finished, session, &QObject::deleteLater);
    sessionThread.start();
    qRegisterMetaType<huginn::api::NestDiscovery>("huginn::api::NestDiscovery");
    qRegisterMetaType<huginn::api::AuthTokens>("huginn::api::AuthTokens");

    const auto voice = huginn::voice::create_voice_engine();
    qInfo().noquote() << huginn::build_info::summary();
    qInfo().noquote() << "voice backend:" << voice->backendName()
                      << "available:" << voice->available();

    const QString aboutText =
        QStringLiteral("Huginn Client %1\nQt %2\nhuginn-protocol %3\n\nAGPL-3.0-or-later")
            .arg(huginn::build_info::clientVersion(), huginn::build_info::qtVersion(),
                 huginn::build_info::specVersion());

    MainWindow window(aboutText);
    QObject::connect(&window, &MainWindow::identityRequested, &window, [&window, &identityManager] {
        huginn::ui::IdentityDialog dialog(*identityManager, &window);
        dialog.exec();
    });
    QObject::connect(&window, &MainWindow::connectRequested, &window, [&window, connectService] {
        huginn::ui::ConnectDialog dialog(*connectService, &window);
        dialog.exec();
    });
    QObject::connect(&window, &MainWindow::disconnectRequested, session,
                     [session] { session->stop(); });
    auto sessionNestName = QString();
    auto sessionUserName = QString();
    const auto applyState = [&window, &sessionNestName, &sessionUserName](
                                huginn::model::ConnectionState state, int reconnectSeconds = 0,
                                const QString& error = {}) {
        huginn::model::ShellState shell;
        shell.connection = state;
        shell.nestName = sessionNestName;
        shell.userName = sessionUserName;
        shell.reconnectSeconds = reconnectSeconds;
        shell.errorText = error;
        window.setShellState(shell);
    };

    QObject::connect(connectService, &huginn::model::ConnectionService::connected, &window,
                     [&applyState, &sessionNestName,
                      &sessionUserName](const huginn::model::ConnectResult& result) {
                         sessionNestName = result.nestName;
                         sessionUserName = result.displayName;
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
                     &MainWindow::setCommunity);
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
    QObject::connect(session, &huginn::session::SessionController::draftLoaded, &window,
                     [&window](const QString&, const QString& text) { window.setDraft(text); });
    QObject::connect(session, &huginn::session::SessionController::errorOccurred, &window,
                     [&applyState](const QString& message) {
                         applyState(huginn::model::ConnectionState::Offline, 0, message);
                     });
    window.show();

    if (startupProbe) {
        QTimer::singleShot(0, &application, [&application, &startupTimer] {
            std::printf("startup_ms=%lld\n", static_cast<long long>(startupTimer.elapsed()));
            std::fflush(stdout);
            application.quit();
        });
    }

    const int result = application.exec();
    QMetaObject::invokeMethod(session, &huginn::session::SessionController::stop,
                              Qt::BlockingQueuedConnection);
    sessionThread.quit();
    sessionThread.wait();
    huginn::logging::shutdown();
    return result;
}
