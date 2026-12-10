# ADR 0010 — Session-thread move deferred to C08

- Status: Accepted
- Date: 2026-12-10
- Decision owners: Huginn client maintainers

## Context

ADR 0004 decided that one session thread owns the API client, gateway, cache,
and session controller, and expected C07 to perform the move. C07 delivered the
cache and session controller while keeping them on the GUI thread: every call is
asynchronous, the SQLite writes are sub-millisecond for the current payloads,
and the chunk ended with the C07 acceptance tests green. Moving a live
`QWebSocket`, a `QSqlDatabase`, and the new controller in the same session would
have added a thread-lifecycle change without a UI consumer yet.

## Decision

1. Keep the C07 session controller on the GUI thread for C07.
2. Move the controller, gateway, HTTP client, and database to the dedicated
   session thread at the start of C08, before the channel tree and chat model
   consume their signals.
3. The move must stop the socket and close the database on their current thread
   before `moveToThread`, then restart them. Tests must cover a start/stop cycle
   around the move.
4. ADR 0004 remains the target architecture and is not superseded; this ADR
   only records the timing change. The GUI thread rules in AGENTS.md remain
   binding in the meantime: no blocking waits, no synchronous database calls
   from a paint path.

## Consequences

- C07 ships with no thread-lifecycle risk and a smaller test surface.
- C08 carries a migration task and must verify that no core object is destroyed
  on the wrong thread.
- The interim code must not add blocking calls. `Database` is used only by the
  controller, and the controller's methods are event-driven.

## References

- ADR 0004 — Threads and the session controller
- `docs/architecture.md` — Runtime model
