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

namespace {

constexpr const char* kIdentitySecret = "identity.seed";

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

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
    const QString vault = dir.path() + QStringLiteral("/secure");
    const QString passphrase = QStringLiteral("correct horse battery staple");
    auto provider = [&passphrase](bool) { return std::optional<QString>(passphrase); };

    QString error;
    auto store = huginn::identity::createVaultStore(vault, provider, &error);
    QVERIFY2(store != nullptr, qPrintable(error));
    QCOMPARE(store->backendName(), QStringLiteral("vault"));

    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY2(identity.has_value(), qPrintable(error));
    const QByteArray seed = identity->seed();
    QVERIFY2(store->save(QString::fromLatin1(kIdentitySecret), seed, &error), qPrintable(error));

    const QByteArray contents = readFile(vault + QStringLiteral("/identity.seed.vault"));
    QVERIFY(!contents.isEmpty());
    QVERIFY(!contents.contains(seed));
    QVERIFY(!contents.contains(passphrase.toUtf8()));

    auto loaded = store->load(QString::fromLatin1(kIdentitySecret), &error);
    QVERIFY2(loaded.has_value(), qPrintable(error));
    QCOMPARE(*loaded, seed);
}

void SecureStoreTest::vaultRejectsWrongPassphrase() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString vault = dir.path() + QStringLiteral("/secure");
    QString passphrase = QStringLiteral("right passphrase");
    auto provider = [&passphrase](bool) { return std::optional<QString>(passphrase); };

    QString error;
    auto store = huginn::identity::createVaultStore(vault, provider, &error);
    QVERIFY(store != nullptr);
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    QVERIFY(store->save(QString::fromLatin1(kIdentitySecret), identity->seed(), &error));

    passphrase = QStringLiteral("wrong passphrase");
    auto other = huginn::identity::createVaultStore(vault, provider, &error);
    QVERIFY(other != nullptr);
    error.clear();
    auto loaded = other->load(QString::fromLatin1(kIdentitySecret), &error);
    QVERIFY(!loaded.has_value());
    QVERIFY(error.contains(QStringLiteral("wrong")));
}

void SecureStoreTest::vaultRejectsTamperedFile() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString vault = dir.path() + QStringLiteral("/secure");
    const QString passphrase = QStringLiteral("correct horse battery staple");
    auto provider = [&passphrase](bool) { return std::optional<QString>(passphrase); };

    QString error;
    auto store = huginn::identity::createVaultStore(vault, provider, &error);
    QVERIFY(store != nullptr);
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    QVERIFY(store->save(QString::fromLatin1(kIdentitySecret), identity->seed(), &error));

    const QString path = vault + QStringLiteral("/identity.seed.vault");
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadWrite));
    QByteArray contents = file.readAll();
    QVERIFY(!contents.isEmpty());
    contents[contents.size() - 1] = static_cast<char>(contents.back() ^ 0x01);
    file.seek(0);
    QCOMPARE(file.write(contents), contents.size());
    file.close();

    error.clear();
    QVERIFY(!store->load(QString::fromLatin1(kIdentitySecret), &error).has_value());
    QVERIFY(!error.isEmpty());
}

void SecureStoreTest::vaultFileIsOwnerOnly() {
#if defined(Q_OS_WIN)
    QSKIP("POSIX permission bits are not meaningful on Windows");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString vault = dir.path() + QStringLiteral("/secure");
    const QString passphrase = QStringLiteral("correct horse battery staple");
    auto provider = [&passphrase](bool) { return std::optional<QString>(passphrase); };

    QString error;
    auto store = huginn::identity::createVaultStore(vault, provider, &error);
    QVERIFY(store != nullptr);
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    QVERIFY(store->save(QString::fromLatin1(kIdentitySecret), identity->seed(), &error));

    const QFile::Permissions permissions =
        QFileInfo(vault + QStringLiteral("/identity.seed.vault")).permissions();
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
    const QString vault = dir.path() + QStringLiteral("/secure");
    const QString passphrase = QStringLiteral("correct horse battery staple");
    auto provider = [&passphrase](bool) { return std::optional<QString>(passphrase); };

    QString error;
    auto store = huginn::identity::createVaultStore(vault, provider, &error);
    QVERIFY(store != nullptr);
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    QVERIFY(store->save(QString::fromLatin1(kIdentitySecret), identity->seed(), &error));
    QVERIFY(store->remove(QString::fromLatin1(kIdentitySecret), &error));
    QVERIFY(!QFileInfo::exists(vault + QStringLiteral("/identity.seed.vault")));
    QVERIFY(!store->load(QString::fromLatin1(kIdentitySecret), &error).has_value());
}

void SecureStoreTest::keychainRoundTripWhenEnabled() {
    if (!qEnvironmentVariableIsSet("HUGINN_KEYCHAIN_TESTS")) {
        QSKIP("set HUGINN_KEYCHAIN_TESTS=1 to touch the platform keychain");
    }

    QString error;
    huginn::identity::KeychainOptions options;
    options.service = QStringLiteral("dev.huginn.client.tests");
    options.keyPrefix = QStringLiteral("huginn-test-%1").arg(QCoreApplication::applicationPid());
    auto store = huginn::identity::createKeychainStore(&error, options);
    QVERIFY2(store != nullptr, qPrintable(error));

    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY2(identity.has_value(), qPrintable(error));
    const QByteArray seed = identity->seed();
    QVERIFY2(store->save(QString::fromLatin1(kIdentitySecret), seed, &error), qPrintable(error));

    auto loaded = store->load(QString::fromLatin1(kIdentitySecret), &error);
    QVERIFY2(loaded.has_value(), qPrintable(error));
    QCOMPARE(*loaded, seed);

    QVERIFY2(store->remove(QString::fromLatin1(kIdentitySecret), &error), qPrintable(error));
    QVERIFY(!store->load(QString::fromLatin1(kIdentitySecret), &error).has_value());
}

QTEST_GUILESS_MAIN(SecureStoreTest)

#include "test_secure_store.moc"
