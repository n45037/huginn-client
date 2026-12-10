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

#include "core/identity/identity_manager.h"

#include <QTest>

#include <QHash>

#include <memory>
#include <optional>

namespace {

class MemoryStore final : public huginn::identity::SecureStore {
public:
    explicit MemoryStore(std::shared_ptr<QHash<QString, QByteArray>> secrets =
                             std::make_shared<QHash<QString, QByteArray>>())
        : secrets_(std::move(secrets)) {}

    [[nodiscard]] bool save(const QString& name, const QByteArray& secret,
                            QString* error) override {
        Q_UNUSED(error);
        secrets_->insert(name, secret);
        return true;
    }

    [[nodiscard]] std::optional<QByteArray> load(const QString& name, QString* error) override {
        Q_UNUSED(error);
        const auto found = secrets_->constFind(name);
        if (found == secrets_->cend()) {
            return std::nullopt;
        }
        return found.value();
    }

    [[nodiscard]] bool remove(const QString& name, QString* error) override {
        Q_UNUSED(error);
        secrets_->remove(name);
        return true;
    }

    [[nodiscard]] QString backendName() const override { return QStringLiteral("memory"); }

    [[nodiscard]] bool has(const QString& name) const { return secrets_->contains(name); }

private:
    std::shared_ptr<QHash<QString, QByteArray>> secrets_;
};

} // namespace

class IdentityManagerTest final : public QObject {
    Q_OBJECT

private slots:
    void createPersistAndReload();
    void restoreRejectsInvalidPhrase();
    void persistWithoutIdentityFails();
};

void IdentityManagerTest::createPersistAndReload() {
    auto secrets = std::make_shared<QHash<QString, QByteArray>>();
    auto store = std::make_unique<MemoryStore>(secrets);
    auto* storePointer = store.get();
    QString error;
    auto manager = huginn::identity::IdentityManager::load(std::move(store), &error);
    QVERIFY(manager != nullptr);
    QVERIFY(error.isEmpty());
    QVERIFY(!manager->hasIdentity());
    QCOMPARE(manager->backendName(), QStringLiteral("memory"));

    QString phrase;
    QVERIFY2(manager->create(&phrase, &error), qPrintable(error));
    QCOMPARE(phrase.split(QLatin1Char(' ')).size(), 24);
    QVERIFY(manager->hasIdentity());
    QVERIFY(!manager->publicKeyBase64Url().isEmpty());
    QVERIFY(!storePointer->has(QStringLiteral("identity.seed")));

    QVERIFY2(manager->persist(&error), qPrintable(error));
    QVERIFY(storePointer->has(QStringLiteral("identity.seed")));

    const QString publicKey = manager->publicKeyBase64Url();
    QString loadError;
    auto reloaded =
        huginn::identity::IdentityManager::load(std::make_unique<MemoryStore>(secrets), &loadError);
    QVERIFY(reloaded != nullptr);
    QVERIFY2(reloaded->hasIdentity(), qPrintable(loadError));
    QCOMPARE(reloaded->publicKeyBase64Url(), publicKey);
}

void IdentityManagerTest::restoreRejectsInvalidPhrase() {
    auto manager =
        huginn::identity::IdentityManager::load(std::make_unique<MemoryStore>(), nullptr);
    QString error;
    QVERIFY(!manager->restore(QStringLiteral("not a phrase"), &error));
    QVERIFY(error.contains(QStringLiteral("24 words")));
    QVERIFY(!manager->hasIdentity());
}

void IdentityManagerTest::persistWithoutIdentityFails() {
    auto manager =
        huginn::identity::IdentityManager::load(std::make_unique<MemoryStore>(), nullptr);
    QString error;
    QVERIFY(!manager->persist(&error));
    QVERIFY(!error.isEmpty());
}

QTEST_GUILESS_MAIN(IdentityManagerTest)

#include "test_identity_manager.moc"
