# C06 — Gateway client and connection state

Status: complete
Goal: connect the authenticated session to the gateway, keep it alive, apply
sequenced events in order, resume after a drop with backoff, and reflect the
connection state in the shell.
Prerequisites: C05 complete. Discovery and authentication work; 14 tests pass.
Read first: `AGENTS.md`, `docs/PLAN.md`, `docs/PROGRESS.md`,
`docs/security.md`, `docs/architecture.md`, `spec/docs/gateway.md`,
`spec/docs/errors.md` section 5, `spec/asyncapi/gateway.v1.yaml`, this file.

## Normative reminders

- HELLO → IDENTIFY → READY is the only v1 handshake. Resume is
  `IDENTIFY.d.resume_token`; `READY.d.resumed` false means refetch state.
- The token is sent only in IDENTIFY. Never put it in the URL, subprotocol,
  cookies, handshake headers, or logs.
- Heartbeat acknowledgement defines the resume point. Acknowledge after
  processing, not on receipt. Never send a lower `ack_seq`.
- DISPATCH `seq` is monotonic per user. Ignore duplicates; a gap requires a
  resume reconnect, not blind application.
- Unknown server opcodes and event types are ignored. Unknown client opcodes
  would close with `4000`; the client sends only IDENTIFY, HEARTBEAT, and
  VOICE_SIGNAL.
- Reconnect with exponential backoff and jitter: 1 s to 60 s.
- Never block the GUI thread; QWebSocket is asynchronous.
- Every source file starts with the AGPL header in `AGENTS.md`.

## Tasks (5 max)

- [x] **Task 1 — Gateway protocol client.**
  Add `src/core/gateway/gateway_client.*` over `QWebSocket`: HELLO validation,
  IDENTIFY with version and capabilities, READY parsing, heartbeat
  acknowledgement, DISPATCH sequence gate, close-code handling, and payload
  limits. Never log the access or resume token.

- [x] **Task 2 — Reconnect, resume, and state.**
  Add exponential backoff with jitter, resume-token reuse, fresh-session
  recovery when `READY.resumed` is false, and the connection-state signal
  mapping. Normal close does not reconnect; auth and version failures do not
  loop; heartbeat and rate-limit closes back off.

- [x] **Task 3 — App wiring.**
  Emit the authenticated session from `ConnectService` to the app, start the
  gateway, and render connecting, online, reconnecting, offline, and
  incompatible states in the shell. Keep tokens out of the model layer.

- [x] **Task 4 — Fake gateway tests and ADR 0004.**
  Add an in-process `QWebSocketServer` fake and cover handshake, dispatch order,
  duplicate suppression, heartbeat ack, sequence-gap reconnect, auth close,
  resume token reuse, and an unsupported version. Write ADR 0004 for the
  session thread.

- [x] **Task 5 — Verification and hand-off.**
  Run `make check`, `make voice-check`, and `make docs-check`. Update PLAN,
  architecture, CHANGELOG, README, PROGRESS, and this file.

## Acceptance criteria

- A fake gateway completes HELLO → IDENTIFY → READY and the client enters
  Online.
- Dispatch events arrive in order; duplicates are ignored; a gap triggers a
  reconnect with the resume token.
- Heartbeats are acknowledged after processing, with a non-decreasing
  `ack_seq`.
- 4002/4010 emit an auth rejection and stop reconnecting; 4001 marks the client
  incompatible; 1001 reconnects; 4009 waits at least ten seconds.
- `READY.resumed` false resets the session and emits a resync request.
- The shell shows connecting, online, reconnecting, offline, and incompatible
  states.
- `make check` is green and no protocol-visible behavior changed.

## Verification

- `make check` — green locally with 15 tests.
- `test_gateway` covers handshake, dispatch/duplicate/heartbeat ack, sequence
  gap reconnect, 4002 auth stop, resume token reuse, and unsupported version.
- `make voice-check` — 15 of 15 tests with the media engine.
- The app starts the gateway after authentication; the shell state follows the
  gateway signals.
- Live gateway run against a disposable nest: not available in this
  environment; the fake `QWebSocketServer` covers the v1 flow.

## Stop rule

Do not start C07. Update `docs/PROGRESS.md` with a complete hand-off and stop.
