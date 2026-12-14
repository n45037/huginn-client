# C17 — Non-blocking voice control and reconnect recovery

Status: in progress
Goal: stop the session thread from starving the gateway socket during voice
work, and recover the voice session automatically after a gateway reconnect.
Prerequisites: C16 complete. `ADR 0004`/`ADR 0011` keep the gateway and the
session controller on the session thread; the voice engine owns two libwebrtc
threads.
Read first: `AGENTS.md`, `docs/PLAN.md`, `docs/PROGRESS.md`,
`src/core/voice/webrtc_voice_engine.cpp`, `src/core/voice/voice_engine.h`,
`src/core/session/session_controller.{h,cpp}`,
`src/core/gateway/gateway_client.{h,cpp}`, `tests/integration/fake_gateway.h`,
this file.

## Why

The nest closes a gateway socket when a write exceeds 5 s and logs nothing
(`nest/internal/gateway/session.go:331`). The client blocks its own session
thread, which owns the socket, on every `VoicePeer` call
(`webrtc_voice_engine.cpp:273-361`) and while creating or closing the media
peer. The observed reconnects are 1–2 s apart and follow voice REST calls, not
the 30 s heartbeat.

## Tasks (5 max)

- [ ] **Task 1 — Gateway diagnostics.**
  Track the last close code and reason. Emit `connectionLost(code, reason)` and
  a human-readable `diagnostic(QString)` for close, reconnect scheduling,
  resume state, and session-thread stalls (250 ms tick, report lateness above
  1 s). Forward the signal through `SessionController` and log it from
  `src/app/main.cpp`. Never include tokens or SDP.

- [ ] **Task 2 — Async voice control.**
  Split `WebRtcVoicePeer` into a caller-owned handle and a shared
  `WebRtcVoicePeer::State` that lives on the signaling thread. Every public
  `VoicePeer` method posts a task capturing the shared state; the destructor
  posts the final `close()`. `close()` stays idempotent and later tasks are
  ignored. The session thread must never call `BlockingCall`. Keep the
  `VoicePeer` interface unchanged.

- [ ] **Task 3 — Reconnect recovery.**
  Emit `resyncRequired` only when `READY` is not a resume, and sync once per
  fresh connection. Remember the voice channel and self mute/deafen when the
  gateway drops; on `Online`, rejoin automatically and restore the state.
  Clear the memory on explicit leave, stop, or a fatal voice error. Show a
  status message while rejoining.

- [ ] **Task 4 — Tests.**
  Extend `tests/integration/test_gateway.cpp` for close reporting and
  resume-aware resync. Extend `tests/integration/test_session.cpp` for
  auto-rejoin, restored mute/deafen, one community sync on resume, and explicit
  leave cancelling the restore. Keep `make check` and `make voice-check` green.

- [ ] **Task 5 — Docs and verification.**
  Add ADR 0013, update `docs/architecture.md`, `docs/PLAN.md`,
  `CHANGELOG.md`, and `CLIENT_GUIDE.md` if third-party behavior changes. Run
  `make check`, `make voice-check`, and `make live-test`; record the result and
  the remaining manual audio smoke in `docs/PROGRESS.md`.

## Acceptance criteria

- A `VoicePeer` call never blocks the thread that owns the gateway socket.
- A dropped gateway connection is logged with its close code and reason.
- A resumed session does not clear and re-fetch the community cache.
- After a reconnect the client rejoins the previous voice channel with the
  previous self mute/deafen state, once.
- Explicitly leaving voice while reconnecting does not rejoin later.
- `make check` and `make voice-check` stay green.

## Verification

- Unit/integration: gateway diagnostics, resume resync, session auto-rejoin.
- Live: `make live-test` must stay green. A human audio smoke is still needed
  because CI has no audio device.

## Known gaps

- ICE restart and candidate queueing are C18.
- The nest's silent close path and its policy for slow readers are a separate
  `huginn-nest` session.
- Windows and macOS audio behavior is verified by the owner, not by CI.

## Stop rule

Stop after the C17 boundary. Update `docs/PROGRESS.md` and do not open C18.
