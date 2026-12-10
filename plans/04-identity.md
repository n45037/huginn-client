# C04 — Identity and onboarding

Status: complete
Goal: create, restore, store, and display a portable Ed25519 identity with a
24-word BIP39 recovery phrase, then add the first-run onboarding flow.
Prerequisites: C03 complete. `make check` is green with 6 tests.
Read first: `AGENTS.md`, `docs/PLAN.md`, `docs/PROGRESS.md`,
`docs/security.md`, `docs/architecture.md`, `spec/docs/conventions.md` section
7, the auth schemas in `spec/schemas/nest/`, this file.

## Normative reminders

- The raw 32-byte Ed25519 public key, base64url without padding, is the portable
  identity. The `usr_` ID is per nest and is not derived from the key.
- The canonical signing bytes are `HUGINN-AUTH-V1\n<nest_id>\n<challenge>` with
  LF separators and no trailing newline. C05 uses them; C04 signs test vectors.
- Never log, print, commit, or transmit a private key, seed, or phrase.
- Private keys live in the OS keychain by default, or in the Argon2id +
  XChaCha20-Poly1305 vault when selected.
- `src/ui` must not include `core/` or `app/`. The UI talks to a model
  interface implemented in core.
- Every source file starts with the AGPL header in `AGENTS.md`; the vendored
  BIP39 wordlist keeps its upstream MIT notice and is recorded in
  `THIRD_PARTY_NOTICES.md` and `docs/PROGRESS.md`.
- No endpoint, opcode, field, or event may be invented.

## Tasks (5 max)

- [x] **Task 1 — Mnemonic and identity core.**
  Add `src/core/identity/mnemonic.*` and `src/core/identity/identity.*`: libsodium
  initialization, 32-byte seed generation, Ed25519 keypair derivation, raw
  public key encoding, signing, BIP39 24-word encoding and validation with the
  vendored English wordlist, and zeroization on destruction. Add unit tests
  with the official 256-bit BIP39 vectors, checksum failures, and Ed25519
  sign/verify round trips.

- [x] **Task 2 — Secure store.**
  Add `src/core/identity/secure_store.*` with the qt6keychain backend (pinned
  qtkeychain 0.18.0 through `FetchContent`) and the encrypted vault fallback:
  Argon2id (interactive parameters), XChaCha20-Poly1305, a magic header in the
  associated data, a fresh nonce per write, atomic replacement, and owner-only
  permissions. Tests cover save/load/remove, wrong passphrase, tampered
  ciphertext, permissions, and the keychain backend when available. Write ADR
  0006.

- [x] **Task 3 — Identity service and onboarding.**
  Add `src/model/identity_service.h` and the core `IdentityManager` that owns
  the store and exposes has/create/restore/persist/public-key to the UI. Add
  `src/ui/dialogs/onboarding_dialog.*` with welcome, create, phrase display,
  word confirmation, restore, and done pages. Wire it into startup: load the
  identity, show onboarding only when missing, and let the Tools/Identity menu
  show the public key. The UI never includes core identity code.

- [x] **Task 4 — Tests and CI.**
  Add unit tests for the vault and identity manager, and a widget test for the
  onboarding pages. Add `libsecret-1-dev` to the Linux CI images for
  qtkeychain. Keep the keychain tests opt-in so CI never touches a real user
  keychain.

- [x] **Task 5 — Verification and hand-off.**
  Run `make check`, `make ui-test`, `make perf`, and `make docs-check`. Update
  PLAN, architecture, security, notices, CHANGELOG, PROGRESS, and this file.

## Acceptance criteria

- A new identity generates a 32-byte seed and a 24-word BIP39 phrase that
  decodes back to the same Ed25519 public key.
- The BIP39 decoder rejects unknown words, wrong lengths, and bad checksums.
- Signing uses Ed25519 over the supplied bytes and verifies with the public key.
- The keychain is the default store; the vault works when selected and rejects
  a wrong passphrase or tampered file without leaking plaintext.
- The vault file is owner-only, replaced atomically, and never contains the
  plaintext seed.
- First run shows onboarding; creating requires confirming words from the
  phrase; restoring accepts a valid phrase; cancel leaves no identity behind.
- Tools/Identity shows the public key, never the phrase or private key.
- `make check` is green; no protocol-visible behavior changed.

## Stop rule

Do not start C05. Update `docs/PROGRESS.md` with a complete hand-off and stop.

## Verification

- `make check` — green locally on macOS arm64 with 11 tests, headers, layers,
  and clang-format.
- `test_identity` — official 256-bit BIP39 vectors, checksum and word errors,
  Ed25519 sign/verify, base64url public keys, and phrase round trips.
- `test_secure_store` — vault save/load/remove, wrong passphrase, tampered
  ciphertext, owner-only permissions, and no plaintext seed in the file. The
  keychain case is opt-in with `HUGINN_KEYCHAIN_TESTS=1`.
- `test_identity_manager` — create, persist, reload, invalid restore, and
  persist-without-identity.
- `test_onboarding` — create/confirm flow, wrong-word error, restore flow, and
  the identity dialog showing only the public key.
- A two-second offscreen start of `huginn-client` with a fresh data directory
  shows onboarding without a crash.

## Notes

- The BIP39 English wordlist is vendored as `src/core/identity/bip39_english.inc`
  under its upstream MIT notice. It is data, not a source file, so it does not
  carry the AGPL header; the exception is recorded in `docs/PROGRESS.md` and
  `THIRD_PARTY_NOTICES.md`.
- The Argon2id vault uses interactive parameters; the test suite spends about
  13 s on repeated derivations.
- qtkeychain is fetched at configure time with `FetchContent`; the first
  configure needs network access and `libsecret-1-dev` on Linux.
