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

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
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

void setError(QString* error, const QString& message) {
    if (error != nullptr) {
        *error = message;
    }
}

bool validName(const QString& name) {
    static const QRegularExpression pattern(QStringLiteral("^[a-z0-9][a-z0-9._-]*[a-z0-9]$"));
    return name.size() >= 2 && pattern.match(name).hasMatch();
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

    [[nodiscard]] bool save(const QString& name, const QByteArray& secret,
                            QString* error) override {
        if (!validName(name)) {
            setError(error, QStringLiteral("the secret name is invalid"));
            return false;
        }
        QKeychain::WritePasswordJob job(options_.service);
        job.setAutoDelete(false);
        job.setKey(options_.keyPrefix + QLatin1Char('.') + name);
        job.setTextData(QString::fromLatin1(
            secret.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)));
        if (!runKeychainJob(job, error)) {
            return false;
        }
        if (job.error() != QKeychain::NoError) {
            setError(error, keychainError(job));
            return false;
        }
        return true;
    }

    [[nodiscard]] std::optional<QByteArray> load(const QString& name, QString* error) override {
        if (!validName(name)) {
            setError(error, QStringLiteral("the secret name is invalid"));
            return std::nullopt;
        }
        QKeychain::ReadPasswordJob job(options_.service);
        job.setAutoDelete(false);
        job.setKey(options_.keyPrefix + QLatin1Char('.') + name);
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
        return QByteArray::fromBase64(job.textData().toLatin1(), QByteArray::Base64UrlEncoding);
    }

    [[nodiscard]] bool remove(const QString& name, QString* error) override {
        if (!validName(name)) {
            setError(error, QStringLiteral("the secret name is invalid"));
            return false;
        }
        QKeychain::DeletePasswordJob job(options_.service);
        job.setAutoDelete(false);
        job.setKey(options_.keyPrefix + QLatin1Char('.') + name);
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
    if (!ensureCrypto()) {
        setError(error, QStringLiteral("libsodium initialization failed"));
        return false;
    }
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
    VaultStore(QString directory, PassphraseProvider provider)
        : directory_(std::move(directory)), provider_(std::move(provider)) {}

    ~VaultStore() override {
        if (passphrase_.has_value()) {
            passphrase_->fill(QChar::Null);
        }
    }

    [[nodiscard]] bool save(const QString& name, const QByteArray& secret,
                            QString* error) override {
        if (!validName(name)) {
            setError(error, QStringLiteral("the secret name is invalid"));
            return false;
        }
        if (!ensureCrypto()) {
            setError(error, QStringLiteral("libsodium initialization failed"));
            return false;
        }
        const auto unlocked = unlock(true);
        if (!unlocked.has_value() || unlocked->isEmpty()) {
            setError(error, QStringLiteral("the vault passphrase was not provided"));
            return false;
        }
        if (!QDir().mkpath(directory_)) {
            setError(error, QStringLiteral("the vault directory could not be created"));
            return false;
        }
#if !defined(Q_OS_WIN)
        QFile::setPermissions(directory_, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                              QFileDevice::ExeOwner);
#endif

        QByteArray data(kMagicSize + kSaltSize + kNonceSize + secret.size() + kMacSize, '\0');
        std::memcpy(data.data(), kVaultMagic, static_cast<std::size_t>(kMagicSize));
        auto* salt = reinterpret_cast<unsigned char*>(data.data() + kMagicSize);
        auto* nonce = salt + kSaltSize;
        auto* cipher = nonce + kNonceSize;
        randombytes_buf(salt, static_cast<std::size_t>(kSaltSize));
        randombytes_buf(nonce, static_cast<std::size_t>(kNonceSize));

        std::array<unsigned char, 32> key{};
        if (!deriveKey(
                *unlocked,
                QByteArray(reinterpret_cast<const char*>(salt), static_cast<qsizetype>(kSaltSize)),
                key, error)) {
            return false;
        }

        unsigned long long cipherLength = 0;
        const int result = crypto_aead_xchacha20poly1305_ietf_encrypt(
            cipher, &cipherLength, reinterpret_cast<const unsigned char*>(secret.constData()),
            static_cast<unsigned long long>(secret.size()),
            reinterpret_cast<const unsigned char*>(data.constData()),
            static_cast<unsigned long long>(kMagicSize + kSaltSize), nullptr, nonce, key.data());
        sodium_memzero(key.data(), key.size());
        if (result != 0 ||
            cipherLength != static_cast<unsigned long long>(secret.size() + kMacSize)) {
            setError(error, QStringLiteral("the secret could not be encrypted"));
            return false;
        }

        QSaveFile file(filePath(name));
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

    [[nodiscard]] std::optional<QByteArray> load(const QString& name, QString* error) override {
        if (!validName(name)) {
            setError(error, QStringLiteral("the secret name is invalid"));
            return std::nullopt;
        }
        const QString path = filePath(name);
        if (!QFileInfo::exists(path)) {
            return std::nullopt;
        }
        if (!ensureCrypto()) {
            setError(error, QStringLiteral("libsodium initialization failed"));
            return std::nullopt;
        }

        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            setError(error, QStringLiteral("the vault file cannot be read: ") + file.errorString());
            return std::nullopt;
        }
        const QByteArray data = file.readAll();
        if (data.size() < kMagicSize + kSaltSize + kNonceSize + kMacSize ||
            std::memcmp(data.constData(), kVaultMagic, static_cast<std::size_t>(kMagicSize)) != 0) {
            setError(error, QStringLiteral("the vault file is not a Huginn vault"));
            return std::nullopt;
        }

        const auto* salt = reinterpret_cast<const unsigned char*>(data.constData() + kMagicSize);
        const auto* nonce = salt + kSaltSize;
        const auto* cipher = nonce + kNonceSize;
        const qsizetype cipherLength = data.size() - kMagicSize - kSaltSize - kNonceSize;

        const auto unlocked = unlock(false);
        if (!unlocked.has_value() || unlocked->isEmpty()) {
            setError(error, QStringLiteral("the vault passphrase was not provided"));
            return std::nullopt;
        }

        std::array<unsigned char, 32> key{};
        if (!deriveKey(
                *unlocked,
                QByteArray(reinterpret_cast<const char*>(salt), static_cast<qsizetype>(kSaltSize)),
                key, error)) {
            return std::nullopt;
        }

        QByteArray plain(cipherLength - kMacSize, '\0');
        unsigned long long plainLength = 0;
        const int result = crypto_aead_xchacha20poly1305_ietf_decrypt(
            reinterpret_cast<unsigned char*>(plain.data()), &plainLength, nullptr, cipher,
            static_cast<unsigned long long>(cipherLength),
            reinterpret_cast<const unsigned char*>(data.constData()),
            static_cast<unsigned long long>(kMagicSize + kSaltSize), nonce, key.data());
        sodium_memzero(key.data(), key.size());
        if (result != 0 || plainLength != static_cast<unsigned long long>(plain.size())) {
            plain.fill('\0');
            setError(error,
                     QStringLiteral("the vault passphrase is wrong or the file was modified"));
            return std::nullopt;
        }
        return plain;
    }

    [[nodiscard]] bool remove(const QString& name, QString* error) override {
        if (!validName(name)) {
            setError(error, QStringLiteral("the secret name is invalid"));
            return false;
        }
        const QString path = filePath(name);
        if (!QFileInfo::exists(path)) {
            return true;
        }
        if (!QFile::remove(path)) {
            setError(error, QStringLiteral("the vault file could not be removed"));
            return false;
        }
        return true;
    }

    [[nodiscard]] QString backendName() const override { return QStringLiteral("vault"); }

private:
    std::optional<QString> unlock(bool creating) {
        if (passphrase_.has_value()) {
            return passphrase_;
        }
        if (!provider_) {
            return std::nullopt;
        }
        auto value = provider_(creating);
        if (value.has_value() && !value->isEmpty()) {
            passphrase_ = value;
        }
        return value;
    }

    [[nodiscard]] QString filePath(const QString& name) const {
        return directory_ + QLatin1Char('/') + name + QStringLiteral(".vault");
    }

    QString directory_;
    PassphraseProvider provider_;
    std::optional<QString> passphrase_;
};

} // namespace

std::unique_ptr<SecureStore> createKeychainStore(QString* error, const KeychainOptions& options) {
    if (!ensureCrypto()) {
        setError(error, QStringLiteral("libsodium initialization failed"));
        return nullptr;
    }
    return std::make_unique<KeychainStore>(options);
}

std::unique_ptr<SecureStore> createVaultStore(QString directory, PassphraseProvider provider,
                                              QString* error) {
    if (!ensureCrypto()) {
        setError(error, QStringLiteral("libsodium initialization failed"));
        return nullptr;
    }
    return std::make_unique<VaultStore>(std::move(directory), std::move(provider));
}

} // namespace huginn::identity
