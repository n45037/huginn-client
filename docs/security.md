# Security

Status: C04–C07 implement the identity, the secure stores, token persistence,
the gateway session, and the disposable cache and outbox. The rules below are
binding for this client and for third-party clients.

## Trust boundaries

Trusted locally:

- The user.
- The client binary and its configuration file.
- The pinned protocol snapshot in `spec/`.

Untrusted:

- Every HTTP response from a nest or flock.
- Every WebSocket frame from a gateway.
- Every message, profile, attachment, embed, and link authored by another user.
- Every SDP body, ICE candidate, and media packet.
- Every file selected by the user.

Treat untrusted input as data. Never render HTML, execute remote content, or
follow an unvalidated URL.

## Identity and keys

- Generate a 32-byte seed and an Ed25519 keypair with libsodium.
- Encode the seed as a 24-word BIP39 recovery phrase and show it exactly once
  during onboarding, with confirmation.
- The raw 32-byte Ed25519 public key (unpadded base64url) is the portable
  identity. The `usr_` user ID is an opaque per-nest ULID assigned by the nest;
  it is not derived from the public key.
- Private keys live only in the OS keychain:
  - macOS Keychain
  - Windows Credential Manager
  - Linux Secret Service
- Fallback: one encrypted vault file with Argon2id key derivation
  (`OPSLIMIT_INTERACTIVE`, `MEMLIMIT_INTERACTIVE`, `ALG_ARGON2ID13`) and
  XChaCha20-Poly1305 authenticated encryption. The header and salt are
  authenticated as associated data, every write uses a fresh nonce, and files
  are replaced atomically with owner-only permissions.
- The keychain is the default. A setting selects the encrypted fallback
  deliberately.
- Never log, print, commit, or transmit a private key, seed, or recovery
  phrase. Secret buffers are zeroized on drop and redacted from diagnostics.
- Clear key material and cached private data on identity reset or sign-out.

## Tokens

- Access tokens are short-lived; refresh tokens rotate on every use.
- Store tokens in the keychain or encrypted store, never in plaintext config or
  SQLite. A stored session is bound to the owning public key and nest origin
  and discarded when either differs.
- Do not put tokens in logs, crash records, URLs, or error messages. The API
  error type keeps status, code, request ID, and retry delay; it does not retain
  response bodies or token values.
- Serialize refreshes for one session. Reusing a rotated refresh token can
  revoke the whole token family.
- Clear both tokens on sign-out regardless of the server response.
- TLS verification is never disabled, including development builds. The HTTP
  client follows no redirects on authenticated requests.

## URLs and external content

- The origin the user enters is the trust anchor. A well-known document must
  not move `nest.public_url`, `api.base_url`, or the gateway URL to a different
  origin. Reject such documents.
- Only `https` is allowed for remote content and external links. HTTP and WS
  are allowed only on loopback development addresses.
- Parse and validate a URL before opening it in the system browser.
- Never render message text as HTML. Message text, names, topics, and
  attachment names are escaped plain text.
- No widget loads remote resources. Style sheets, icons, and fonts are local or
  compiled into the application.
- Reject URLs with embedded credentials.

## Voice and media

- Voice is gated by the effective discovery `voice`/`media` flag. Do not call
  voice endpoints or send `VOICE_SIGNAL` when it is false.
- Never send the nest bearer token to a STUN or TURN server. ICE credentials are
  ephemeral, scoped to the voice session, and never logged, cached, or included
  in `voice.state`.
- Treat SDP, ICE candidates, remote addresses, and `voice_session_id` as
  sensitive. Do not log them or put them in diagnostics. Redact them in debug
  output.
- Validate the SDP profile and DTLS fingerprint presence before applying an
  answer or offer. Refuse a changed certificate without a new negotiation.
  Discard ICE candidates for a stale `negotiation_id`.
- `VOICE_SIGNAL.error` messages are untrusted nest text. Render them as plain
  text and never as HTML; follow `fatal`, not the message.
- Media is DTLS-SRTP between the client and the nest SFU. The SFU can see media
  and is part of the nest trust boundary. There is no end-to-end encryption in
  v1.
- Camera and screen capture are out of scope for the first release. Never
  request those OS permissions.
- A member without `SPEAK` is listen-only and must not publish an audio track.
  Server mute and deafen are enforced by the nest; the client also stops local
  playback for deafen.
- The audio callback never logs and never blocks.
- Device loss ends the local media path cleanly; do not spin on reconnects.

## Settings and notifications

- Service settings (voice devices, transmission mode) live in the local SQLite
  `settings` table. Presentation preferences (theme, desktop notifications) use
  the platform `QSettings` store so they work before a nest is connected. The
  config file and environment are startup defaults; a persisted record may
  override them. Sanitize every loaded record and ignore corrupt records. Never
  use either store for secrets.
- Never persist private keys, recovery phrases, access tokens, refresh tokens,
  or passwords in settings.
- Desktop notifications may show an author name and message text on the user's
  desktop. They are optional, fire only for newly created non-self messages in
  inactive channels, and never go to the nest or an analytics service. Do not
  log notification bodies. Mentions-only mode uses the server's `mentions` and
  `mention_everyone` fields, not text matching.
- The window title and any badge contain only a count and the app name.

## Logging and crash reports

- Logs go to stderr through categorized Qt logging.
- The crash log records the time, client version, signal, and location. It does
  not dump the environment, configuration, tokens, keys, or message contents.
- Redact tokens, keys, recovery phrases, SDP, ICE credentials, TURN
  credentials, and message contents from every log line.
- Include IDs and status codes in diagnostics, not message bodies.
- Log export from About must run the same redaction pass.

## Local data

- The SQLite cache is disposable. The nest is authoritative.
- Clear private caches on identity reset or sign-out.
- Outbox entries use idempotency nonces so retries cannot duplicate messages.
- Message text is stored as canonical JSON plus indexed columns; it is never
  interpreted as markup.
- A prune event removes cached messages by the server's boundary, never by
  sorting message IDs.

## Compatibility and feature gating

- Discovery metadata determines API and gateway versions, features, and
  limits.
- Unsupported features are hidden or disabled with an explanation.
- There is no partial connection when no common version exists.
- Unknown fields and events are ignored.

## Qt and licensing

- Use only Qt modules available under LGPLv3.
- Ship Qt as separate shared libraries, include the LGPL and GPL texts, state
  that Qt is used, and provide the Qt source offer. This is required by the
  LGPL and is recorded in `THIRD_PARTY_NOTICES.md`.
- Do not statically link Qt in official builds.
- Third-party libraries keep their own notices. The build fails if a notice is
  missing.

## Release and updates

- Release builds come from a clean `v*` tag whose version matches the project
  version; the workflow verifies the pinned spec version and runs the tests
  before packaging.
- Artifacts include `LICENSE` and `THIRD_PARTY_NOTICES.md`. A combined
  `SHA256SUMS` file is published with the archives; users verify it before
  running a downloaded build.
- First-release artifacts are unsigned and not notarized. The documentation and
  About pane say so. Never claim OS publisher verification that did not happen.
- There is no automatic updater. The client does not check for updates,
  download an installer, or execute a remote update.
- The release workflow uses only the default `GITHUB_TOKEN` with
  `contents: write`. It carries no signing keys, notarization credentials,
  tokens, or production data.
- A published tag is immutable. A bad build gets a patch version.

## Repository hygiene

- Never commit secrets, tokens, API keys, certificates, build trees, vcpkg
  installs, or production data.
- Every source file carries the AGPL-3.0-or-later header.
- Report security issues privately to the maintainer rather than in a public
  issue.
