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

#include <QString>

namespace huginn::model {

/// The identity surface the onboarding and identity dialogs use. The core
/// implementation owns the seed and the secure store; the UI only sees the
/// public key and the one-time phrase.
class IdentityService {
public:
    virtual ~IdentityService() = default;

    [[nodiscard]] virtual bool hasIdentity() const = 0;
    [[nodiscard]] virtual QString publicKeyBase64Url() const = 0;
    [[nodiscard]] virtual QString backendName() const = 0;

    /// Generates a new identity and returns its 24-word phrase. The identity is
    /// not persisted until `persist` succeeds.
    [[nodiscard]] virtual bool create(QString* recoveryPhrase, QString* error) = 0;

    /// Replaces the in-memory identity from a recovery phrase.
    [[nodiscard]] virtual bool restore(const QString& recoveryPhrase, QString* error) = 0;

    /// Writes the in-memory identity through the secure store.
    [[nodiscard]] virtual bool persist(QString* error) = 0;
};

} // namespace huginn::model
