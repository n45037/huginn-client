# ADR 0011 — Session-thread move lands with the ClientService intent layer

- Status: Accepted
- Date: 2026-12-10
- Decision owners: Huginn client maintainers

## Context

ADR 0004 targets one session thread. ADR 0010 expected the move in C08, but
C08 added the community fetch and tree while the UI still calls the session
controller for `enqueueMessage` (it needs a synchronous nonce) and the connect
flow still lives on the GUI thread. Moving the controller now would change the
ConnectDialog and future composer contracts twice.

## Decision

1. C08 keeps the session controller, gateway, HTTP clients, and SQLite on the
   GUI thread. All calls remain asynchronous except `enqueueMessage`, which only
   writes one small row.
2. C09 introduces the `ClientService` intent façade with queued signals for
   everything the composer needs. That is the right moment to move the
   controller, gateway, HTTP clients, and database onto the session thread in
   one reviewed change.
3. ADR 0004 remains the target architecture. ADR 0010's timing is superseded by
   this ADR; its technical rules (stop/close before moving, no object
   destruction on the wrong thread) stay.
4. Until then, no blocking work may be added to the controller. The SQLite
   writes are bounded and the network is event-driven.

## Consequences

- One more interim chunk runs the session on the GUI thread; the responsiveness
  rules still hold because nothing blocks.
- C09 must include a start/stop thread test and a composer intent test.
- Reviewers should reject new synchronous core calls from widgets.

## References

- ADR 0004 — Threads and the session controller
- ADR 0010 — Session-thread move deferred to C08
