# PLAN.md — Huginn Client

Status: C01–C17 complete; the Windows hotkey smoke and 0.1.0 tag are pending
Updated: 2026-12-14
Repository: `huginn-client`

## 1. Vision

Build the reference desktop client for Huginn: a fast, native, TeamSpeak-style
application that connects directly to self-hosted nests and treats discovery
services as replaceable.

The client must:

- Work without a central account service.
- Let a user keep one portable identity across nests.
- Connect directly to a nest by URL or invite, even if every flock is down.
- Degrade gracefully when a nest is older than the client.
- Look and feel like TeamSpeak 3 on Windows, macOS, and Linux.
- Stay responsive and light: instant startup, compact memory, and no webview.
- Be understandable enough that someone can build another client from
  `CLIENT_GUIDE.md`.

## 2. Non-goals

For the first public release:

- File and image attachments.
- Reactions and emoji picker.
- GIF picker.
- Several nests connected at once.
- Camera video and screen sharing.
- Direct messages.
- Mobile and web clients.
- App-store distribution.
- Automatic updates.
- A second UI framework or a webview.

Attachments and embeds authored by other clients are shown as read-only
placeholders. The protocol remains additive, so these surfaces can be added
later without a wire change.

## 3. Stack and pinned versions

| Area | Choice |
|---|---|
| Language | C++20 |
| UI | Qt 6.12 Widgets (Core, Gui, Widgets, Network, Svg, Test; DBus on Linux) |
| Build | CMake 3.25+ with presets and Ninja |
| Dependencies | vcpkg manifest mode |
| Voice | libwebrtc through the vcpkg `webrtc` port (ADR 0002) |
| Keychain | qtkeychain built against Qt 6 from a pinned tag |
| JSON | nlohmann/json |
| Config | toml++ |
| Crypto and codecs | libsodium, libopus (through libwebrtc) |
| Icons | Lucide SVG subset (ISC) |
| Protocol | `huginn-protocol` `1.0.0-rc.2` snapshot in `spec/` |
| License | AGPL-3.0-or-later |

Qt is pinned to `6.12.x`. A minor upgrade needs an ADR and a smoke test on
macOS, Linux, and Windows. Only Qt modules available under LGPLv3 are used;
GPL-only modules such as Qt Charts, Qt Graphs, Qt gRPC, Qt HTTP Server, and
Qt Quick 3D are forbidden.

Every dependency version is recorded in `vcpkg.json` and the vcpkg baseline
commit. Qt is installed with aqtinstall, not built through vcpkg.

Pinned at C01:

| Component | Version | Source |
|---|---|---|
| Qt | 6.12.1 | aqtinstall |
| vcpkg | baseline `ba0a3af9dbabc56fb515bf9d43f0ab12f95668f0` | git |
| libsodium | 1.0.22#1 | vcpkg `arm64-osx` |
| SQLite | 3.55.0 | vcpkg |
| nlohmann/json | 3.12.0#2 | vcpkg |
| toml++ | 3.5.1 | vcpkg |
| yaml-cpp | 0.9.0#1 | vcpkg |

Pinned at C02:

| Component | Version | Source |
|---|---|---|
| libwebrtc | port 2026-03-17#1, source `aa217206` | vcpkg `webrtc` port |
| pffft | Chromium third_party `7048751` | project overlay `ports/pffft` |
| NASM | 3.02 on macOS | Homebrew; required by the port |

## 4. Architecture

### Layout

```text
src/
  app/        application start, config, logging, crash log, paths, version
  core/       QtCore and QtNetwork only, never QtWidgets
    wire/     protocol objects, validation
    api/      HTTP client, nest REST, flock REST, version negotiation, auth
    gateway/  WebSocket lifecycle, heartbeat, sequence gate, resume, backoff
    store/    SQLite cache, migrations, outbox, drafts, read states
    session/  session controller, connection state, unread logic
    identity/ key pair, recovery phrase, signing, secure storage
    voice/    voice engine, signaling bridge, lifecycle controller
  model/      UI-facing data types and the ClientService interface
  ui/         Qt Widgets only
    mainwindow/  tree/  chat/  tabs/  voice/  dialogs/  theme/
```

Dependency direction:

