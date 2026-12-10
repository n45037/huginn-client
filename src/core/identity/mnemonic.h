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

#include <QByteArray>
#include <QString>

namespace huginn::identity {

/// The seed is 32 bytes; the recovery phrase is 24 BIP39 words.
inline constexpr int kSeedSize = 32;

/// Initializes libsodium once. All identity functions call it; it is
/// idempotent and thread-safe after the first successful call.
[[nodiscard]] bool ensureCrypto();

/// Returns 32 random bytes from the OS CSPRNG, or an empty array on failure.
[[nodiscard]] QByteArray randomSeed(QString* error = nullptr);

/// Encodes a 32-byte seed as 24 BIP39 words separated by single spaces.
[[nodiscard]] QString encodeMnemonic(const QByteArray& seed, QString* error = nullptr);

/// Validates 24 BIP39 English words and returns the 32-byte seed.
/// The input is trimmed, lowercased, and collapsed whitespace. Returns an empty
/// array and sets `error` for an unknown word, wrong length, or bad checksum.
[[nodiscard]] QByteArray decodeMnemonic(const QString& mnemonic, QString* error = nullptr);

} // namespace huginn::identity
