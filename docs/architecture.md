# Architecture

Status: bootstrap. The boundaries and runtime rules below are the plan for
C01–C14. No application code exists yet.

## Goals

- A fast, native desktop client with no webview and no QML.
- Direct connections to self-hosted nests, with flocks as replaceable
  discovery.
- One portable identity across nests.
- Graceful compatibility with older nests.
- A strict boundary between protocol code and the Qt Widgets interface.
- A light footprint and predictable performance on Windows, macOS, and Linux.

## Modules

| Module | Responsibility | Must not depend on |
|---|---|---|
| `src/app` | Startup, configuration, logging, crash log, paths, window creation, dependency wiring | UI internals, business logic |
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

## Voice

`src/core/voice` owns the engine, the signaling bridge, and the lifecycle
controller. The engine is selected by C02 and hidden behind one interface so
the UI and the session code do not depend on the library.

The controller calls the REST lifecycle, builds the peer from the session's ICE
servers and media policy, maps local SDP and ICE to `VOICE_SIGNAL`, and maps
server signals back into the peer. A gateway disconnect, a move, a fatal
signal, or an explicit leave tears the peer down. Sessions are never resumed.

## UI structure

`src/ui` owns:

- `theme` — color tokens, style sheets, and palette roles.
- `mainwindow` — menu bar, toolbar, splitters, tabs, status bar.
- `tree` — channel tree model and delegate.
- `chat` — timeline view, message delegate, composer.
- `tabs` — server, channel, and chat tabs.
- `voice` — voice strip and participant rows.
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

## Testing

- Unit tests: protocol objects against pinned fixtures, permission helper,
  backoff, sequence rules, store migrations, outbox, BIP39 vectors, signing
  bytes, SDP policy.
- Integration tests: an in-process fake nest over `QTcpServer` and
  `QWebSocketServer`.
- Widget tests: `QT_QPA_PLATFORM=offscreen` with screenshot baselines.
- Live tests: a disposable nest and flock from the sibling checkouts.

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
