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

#include "core/identity/secure_store.h"

#include "core/identity/mnemonic.h"

#include <qtkeychain/keychain.h>
#include <sodium.h>

#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <array>
#include <cstring>
#include <utility>

namespace huginn::identity {
namespace {

constexpr auto kVaultMagic = "HUGV1";
constexpr qsizetype kMagicSize = 5;
constexpr qsizetype kSaltSize = crypto_pwhash_SALTBYTES;
constexpr qsizetype kNonceSize = crypto_aead_xchacha20poly1305_ietf_NPUBBYTES;
constexpr qsizetype kMacSize = crypto_aead_xchacha20poly1305_ietf_ABYTES;
constexpr qsizetype kCipherSize = kSeedSize + kMacSize;

void setError(QString* error, const QString& message) {
    if (error != nullptr) {
        *error = message;
    }
}

QString keychainError(QKeychain::Job& job) {
    return QStringLiteral("keychain error %1: %2")
        .arg(static_cast<int>(job.error()))
        .arg(job.errorString());
}

bool runKeychainJob(QKeychain::Job& job, QString* error) {
    QEventLoop loop;
    bool finished = false;
    QObject::connect(&job, &QKeychain::Job::finished, &loop, [&finished, &loop] {
        finished = true;
        loop.quit();
    });
    job.start();
    if (!finished) {
        loop.exec();
    }
    if (!finished) {
        setError(error, QStringLiteral("the keychain did not respond"));
        return false;
    }
    return true;
}

class KeychainStore final : public SecureStore {
public:
    explicit KeychainStore(KeychainOptions options) : options_(std::move(options)) {}

    [[nodiscard]] bool save(const Identity& identity, QString* error) override {
        QKeychain::WritePasswordJob job(options_.service);
        job.setAutoDelete(false);
        job.setKey(options_.key);
        QByteArray seed = identity.seed();
        job.setTextData(QString::fromLatin1(
            seed.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)));
        sodium_memzero(seed.data(), static_cast<std::size_t>(seed.size()));
        if (!runKeychainJob(job, error)) {
            return false;
        }
        if (job.error() != QKeychain::NoError) {
            setError(error, keychainError(job));
            return false;
        }
        return true;
    }

    [[nodiscard]] std::optional<Identity> load(QString* error) override {
        QKeychain::ReadPasswordJob job(options_.service);
        job.setAutoDelete(false);
        job.setKey(options_.key);
        if (!runKeychainJob(job, error)) {
            return std::nullopt;
        }
        if (job.error() == QKeychain::EntryNotFound) {
            return std::nullopt;
        }
        if (job.error() != QKeychain::NoError) {
            setError(error, keychainError(job));
            return std::nullopt;
        }
        QByteArray seed =
            QByteArray::fromBase64(job.textData().toLatin1(), QByteArray::Base64UrlEncoding);
        auto identity = Identity::fromSeed(seed, error);
        // fromSeed copies the seed into the identity; clear the temporary.
        seed.fill('\0');
        return identity;
    }

    [[nodiscard]] bool remove(QString* error) override {
        QKeychain::DeletePasswordJob job(options_.service);
        job.setAutoDelete(false);
        job.setKey(options_.key);
        if (!runKeychainJob(job, error)) {
            return false;
        }
        if (job.error() != QKeychain::NoError && job.error() != QKeychain::EntryNotFound) {
            setError(error, keychainError(job));
            return false;
        }
        return true;
    }

    [[nodiscard]] QString backendName() const override { return QStringLiteral("keychain"); }

private:
    KeychainOptions options_;
};

bool deriveKey(const QString& passphrase, const QByteArray& salt,
               std::array<unsigned char, 32>& key, QString* error) {
    QByteArray bytes = passphrase.toUtf8();
    const int result = crypto_pwhash(
        key.data(), key.size(), bytes.constData(), static_cast<unsigned long long>(bytes.size()),
        reinterpret_cast<const unsigned char*>(salt.constData()),
        crypto_pwhash_OPSLIMIT_INTERACTIVE, crypto_pwhash_MEMLIMIT_INTERACTIVE,
        crypto_pwhash_ALG_ARGON2ID13);
    sodium_memzero(bytes.data(), static_cast<std::size_t>(bytes.size()));
    if (result != 0) {
        setError(error, QStringLiteral("the passphrase could not be processed"));
        return false;
    }
    return true;
}

class VaultStore final : public SecureStore {
public:
    VaultStore(QString path, PassphraseProvider provider)
        : path_(std::move(path)), provider_(std::move(provider)) {}

