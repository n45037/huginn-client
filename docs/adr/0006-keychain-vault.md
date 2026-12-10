# ADR 0006 — Keychain with an encrypted-file fallback

- Status: Accepted
- Date: 2026-12-10
- Decision owners: Huginn client maintainers

## Context

The identity is a 32-byte Ed25519 seed. It is portable across nests and is the
only credential the user cannot ask a server to reset; losing it means losing
the account, and leaking it means someone else can sign as the user. It must
never appear in configuration, logs, the SQLite cache, or a release artifact.

The three desktop platforms expose different secure stores:

- macOS Keychain
- Windows Credential Manager
- Linux Secret Service (GNOME Keyring, KWallet, or another provider)

The Linux store is not always present, especially on minimal desktops and CI
runners. The client must still work there without silently storing a private
key in plaintext, and C05 will also store rotating tokens in the same place.

Qt has no keychain module. The vcpkg `qtkeychain` port targets Qt 5, so it
cannot be used as-is. Options were to call the platform APIs directly, add a
small cross-platform library, or use an encrypted file only.

## Decision

1. Use **qtkeychain 0.18.0**, built from source against Qt 6 with
   `FetchContent` and statically linked. It wraps Keychain, Credential Manager,
   and Secret Service behind one API. The version is pinned; upgrading is a
   reviewed change with a three-platform smoke test.
2. The keychain is the default store. The service is `dev.huginn.client` and
   each key is `huginn.<name>` (`huginn.identity.seed`,
   `huginn.session.<hash>`).
3. The deliberate fallback is an **encrypted vault directory** at
   `<data dir>/secure`, selected by `HUGINN_KEY_STORE=file` or when no keychain
   backend is available. Each named secret gets `<name>.vault`; the identity is
   `identity.seed.vault` and a nest session is `session.<hash>.vault`.
4. The vault uses Argon2id (`crypto_pwhash_OPSLIMIT_INTERACTIVE`,
   `MEMLIMIT_INTERACTIVE`, `ALG_ARGON2ID13`) with a fresh 16-byte salt, then
   XChaCha20-Poly1305 with a fresh 24-byte nonce for every write. The magic
   header and salt are authenticated as associated data.
5. The vault file is replaced atomically through `QSaveFile` and is owner
   readable and writable only. A wrong passphrase or a tampered file returns an
   error and never plaintext.
6. The onboarding dialog asks for the passphrase through the app, not core
   code: the secure-store factory takes a passphrase provider callback. The UI
   only sees the public key and the one-time recovery phrase. The vault caches
   the passphrase for the rest of the session so token writes do not re-prompt,
   and clears it on destruction.
7. Seeds, passphrase byte buffers, derived keys, and Ed25519 secret keys are
   zeroized with libsodium after use. The vault never stores the phrase.
8. C05 stores access and refresh tokens through the same store, bound to the
   owning public key and nest origin; this ADR records the storage boundary.

## Consequences

- macOS and Windows users get a native keychain with no extra password. Linux
  users get Secret Service when it exists; otherwise the app asks for a vault
  passphrase.
- The first configure downloads qtkeychain from GitHub. CI needs
  `libsecret-1-dev` on Linux; macOS uses Security.framework and Windows uses
  Credential Manager with no extra packages.
- Unlocking the vault costs an Argon2id derivation (about 0.5–1.5 s on the
  development machine). That is intentional and happens at startup, not per
  message.
- qtkeychain calls are local but synchronous. The identity is loaded before the
  main window is shown; a keychain that never answers blocks startup. C06 may
  move this behind a splash screen if a real hang is observed.
- The keychain entry and vault contain different representations of the same
  seed. Resetting an identity must remove both.
- Tests use the vault with a fixed passphrase and never touch a real keychain
  unless `HUGINN_KEYCHAIN_TESTS=1`.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Platform APIs directly | Three separate implementations, three sets of error paths, and a larger security-sensitive surface for C04 |
| libsecret + Security + wincred wrappers | Same as above with extra dependencies |
| Vault only | No OS-managed protection and an extra passphrase on every platform |
| Plaintext key file | Violates the security rules |
| SQLite encryption | A second key still has to live somewhere; the identity would be tied to the cache |
| Burn the seed after login | Tokens expire and rotate; the client must be able to sign again |

## References

- `docs/security.md` — Identity and keys
- `docs/PLAN.md` section 6
- `spec/docs/conventions.md` section 7
- qtkeychain: <https://github.com/frankosterfeld/qtkeychain>
- libsodium password hashing: <https://doc.libsodium.org/password_hashing>
- XChaCha20-Poly1305: <https://doc.libsodium.org/secret-key_cryptography/aead>
