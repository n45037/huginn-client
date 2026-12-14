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

#include "core/api/auth.h"
#include "core/api/connect_service.h"
#include "core/api/discovery.h"
#include "core/identity/identity.h"
#include "core/identity/secure_store.h"
#include "core/session/session_controller.h"
#include "model/community_state.h"
#include "model/shell_state.h"
#include "model/voice_state.h"

#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

#include <algorithm>
#include <optional>

namespace {

/// The live suite never touches the user's real keychain. Identities and
/// token pairs live in memory for the duration of the run.
class MemoryStore final : public huginn::identity::SecureStore {
public:
    [[nodiscard]] bool save(const QString& name, const QByteArray& secret,
                            QString* error) override {
        Q_UNUSED(error);
        secrets_.insert(name, secret);
        return true;
    }
    [[nodiscard]] std::optional<QByteArray> load(const QString& name, QString* error) override {
        Q_UNUSED(error);
        const auto found = secrets_.constFind(name);
        return found == secrets_.cend() ? std::nullopt : std::optional<QByteArray>(found.value());
    }
    [[nodiscard]] bool remove(const QString& name, QString* error) override {
        Q_UNUSED(error);
        secrets_.remove(name);
        return true;
    }
    [[nodiscard]] QString backendName() const override { return QStringLiteral("memory"); }

private:
    QHash<QString, QByteArray> secrets_;
};

huginn::model::CommunityState lastState(const QSignalSpy& spy) {
    return spy.last().at(0).value<huginn::model::CommunityState>();
}

std::optional<huginn::model::CommunityMember> findMember(const huginn::model::CommunityState& state,
                                                         const QString& userId) {
    const auto found = std::find_if(state.members.cbegin(), state.members.cend(),
                                    [&userId](const huginn::model::CommunityMember& member) {
                                        return member.userId == userId;
                                    });
    return found == state.members.cend() ? std::nullopt
                                         : std::optional<huginn::model::CommunityMember>(*found);
}

std::optional<huginn::model::CommunityRoom>
findRoomByName(const huginn::model::CommunityState& state, const QString& name) {
    const auto found = std::find_if(
        state.rooms.cbegin(), state.rooms.cend(),
        [&name](const huginn::model::CommunityRoom& room) { return room.name == name; });
    return found == state.rooms.cend() ? std::nullopt
                                       : std::optional<huginn::model::CommunityRoom>(*found);
}

std::optional<huginn::model::CommunityChannel>
findChannelById(const huginn::model::CommunityState& state, const QString& channelId) {
    const auto found = std::find_if(state.channels.cbegin(), state.channels.cend(),
                                    [&channelId](const huginn::model::CommunityChannel& channel) {
                                        return channel.id == channelId;
                                    });
    return found == state.channels.cend() ? std::nullopt
                                          : std::optional<huginn::model::CommunityChannel>(*found);
}

std::optional<huginn::model::CommunityChannel>
findChannelByName(const huginn::model::CommunityState& state, const QString& name,
                  const QString& roomId) {
    const auto found =
        std::find_if(state.channels.cbegin(), state.channels.cend(),
                     [&name, &roomId](const huginn::model::CommunityChannel& channel) {
                         return channel.name == name && channel.roomId == roomId;
                     });
    return found == state.channels.cend() ? std::nullopt
                                          : std::optional<huginn::model::CommunityChannel>(*found);
}

std::optional<huginn::model::CommunityRole> findRoleById(const huginn::model::CommunityState& state,
                                                         const QString& roleId) {
    const auto found = std::find_if(
        state.roles.cbegin(), state.roles.cend(),
        [&roleId](const huginn::model::CommunityRole& role) { return role.id == roleId; });
    return found == state.roles.cend() ? std::nullopt
                                       : std::optional<huginn::model::CommunityRole>(*found);
}

std::optional<huginn::model::CommunityRole>
findRoleByName(const huginn::model::CommunityState& state, const QString& name) {
    const auto found = std::find_if(
        state.roles.cbegin(), state.roles.cend(),
        [&name](const huginn::model::CommunityRole& role) { return role.name == name; });
    return found == state.roles.cend() ? std::nullopt
                                       : std::optional<huginn::model::CommunityRole>(*found);
}

bool roleAssigned(const huginn::model::CommunityState& state, const QString& userId,
                  const QString& roleId) {
    const auto member = findMember(state, userId);
    return member.has_value() && member->roleIds.contains(roleId);
}

/// Runs `nest member role add <user> <role>` with the nest's own config so the
/// disposable nest sees the assignment. Role assignment has no wire endpoint
/// yet, so the operator CLI is the only server-side way to grant a role.
void assignRole(const QString& user, const QString& role) {
    const QString binary = qEnvironmentVariable("HUGINN_LIVE_NEST_BIN");
    const QString config = qEnvironmentVariable("HUGINN_LIVE_NEST_CONFIG");
    QProcess process;
    process.setProgram(binary);
    process.setArguments(
        {QStringLiteral("member"), QStringLiteral("role"), QStringLiteral("add"), user, role});
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("HUGINN_CONFIG"), config);
    process.setProcessEnvironment(environment);
    process.start();
    QVERIFY2(process.waitForFinished(15000), qPrintable(process.errorString()));
    const QByteArray errors = process.readAllStandardError();
    QVERIFY2(process.exitCode() == 0, errors.constData());
}

} // namespace