```text
app  -> ui, model, core (wiring only)
ui   -> model, Qt Widgets
model -> QtCore
core -> QtCore, QtNetwork, third-party libraries
```

Widgets never call network, database, or voice code. They render model data
and emit intents through `ClientService`. `core` never includes a QtWidgets
header. Protocol objects live in `core/wire`.

### Runtime model

- The Qt GUI thread owns every widget and performs no blocking work.
- One session thread owns the API client, the gateway client, the database, and
  the session state machine. It receives intents through queued signals and
  sends typed updates back the same way.
- Voice engine threads are owned by libwebrtc. Callbacks are forwarded to the
  session thread.
- The audio real-time callback never allocates, locks, or logs.
- A model change that originates inside a view callback is queued, so a view
  is never modified while it is painting.

### Data flow

```text
User action -> widget -> ClientService intent -> session thread
                                                    |
                                       REST or gateway, then database
                                                    |
                                     typed update, queued to the GUI thread
                                                    |
                                                 widget update
```

Optimistic updates are allowed for message sends and self voice state. Each one
has a server-confirmed replacement path and a rollback.

### Session model for the first release

One nest is connected at a time. Connecting to a second nest disconnects the
first. Voice sessions are never resumed: after a gateway reconnect the client
joins again. Resume tokens are kept in memory only; a restart always begins
with a full resynchronization.

## 5. Client lifecycle

1. Load config, settings, theme, and the secure store.
2. Open the SQLite cache and run migrations.
3. Load the identity from the keychain or the encrypted vault.
4. Restore the last active nest if it is in the bookmarks list.
5. Fetch `/.well-known/huginn` and negotiate the highest common REST and
   gateway versions.
6. Refresh tokens if needed and connect the gateway.
7. Hydrate channels, members, roles, and recent messages from cache, then sync.
8. Show one of: online, connecting, reconnecting, offline, incompatible.

First-run onboarding:

1. Welcome and identity creation or restore.
2. Show the recovery phrase once; require confirmation.
3. Connect by address, invite, or directory search.
4. Register or log in.
5. Open the first text channel.

## 6. Identity and security

- Generate a 32-byte seed and an Ed25519 keypair.
- Encode the seed as a 24-word BIP39 recovery phrase.
- Store the private key in the OS keychain:
  - macOS Keychain
  - Windows Credential Manager
  - Linux Secret Service
- Fallback: Argon2id + XChaCha20-Poly1305 encrypted file.
- The raw 32-byte Ed25519 public key (unpadded base64url) is the portable
  identity. The `usr_` user ID is an opaque per-nest ULID assigned by the nest.
- Login: challenge -> sign -> verify -> access token + refresh token.
- Access tokens are short-lived; refresh tokens are rotated.
- Never log keys, tokens, message contents, or decrypted cache data.
- Treat nest and flock responses as untrusted.
- Only open `https` links. Message text is escaped plain text, never HTML.

## 7. Protocol and compatibility

- `huginn-protocol` is normative. The client vendors a pinned snapshot in
  `spec/` and records `SPEC_VERSION` and `SPEC_SOURCE`.
- Discovery metadata determines API versions, gateway versions, feature flags,
  and limits.
- The client chooses the highest common version.
- Unknown fields and gateway events are ignored.
- Unsupported features are hidden or disabled with an explanation.
- If there is no common version, show a clear upgrade screen; do not attempt a
  partial connection.
- Compatibility tests run against the current and previous nest release.

## 8. Local data model

SQLite tables (schema version 1):

- `nests` — URL, nest ID, name, API and gateway versions, features, last seen.
- `rooms` — nest ID, room ID, name, position.
- `channels` — nest ID, channel ID, room ID, type, name, topic, position,
  NSFW, slowmode.
- `messages` — channel ID, message ID, author, canonical JSON, timestamp,
  edited timestamp.
- `members` — nest ID, user ID, canonical JSON.
- `roles` — nest ID, role ID, canonical JSON.
- `read_states` — channel ID, last read message ID and timestamp.
- `unread_counts` — channel ID and an advisory count.
- `outbox` — nonce, channel ID, request JSON, attempts, next retry.
- `drafts` — channel ID and composer text.
- `settings` — local key/value settings.
- `bookmarks` — nest URL, display name, last connected.

Rules:

