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

#include "core/identity/identity.h"
#include "core/identity/secure_store.h"
#include "model/identity_service.h"

#include <memory>
#include <optional>

namespace huginn::identity {

/// Owns the in-memory identity and the secure store. Construct with `load`;
/// errors from a corrupt or locked store are reported but leave an empty
/// manager so onboarding can run.
class IdentityManager final : public model::IdentityService {
public:
    [[nodiscard]] static std::unique_ptr<IdentityManager> load(std::unique_ptr<SecureStore> store,
                                                               QString* error = nullptr);

    [[nodiscard]] bool hasIdentity() const override;
    [[nodiscard]] QString publicKeyBase64Url() const override;
    [[nodiscard]] QString backendName() const override;
    [[nodiscard]] bool create(QString* recoveryPhrase, QString* error) override;
    [[nodiscard]] bool restore(const QString& recoveryPhrase, QString* error) override;
    [[nodiscard]] bool persist(QString* error) override;

    /// Internal wiring for the app: the connect service signs with the identity
    /// and stores tokens through the same secure store.
    [[nodiscard]] const Identity* identity() const;
    [[nodiscard]] SecureStore& secureStore();

private:
    explicit IdentityManager(std::unique_ptr<SecureStore> store);

    std::unique_ptr<SecureStore> store_;
    std::optional<Identity> identity_;
};

} // namespace huginn::identity
