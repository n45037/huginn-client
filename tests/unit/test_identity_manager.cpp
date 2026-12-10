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

#include <memory>
#include <optional>

namespace {

class MemoryStore final : public huginn::identity::SecureStore {
public:
    explicit MemoryStore(std::shared_ptr<QByteArray> seed = std::make_shared<QByteArray>())
        : seed_(std::move(seed)) {}

    [[nodiscard]] bool save(const huginn::identity::Identity& identity, QString* error) override {
        Q_UNUSED(error);
        *seed_ = identity.seed();
        return true;
    }

    [[nodiscard]] std::optional<huginn::identity::Identity> load(QString* error) override {
        if (seed_->isEmpty()) {
            return std::nullopt;
        }
        return huginn::identity::Identity::fromSeed(*seed_, error);
    }

    [[nodiscard]] bool remove(QString* error) override {
        Q_UNUSED(error);
        seed_->clear();
        return true;
    }

    [[nodiscard]] QString backendName() const override { return QStringLiteral("memory"); }

    [[nodiscard]] bool hasSeed() const { return !seed_->isEmpty(); }

private:
    std::shared_ptr<QByteArray> seed_;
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
    auto seed = std::make_shared<QByteArray>();
    auto store = std::make_unique<MemoryStore>(seed);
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
    QVERIFY(!storePointer->hasSeed());

    QVERIFY2(manager->persist(&error), qPrintable(error));
    QVERIFY(storePointer->hasSeed());

    const QString publicKey = manager->publicKeyBase64Url();
    QString loadError;
    auto reloaded =
        huginn::identity::IdentityManager::load(std::make_unique<MemoryStore>(seed), &loadError);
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