    [[nodiscard]] bool save(const Identity& identity, QString* error) override {
        if (!ensureCrypto()) {
            setError(error, QStringLiteral("libsodium initialization failed"));
            return false;
        }
        const auto passphrase = provider_ ? provider_(true) : std::nullopt;
        if (!passphrase.has_value() || passphrase->isEmpty()) {
            setError(error, QStringLiteral("the vault passphrase was not provided"));
            return false;
        }

        QByteArray data(kMagicSize + kSaltSize + kNonceSize + kCipherSize, '\0');
        std::memcpy(data.data(), kVaultMagic, static_cast<std::size_t>(kMagicSize));
        auto* salt = reinterpret_cast<unsigned char*>(data.data() + kMagicSize);
        auto* nonce = salt + kSaltSize;
        auto* cipher = nonce + kNonceSize;
        randombytes_buf(salt, static_cast<std::size_t>(kSaltSize));
        randombytes_buf(nonce, static_cast<std::size_t>(kNonceSize));

        std::array<unsigned char, 32> key{};
        if (!deriveKey(
                *passphrase,
                QByteArray(reinterpret_cast<const char*>(salt), static_cast<qsizetype>(kSaltSize)),
                key, error)) {
            return false;
        }

        // Authenticate the header (magic + salt) as associated data.
        QByteArray seed = identity.seed();
        unsigned long long cipherLength = 0;
        const int result = crypto_aead_xchacha20poly1305_ietf_encrypt(
            cipher, &cipherLength, reinterpret_cast<const unsigned char*>(seed.constData()),
            static_cast<unsigned long long>(seed.size()),
            reinterpret_cast<const unsigned char*>(data.constData()),
            static_cast<unsigned long long>(kMagicSize + kSaltSize), nullptr, nonce, key.data());
        sodium_memzero(key.data(), key.size());
        sodium_memzero(seed.data(), static_cast<std::size_t>(seed.size()));
        if (result != 0 || cipherLength != static_cast<unsigned long long>(kCipherSize)) {
            setError(error, QStringLiteral("the identity could not be encrypted"));
            return false;
        }

        QSaveFile file(path_);
        if (!file.open(QIODevice::WriteOnly)) {
            setError(error,
                     QStringLiteral("the vault file cannot be written: ") + file.errorString());
            return false;
        }
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        if (file.write(data) != data.size() || !file.commit()) {
            setError(error, QStringLiteral("the vault file could not be replaced"));
            return false;
        }
        return true;
    }

    [[nodiscard]] std::optional<Identity> load(QString* error) override {
        if (!QFileInfo::exists(path_)) {
            return std::nullopt;
        }
        if (!ensureCrypto()) {
            setError(error, QStringLiteral("libsodium initialization failed"));
            return std::nullopt;
        }

        QFile file(path_);
        if (!file.open(QIODevice::ReadOnly)) {
            setError(error, QStringLiteral("the vault file cannot be read: ") + file.errorString());
            return std::nullopt;
        }
        const QByteArray data = file.readAll();
        if (data.size() != kMagicSize + kSaltSize + kNonceSize + kCipherSize ||
            std::memcmp(data.constData(), kVaultMagic, static_cast<std::size_t>(kMagicSize)) != 0) {
            setError(error, QStringLiteral("the vault file is not a Huginn vault"));
            return std::nullopt;
        }

        const auto* salt = reinterpret_cast<const unsigned char*>(data.constData() + kMagicSize);
        const auto* nonce = salt + kSaltSize;
        const auto* cipher = nonce + kNonceSize;

        const auto passphrase = provider_ ? provider_(false) : std::nullopt;
        if (!passphrase.has_value() || passphrase->isEmpty()) {
            setError(error, QStringLiteral("the vault passphrase was not provided"));
            return std::nullopt;
        }

        std::array<unsigned char, 32> key{};
        if (!deriveKey(
                *passphrase,
                QByteArray(reinterpret_cast<const char*>(salt), static_cast<qsizetype>(kSaltSize)),
                key, error)) {
            return std::nullopt;
        }

        std::array<unsigned char, kSeedSize> seed{};
        unsigned long long plainLength = 0;
        const int result = crypto_aead_xchacha20poly1305_ietf_decrypt(
            seed.data(), &plainLength, nullptr, cipher,
            static_cast<unsigned long long>(kCipherSize),
            reinterpret_cast<const unsigned char*>(data.constData()),
            static_cast<unsigned long long>(kMagicSize + kSaltSize), nonce, key.data());
        sodium_memzero(key.data(), key.size());
        if (result != 0 || plainLength != static_cast<unsigned long long>(kSeedSize)) {
            sodium_memzero(seed.data(), seed.size());
            setError(error,
                     QStringLiteral("the vault passphrase is wrong or the file was modified"));
            return std::nullopt;
        }

        QByteArray bytes(reinterpret_cast<const char*>(seed.data()),
                         static_cast<qsizetype>(seed.size()));
        sodium_memzero(seed.data(), seed.size());
        auto identity = Identity::fromSeed(bytes, error);
        sodium_memzero(bytes.data(), static_cast<std::size_t>(bytes.size()));
        return identity;
    }

    [[nodiscard]] bool remove(QString* error) override {
        if (!QFileInfo::exists(path_)) {
            return true;
        }
        if (!QFile::remove(path_)) {
            setError(error, QStringLiteral("the vault file could not be removed"));
            return false;
        }
        return true;
    }

    [[nodiscard]] QString backendName() const override { return QStringLiteral("vault"); }

private:
    QString path_;
    PassphraseProvider provider_;
};

} // namespace

std::unique_ptr<SecureStore> createKeychainStore(QString* error, const KeychainOptions& options) {
    if (!ensureCrypto()) {
        setError(error, QStringLiteral("libsodium initialization failed"));
        return nullptr;
    }
    return std::make_unique<KeychainStore>(options);
}

std::unique_ptr<SecureStore> createVaultStore(QString path, PassphraseProvider provider,
                                              QString* error) {
    if (!ensureCrypto()) {
        setError(error, QStringLiteral("libsodium initialization failed"));
        return nullptr;
    }
    return std::make_unique<VaultStore>(std::move(path), std::move(provider));
}

} // namespace huginn::identity
