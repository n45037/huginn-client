# ADR 0013 — Voice control never blocks the session thread

- Status: Accepted
- Date: 2026-12-14
- Decision owners: Huginn client maintainers

## Context

The gateway WebSocket lives on the session thread. Every `VoicePeer` method used
`webrtc::Thread::BlockingCall` on the engine's signaling thread, and `close()`
waited for `PeerConnection::Close()` before returning. A slow or busy libwebrtc
thread therefore stopped the session event loop, and with it gateway reads and
heartbeat acknowledgements. The nest closes a socket when a write exceeds 5 s
(`huginn-nest`, `internal/gateway/session.go`) and logs nothing, so the client
saw unexplained reconnects immediately after voice REST calls.

## Decision

1. `VoicePeer` stays synchronous in shape, but every implementation method posts
   a task to the signaling thread and returns immediately. The session thread
   never calls `BlockingCall` for peer control or teardown.
2. The peer is owned through `std::shared_ptr`. A posted task captures the
   shared reference, so the peer outlives queued work, and `close()` posts the
   final teardown. `close()` is idempotent; work queued after it is ignored via
   an atomic closed flag. Trickled candidates are no longer dropped when the
   negotiation id has moved on: the ufrag in the candidate lets libwebrtc
   reject stale generations, while filtering by our id lost valid candidates
   during a polite glare.
3. `VoiceEngine::createPeer` returns `std::shared_ptr<VoicePeer>`. The engine
   destructor already drains the signaling queue before stopping the threads,
   so a pending close task runs before the factory is released.
4. Gateway lifecycle is observable. `GatewayClient` reports the WebSocket close
   code and reason, reconnect scheduling, resume state, sequence gaps, and
   session-thread stalls above 1 s. The app logs the diagnostics; core carries
   no tokens, SDP, or message bodies.
5. `resyncRequired` fires only for a fresh `READY` (`resumed == false`). A
   resumed session relies on the replay buffer and does not clear the cache.
6. When the gateway drops, the controller remembers the channel and self
   mute/deafen state and rejoins the channel on the next `Online`. An explicit
   leave or a fatal voice error clears the memory. A fresh-connection resync is
   awaited before the rejoin so `SPEAK` is decided from fresh roles.

## Consequences

- A voice operation cannot starve the gateway socket. A stall, if it happens,
  is measured and logged instead of being invisible.
- Reconnects no longer cause a duplicated community fetch: fresh sessions sync
  once, resumed sessions not at all.
- A short gateway blip costs at most one audio gap; the client returns to the
  same channel without user action.
- The shared peer means a late task keeps the object alive briefly after the
  caller drops it. That is bounded by the signaling queue and the engine drain.
- The nest still ends the media session on gateway disconnect and still logs
  nothing. Server-side grace and close logging remain a separate `huginn-nest`
  task.

## Alternatives considered

- **Dedicated voice-control thread with blocking calls.** Solves the symptom
  but adds a third thread and still blocks that thread's queue during
  renegotiation.
- **`QtConcurrent` for every call.** Unordered execution would break SDP and
  candidate ordering.
- **Keep blocking and lengthen the nest write timeout.** Hides a client bug and
  needs a server change for a client-side stall.

## References

- `src/core/voice/webrtc_voice_engine.cpp`
- `src/core/gateway/gateway_client.*`
- `src/core/session/session_controller.*`
- ADR 0004 — Threads and the session controller
- ADR 0011 — Session-thread move
