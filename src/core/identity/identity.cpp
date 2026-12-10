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

#include "core/identity/mnemonic.h"

#include <sodium.h>

#include <cstring>

namespace huginn::identity {
namespace {

void setError(QString* error, const QString& message) {
    if (error != nullptr) {
        *error = message;
    }
}

bool seedIsValid(const QByteArray& seed, QString* error) {
    if (seed.size() != kSeedSize) {
        setError(error, QStringLiteral("the identity seed must be 32 bytes"));
        return false;
    }
    if (!ensureCrypto()) {
        setError(error, QStringLiteral("libsodium initialization failed"));
        return false;
    }
    return true;
}

std::array<unsigned char, kSeedSize> seedBytes(const QByteArray& seed) {
    std::array<unsigned char, kSeedSize> bytes{};
    std::memcpy(bytes.data(), seed.constData(), static_cast<std::size_t>(seed.size()));
    return bytes;
}

} // namespace

Identity::Identity(std::array<unsigned char, kSeedSize> seed) : seed_(seed) {
    std::array<unsigned char, crypto_sign_SECRETKEYBYTES> secret{};
    crypto_sign_seed_keypair(publicKey_.data(), secret.data(), seed_.data());
    sodium_memzero(secret.data(), secret.size());
}

Identity::Identity(Identity&& other) noexcept : seed_(other.seed_), publicKey_(other.publicKey_) {
    other.zeroize();
}

Identity& Identity::operator=(Identity&& other) noexcept {
    if (this != &other) {
        zeroize();
        seed_ = other.seed_;
        publicKey_ = other.publicKey_;
        other.zeroize();
    }
    return *this;
}

Identity::~Identity() {
    zeroize();
}

void Identity::zeroize() {
    sodium_memzero(seed_.data(), seed_.size());
    sodium_memzero(publicKey_.data(), publicKey_.size());
}

std::optional<Identity> Identity::generate(QString* error) {
    if (!ensureCrypto()) {
        setError(error, QStringLiteral("libsodium initialization failed"));
        return std::nullopt;
    }
    std::array<unsigned char, kSeedSize> seed{};
    randombytes_buf(seed.data(), seed.size());
    Identity identity(seed);
    sodium_memzero(seed.data(), seed.size());
    return identity;
}

std::optional<Identity> Identity::fromMnemonic(const QString& mnemonic, QString* error) {
    QByteArray seed = decodeMnemonic(mnemonic, error);
    if (seed.isEmpty()) {
        return std::nullopt;
    }
    Identity identity(seedBytes(seed));
    sodium_memzero(seed.data(), static_cast<std::size_t>(seed.size()));
    return identity;
}

std::optional<Identity> Identity::fromSeed(const QByteArray& seed, QString* error) {
    if (!seedIsValid(seed, error)) {
        return std::nullopt;
    }
    return Identity(seedBytes(seed));
}

QByteArray Identity::seed() const {
    return QByteArray(reinterpret_cast<const char*>(seed_.data()),
                      static_cast<qsizetype>(seed_.size()));
}

QByteArray Identity::publicKey() const {
    return QByteArray(reinterpret_cast<const char*>(publicKey_.data()),
                      static_cast<qsizetype>(publicKey_.size()));
}

QString Identity::publicKeyBase64Url() const {
    return QString::fromLatin1(
        publicKey().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QString Identity::mnemonic() const {
    return encodeMnemonic(seed());
}

QByteArray Identity::sign(const QByteArray& message) const {
    if (!ensureCrypto()) {
        return {};
    }

    std::array<unsigned char, crypto_sign_SECRETKEYBYTES> secret{};
    std::array<unsigned char, 32> publicKey{};
    crypto_sign_seed_keypair(publicKey.data(), secret.data(), seed_.data());

    QByteArray signature(crypto_sign_BYTES, '\0');
    unsigned long long signatureLength = 0;
    const int result =
        crypto_sign_detached(reinterpret_cast<unsigned char*>(signature.data()), &signatureLength,
                             reinterpret_cast<const unsigned char*>(message.constData()),
                             static_cast<unsigned long long>(message.size()), secret.data());
    sodium_memzero(secret.data(), secret.size());
    sodium_memzero(publicKey.data(), publicKey.size());
    if (result != 0 || signatureLength != crypto_sign_BYTES) {
        return {};
    }
    return signature;
}

} // namespace huginn::identity