- The cache is disposable; the nest is authoritative.
- `messages.pruned` removes cached messages older than the cutoff.
- The outbox uses idempotency nonces so retries cannot duplicate messages.
- Clearing an identity clears private caches.

## 9. UI map

```text
+--------------------------------------------------------------------------+
| Menu bar                                                                  |
+--------------------------------------------------------------------------+
| Toolbar: Connect | Bookmarks | Nest | Mute | Deafen | Settings            |
+----------------------+---------------------------------------------------+
| Channel tree         | Server | Channel | # general | # off-topic | ...   |
|   rooms              +---------------------------------------------------+
|   channels           | chat timeline                                     |
|   voice participants |                                                   |
+----------------------+---------------------------------------------------+
| Voice strip          | typing line                                       |
|                      | composer                                          |
+----------------------+---------------------------------------------------+
| Status bar: connection | user and nest | online | latency | version      |
+--------------------------------------------------------------------------+
```

Views:

- Onboarding and identity.
- Connect dialog: address, invite, bookmarks, directory search.
- Main window with the tree, tabs, chat, voice strip, and status bar.
- Settings: identity, notifications, audio, appearance, hotkeys, bookmarks,
  about.
- Profile popover.

Base components: toolbar, status lamp, tab, tree delegate, chat delegate,
composer, avatar, badge, tooltip, modal.

Details are in [`ui-design.md`](ui-design.md).

## 10. Voice

- Join and leave through REST; signaling through `VOICE_SIGNAL`.
- Client is the polite peer; rollback on glare.
- Opus at 48 kHz, 20 ms frames, with FEC and optional DTX.
- Echo cancellation, noise suppression, and gain control from the engine.
- Transmission modes: continuous, voice activity, push-to-talk.
- Mute, deafen, server mute, server deafen, speaking indicators.
- Rebindable system-wide mute and deafen hotkeys on Windows (C16); in-app
  shortcuts remain the fallback everywhere.
- Per-user volume is local and saved in settings.
- Device selection and a microphone test.
- Sessions are never resumed; reconnect and join again.
- C02 selected and froze libwebrtc through the pinned vcpkg `webrtc` port; see
  [ADR 0002](adr/0002-voice-stack.md). The fallback stack stays documented:
  libdatachannel with libopus, miniaudio, and webrtc-audio-processing.

## 11. Performance budget

Measured on the development machine; CI records the numbers and fails only on
large regressions.

| Measure | Target |
|---|---|
| Cold start to first frame | ≤ 300 ms |
| Idle memory, connected, no voice | ≤ 60 MB |
| Idle memory while in voice | ≤ 120 MB |
| Idle CPU | ≤ 0.5% of one core |
| Scrolling a 10,000-message channel | 60 fps, ≤ 8 ms per frame |
| Opening a channel with 1,000 cached messages | ≤ 100 ms |
| Keystroke to paint in the composer | ≤ 10 ms |
| Voice, mouth to ear on a local network | ≤ 150 ms |
| Downloaded archive per platform | ≤ 60 MB |

Details are in [`performance.md`](performance.md).

## 12. Testing

- Unit tests with Qt Test against the pinned fixtures.
- An in-process fake nest for discovery, auth, gateway, and chat flows.
- Offscreen widget tests with per-platform screenshot baselines.
- Opt-in live tests against a disposable nest and flock.
- A sanitizer CI job.
- Security tests for redaction, URL policy, and HTML safety.

C01 provides the unit harness; C02 adds the voice engine test; C03 adds the
offscreen widget test with per-platform screenshot baselines and the startup
probe; C04 adds the identity, vault, manager, and onboarding tests; C05 adds
the loopback fake nest/flock and the discovery, auth, flock, and Connect dialog
tests; C06 adds the fake gateway; C07 adds the SQLite store and session tests. `docs/architecture.md` records the module boundaries that the loopback,
widget, live, and security tests use.

## 13. Third-party client guide

`CLIENT_GUIDE.md` at the repository root is a required deliverable. It must:

- Be self-contained enough to implement a client from scratch.
- State that the pinned protocol spec is normative.
- Separate protocol requirements from Qt implementation choices.
- Include a quickstart, a minimum viable client checklist, common mistakes, a
  glossary, and an AI usage section.
- Be updated in the same commit as any protocol-visible behavior change.

