# Architecture

Status: C01–C09 complete. The build, the themed shell, the portable identity
with keychain and vault storage, discovery and authentication, the flock
directory, the Connect dialog, the gateway client with resume and backoff, the
SQLite cache and outbox, the session controller on its own thread, the
community sync and channel tree, message history, the chat timeline and
composer, configuration, logging, crash handling, the voice engine boundary with
a real libwebrtc backend, and the test and CI harness exist. Voice and settings
arrive in C10–C12.

## Goals

- A fast, native desktop client with no webview and no QML.
- Direct connections to self-hosted nests, with flocks as replaceable
  discovery.
- One portable identity across nests.
- Graceful compatibility with older nests.
- A strict boundary between protocol code and the Qt Widgets interface.
- A light footprint and predictable performance on Windows, macOS, and Linux.

## Build and dependency pins

- CMake 3.25+ with Ninja. Configure through `CMakePresets.json` or the Makefile.
- C++20, warnings as errors on every target.
- Qt 6.12.1 from aqtinstall, exported as `QTDIR`. Only Core, Gui, Widgets,
  Network, Svg, Test, and DBus (Linux) are used. No QML or Qt Quick.
- vcpkg manifest mode at baseline
  `ba0a3af9dbabc56fb515bf9d43f0ab12f95668f0`. Base dependencies: libsodium
  1.0.22, SQLite 3.55.0, nlohmann/json 3.12.0, toml++ 3.5.1, yaml-cpp 0.9.0.
