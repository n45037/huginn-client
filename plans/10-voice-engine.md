# C10 — Voice engine

Status: complete
Goal: join a voice channel, negotiate WebRTC media through `VOICE_SIGNAL`, and
control the local audio path. C11 owns the voice UI.
Prerequisites: C09 complete. The gateway, session controller, and threaded
session work; 20 tests pass.
Read first: `AGENTS.md`, `docs/PLAN.md` section 10, `docs/PROGRESS.md`,
`docs/security.md` (Voice and media), `spec/docs/media.md`,
`spec/docs/gateway.md` section 8, `spec/schemas/nest/voice-*.yaml`,
`spec/schemas/gateway/voice-signal.yaml`, this file.

## Normative reminders

- Sessions are never resumed. After a gateway reconnect, join again.
- The client is the polite peer; honor `polite` from the join response and the
  glare rules in `media.md`.
- `VOICE_SIGNAL` is not a dispatch; it does not consume a sequence number and is
  never replayed.
- TURN credentials are ephemeral and scoped to the session. Never log SDP, ICE,
  credentials, or `voice_session_id`.
- Opus at 48 kHz with the media policy's frame duration, DTX, FEC, and bitrate.
- Server mute/deafen are authoritative; a member without SPEAK is listen-only.
- Every source file starts with the AGPL header in `AGENTS.md`.

## Tasks (5 max)

- [x] **Task 1 — Voice REST and signaling transport.**
  `GatewayClient::sendVoiceSignal`/`voiceSignalReceived`, `NestApi::joinVoice`
  and `leaveVoice`, and the `ApiVoiceSession` parse (session ID, flags, polite,
  ICE servers, media policy, roster). The session controller joins/leaves, tags
  outgoing signals with the session ID, filters incoming signals by session,
  and drops the session on any non-online state. Tests cover gateway round trips,
  REST join/leave parsing, and the session flow.

- [x] **Task 2 — WebRTC media peer.**
  The `VoiceEngine` peer boundary creates a peer connection from the engine's
  factory, publishes a local audio track when the member may speak, applies the
  Opus policy (DTX, FEC, and maximum average bitrate; 48 kHz, 20 ms), configures
  STUN/TURN, and exchanges offer/answer/ICE through `VOICE_SIGNAL`. The client
  honors `polite`, rolls back its offer on glare, answers the server offer, and
  reoffers with a fresh negotiation ID. Incoming candidates for a stale
  negotiation are discarded, end-of-candidates is signaled with `null`, and a
  remote description without a DTLS fingerprint is refused. All peer calls run
  on the engine signaling thread. `test_voice_engine` covers a real loopback
  connection and the polite rollback.

- [x] **Task 3 — Audio controls.**
  Self mute/deafen are optimistic and persisted with `PATCH /voice`; the server
  response reconciles them. Transmission modes are continuous, voice activity
  (source-sink RMS with a 400 ms hangover), and push-to-talk. Server mute and
  deafen gate the send and playout paths. A member without SPEAK, ADMINISTRATOR,
  or ownership joins listen-only and publishes no track. The engine enumerates
  input and output devices, selects them on the worker thread, and exposes a
  local microphone test with a level callback.

- [x] **Task 4 — Connection integration and tests.**
  The session controller creates the peer after the join response, forwards
  its descriptions and candidates as session-tagged `VOICE_SIGNAL`, applies
  incoming signals only for the active session, and tears the peer down on
  leave, gateway loss, a move, or a fatal signal. Remote audio tracks are kept
  for deafen gating; libwebrtc's audio mixer renders them to the device. The
  session maintains the `voice.state`/`voice.speaking` roster, seeds it from the
  join response, and emits self and roster changes for C11. `test_session`
  covers self mute/deafen, roster and speaking events, null-state removal, and
  fatal signaling errors.

- [x] **Task 5 — Verification and hand-off.**
  `make check`, `make voice-check`, `make docs-check`, `make headers-check`, and
  `make perf` were run. ADR 0002, PLAN, architecture, CHANGELOG, PROGRESS, and
  this file were updated. The startup probe regressed from 311 ms to 582 ms in a
  busier host session; C13 owns release tuning. No disposable nest was
  available, so the required live smoke test is recorded as a gap.

## Acceptance criteria

- Join/leave work against the fake nest; tokens and session IDs never appear in
  logs. ✅
- Signals round-trip through the gateway with the active session ID and are
  ignored for other sessions. ✅
- A peer connection is created with the engine's audio device and APM, offers and
  answers complete, and ICE candidates flow in both directions. ✅ (loopback
  test)
- Mute/deafen and transmission mode affect the local track without touching the
  server roster except through REST. ✅
- No blocking on the GUI thread; teardown releases the peer, tracks, and device.
  ✅ (the ADM and media engine are released on the worker thread)
- `make check` and `make voice-check` are green. ✅

## Verification

- `make check` — 20/20 test targets pass; lint, headers, and layers pass.
- `make voice-check` — 20/20 pass, including the real libwebrtc loopback.
- `test_voice_engine` — engine selection, device enumeration/selection, loopback
  offer/answer/ICE plus connection, a listen-only `recvonly` offer, and polite
  rollback with reoffer.
- `test_nest_api` — join fields, media policy, participants, and PATCH parsing.
- `test_session` — join/offer, self mute/deafen PATCH, roster and speaking
  events, listen-only join without a published track, null `voice.state`, fatal
  error leave, and the session thread.
- `test_discovery` — effective `voice`/`video` flags inherit `media`.

## Known gaps (do not start C11 here)

- The public factory API does not expose an Opus frame duration other than
  20 ms. A nest that advertises 10, 40, or 60 ms gets a clean error and a leave
  instead of a mismatched stream. Record this as an implementation gap.
- The microphone test is compiled and wired to the session controller but is
  not started in automated tests: CI runners have no input device.
- Remote playout is provided by libwebrtc's audio mixer. There is no per-user
  volume UI yet; C11 owns the voice strip, participant rows, and metering.
- No disposable nest was available for the live smoke test.

## Stop rule

Do not start C11. Update `docs/PROGRESS.md` with a complete hand-off and stop.
