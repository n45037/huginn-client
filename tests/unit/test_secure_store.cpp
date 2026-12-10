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

#include "core/identity/identity.h"
#include "core/identity/secure_store.h"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

class SecureStoreTest final : public QObject {
    Q_OBJECT

private slots:
    void vaultRoundTrip();
    void vaultRejectsWrongPassphrase();
    void vaultRejectsTamperedFile();
    void vaultFileIsOwnerOnly();
    void vaultRemove();
    void keychainRoundTripWhenEnabled();
};

void SecureStoreTest::vaultRoundTrip() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/identity.vault");
    const QString passphrase = QStringLiteral("correct horse battery staple");
    auto provider = [&passphrase](bool) { return std::optional<QString>(passphrase); };

    QString error;
    auto store = huginn::identity::createVaultStore(path, provider, &error);
    QVERIFY2(store != nullptr, qPrintable(error));

    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY2(identity.has_value(), qPrintable(error));
    QVERIFY2(store->save(*identity, &error), qPrintable(error));
    QVERIFY(QFileInfo::exists(path));

    const QByteArray contents = [&path] {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }();
    QVERIFY(!contents.isEmpty());
    QVERIFY(!contents.contains(identity->seed()));
    QVERIFY(!contents.contains(passphrase.toUtf8()));

    auto loaded = store->load(&error);
    QVERIFY2(loaded.has_value(), qPrintable(error));
    QCOMPARE(loaded->publicKeyBase64Url(), identity->publicKeyBase64Url());
}

void SecureStoreTest::vaultRejectsWrongPassphrase() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/identity.vault");
    QString passphrase = QStringLiteral("right passphrase");
    auto provider = [&passphrase](bool) { return std::optional<QString>(passphrase); };

    QString error;
    auto store = huginn::identity::createVaultStore(path, provider, &error);
    QVERIFY(store != nullptr);
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    QVERIFY(store->save(*identity, &error));

    passphrase = QStringLiteral("wrong passphrase");
    error.clear();
    auto loaded = store->load(&error);
    QVERIFY(!loaded.has_value());
    QVERIFY(error.contains(QStringLiteral("wrong")));
}

void SecureStoreTest::vaultRejectsTamperedFile() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/identity.vault");
    const QString passphrase = QStringLiteral("correct horse battery staple");
    auto provider = [&passphrase](bool) { return std::optional<QString>(passphrase); };

    QString error;
    auto store = huginn::identity::createVaultStore(path, provider, &error);
    QVERIFY(store != nullptr);
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    QVERIFY(store->save(*identity, &error));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadWrite));
    QByteArray contents = file.readAll();
    QVERIFY(!contents.isEmpty());
    contents[contents.size() - 1] = static_cast<char>(contents.back() ^ 0x01);
    file.seek(0);
    QCOMPARE(file.write(contents), contents.size());
    file.close();

    error.clear();
    auto loaded = store->load(&error);
    QVERIFY(!loaded.has_value());
    QVERIFY(!error.isEmpty());
}

void SecureStoreTest::vaultFileIsOwnerOnly() {
#if defined(Q_OS_WIN)
    QSKIP("POSIX permission bits are not meaningful on Windows");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/identity.vault");
    const QString passphrase = QStringLiteral("correct horse battery staple");
    auto provider = [&passphrase](bool) { return std::optional<QString>(passphrase); };

    QString error;
    auto store = huginn::identity::createVaultStore(path, provider, &error);
    QVERIFY(store != nullptr);
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    QVERIFY(store->save(*identity, &error));

    const QFile::Permissions permissions = QFileInfo(path).permissions();
    QVERIFY(permissions.testFlag(QFileDevice::ReadOwner));
    QVERIFY(permissions.testFlag(QFileDevice::WriteOwner));
    QVERIFY(!permissions.testFlag(QFileDevice::ReadGroup));
    QVERIFY(!permissions.testFlag(QFileDevice::WriteGroup));
    QVERIFY(!permissions.testFlag(QFileDevice::ReadOther));
    QVERIFY(!permissions.testFlag(QFileDevice::WriteOther));
#endif
}

void SecureStoreTest::vaultRemove() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/identity.vault");
    const QString passphrase = QStringLiteral("correct horse battery staple");
    auto provider = [&passphrase](bool) { return std::optional<QString>(passphrase); };

    QString error;
    auto store = huginn::identity::createVaultStore(path, provider, &error);
    QVERIFY(store != nullptr);
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    QVERIFY(store->save(*identity, &error));
    QVERIFY(store->remove(&error));
    QVERIFY(!QFileInfo::exists(path));
    QVERIFY(!store->load(&error).has_value());
}

void SecureStoreTest::keychainRoundTripWhenEnabled() {
    if (!qEnvironmentVariableIsSet("HUGINN_KEYCHAIN_TESTS")) {
        QSKIP("set HUGINN_KEYCHAIN_TESTS=1 to touch the platform keychain");
    }

    QString error;
    huginn::identity::KeychainOptions options;
    options.service = QStringLiteral("dev.huginn.client.tests");
    options.key = QStringLiteral("identity-seed-test-%1").arg(QCoreApplication::applicationPid());
    auto store = huginn::identity::createKeychainStore(&error, options);
    QVERIFY2(store != nullptr, qPrintable(error));

    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY2(identity.has_value(), qPrintable(error));
    QVERIFY2(store->save(*identity, &error), qPrintable(error));

    auto loaded = store->load(&error);
    QVERIFY2(loaded.has_value(), qPrintable(error));
    QCOMPARE(loaded->publicKeyBase64Url(), identity->publicKeyBase64Url());

    QVERIFY2(store->remove(&error), qPrintable(error));
    QVERIFY(!store->load(&error).has_value());
}

QTEST_GUILESS_MAIN(SecureStoreTest)

#include "test_secure_store.moc"
