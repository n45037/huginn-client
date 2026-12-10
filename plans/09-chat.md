# C09 — Chat view and composer

Status: complete
Goal: load channel history, render it in a model-driven timeline, send messages
through the outbox, and keep drafts. Move the session controller to its thread
now that the composer intents exist.
Prerequisites: C08 complete. The tree and community sync work; 19 tests pass.
Read first: `AGENTS.md`, `docs/PLAN.md` sections 8–9, `docs/PROGRESS.md`,
`docs/ui-design.md` (Chat line style, Composer), `docs/security.md`,
`docs/architecture.md`, `spec/docs/conventions.md` section 10,
`spec/schemas/nest/message*.yaml`, `spec/openapi/nest.v1.yaml` (Messages),
this file.

## Normative reminders

- Message text is untrusted. Escape it; never render HTML or remote resources.
- The composer respects nest `message_length` and channel slowmode hints.
- Sends are idempotent through the outbox nonce. The UI never generates a new
  nonce on retry.
- History is oldest to newest; cursors are opaque.
- The GUI thread never blocks. The session controller, gateway, HTTP clients,
  and database move to the session thread; UI intents are queued.
- Every source file starts with the AGPL header in `AGENTS.md`.

## Tasks (5 max)

- [x] **Task 1 — Message history.**
  Add `NestApi::fetchMessages` and session-controller `loadChannel`: emit cached
  history first, then fetch the latest page and save it. Parse canonical message
  JSON into `ChatMessage`.

- [x] **Task 2 — Chat model and delegate.**
  Add `src/model/chat_model.*` (time, author, content, edited, pending, failed)
  and `src/ui/chat/chat_delegate.*` (escaped text document, wrapping, timestamps).
  Replace the plain `QTextBrowser` with a `QListView`.

- [x] **Task 3 — Composer and drafts.**
  Enable the composer for a selected text channel; Enter sends (Shift+Enter is a
  newline); Save/load drafts through the cache; clear on send.

- [x] **Task 4 — Channel selection and send wiring.**
  Select a text channel in the tree, set the tab title, load history/draft, and
  route `messageSubmitted` through the outbox. On a successful POST, cache and
  append the returned message. Move the session controller, gateway, HTTP
  clients, and database to a `QThread` with queued intents.

- [x] **Task 5 — Verification and hand-off.**
  Run `make check`, `make voice-check`, and `make docs-check`. Update ADR 0007,
  PLAN, architecture, CHANGELOG, README, PROGRESS, and this file.

## Acceptance criteria

- Cached history appears immediately; a REST sync replaces it in order.
- Messages render with time and author; user text is escaped; edited/pending/
  failed markers are supported by the model and delegate.
- Selecting a text channel opens it, loads its draft, and enables the composer;
  voice channels do not open the composer.
- Enter or Send emits the channel and text; the app queues it through the
  outbox; a successful response caches and appends the message.
- The session controller runs on its own thread; UI connections are queued and
  shutdown stops the socket and closes the database on that thread.
- `make check` is green and `make docs-check` passes.

## Verification

- `make check` — green locally with 20 tests.
- `test_chat_model` — canonical parsing, time text, append/dedupe.
- `test_nest_api` — message paging fields.
- `test_main_window` — composer send/draft signals and the chat model row count;
  baselines regenerated for the timeline.
- Session-thread relocation is exercised by the app start/stop path; a dedicated
  thread lifecycle test remains in C13's hardening list.
- Live run against a disposable nest: not available; the fake nest covers the
  flows.

## Stop rule

Do not start C10. Update `docs/PROGRESS.md` with a complete hand-off and stop.
