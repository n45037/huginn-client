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
    manager->identity_ = manager->store_->load(&loadError);
    if (!manager->identity_.has_value() && !loadError.isEmpty() && error != nullptr) {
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
    return store_->save(*identity_, error);
}

} // namespace huginn::identity