/// Live smoke against a disposable nest. `make live-test` starts a local nest
/// with short-lived access tokens and runs this binary. It can also be pointed
/// at a nest manually with `HUGINN_LIVE_NEST`, `HUGINN_LIVE_NEST_BIN`, and
/// `HUGINN_LIVE_NEST_CONFIG`; the token check needs an access token TTL of at
/// most roughly a minute.
class LiveNestTest final : public QObject {
    Q_OBJECT

private slots:
    void fullSmoke();
};

void LiveNestTest::fullSmoke() {
    const QString nestAddress = qEnvironmentVariable("HUGINN_LIVE_NEST");
    const QString nestBinary = qEnvironmentVariable("HUGINN_LIVE_NEST_BIN");
    const QString nestConfig = qEnvironmentVariable("HUGINN_LIVE_NEST_CONFIG");
    if (nestAddress.isEmpty()) {
        QSKIP("HUGINN_LIVE_NEST is not set; run `make live-test`");
    }
    if (nestBinary.isEmpty() || nestConfig.isEmpty() || !QFileInfo::exists(nestBinary) ||
        !QFileInfo::exists(nestConfig)) {
        QSKIP("HUGINN_LIVE_NEST_BIN and HUGINN_LIVE_NEST_CONFIG must point at the "
              "disposable nest and the config it is running with");
    }

    // --- Owner identity: register, connect, and load the community. -------
    QString error;
    auto identityA = huginn::identity::Identity::generate(&error);
    QVERIFY2(identityA.has_value(), qPrintable(error));
    MemoryStore storeA;
    huginn::api::ConnectService serviceA(*identityA, storeA, {}, this);
    huginn::api::NestDiscovery discoveryA;
    huginn::api::AuthTokens tokensA;
    QObject::connect(&serviceA, &huginn::api::ConnectService::sessionEstablished, &serviceA,
                     [&discoveryA, &tokensA](const huginn::api::NestDiscovery& discovery,
                                             const huginn::api::AuthTokens& tokens) {
                         discoveryA = discovery;
                         tokensA = tokens;
                     });
    QSignalSpy connectedA(&serviceA, &huginn::model::ConnectionService::connected);
    QSignalSpy failedA(&serviceA, &huginn::model::ConnectionService::failed);
    const QString nameA =
        QStringLiteral("ada-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    serviceA.connectToNest(nestAddress, nameA, {});
    QTRY_VERIFY_WITH_TIMEOUT(!connectedA.isEmpty() || !failedA.isEmpty(), 30000);
    if (connectedA.isEmpty()) {
        qWarning().noquote() << "owner registration failed:"
                             << (failedA.isEmpty() ? QStringLiteral("no result")
                                                   : failedA.last().at(0).toString())
                             << (failedA.isEmpty() ? QString() : failedA.last().at(1).toString());
    }
    QVERIFY2(!connectedA.isEmpty(), "owner registration failed");
    QVERIFY(!tokensA.accessToken.isEmpty());
    QVERIFY(!discoveryA.nestId.isEmpty());

    QTemporaryDir dirA;
    QVERIFY(dirA.isValid());
    huginn::session::SessionController sessionA(dirA.path());
    QSignalSpy communityA(&sessionA, &huginn::session::SessionController::communityChanged);
    QSignalSpy refreshedA(&sessionA, &huginn::session::SessionController::tokensRefreshed);
    QSignalSpy managementA(&sessionA,
                           &huginn::session::SessionController::managementPermissionsChanged);
    QObject::connect(
        &sessionA, &huginn::session::SessionController::tokensRefreshed, &sessionA,
        [&storeA](const huginn::api::AuthTokens& tokens) {
            QString saveError;
            if (!storeA.save(huginn::api::NestAuth::secretNameFor(tokens.origin),
                             huginn::api::serializeTokenPairJson(tokens), &saveError)) {
                qWarning().noquote() << "could not persist the rotated token pair:" << saveError;
            }
        });
    sessionA.start(discoveryA, tokensA);
    QTRY_COMPARE_WITH_TIMEOUT(sessionA.state(), huginn::model::ConnectionState::Online, 15000);
    QTRY_VERIFY_WITH_TIMEOUT(!communityA.isEmpty() &&
                                 findMember(lastState(communityA), tokensA.userId).has_value() &&
                                 !lastState(communityA).roles.isEmpty(),
                             15000);
    const auto selfA = findMember(lastState(communityA), tokensA.userId);
    QVERIFY(selfA.has_value());
    QVERIFY(selfA->owner);
    QVERIFY(!managementA.isEmpty() && managementA.last().at(0).toBool() &&
            managementA.last().at(1).toBool());

    // The token rotates before expiry and the rotated pair reaches the store.
    QTRY_VERIFY_WITH_TIMEOUT(refreshedA.size() >= 1, 30000);
    const auto rotated = refreshedA.last().at(0).value<huginn::api::AuthTokens>();
    QVERIFY(rotated.accessToken != tokensA.accessToken);
    const auto storedA = storeA.load(huginn::api::NestAuth::secretNameFor(tokensA.origin), &error);
    QVERIFY2(storedA.has_value(), qPrintable(error));
    huginn::api::ApiError parseError;
    const auto parsedA = huginn::api::parseTokenPairJson(*storedA, tokensA.origin, &parseError);
    QVERIFY2(parsedA.has_value(), qPrintable(parseError.message));
    QCOMPARE(parsedA->refreshToken, rotated.refreshToken);

    // --- Community management: rooms, channels, and roles. -----------------
    sessionA.createRoom(QStringLiteral("Live Ops"), 0);
    QTRY_VERIFY_WITH_TIMEOUT(
        !communityA.isEmpty() &&
            findRoomByName(lastState(communityA), QStringLiteral("Live Ops")).has_value(),
        10000);
    const auto room = findRoomByName(lastState(communityA), QStringLiteral("Live Ops"));
    QVERIFY(room.has_value());
    const QString roomId = room->id;
    QCOMPARE(room->position, 0);

    sessionA.createChannel(roomId, QStringLiteral("voice"), QStringLiteral("Live Lounge"),
                           QStringLiteral("Live smoke topic"), 0, false, 0);
    QTRY_VERIFY_WITH_TIMEOUT(
        !communityA.isEmpty() &&
            findChannelByName(lastState(communityA), QStringLiteral("Live Lounge"), roomId)
                .has_value(),
        10000);
    const auto channel =
        findChannelByName(lastState(communityA), QStringLiteral("Live Lounge"), roomId);
    QVERIFY(channel.has_value());
    const QString channelId = channel->id;
    QCOMPARE(channel->type, QStringLiteral("voice"));
    QCOMPARE(channel->topic, QStringLiteral("Live smoke topic"));

    sessionA.updateChannel(channelId, QStringLiteral("Live Lounge 2"),
                           QStringLiteral("Renamed live"), 1, false, 5);
    QTRY_VERIFY_WITH_TIMEOUT(
        !communityA.isEmpty() && findChannelById(lastState(communityA), channelId).has_value() &&
            findChannelById(lastState(communityA), channelId)->name ==
                QStringLiteral("Live Lounge 2") &&
            findChannelById(lastState(communityA), channelId)->slowmodeSeconds == 5,
        10000);

    sessionA.createRole(QStringLiteral("Listener"), QStringLiteral("#57F287"), 128, 5, false, true);
    QTRY_VERIFY_WITH_TIMEOUT(
        !communityA.isEmpty() &&
            findRoleByName(lastState(communityA), QStringLiteral("Listener")).has_value(),
        10000);
    const auto listener = findRoleByName(lastState(communityA), QStringLiteral("Listener"));
    QVERIFY(listener.has_value());
    QCOMPARE(listener->permissions, quint64(128));
    QCOMPARE(listener->hoist, false);
    QCOMPARE(listener->mentionable, true);
    const QString listenerRoleId = listener->id;

    // --- Owner voice join and leave. --------------------------------------
#if HUGINN_VOICE_ENABLED
    QSignalSpy joinedA(&sessionA, &huginn::session::SessionController::voiceJoined);
    QSignalSpy leftA(&sessionA, &huginn::session::SessionController::voiceLeft);
    sessionA.joinVoice(channelId, false, false);
    QTRY_COMPARE_WITH_TIMEOUT(joinedA.size(), 1, 15000);
    sessionA.leaveVoice();
    QTRY_COMPARE_WITH_TIMEOUT(leftA.size(), 1, 10000);
#endif

    // --- Second member: register, denied mutations, denied voice join. ----
    auto identityB = huginn::identity::Identity::generate(&error);
    QVERIFY2(identityB.has_value(), qPrintable(error));
    MemoryStore storeB;
    huginn::api::ConnectService serviceB(*identityB, storeB, {}, this);
    huginn::api::NestDiscovery discoveryB;
    huginn::api::AuthTokens tokensB;
    QObject::connect(&serviceB, &huginn::api::ConnectService::sessionEstablished, &serviceB,
                     [&discoveryB, &tokensB](const huginn::api::NestDiscovery& discovery,
                                             const huginn::api::AuthTokens& tokens) {
                         discoveryB = discovery;
                         tokensB = tokens;
                     });
    QSignalSpy connectedB(&serviceB, &huginn::model::ConnectionService::connected);
    QSignalSpy failedB(&serviceB, &huginn::model::ConnectionService::failed);
    const QString nameB =
        QStringLiteral("ben-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    serviceB.connectToNest(nestAddress, nameB, {});
    QTRY_VERIFY_WITH_TIMEOUT(!connectedB.isEmpty() || !failedB.isEmpty(), 30000);
    if (connectedB.isEmpty()) {
        qWarning().noquote() << "member registration failed:"
                             << (failedB.isEmpty() ? QStringLiteral("no result")
                                                   : failedB.last().at(0).toString())
                             << (failedB.isEmpty() ? QString() : failedB.last().at(1).toString());
    }
    QVERIFY2(!connectedB.isEmpty(), "member registration failed");
    QVERIFY(!tokensB.accessToken.isEmpty());

    QTemporaryDir dirB;
    QVERIFY(dirB.isValid());
    huginn::session::SessionController sessionB(dirB.path());
    QSignalSpy communityB(&sessionB, &huginn::session::SessionController::communityChanged);
    QSignalSpy errorsB(&sessionB, &huginn::session::SessionController::errorOccurred);
    QSignalSpy managementB(&sessionB,
                           &huginn::session::SessionController::managementPermissionsChanged);
    QSignalSpy joinedB(&sessionB, &huginn::session::SessionController::voiceJoined);
    QSignalSpy leftB(&sessionB, &huginn::session::SessionController::voiceLeft);
    QSignalSpy signalsB(&sessionB, &huginn::session::SessionController::voiceSignalReceived);
    QObject::connect(
        &sessionB, &huginn::session::SessionController::tokensRefreshed, &sessionB,
        [&storeB](const huginn::api::AuthTokens& tokens) {
            QString saveError;
            if (!storeB.save(huginn::api::NestAuth::secretNameFor(tokens.origin),
                             huginn::api::serializeTokenPairJson(tokens), &saveError)) {
                qWarning().noquote() << "could not persist the rotated token pair:" << saveError;
            }
        });
    sessionB.start(discoveryB, tokensB);
    QTRY_COMPARE_WITH_TIMEOUT(sessionB.state(), huginn::model::ConnectionState::Online, 15000);
    QTRY_VERIFY_WITH_TIMEOUT(!communityB.isEmpty() && lastState(communityB).members.size() >= 2 &&
                                 findRoleById(lastState(communityB), listenerRoleId).has_value(),
                             15000);
    QVERIFY(!managementB.isEmpty() && !managementB.last().at(0).toBool() &&
            !managementB.last().at(1).toBool());

    const int roomsBefore = lastState(communityB).rooms.size();
    const int errorsBefore = errorsB.size();
    sessionB.createRoom(QStringLiteral("Nope"), 0);
    QTRY_VERIFY_WITH_TIMEOUT(errorsB.size() > errorsBefore, 5000);
    QCOMPARE(lastState(communityB).rooms.size(), roomsBefore);

#if HUGINN_VOICE_ENABLED
    const int joinErrorsBefore = errorsB.size();
    sessionB.joinVoice(channelId, false, false);
    QTRY_VERIFY_WITH_TIMEOUT(errorsB.size() > joinErrorsBefore, 10000);
    QCOMPARE(joinedB.size(), 0);
#endif

    // --- Operator grants CONNECT; the member reconnects and joins. --------
    assignRole(tokensB.userId, listenerRoleId);
    sessionB.stop();
    const auto storedB = storeB.load(huginn::api::NestAuth::secretNameFor(tokensB.origin), &error);
    QVERIFY2(storedB.has_value(), qPrintable(error));
    const auto loadedB = huginn::api::parseTokenPairJson(*storedB, tokensB.origin, &parseError);
    QVERIFY2(loadedB.has_value(), qPrintable(parseError.message));
    sessionB.start(discoveryB, *loadedB);
    QTRY_COMPARE_WITH_TIMEOUT(sessionB.state(), huginn::model::ConnectionState::Online, 15000);
    QTRY_VERIFY_WITH_TIMEOUT(!communityB.isEmpty() && roleAssigned(lastState(communityB),
                                                                   tokensB.userId, listenerRoleId),
                             15000);

#if HUGINN_VOICE_ENABLED
    const int joinErrorsBefore2 = errorsB.size();
    sessionB.joinVoice(channelId, false, false);
    QTRY_COMPARE_WITH_TIMEOUT(joinedB.size(), 1, 15000);
    QCOMPARE(errorsB.size(), joinErrorsBefore2);

    // --- Gaining SPEAK while in voice renegotiates without a rejoin. ------
    const int signalsBefore = signalsB.size();
    sessionA.updateRole(listenerRoleId, QStringLiteral("Listener"), QStringLiteral("#57F287"),
                        128 | 256 | 512, 5, false, true);
    QTRY_VERIFY_WITH_TIMEOUT(
        !communityB.isEmpty() && findRoleById(lastState(communityB), listenerRoleId).has_value() &&
            findRoleById(lastState(communityB), listenerRoleId)->permissions == quint64(896),
        10000);
    QCOMPARE(joinedB.size(), 1);
    QCOMPARE(leftB.size(), 0);
    // Attaching the microphone track sends a fresh offer; the nest answers it.
    QTRY_VERIFY_WITH_TIMEOUT(signalsB.size() > signalsBefore, 10000);

    sessionB.leaveVoice();
    QTRY_COMPARE_WITH_TIMEOUT(leftB.size(), 1, 10000);
#endif

    // --- Cleanup: the owner deletes the role, channel, and room. ----------
    sessionA.deleteRole(listenerRoleId);
    QTRY_VERIFY_WITH_TIMEOUT(!communityA.isEmpty() &&
                                 !findRoleById(lastState(communityA), listenerRoleId).has_value(),
                             10000);
    sessionA.deleteChannel(channelId);
    QTRY_VERIFY_WITH_TIMEOUT(!communityA.isEmpty() &&
                                 !findChannelById(lastState(communityA), channelId).has_value(),
                             10000);
    sessionA.deleteRoom(roomId);
    QTRY_VERIFY_WITH_TIMEOUT(
        !communityA.isEmpty() &&
            !findRoomByName(lastState(communityA), QStringLiteral("Live Ops")).has_value(),
        10000);

    sessionA.stop();
    sessionB.stop();
}

QTEST_GUILESS_MAIN(LiveNestTest)

#include "test_live_nest.moc"
