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

#include <functional>
#include <memory>
#include <optional>

namespace huginn::identity {

/// Persists named secrets (the identity seed and nest token pairs). Names are
/// lowercase dotted keys such as `identity.seed`. Implementations never log
/// secret bytes.
class SecureStore {
public:
    virtual ~SecureStore() = default;

    virtual bool save(const QString& name, const QByteArray& secret, QString* error) = 0;
    [[nodiscard]] virtual std::optional<QByteArray> load(const QString& name, QString* error) = 0;
    virtual bool remove(const QString& name, QString* error) = 0;
    [[nodiscard]] virtual QString backendName() const = 0;
};

/// Asks the user for a vault passphrase. `creating` is true when a new vault is
/// written. Returning nullopt cancels the operation. The store caches the
/// passphrase for the rest of the session after the first success.
using PassphraseProvider = std::function<std::optional<QString>(bool creating)>;

struct KeychainOptions {
    QString service = QStringLiteral("dev.huginn.client");
    QString keyPrefix = QStringLiteral("huginn");
};

/// The platform keychain through qtkeychain: macOS Keychain, Windows Credential
/// Manager, and Linux Secret Service. Keys are `<keyPrefix>.<name>`. Tests use
/// a separate service name.
[[nodiscard]] std::unique_ptr<SecureStore> createKeychainStore(QString* error = nullptr,
                                                               const KeychainOptions& options = {});

/// An Argon2id + XChaCha20-Poly1305 file per secret in `directory`.
[[nodiscard]] std::unique_ptr<SecureStore>
createVaultStore(QString directory, PassphraseProvider provider, QString* error = nullptr);

} // namespace huginn::identity
