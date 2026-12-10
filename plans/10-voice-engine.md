# C10 — Voice engine

Status: in progress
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
  Add gateway `sendVoiceSignal`/`voiceSignalReceived`, `NestApi::joinVoice` and
  `leaveVoice`, and the `ApiVoiceSession` parse (session ID, flags, polite, ICE
  servers, media policy, roster). The session controller joins/leaves, tags
  outgoing signals with the session ID, filters incoming signals by session,
  and drops the session on any non-online state. Tests cover gateway round trips,
  REST join/leave parsing, and the session flow.

- [ ] **Task 2 — WebRTC media peer (in progress).**
  Done: the `VoiceEngine` peer boundary, local audio source/track, STUN/TURN
  configuration, offer/local description/ICE through `VOICE_SIGNAL`, remote
  offer/answer/ICE handling, negotiation IDs, and teardown on the engine's
  signaling thread. The voice-build session test asserts a real SDP offer.
  Pending: polite-peer rollback, the Opus policy (frame duration, DTX, FEC,
  bitrate), and a remote-answer/loopback negotiation test.

- [ ] **Task 3 — Audio controls.**
  Implement self mute/deafen (track enabled, playout stopped), transmission
  modes (voice activity and push-to-talk gating), server mute/deafen reflection,
  device enumeration/selection, and a microphone test path. Update the REST
  voice state on mute/deafen changes.

- [ ] **Task 4 — Connection integration and tests.**
  Wire the engine into the session controller, forward remote tracks to the
  audio sink, handle media errors (`VOICE_SIGNAL.error`, fatal rules), and add
  fake-gateway signaling tests with the peer. Leave voice on disconnect.

- [ ] **Task 5 — Verification and hand-off.**
  Run `make check`, `make voice-check`, `make perf`, and `make docs-check`.
  Update ADR 0002 if media behavior changed, PLAN, architecture, security,
  CHANGELOG, PROGRESS, and this file.

## Acceptance criteria

- Join/leave work against the fake nest; tokens and session IDs never appear in
  logs.
- Signals round-trip through the gateway with the active session ID and are
  ignored for other sessions.
- A peer connection is created with the engine's audio device and APM, offers and
  answers complete, and ICE candidates flow in both directions.
- Mute/deafen and transmission mode affect the local track without touching the
  server roster except through REST.
- No blocking on the GUI thread; teardown releases the peer, tracks, and device.
- `make check` and `make voice-check` are green.

## Verification

- `make check` — green locally with 20 tests after Task 1.
- Gateway `voiceSignalsRoundTrip` — incoming and outgoing VOICE_SIGNAL.
- `NestApi::joinsAndLeavesVoice` — session fields, polite, ICE servers.
- Session `joinsAndSignalsVoice` — join, session-tagged signaling, leave.
- Peer negotiation, audio controls, and device selection are pending Task 2/3.

## Stop rule

Do not start C11. Update `docs/PROGRESS.md` with a complete hand-off and stop.
