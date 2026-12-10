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

#include "core/identity/mnemonic.h"

#include "core/identity/bip39_english.inc"

#include <sodium.h>

#include <QHash>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cstdint>

namespace huginn::identity {
namespace {

constexpr int kMnemonicWords = 24;
constexpr int kBitsPerWord = 11;

const QHash<QString, int>& wordIndex() {
    static const QHash<QString, int> index = [] {
        QHash<QString, int> map;
        map.reserve(static_cast<qsizetype>(kBip39English.size()));
        for (std::size_t word = 0; word < kBip39English.size(); ++word) {
            map.insert(QString::fromLatin1(kBip39English[word]), static_cast<int>(word));
        }
        return map;
    }();
    return index;
}

void setError(QString* error, const QString& message) {
    if (error != nullptr) {
        *error = message;
    }
}

bool bitAt(const std::array<unsigned char, 33>& bytes, int bit) {
    const int index = bit / 8;
    const int offset = 7 - (bit % 8);
    return ((bytes[static_cast<std::size_t>(index)] >> offset) & 1U) != 0U;
}

} // namespace

bool ensureCrypto() {
    return sodium_init() >= 0;
}

QByteArray randomSeed(QString* error) {
    if (!ensureCrypto()) {
        setError(error, QStringLiteral("libsodium initialization failed"));
        return {};
    }
    QByteArray seed(kSeedSize, '\0');
    randombytes_buf(seed.data(), static_cast<std::size_t>(seed.size()));
    return seed;
}

QString encodeMnemonic(const QByteArray& seed, QString* error) {
    if (seed.size() != kSeedSize) {
        setError(error, QStringLiteral("the identity seed must be 32 bytes"));
        return {};
    }
    if (!ensureCrypto()) {
        setError(error, QStringLiteral("libsodium initialization failed"));
        return {};
    }

    std::array<unsigned char, 33> bits{};
    std::copy(seed.cbegin(), seed.cend(), bits.begin());
    std::array<unsigned char, 32> checksum{};
    crypto_hash_sha256(checksum.data(), reinterpret_cast<const unsigned char*>(seed.constData()),
                       static_cast<unsigned long long>(seed.size()));
    bits[kSeedSize] = checksum[0];
    sodium_memzero(checksum.data(), checksum.size());

    QStringList words;
    words.reserve(kMnemonicWords);
    for (int word = 0; word < kMnemonicWords; ++word) {
        std::uint32_t index = 0;
        for (int bit = 0; bit < kBitsPerWord; ++bit) {
            index = (index << 1U) | (bitAt(bits, word * kBitsPerWord + bit) ? 1U : 0U);
        }
        words.append(QString::fromLatin1(kBip39English[index]));
    }
    sodium_memzero(bits.data(), bits.size());
    return words.join(QLatin1Char(' '));
}

QByteArray decodeMnemonic(const QString& mnemonic, QString* error) {
    if (!ensureCrypto()) {
        setError(error, QStringLiteral("libsodium initialization failed"));
        return {};
    }
    const QString normalized = mnemonic.simplified().toLower();
    const QStringList words = normalized.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.size() != kMnemonicWords) {
        setError(error, QStringLiteral("the recovery phrase must have 24 words"));
        return {};
    }

    const auto& index = wordIndex();
    std::array<unsigned char, 33> bits{};
    for (int word = 0; word < kMnemonicWords; ++word) {
        const auto found = index.constFind(words.at(word));
        if (found == index.cend()) {
            setError(error, QStringLiteral("the recovery phrase contains an unknown word"));
            return {};
        }
        const auto value = static_cast<std::uint32_t>(found.value());
        for (int bit = 0; bit < kBitsPerWord; ++bit) {
            const bool set = ((value >> (kBitsPerWord - 1 - bit)) & 1U) != 0U;
            if (!set) {
                continue;
            }
            const int position = word * kBitsPerWord + bit;
            bits[static_cast<std::size_t>(position / 8)] |=
                static_cast<unsigned char>(1U << (7 - (position % 8)));
        }
    }

    std::array<unsigned char, kSeedSize> entropy{};
    std::copy_n(bits.cbegin(), kSeedSize, entropy.begin());
    std::array<unsigned char, 32> checksum{};
    crypto_hash_sha256(checksum.data(), entropy.data(), entropy.size());

    unsigned char actual = bits[kSeedSize];
    if (actual != checksum[0]) {
        sodium_memzero(entropy.data(), entropy.size());
        setError(error, QStringLiteral("the recovery phrase checksum is invalid"));
        return {};
    }

    QByteArray seed(reinterpret_cast<const char*>(entropy.data()), kSeedSize);
    sodium_memzero(bits.data(), bits.size());
    sodium_memzero(entropy.data(), entropy.size());
    return seed;
}

} // namespace huginn::identity