The guide was adopted from the retired GPUI client with an adoption notice.
C14 rewrote the reference-implementation paragraphs and the implementation map;
ADR 0009 records the maintenance rule.

## 14. Milestones and chunk index

| Milestone | Outcome |
|---|---|
| M0 Foundations | C01–C03: build, voice spike, shell |
| M1 Identity and connection | C04–C07: identity, discovery, gateway, store |
| M2 Text chat | C08–C09: tree, community, chat |
| M3 Voice | C10–C11: engine and voice UX |
| M4 Release | C12–C14: settings, polish, packaging, guide |

| Chunk | Status | File |
|---|---|---|
| C01 Foundation | complete | `plans/01-foundation.md` |
| C02 Voice stack spike | complete | `plans/02-voice-spike.md` |
| C03 Design system and static shell | complete | `plans/03-shell.md` |
| C04 Identity and onboarding | complete | `plans/04-identity.md` |
| C05 Discovery, authentication, directory, Connect dialog | complete | `plans/05-connect.md` |
| C06 Gateway client and connection state | complete | `plans/06-gateway.md` |
| C07 Local store and session controller | complete | `plans/07-store-session.md` |
| C08 Channel tree and community state | complete | `plans/08-tree.md` |
| C09 Chat view and composer | complete | `plans/09-chat.md` |
| C10 Voice engine | complete | `plans/10-voice-engine.md` |
| C11 Voice user experience | complete | `plans/11-voice-ux.md` |
| C12 Settings, notifications, bookmarks | complete | `plans/12-settings.md` |
| C13 Performance, polish, packaging | complete | `plans/13-release.md` |
| C14 Client guide and release readiness | complete | `plans/14-guide.md` |
| C15 Session continuity and community management | complete | `plans/15-session-continuity.md` |
| C16 System-wide mute and deafen hotkeys (Windows) | complete; manual Windows smoke pending | `plans/16-global-hotkeys.md` |
| C17 Non-blocking voice control and reconnect recovery | complete; live audio smoke pending | `plans/17-voice-reconnect.md` |

Each chunk has 3–5 tasks and must fit in one session. Only the current chunk
file exists; later files are materialized from this index by their sessions.

Chunk IDs restart at C01 because this is a new repository. The archived GPUI
client's C01–C15 are unrelated history.

## 15. Cross-repo contracts

- `huginn-protocol` — normative OpenAPI, AsyncAPI, JSON Schema, and fixtures.
- `huginn-nest` — REST and gateway server; discovery metadata.
- `huginn-flock` — search and directory API.
- This repo — reference client and `CLIENT_GUIDE.md`.

Rules:

- Protocol changes start in `huginn-protocol`, then land in the other repos.
- The client must not depend on a specific nest release.
- The client must work with the current and previous API major version where
  possible.
- Direct nest connection and invite links work with zero flocks configured.

## 16. Risks

| Risk | Mitigation |
|---|---|
| The vcpkg `webrtc` port is new and may be slow or fragile | C02 measures it before anything depends on it; libdatachannel is the fallback |
| C++ memory errors | RAII, warnings as errors, clang-tidy, sanitizer CI |
| Heavy voice toolchain slows sessions | UI work builds with `VOICE=0`; vcpkg binary caching |
| Qt licensing mistakes | Only LGPL modules; notice and source offer written in C01 |
| Screenshots differ between platforms | Per-platform baselines with fuzzy comparison |
| Scope grows into attachments, reactions, GIFs | Non-goals for the first release; placeholders for other clients' content |
| Layout or behavior drifts from the protocol | Fixture tests and live suite every feature chunk |

## 17. Decisions and ADRs

New ADRs live in `docs/adr/`:

- 0001 — Qt 6 Widgets as the UI toolkit, with LGPL compliance (accepted, C01).
- 0002 — Voice media stack: libwebrtc through vcpkg (accepted, C02).
- 0003 — CMake, vcpkg manifest, and pinned Qt (accepted, C01).
- 0004 — Threads and the session controller (accepted, C06).
- 0005 — Cache schema and outbox (accepted, C07).
- 0006 — Keychain with an encrypted-file fallback (C04).
- 0007 — Chat rendering with item delegates and text documents (accepted, C09).
- 0008 — Unsigned builds and manual updates (accepted, C13).
- 0009 — Taking over `CLIENT_GUIDE.md` (accepted, C14).
- 0010 — Session-thread move deferred to C08 (accepted, C07).
- 0011 — Session-thread move lands with ClientService in C09 (accepted, C08).