- The `voice` feature adds the pinned `webrtc` port (2026-03-17#1) and the
  `alsa`/`pulseaudio` audio backends on Linux. `HUGINN_VOICE=ON` compiles the
  WebRTC engine; the default `OFF` build stays light and uses the null engine.
- `ports/pffft` is a project overlay for a dead upstream download, not a
  version bump. It serves the pffft copy that WebRTC builds, pinned by SHA-512.
  See [ADR 0002](adr/0002-voice-stack.md).
- `HUGINN_CLIENT_VERSION` and `HUGINN_SPEC_VERSION` are compile definitions.
  The spec version is read from `SPEC_VERSION` and validated at configure time.
- Tests are CTest targets using Qt Test and run with
  `QT_QPA_PLATFORM=offscreen`.

See [ADR 0001](adr/0001-qt-widgets.md) and
[ADR 0003](adr/0003-build-toolchain.md).

## Modules

| Module | Responsibility | Must not depend on |
|---|---|---|
| `src/app` | Startup, configuration, logging, crash log, paths, window creation, native global hotkeys, dependency wiring | UI internals, business logic |
| `src/ui` | Qt Widgets views, theme, presentational components | REST, gateway, store, voice engine |
| `src/model` | UI-facing data types and the `ClientService` interface | QtWidgets, network, database |
| `src/core/wire` | Protocol objects and validation | QtWidgets |
| `src/core/api` | HTTP transport, nest REST, flock REST, version negotiation, auth | QtWidgets |
| `src/core/gateway` | WebSocket lifecycle, heartbeat, sequence gate, resume, backoff | QtWidgets |
| `src/core/store` | SQLite cache, migrations, outbox, drafts, read states | QtWidgets |
| `src/core/session` | Session controller, connection state, unread logic | QtWidgets |
| `src/core/identity` | Keypair, recovery phrase, signing, secure storage | QtWidgets |
| `src/core/voice` | Voice engine, signaling bridge, lifecycle controller | QtWidgets |

Dependency direction:

```text
app  -> ui, model, core (wiring only)
ui   -> model, Qt Widgets
model -> QtCore
core -> QtCore, QtNetwork, third-party libraries
```

`src/core` and `src/model` never include a QtWidgets header. A build check
enforces this by scanning includes in C01.

## Runtime model

- The Qt GUI thread owns every widget. No network, database, crypto, or voice
  call runs on it.
- One session thread owns the API client, the gateway client, the database,
  and the session state machine for the process lifetime.
- Voice engine threads are owned by libwebrtc. Engine callbacks are forwarded
  to the session thread.
- The audio real-time callback never allocates, locks, or logs.
- Blocking work on the session thread is bounded: HTTP timeouts, SQLite busy
  timeouts, and cancellation on disconnect.

Intents reach the session thread through queued signals. Results return through
queued signals carrying registered value types. The GUI thread never waits on a
future or a lock held by the session thread.

Windows global hotkeys are registered on the GUI thread with
`RegisterHotKey(nullptr, …)` and delivered as `WM_HOTKEY` through a
`QAbstractNativeEventFilter`. They are active only while the member is in a
voice channel, the preference is enabled, and Settings is closed. The resulting
action flips the same checkable toolbar action as a click, so the nest still
owns the authoritative mute/deafen state.

## Threading rules

1. A widget callback must not mutate a model that the same view is painting.
   Queue the change when it originates inside a view callback.
2. All values crossing threads are passed by value and registered with Qt's
   meta-object system.
3. A gateway sequence is acknowledged only after the event is stored.
4. Closing the window requests a clean shutdown: leave voice, then close the
   gateway, then stop the session thread.

## Data flow

```text
User action -> widget -> ClientService intent -> session thread
                                                    |
                                       REST or gateway, then database
                                                    |
                                     typed update, queued to the GUI thread
                                                    |
                                                 widget update
```

Optimistic updates are allowed for message sends and self voice state. Every
optimistic mutation has a server-confirmed replacement path and a failure
rollback.

## Protocol boundary

- `huginn-protocol` is normative. The pinned snapshot lives in `spec/` and its
  version is recorded in `SPEC_VERSION` and `SPEC_SOURCE`.
- Never hand-edit `spec/`. Use `make sync-spec`.
- Protocol types live in `src/core/wire`, not in widgets.
- Unknown fields and gateway events are ignored. Behavior is feature-gated on
  discovery metadata.
- No endpoint, opcode, field, or event name may be invented in the client.

## Discovery and flocks

`src/core/api` owns the nest well-known client and the flock well-known and
search client. Both validate untrusted documents, never follow redirects,
require WSS or loopback for the gateway, and pin API URLs to the discovery
origin.

A flock listing is a hint: only its canonical nest URL is used, then the app
re-runs nest discovery, version negotiation, and authentication before
trusting it. Direct nest URLs and invite codes work with zero flocks. Multiple
flocks are queried concurrently; results are merged by nest ID with per-flock
health.

## Gateway client

`src/core/gateway` runs one connection controller on the session thread. It
waits for `HELLO`, sends `IDENTIFY`, applies `READY`, answers heartbeats,
orders `DISPATCH` envelopes, and reconnects with jittered exponential backoff.
A session store keeps the latest resume token and the highest acknowledged
sequence for the life of the process.

`VOICE_SIGNAL` is unsequenced: it never enters the sequence gate or the resume
buffer. Every frame is validated before it reaches the voice layer.

Close codes, the close reason, reconnect scheduling, the resume flag, sequence
gaps, and session-thread stalls above one second are reported through
`GatewayClient::diagnostic` and logged by the app. A fresh `READY` clears the
cached community once; a resumed `READY` does not.

## Local cache and chat

`src/core/store` owns one SQLite database per data directory. Migrations are
versioned through `PRAGMA user_version`; WAL, foreign keys, and a busy timeout
are enabled. Rooms, channels, canonical message JSON, members, roles, read
states, unread counts, outbox entries, drafts, settings, bookmarks, and known
nests live there. Tokens, keys, and message contents in plaintext logs never
do.

The session controller applies every gateway event to the database before
acknowledging it. Sends insert an outbox row before the network call and retry
with the same nonce. Reads and writes stay on the session thread.

Presentation preferences (theme and notification choices) live in the
platform `QSettings` store in `src/app/preferences.*`, so they work before a
nest is connected. Service settings such as voice devices and transmission
mode stay in the SQLite `settings` table. Bookmarks are rows in the SQLite
`bookmarks` table, written on a successful session start and read on request
through the session thread.

Desktop notifications are best-effort. `src/ui/notifier.*` wraps a system tray
icon where one exists. The app gates them on the preferences, the self user ID,
the active channel, and the message's `mentions`/`mention_everyone` fields;
they never reach the network.

## Voice

`src/core/voice` owns the engine, the signaling bridge, and the lifecycle
controller. C02 selected libwebrtc through the vcpkg port (ADR 0002) and hides
it behind the `VoiceEngine` interface, so the UI and the session code never
depend on the library. `HUGINN_VOICE=OFF` supplies the null engine instead.

The controller calls the REST lifecycle, builds the peer from the session's ICE
servers and media policy, maps local SDP and ICE to `VOICE_SIGNAL`, and maps
server signals back into the peer. It owns self mute/deafen, transmission
mode, the voice roster from `voice.state`/`voice.speaking`, and the C11-facing
signals.

The peer connection runs on the engine's signaling thread. Every `VoicePeer`
method posts a task to that thread and returns; the peer is held through a
shared reference so queued work outlives the caller, and `close()` posts the
teardown. The session thread that owns the gateway socket therefore never blocks
on libwebrtc (ADR 0013). The audio device module is created, enumerated, and
released on the engine's worker thread, so device selection and teardown satisfy
libwebrtc's thread checks. The peer is the polite WebRTC endpoint: glare rolls
back the local offer, answers the server, and reoffers.

A gateway disconnect tears the peer down and the controller remembers the
channel and self mute/deafen state. On the next `Online` it rejoins that channel
automatically. A fresh `READY` triggers one community resync before the rejoin;
a resumed session uses the gateway replay and does not refetch the community.

The session controller keeps a roster per channel, applies `voice.state` and
`voice.speaking` to it, and persists the transmission mode and device GUIDs in
the local settings table. `src/model/voice_state.h` carries the UI-facing
roster, device, and transmission-mode types, so `src/ui` never includes a core
voice header. The window receives rosters and self state through queued
signals and emits join, leave, mute, deafen, push-to-talk, device, mode, and
microphone-test intents back to the app. Widgets never touch the engine. The
session releases the peer and the WebRTC engine when the gateway stops, so a
disconnected client holds no audio device.

## UI structure

`src/ui` owns:

- `theme` — color tokens, style sheets, and palette roles.
- `mainwindow` — menu bar, toolbar, splitters, tabs, status bar.
- `tree` — channel tree model and delegate.
- `chat` — timeline view, message delegate, composer.
- `tabs` — server, channel, and chat tabs.
- `voice` — the strip and participant rows in `mainwindow`/`tree`, plus
  `dialogs/voice_audio_dialog`.
- `dialogs` — connect, settings, identity, about.
- Components are presentational. They receive data and callbacks from
  `model` and never fetch, persist, or decode protocol payloads.

Widgets are stock Qt widgets wherever possible. A custom delegate is used only
where the compact chat line style or the two-line tree row requires it.

## Startup order

1. Resolve platform paths, the TOML file, and environment overrides.
2. Validate the theme and the secure-store backend.
3. Initialize logging on stderr and install the crash handler.
4. Open the SQLite cache and run migrations.
5. Load the identity off the GUI thread.
6. Choose the first screen: onboarding, vault unlock, or the main window.
7. Restore the last nest if bookmarks allow it, then discover and authenticate.
8. Start the gateway and session controller.
9. Hydrate from cache, then sync from REST.

## Packaging and release

`scripts/package.sh` stages the host platform into `dist/`. On macOS it creates
`Huginn.app`, writes the versioned `Info.plist`, runs `macdeployqt`, removes
the SQL drivers the client does not need, ad-hoc signs the bundle, and zips it
with `ditto`. Linux and Windows use `linuxdeployqt`/`windeployqt` when present.
Every archive carries `README.md`, `LICENSE`, `THIRD_PARTY_NOTICES.md`, and a
SHA-256 entry.

`.github/workflows/release.yml` runs only for `v*` tags or a manual dispatch.
It verifies the tag against `CMakeLists.txt`, builds with `HUGINN_VOICE=ON`,
tests `--version`, packages, and creates a draft GitHub release with a combined
`SHA256SUMS`. 0.1.0 is unsigned and manual-update only (ADR 0008). The tag is
the release boundary; `make package` is the local equivalent.

## Testing

- Unit tests: protocol objects against pinned fixtures, permission helper,
  backoff, sequence rules, store migrations, outbox, BIP39 vectors, signing
  bytes, SDP policy.
- Integration tests: an in-process fake nest over `QTcpServer` and
  `QWebSocketServer`.
- Widget tests: `QT_QPA_PLATFORM=offscreen` with screenshot baselines.
- Live tests: a disposable nest and flock from the sibling checkouts.

C01 creates the unit harness; C02 adds `test_voice_engine`, which checks the
null or WebRTC engine according to the build feature. C03 adds
`test_main_window`: offscreen widget assertions, screenshot baselines under
`tests/widgets/baselines/<platform>/`, and `scripts/perf.sh` with the hidden
`--startup-probe`. Later chunks add targets to the same CTest run.

## Implemented at C09

```text
src/core/api/*                 HTTP, discovery, auth, flock, nest API, messages
src/core/build_info.*          client, Qt, and protocol versions
src/core/gateway/*             v1 handshake, heartbeat, dispatch, resume, backoff
src/core/session/*             threaded cache-backed controller, outbox, voice state
src/core/store/*               SQLite schema, migrations, cache queries
src/model/community_state.h    UI-facing community snapshot
src/model/channel_tree_model.* rooms → channels, unread, mention, kind
src/model/chat_model.*         timeline rows and canonical message parsing
src/core/identity/*            Ed25519, BIP39, keychain, vault, manager
src/core/voice/*               VoiceEngine boundary, null engine, WebRTC engine
src/model/connection_service.h UI-facing connect contract
src/model/identity_service.h   UI-facing identity contract
src/model/shell_state.h        UI-facing connection and shell value types
src/app/config.*               TOML + HUGINN_* overrides with validation
src/app/hotkeys/*              hotkey policy, Win32 backend, null backend, key mapping
src/app/logging.*              stderr handler and secret redaction
src/app/crash_handler.*        crash log with version, time, and signal
src/app/paths.*                platform config and data paths, 0700 data dir
src/app/main.cpp               argument handling, theme, startup, wiring
src/model/hotkeys.*            action enum, bindings, defaults, validation
src/ui/widgets/hotkey_capture_edit.*  portable shortcut capture field
src/ui/theme.*                 light/dark tokens, palette, style sheet, font
src/ui/main_window.*           themed shell: menus, tree, tabs, chat, voice
src/ui/dialogs/*               onboarding, identity, and connect dialogs
src/ui/tree/*                  channel tree delegate
src/ui/chat/*                  chat delegate
tests/unit/*                   identity, vault, chat, tree, config, logging, crash, voice
tests/integration/*            fake HTTP nest/flock, WebSocket gateway, nest API, session
tests/widgets/*                shell, onboarding, connect dialog, baselines
ports/pffft/*                  pffft overlay pinned to the WebRTC Chromium copy
scripts/*                      bootstrap, spec sync, docs/header/layer checks
scripts/perf.sh                startup probe measurement
.github/workflows/ci.yml       check, docs, contract, and voice-spike jobs
```

The shell renders the live community tree from `ChannelTreeModel` and a
message timeline from `ChatModel`. The identity is local, the Connect dialog
performs discovery and authentication asynchronously, the gateway keeps a live
connection with resume and backoff, and the session controller runs on its own
thread, persists messages before acknowledging them, and sends through the
outbox. Voice join/leave and `VOICE_SIGNAL` transport are wired; the WebRTC media
peer and audio controls remain in C10. `HUGINN_VOICE=ON` proves the media
stack. The thread move follows ADR 0011.

C15 adds `src/model/member_list_model.*` (owner/online/offline groups, role
colors, voice status), `src/ui/dialogs/community_dialog.*` (rooms, channels,
roles), and `src/ui/tree/member_list_delegate.*`. The session controller also
owns proactive token refresh, live `member.*`/`role.*`/`presence.update`
application, full-sync cache pruning, and the room/channel/role mutation
intents. The member pane is a third splitter pane owned by `MainWindow`.

C16 adds `src/model/hotkeys.*`, `src/app/hotkeys/*`, and
`src/ui/widgets/hotkey_capture_edit.*`. `HotkeyService` applies the
voice-active/suspend policy and talks to a platform backend; the Windows
backend uses `RegisterHotKey` plus a `QAbstractNativeEventFilter`, while macOS
and Linux compile a null backend. Bindings are portable `QKeySequence` text in
`QSettings`, and the Settings dialog can capture, clear, and disable them. See
ADR 0012.

## Cross-repo contracts

- Protocol changes start in `huginn-protocol`, then land in nest, flock, and
  client.
- Direct nest connection and invite links work with zero flocks configured.
- `CLIENT_GUIDE.md` is updated with any protocol-visible change.

## Related documents

- [`security.md`](security.md)
- [`performance.md`](performance.md)
- [`ui-design.md`](ui-design.md)
- [`PLAN.md`](PLAN.md)
