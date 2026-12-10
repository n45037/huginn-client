# ADR 0004 — Threads and the session controller

- Status: Accepted
- Date: 2026-12-10
- Decision owners: Huginn client maintainers

## Context

The client must never block the Qt GUI thread. Network, database, crypto, and
voice work all have latency or blocking calls, and the UI must repaint while a
nest is slow, a keychain prompt is open, or a voice engine is starting. Qt
objects are thread-affine: a `QNetworkAccessManager`, `QWebSocket`, SQLite
connection, or timer belongs to the thread that created it and must not be
touched from another thread except through queued signals.

The first chunks placed the few core objects on the GUI thread because they were
asynchronous: the identity load runs before the window and the HTTP/gateway
clients use Qt's event-driven APIs. C06 adds a long-lived gateway connection,
and C07 adds a SQLite cache, outbox, and session controller that own mutable
state. That state cannot safely stay on the GUI thread.

## Decision

1. From C07 onward, one **session thread** owns the API client, the gateway
   client, the SQLite cache, the session controller, and the identity-aware
   token store. The entity is a `QThread` with an event loop.
2. Core service objects are `QObject`s created on the session thread. The app
   moves them with `moveToThread` only before their first use and never calls
   their methods directly from the GUI thread.
3. The GUI thread owns every widget. Widgets emit intents as signals and receive
   typed state updates as signals. Connections between the threads use
   `Qt::QueuedConnection`; no blocking `wait()` or `invokeMethod(BlockingQueued)`
   is allowed from the GUI thread.
4. The session controller is a façade. It serializes REST refreshes, gateway
   resumes, and outbox work, and it is the only object allowed to mutate session
   state. The gateway client stays a transport state machine and does not know
   about widgets.
5. The voice engine's callbacks are forwarded to the session thread. The audio
   real-time callback never allocates, locks, or logs.
6. A `QThread` is stopped cooperatively: close the gateway, leave voice, close
   the database, then quit and wait only after the window is gone. No core
   object is destroyed from another thread.
7. C06 ships the gateway on the GUI thread temporarily: it is fully
   asynchronous and does not block, and its state signals are small. C07 moves
   it, the identity manager's store, and the new session controller to the
   session thread in one reviewed change with tests.

## Consequences

- The UI stays responsive while a gateway reconnects with a 60-second backoff,
  a keychain prompt waits for the user, or SQLite writes a page.
- All cross-thread state is immutable value types sent by queued signals;
  widgets never hold a reference to a core service.
- Tests can run the core services on the test thread and the widgets on the
  GUI thread; the fake nest/gateway servers already run on the test thread.
- The temporary C06 placement is a known, documented exception. Moving a
  `QObject` with a live `QWebSocket` requires stopping the socket first; C07
  owns that change.
- The session thread is not used for the pre-window identity load in C04–C05.
  That load is bounded and happens before any window exists; C07 revisits it
  when the session thread starts.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Run everything on the GUI thread | A slow SQLite write or gateway reconnect would freeze painting; violates the performance rules |
| One thread per service | More synchronization, more failure modes, and no single serialization point for refreshes and the outbox |
| `std::thread` and manual queues | Qt signals, timers, sockets, and SQLite drivers already expect an event loop; manual queues add risk |
| Blocking `invokeMethod` from widgets | Defeats the purpose and can deadlock during paint |
| A process per session | Too heavy for the first release and complicates packaging |

## References

- `docs/PLAN.md` sections 4 and 11
- `docs/architecture.md` — runtime model
- `docs/performance.md` — design rules
- ADR 0001 — Qt Widgets
