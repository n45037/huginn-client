# C07 — Local store and session controller

Status: complete
Goal: add the disposable SQLite cache and a session controller that persists
gateway events before acknowledging them, keeps the nest sequence, clears
derived state when a resume is rejected, and runs the message outbox.
Prerequisites: C06 complete. Gateway and connection state work; 15 tests pass.
Read first: `AGENTS.md`, `docs/PLAN.md` sections 4 and 8, `docs/PROGRESS.md`,
`docs/security.md`, `docs/architecture.md`, `spec/docs/events.md`,
`spec/docs/conventions.md` section 10, `spec/schemas/nest/message.yaml`, this
file.

## Normative reminders

- The cache is disposable; the nest is authoritative.
- Tokens, private keys, and recovery phrases never enter SQLite.
- Message text is canonical JSON plus indexed columns; never interpreted as
  markup.
- Acknowledge a gateway event only after it is persisted. Resume replays from
  the acknowledged sequence.
- An outbox entry carries a stable nonce for idempotency. Retries reuse it.
- A resume rejection clears derived state and refetches through REST.
- Every source file starts with the AGPL header in `AGENTS.md`.
- No endpoint, opcode, field, or event may be invented.

## Tasks (5 max)

- [x] **Task 1 — SQLite schema and store.**
  Add `src/core/store/database.*`: schema version 1 with nests, rooms, channels,
  messages, members, roles, read states, unread counts, outbox, drafts,
  settings, and bookmarks; WAL, foreign keys, prepared statements, and
  owner-only paths. Unit tests cover migration, nest metadata, message upsert
  and ordering, drafts, read state, settings, bookmarks, and persistence across
  reopen.

- [x] **Task 2 — Outbox.**
  Store message requests with a 16–128 character printable nonce, attempts, and
  next retry time. Retry with exponential backoff, remove on success, drop
  permanent 4xx failures, and keep the same nonce across retries.

- [x] **Task 3 — Session controller.**
  Add `src/core/session/session_controller.*`: open the cache, save nest
  metadata, own the gateway, persist `message.create`/`update`/`delete`, update
  the nest sequence, acknowledge after the write, clear derived state on
  `resyncRequired`, and flush the outbox when online. Wire the app to the
  controller instead of the raw gateway.

- [x] **Task 4 — Tests and app wiring.**
  Add `test_store` and `test_session`. The session test uses the fake gateway
  and fake HTTP nest: a dispatched message is cached, the ack advances, an
  unknown event advances the sequence, and an enqueued message is POSTed with
  the stored nonce.

- [x] **Task 5 — Verification and hand-off.**
  Run `make check`, `make voice-check`, and `make docs-check`. Update ADR 0005,
  PLAN, architecture, CHANGELOG, README, PROGRESS, and this file. Record the
  session-thread deferral in ADR 0010.

## Acceptance criteria

- The schema is created once and reopening preserves data.
- Messages upsert by `(channel_id, message_id)` and load in time order.
- The outbox survives reopen, respects `next_retry_at`, and reuses its nonce.
- A dispatched message is written before `ack_seq` advances.
- A resume rejection clears cached derived state and emits a resync signal.
- The app starts the session controller after authentication and still shows
  gateway states.
- `make check` is green and `make docs-check` passes.

## Verification

- `make check` — green locally with 17 tests.
- `test_store` — schema/migration, nests, message upsert/order/delete, drafts,
  read state, settings, bookmarks, outbox scheduling, and reopen.
- `test_session` — persisted dispatch and acknowledgement plus outbox POST with
  the stored nonce.
- Live run against a disposable nest: not available in this environment; the
  fake gateway and HTTP nest cover the flows.

## Stop rule

Do not start C08. Update `docs/PROGRESS.md` with a complete hand-off and stop.
