# ADR 0005 — Cache schema and outbox

- Status: Accepted
- Date: 2026-12-10
- Decision owners: Huginn client maintainers

## Context

The client must open fast, survive a gateway drop, and show cached history
before the network answers. The cache is disposable: the nest is authoritative,
and a corrupt or outdated cache must never block a connection. Message sends
must be idempotent across retries so a reconnect cannot duplicate a message.
Private keys and tokens must never be in the cache.

SQLite is already a dependency. It supports WAL, transactions, and a schema
version without a server. The schema must cover rooms, channels, messages,
members, roles, read state, unread counts, the outbox, drafts, settings, and
bookmarks from `docs/PLAN.md` section 8.

## Decision

1. One SQLite database per client at `<data dir>/cache.sqlite`, opened by the
   session controller. Schema version 1 is created in a transaction and
   recorded in `PRAGMA user_version`.
2. WAL, `synchronous = NORMAL`, and foreign keys are enabled. The connection is
   thread-affine and follows ADR 0004's session ownership.
3. Tables: `nests`, `rooms`, `channels`, `messages`, `members`, `roles`,
   `read_states`, `unread_counts`, `outbox`, `drafts`, `settings`, and
   `bookmarks`. Message bodies are canonical JSON plus indexed columns. IDs are
   opaque text; timestamps are RFC 3339 text as received.
4. The outbox is a table, not an in-memory queue. A row carries a stable
   nonce, channel, request JSON, attempts, and the next retry time. Message
   requests use the protocol's 16–128 printable ASCII nonce and resend the same
   bytes on retry. A 2xx removes the row; a permanent 4xx drops it; rate limits
   and 5xx reschedule with exponential backoff.
5. A gateway event is acknowledged only after its cache write commits. The
   nest's `last_seq` is stored with the same transaction boundary in practice
   (two statements, idempotent upsert). A failed write leaves the acknowledgement
   behind so a resume can replay.
6. `READY.resumed` false clears derived rooms, channels, members, roles, and
   messages for the nest and emits a resync signal; the next REST sync repopulates
   them. Resume tokens live in memory only, never in SQLite.
7. Tokens and private keys are never written to the cache. The database file is
   inside the 0700 data directory and the client does not add a second
   encryption layer; the cache only contains public nest data and local drafts.
8. Schema changes add a new version with a forward migration. A cache with an
   unknown future version is closed with an error and the client falls back to
   an empty cache after user-visible logging; it is never migrated downward.

## Consequences

- Startup can show cached history immediately after the session starts.
- The outbox survives a crash and cannot duplicate a message because the nonce
  is stable.
- WAL adds `-wal` and `-shm` files next to the cache; clearing the identity or
  cache must remove all three.
- Drafts and settings are local private data; `clearNestData` keeps global
  settings and drafts, removes nest-derived rows.
- The C07 schema is intentionally conservative. C08/C09 add room/channel and
  message read queries without changing version 1; a future shape change bumps
  the version.

## Alternatives considered

| Alternative | Why not |
|---|---|
| In-memory cache only | No offline history and no crash-safe outbox |
| JSON files per channel | No transactions, harder migrations, slow listing |
| A full ORM | Heavy for the first release and hides SQL behavior |
| Encrypt the cache | A second key hierarchy; the cache holds public data and drafts, not secrets |
| Store tokens in SQLite | Violates the security rules; tokens stay in the keychain/vault |

## References

- `docs/PLAN.md` section 8
- `docs/security.md` — Local data
- `spec/docs/conventions.md` section 10
- ADR 0004 — Threads and the session controller
- ADR 0006 — Keychain with an encrypted-file fallback
