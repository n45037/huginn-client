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

#include "core/identity/mnemonic.h"

#include <QByteArray>
#include <QString>

#include <array>
#include <optional>

namespace huginn::identity {

/// A portable Ed25519 identity. The seed is the only secret; the public key is
/// derived from it. The class is move-only and zeroizes the seed on move-out
/// and destruction. Never log or print an Identity.
class Identity final {
public:
    [[nodiscard]] static std::optional<Identity> generate(QString* error = nullptr);
    [[nodiscard]] static std::optional<Identity> fromMnemonic(const QString& mnemonic,
                                                              QString* error = nullptr);
    [[nodiscard]] static std::optional<Identity> fromSeed(const QByteArray& seed,
                                                          QString* error = nullptr);

    Identity(const Identity&) = delete;
    Identity& operator=(const Identity&) = delete;
    Identity(Identity&& other) noexcept;
    Identity& operator=(Identity&& other) noexcept;
    ~Identity();

    /// Secret. Used only by the secure store; callers must zero their copy.
    [[nodiscard]] QByteArray seed() const;

    [[nodiscard]] QByteArray publicKey() const;
    [[nodiscard]] QString publicKeyBase64Url() const;

    /// Secret. Shown once during onboarding and never persisted in plain text.
    [[nodiscard]] QString mnemonic() const;

    /// Signs arbitrary bytes with Ed25519. Returns an empty array on failure.
    [[nodiscard]] QByteArray sign(const QByteArray& message) const;

private:
    explicit Identity(std::array<unsigned char, kSeedSize> seed);

    void zeroize();

    std::array<unsigned char, kSeedSize> seed_{};
    std::array<unsigned char, 32> publicKey_{};
};

} // namespace huginn::identity
