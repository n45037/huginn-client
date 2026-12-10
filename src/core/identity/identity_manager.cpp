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

namespace huginn::identity {
namespace {

constexpr auto kIdentitySecret = "identity.seed";

} // namespace

IdentityManager::IdentityManager(std::unique_ptr<SecureStore> store) : store_(std::move(store)) {}

std::unique_ptr<IdentityManager> IdentityManager::load(std::unique_ptr<SecureStore> store,
                                                       QString* error) {
    auto manager = std::unique_ptr<IdentityManager>(new IdentityManager(std::move(store)));
    if (manager->store_ == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("no secure store is available");
        }
        return manager;
    }
    QString loadError;
    auto seed = manager->store_->load(QString::fromLatin1(kIdentitySecret), &loadError);
    if (seed.has_value()) {
        QString identityError;
        manager->identity_ = Identity::fromSeed(*seed, &identityError);
        seed->fill('\0');
        if (!manager->identity_.has_value() && !identityError.isEmpty() && error != nullptr) {
            *error = identityError;
        }
        return manager;
    }
    if (!loadError.isEmpty() && error != nullptr) {
        *error = loadError;
    }
    return manager;
}

bool IdentityManager::hasIdentity() const {
    return identity_.has_value();
}

QString IdentityManager::publicKeyBase64Url() const {
    return identity_.has_value() ? identity_->publicKeyBase64Url() : QString();
}

QString IdentityManager::backendName() const {
    return store_ != nullptr ? store_->backendName() : QStringLiteral("none");
}

bool IdentityManager::create(QString* recoveryPhrase, QString* error) {
    auto identity = Identity::generate(error);
    if (!identity.has_value()) {
        return false;
    }
    const QString phrase = identity->mnemonic();
    identity_ = std::move(identity);
    if (recoveryPhrase != nullptr) {
        *recoveryPhrase = phrase;
    }
    return true;
}

bool IdentityManager::restore(const QString& recoveryPhrase, QString* error) {
    auto identity = Identity::fromMnemonic(recoveryPhrase, error);
    if (!identity.has_value()) {
        return false;
    }
    identity_ = std::move(identity);
    return true;
}

const Identity* IdentityManager::identity() const {
    return identity_.has_value() ? &*identity_ : nullptr;
}

SecureStore& IdentityManager::secureStore() {
    return *store_;
}

bool IdentityManager::persist(QString* error) {
    if (!identity_.has_value()) {
        if (error != nullptr) {
            *error = QStringLiteral("there is no identity to save");
        }
        return false;
    }
    if (store_ == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("no secure store is available");
        }
        return false;
    }
    QByteArray seed = identity_->seed();
    const bool saved = store_->save(QString::fromLatin1(kIdentitySecret), seed, error);
    seed.fill('\0');
    return saved;
}

} // namespace huginn::identity