## 18. Current state

- Session 1 is complete: the retired GPUI client was renamed and archived as
  `huginn-client-gpui`, and this repository contains the bootstrap documents,
  the adopted guide, and the pinned `1.0.0-rc.2` snapshot.
- C01 is complete: CMake 3.25 project with Qt 6.12.1, vcpkg manifest,
  warning-as-error builds, the application window, `--version` and `--help`,
  TOML config with environment overrides, stderr logging with redaction, a
  crash log, the null voice engine boundary, four Qt Test targets, CI on
  macOS/Linux/Windows, and the documentation, header, layer, and contract
  checks. ADR 0001 and ADR 0003 are accepted.
- C02 is complete: the pinned vcpkg `webrtc` port builds on macOS arm64, the
  `voice` feature selects the WebRTC engine, `test_voice_engine` proves the
  factory and the default media stack, `ports/pffft` works around a dead
  upstream download, and the manual three-platform `voice-spike` CI job is in
  place. ADR 0002 is accepted.
- C03 is complete: theme tokens and palette, the TeamSpeak-style static shell,
  offscreen widget tests with macOS baselines, and the startup probe.
- C04 is complete: Ed25519 identity with a 24-word BIP39 phrase, the qtkeychain
  store and the Argon2id vault, the onboarding flow, and the identity dialog.
  ADR 0006 is accepted.
- C05 is complete: discovery and version negotiation, challenge-response
  authentication, token storage, flock search, and the Connect dialog.
- C06 is complete: the gateway v1 handshake, heartbeat acknowledgements,
  sequenced dispatch with a gap-safe reconnect, resume, backoff, and the shell
  connection state. ADR 0004 is accepted.
- C07 is complete: the SQLite cache, crash-safe outbox, session controller that
  persists before acknowledging and clears on resync. ADR 0005 is accepted.
- C08 is complete: paged community sync, the channel tree model and two-line
  delegate, cached rooms/channels/members/roles, and live room/channel events.
  ADR 0011 is accepted.
- C09 is complete: history fetch and cache hydration, the chat model and
  delegate, composer send/draft flow through the outbox, channel selection, and
  the session-thread move. ADR 0007 is accepted.
- C10 is complete: voice REST join/leave, `VOICE_SIGNAL` transport, the polite
  libwebrtc media peer with Opus policy, audio controls and device selection,
  the voice roster, and the session-thread teardown are in place.
- C11 is complete: voice participants and speaking rows in the tree, the voice
  strip and toolbar controls, push-to-talk, the audio dialog with device and
  microphone-test controls, per-channel rosters, and the voice screenshot.
- C12 is complete: local appearance and notification preferences, the Settings
  dialog, bookmarks with reconnect, mention parsing, unread markers, and
  best-effort desktop notifications.
- C13 is complete: `make package` produces a verified local macOS archive, the
  tag workflow creates draft releases, the release docs and ADR 0008 are
  accepted, the offscreen font-alias startup cost is removed (110 ms release
  shell frame), and the data-folder/settings placeholders are gone.
- C14 is complete: the guide and implementation map describe this C++/Qt
  client, the non-goals are explicit, ADR 0009 is accepted, and the 0.1.0
  release checklist is ready. The tag is a human release action.
- `make check` and `make voice-check` are green locally on macOS arm64 with 27
  tests each.
- C16 is complete in code: rebindable mute and deafen hotkeys with a Hotkeys
  settings page. The Windows backend uses `RegisterHotKey` plus a native event
  filter, lives in `src/app/hotkeys`, and registers only while in voice. macOS
  and Linux report the feature as unavailable. ADR 0012 records the decision.
  The manual Windows smoke is the only remaining verification and is an owner
  gate before the 0.1.0 tag.
- C17 is complete in code: voice control posts to the libwebrtc signaling
  thread instead of blocking the gateway thread, gateway diagnostics report
  close codes, resume state, and stalls, and the client rejoins the previous
  voice channel after a reconnect. A resumed session no longer refetches the
  community. ADR 0013 records the decision. A human audio smoke is pending.


