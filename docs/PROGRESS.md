# PROGRESS.md — Huginn Client

Updated: 2026-12-14 by OpenCode (C17 voice reconnect)

## Hand-off

- **Last session:** 2026-12-14 — C17 non-blocking voice control and reconnect
  recovery. Voice control no longer blocks the session thread that owns the
  gateway socket, a successful resume no longer clears and refetches the
  community, and the client rejoins the last voice channel after a reconnect.
  All automated checks are green on macOS arm64. The live audio smoke is an
  owner action; this host has no second participant and no Windows audio.
- **Current chunk:** C17 — Non-blocking voice control and reconnect recovery.
  **Status: complete in code; manual audio smoke pending.**
- **Exact next task:** run the manual smoke below on macOS and Windows, record
  the result here, then hand off for the human `v0.1.0` review. C18 (ICE
  restart, candidate queueing, one negotiation in flight) is not started. The
  nest-side close logging and slow-reader policy are a separate
  `huginn-nest` session.
- **C17 implementation:**
  - **Diagnostics.** `GatewayClient` emits `connectionLost(code, reason)` and
    `diagnostic(message)` for closes, reconnect scheduling, the READY resume
    flag, sequence gaps, and session-thread stalls. A 250 ms precise timer
    reports lateness above 1 s. `SessionController::diagnostic` forwards them
    and `src/app/main.cpp` logs each line as `session: ...`. Tokens, SDP, and
    message bodies are never included.
  - **Async media control.** `VoiceEngine::createPeer` returns
    `std::shared_ptr<VoicePeer>`. `WebRtcVoicePeer` is held by a shared
    reference; every public call posts a task to the signaling thread, and
    `close()` posts the teardown. Tasks queued after close are ignored. The
    engine destructor drains the signaling queue before stopping the threads, so
    a pending close runs before the factory is released.
  - **Candidate fix.** Trickled candidates are applied even when the
    negotiation id has moved on. The previous id filter dropped every valid
    candidate during a polite glare once callers stopped blocking; libwebrtc's
    ufrag check now decides staleness.
  - **Resume-aware resync.** `resyncRequired` fires only when
    `READY.resumed == false`. `SessionController` no longer syncs on every
    `Online`; a fresh connection clears the cache once and fetches once, a
    resumed connection fetches nothing.
  - **Voice restore.** When the gateway leaves `Online`, the controller stores
    the channel and self mute/deafen, drops the peer, and emits `voiceLeft`.
    On the next `Online` it waits for an in-flight resync, then performs the
    voice join directly and emits `voiceReconnecting`, which the app shows in
    the status bar. Explicit leave, stop, or a fatal voice error clears the
    stored state. The restore is attempted once.
- **Build/test:** `make check` 27/27 and `make voice-check` 27/27 are green on
  macOS arm64. `make live-test` passed the disposable-nest smoke 3/3 in 5.1 s
  (two identities, token refresh, CRUD, permission denial, voice join, SPEAK
  renegotiation). `make lint` reports 135 source files with the AGPL header and
  clean module boundaries. `make docs-check` passes with 44 Markdown files, 90
  links, 21 guide sections, and protocol `1.0.0-rc.2`.
- **Manual smoke (owner action, not yet run):**
  1. Join a voice channel on the macOS build and on the Windows build.
  2. Force a gateway drop (for example restart the nest's gateway or briefly
     cut the network). The status bar shows `Voice reconnecting…`, the client
     rejoins the same channel, and mute/deafen match the state before the drop.
  3. Confirm the log shows one `session: gateway closed: code=...` line, one
     `session: gateway ready: resumed=...` line, and no repeated
     `session thread stalled` lines during normal use.
  4. With two clients, mute, deafen, and role changes must still reach the
     nest while voice is connected.
  5. Re-run the outstanding C16 Windows hotkey smoke from the previous
     hand-off. Both smokes are owner gates before the `v0.1.0` tag.
- **Known traps:**
  - Do not reintroduce `BlockingCall` on a `VoicePeer` path. It stops gateway
    reads and was the cause of the 1–2 s reconnect loop.
  - `close()` is the only task that runs after the closed flag is set; all
    other posts are dropped. Keep it that way or teardown races return.
  - The peer must be closed before the engine is released; the engine's
    blocking factory release is what drains the final close task.
  - `communityResyncing_` defers the voice restore. Do not remove the guard or
    a fresh reconnect can decide `SPEAK` from an empty role snapshot.
  - A resume never emits `resyncRequired`. Tests that expect a community fetch
    after every reconnect are wrong for this contract.
  - The nest still ends the media session when the gateway socket closes and
    still logs no close line. The client sees an abnormal close (code 0) in
    that case.
- **Open questions / protocol gaps:** none. The candidate and reconnect
  behavior is client-local; the pinned spec is unchanged.

## Previous hand-off (C15, before C16)

Kept for history. The C16 hand-off above supersedes the status lines in this section.

- **Last session:** 2026-12-14 — C15 live verification. Added an automated
  `make live-test` harness that boots a disposable local nest with 8-second
  access tokens, registers two identities, exercises token refresh, room /
  channel / role CRUD, permission denial, voice join, operator role assignment,
  and the `SPEAK` renegotiation without a rejoin. The short-lived-token refresh
  timer now refreshes at half a sub-two-minute token lifetime instead of
  hot-looping. All checks are green and C15 is complete.
- **Previous session:** 2026-12-11 — C15 session continuity and community
  management. Access tokens now refresh before expiry and after a gateway auth
  rejection, the member directory and roles stay live from gateway events, the
  member list is a foldable third pane, voice re-evaluates `SPEAK` without a
  rejoin, and rooms/channels/roles can be managed from the client.
- **Previous session:** 2026-12-11 — post-C14 Windows packaging fix: the package
  now copies vcpkg's dynamic runtime DLLs into the Windows archive. The previous
  archive omitted `libsodium.dll` and the WebRTC dependencies, so the staged exe
  could not start and packaging exited 127.
- **Previous session:** 2026-12-11 — post-C14 bookmark lifetime fix: the local
  cache is reopened on demand for bookmark reads and removals, so saved nests
  stay visible after a disconnect or an app restart without a connection.
- **Earlier sessions:** 2026-12-11 — post-C14 gateway heartbeat fix; C14 client
  guide and release readiness. The C++/Qt guide, ADR 0009, and the 0.1.0
  checklist are complete.
- **Current chunk:** C15 — Session continuity and community management.
  **Status: complete; live smoke passed 2026-12-14.**
- **Exact next task:** hand off for the human `v0.1.0` release review and tag.
  Do not start a C16 chunk. The release is ready; tagging is an owner action.
- **Next:** 0.1.0 release review and tag.
- **C15 implementation:**
  - **Token lifecycle.** `SessionController` schedules a refresh one minute
    before `access_expires_at`, or at half the lifetime when the token expires
    within two minutes, serializes concurrent refreshes, retries a REST request
    once after `401 token_expired`, and emits `tokensRefreshed`; the app writes
    the rotated pair through `NestAuth::secretNameFor` +
    `serializeTokenPairJson`. `GatewayClient::updateTokens` and the auth-rejected
    path refresh and re-identify on a fresh socket. The refresh token rotates, so
    only one refresh may be in flight.
  - **Live community.** `member.add`, `member.update`, `member.remove`,
    `role.create`, `role.update`, `role.delete`, and `presence.update` update the
    in-memory community and the SQLite cache; presence is merged and never
    stored. A full sync also prunes cached rooms, channels, members, and roles
    that disappeared while the client was offline. `MemberListModel` groups
    owner/online/offline, uses the highest positioned role color, and shows voice
    channel and mute state. The new third pane toggles from the View menu, a
    toolbar action, and `Ctrl/Cmd+Shift+M`; visibility and width persist in
    `QSettings`. Mute moved to `Ctrl/Cmd+Shift+U`.
  - **Voice.** `joinVoice` refreshes a stale community before the first peer, the
    join retries `401` once, and `VoiceEngine::setCanSpeak` attaches or detaches
    the microphone track and re-offers when the effective `SPEAK` changes.
    `SPEAK` is fail-closed while the member snapshot is unknown, and
    `channel_tree_model` resolves participant names from the member directory
    instead of showing raw user IDs.
  - **Management.** `CommunityDialog` has Rooms, Channels, and Roles tabs.
    Channels support `text`, `voice`, and `video` (custom types preserved), name,
    topic, position, NSFW, and slowmode. The Nest menu exposes Manage community
    only when the local owner/`ADMINISTRATOR`/`MANAGE_CHANNELS`/`MANAGE_ROLES`
    resolution allows it; the nest still authorizes every mutation. Role CRUD is
    now documented in `CLIENT_GUIDE.md` section 8.
  - **Status bar.** The online count now comes from the loaded member directory
    and refreshes on presence changes instead of staying at zero.
  - **Tests.** Added `test_member_list_model`, `test_community_dialog`, session
    coverage for token refresh/re-identify, member/role/presence dispatch, CRUD
    request bodies and permission denial, and a main-window member-pane test.
    Screenshot baselines were regenerated. Added `test_live_nest` and
    `scripts/live_test.sh`; `make live-test` boots a disposable nest with
    8-second access tokens and runs the end-to-end smoke.
- **Build/test:** `make lint` (123 source files), `make check` (26/26), and
  `make voice-check` (26/26) are green on macOS arm64. `make live-test` passed
  the disposable-nest smoke 3/3 in 5.4 s. `make docs-check` passes with 40
  Markdown files, 88 links, 21 guide sections, and protocol `1.0.0-rc.2` pinned.
- **Live smoke passed:** `make live-test` built `test_live_nest` with
  `HUGINN_VOICE=ON`, booted a local nest on an ephemeral loopback port with
  `access_token_ttl = "8s"`, and ran two generated identities. It verified:
  the rotated token pair was persisted and parseable; an owner created a room,
  a voice channel, and a role; the channel was renamed and slowmode changed; a
  second member was denied room management and voice join; the operator CLI
  granted `CONNECT`; the member reconnected and joined; the owner added `SPEAK`
  and the member renegotiated without leaving (a fresh offer/answer signal
  arrived); and cleanup deleted the test role, channel, and room. Nest log:
  `build/live/nest.log`. The test asserts signaling, not audible audio; the
  media path was already confirmed manually between two machines.
- **Known traps:**
  - `member.remove` is applied and deletes the cached row, but the pinned spec
    notes the nest may not produce it yet; do not treat its absence as a client
    bug.
  - Presence defaults to `offline` for members with no event and is intentionally
    not persisted; the member pane can show everyone offline until presence
    events arrive after a full resync.
  - The action shortcut uses Qt's `CTRL` constant, which maps to Command on
    macOS. Mute is now `Ctrl/Cmd+Shift+U`; the shortcut help lists both.
  - `CommunityDialog` edits the decimal permission bitfield as text. Invalid
    input becomes `0`; the nest re-checks every value.
  - Role hierarchy and the default `@everyone` role are enforced by the nest.
    The dialog disables save/delete for `@everyone` and surfaces the server
    error otherwise.
  - Management requires a started session. `stop()` emits a disabled permission
    state, the actions reject a mutation after disconnect, and the app closes the
    dialog on disconnect or a fatal offline state.
  - The community dialog ignores community updates that do not change rooms,
    channels, or roles, so presence and member events cannot overwrite an
    in-progress edit.
  - `make live-test` needs `../nest/bin/nest` (build it with `make build` in
    the nest repository) and wipes `build/live` on every run. Its 8-second
    access tokens refresh several times during the smoke by design; that is the
    short-lifetime path, not a loop bug.
- **Previous release state:** release run `48787286972` is green on all three
  platforms. The Windows artifact is
  `huginn-client-0.1.0-windows-x86_64.zip`, 61 MB, 85 files, SHA-256
  `6d935d83f449088443446795abdb83ef3315adb4527c30c46826d1e4b7436da6`. It
  includes the vcpkg runtime DLLs, Qt DLLs/plugins, `vc_redist.x64.exe`, and the
  voice-enabled release binary; the staged `--version` check passed.
- **Bookmark fix:** `SessionController::ensureCacheOpen()` reopens
  `cache.sqlite` for local-only bookmark reads and removals. Previously
  `stop()` closed the database and `requestBookmarks()` returned an empty list,
  so a saved nest disappeared from Bookmarks after disconnect. The
  `bookmarksRoundTrip` test now verifies reading and removing bookmarks after
  `stop()`.
- **Heartbeat fix:** `GatewayClient` now answers every server `HEARTBEAT`,
  including when `last_seq` has not advanced. The ack carries
  `acknowledgedSequence_`, not `lastSequence_`, and the client never sends two
  `HEARTBEAT` frames less than one second apart. This fixes the idle 40-second
  disconnect/reconnect cycle and the burst `4009` path. Three gateway tests
  cover the idle ack, unpersisted dispatch, and ack pacing.
- **Live smoke:** a throwaway identity connected the real `GatewayClient` to the
  disposable `huginn-test` nest at `http://localhost:8080`, stayed idle for 95
  seconds, and reported one `online` transition and zero reconnects. The nest
  with default `30s`/`10s` heartbeat policy logged exactly one `/gateway/v1`
  connection (`101`) for the run.
- **Build/test:** `make check` is green locally on macOS arm64:
  - `make lint`: headers (113 source files), layers, and clang-format pass.
  - `make test`: 24 of 24 Qt Test targets pass, including the chat model,
    tree model, nest API, store, session, gateway, discovery, auth, flock,
    identity, vault, preferences, onboarding, connect, settings, bookmarks,
    voice audio, and widget tests. `test_gateway` includes the heartbeat
    regressions and `test_session` covers bookmarks after disconnect.
  - `make docs-check`: 39 Markdown files, 88 links, 21 guide sections, protocol
    `1.0.0-rc.2` pinned.
  - `make perf`: startup median 111 ms over five runs (dev Debug, offscreen);
    the release binary measures 110 ms. The offscreen `Sans Serif` alias cost
    was removed. The probe measures the shell first frame before the identity
    keychain read and service setup.
  - `./build/dev/huginn-client --version` prints client 0.1.0, Qt 6.12.1, and
    protocol 1.0.0-rc.2.
- **Package:** `make package` builds a release with voice and produces
  `dist/huginn-client-0.1.0-macos-arm64.zip`, about 33 MB compressed and 83 MB
  uncompressed. `plutil -lint`, `codesign --verify --deep --strict`,
  `--version`, and the SHA-256 checksum pass. The archive has only
  `libqsqlite` from the SQL drivers and is ad-hoc signed.
- **Voice build:** `make voice-check` passes 24 of 24 tests, including the real
  libwebrtc loopback and polite-rollback tests and the session voice tests. The
  engine creates the Core Audio device, enumerates it, and tears it down on its
  worker thread.
- **Voice build numbers (macOS arm64, Apple M1 Max):**
  - Cold dependency graph: about 8 min (3.8 min for the other 12 ports, 4.1 min
    for webrtc, 0.3 min for pffft/GN/Ninja). Includes downloads and both debug
    and release configurations.
  - Warm configure from the vcpkg binary cache: 7.8 s wall; 22 packages restored
    in 3.7 s.
  - `libwebrtc.a`: 15 MB release, 449 MB debug. Installed debug+release manifest
    tree: 640 MB.
  - `huginn-client` with voice: 76 MB debug; 23 MB release, 19 MB stripped.
- **Final CI:** run
  [48768583906](https://github.com/n45037/huginn-client/actions/runs/48768583906)
  is green on macOS, Linux, and Windows, plus documentation and the protocol
  contract, for the C13/C14 tree. The voice-spike job remains manual and was
  skipped; the voice build is green locally (24/24).
- **C11 CI:** run
  [48757045970](https://github.com/n45037/huginn-client/actions/runs/48757045970)
  is green on macOS, Linux, and Windows, plus documentation and the protocol
  contract. The voice-spike job is manual and was skipped.
- **CI:** C01 was green for commit `01b70c6` (run
  [48610762991](https://github.com/n45037/huginn-client/actions/runs/48610762991)).
  The C02 push run
  [48622140883](https://github.com/n45037/huginn-client/actions/runs/48622140883)
  is green on macOS, Linux, and Windows.
- The C03 and C04 push runs are green on all three platforms, including the
  qtkeychain 0.18.0 build and `libsecret-1-dev` on Linux. The C05 push run
  [48647198980](https://github.com/n45037/huginn-client/actions/runs/48647198980)
  is green on macOS, Linux, and Windows with 14 tests. The C06 push run
  [48652433323](https://github.com/n45037/huginn-client/actions/runs/48652433323)
  is green with 15 tests. The C07 push run
  [48656059331](https://github.com/n45037/huginn-client/actions/runs/48656059331)
  is green with 17 tests.
- **Voice-spike CI:** the manual run
  [48643630296](https://github.com/n45037/huginn-client/actions/runs/48643630296)
  is green on Ubuntu, macOS, and Windows. The run conclusion is failure only
  because earlier check jobs in the same dispatch were cancelled; the three
  voice-spike jobs all succeeded.
  - Ubuntu x64: cold configure and dependencies 1494 s, app build 52 s, warm
    configure 7 s, 10/10 tests; installed tree 1.1 GB, `libwebrtc.a` 27 MB
    release / 764 MB debug.
  - macOS arm64: cold 768 s, build 12 s, warm 8 s, 10/10 tests; installed tree
    636 MB, `libwebrtc.a` 15 MB release / 446 MB debug.
  - Fixes that made this pass: `libltdl-dev` on Linux, ALSA-only (the PulseAudio
    ADM aborted on a headless runner), and the filesystem vcpkg binary cache
    (`run-vcpkg` had exported `VCPKG_BINARY_SOURCES=clear;x-gha`).
  - Windows x64: cold configure and dependencies 3456 s, app build 68 s, warm
    56 s, 10/10 tests; `webrtc.lib` 75 MB release / 666 MB debug. The installed
    tree reports 6.4 GB because Windows keeps vcpkg build and package staging
    inside `vcpkg_installed`; it is not comparable with the installed-only
    numbers.
- **Git:** C02 is committed and pushed. The repository is public at
  `n45037/huginn-client`.

### What works

- **Build:** CMake 3.25 project with Qt 6.12.1 and vcpkg manifest mode,
  C++20, warnings as errors, and `CMakePresets.json` for dev/test/release.
  `make dev`, `build`, `test`, `lint`, `check`, `voice-check`, `docs-check`,
  `headers-check`, `sync-spec`, and `spec-check` work.
- **Toolchain:** `scripts/bootstrap.sh` installs Qt 6.12.1 with aqtinstall and
  vcpkg at the pinned baseline. `scripts/sync-spec.sh` re-vendors the protocol
  snapshot and records its version and manifest hash.
- **Application:** `QApplication` startup, `--version` and `--help` before GUI
  startup, unknown-option rejection, theme selection from config, and the
  static shell. The shell has the Huginn/Connection/Nest/Tools/Help menus, the
  Connect/Bookmarks/nest/mute/deafen/Settings toolbar, the tree and chat split,
  tabs, composer, voice strip, and the status bar. Disconnected controls are
  disabled with explanations.
- **Identity:** `src/core/identity/*` generates a 32-byte seed, derives an
  Ed25519 key pair with libsodium, encodes and validates a 24-word BIP39
  phrase, signs arbitrary bytes, and zeroizes secrets. The public key is raw
  32-byte base64url without padding.
- **Secure storage:** qtkeychain 0.18.0 is the default store. The encrypted
  vault uses Argon2id (interactive), XChaCha20-Poly1305, a fresh nonce per
  write, an authenticated magic header and salt, atomic replacement, and 0600
  permissions. `HUGINN_KEY_STORE=file` selects the vault.
- **Onboarding:** first run offers create or restore. Create shows the phrase
  once, requires a written-down confirmation and words 5, 13, and 21, then
  persists. Restore validates the phrase before saving. Cancel exits without
  writing. Tools/Identity shows only the public key.
- **HTTP and discovery:** `src/core/api` uses `QNetworkAccessManager` with
  HTTPS-only (loopback HTTP for tests), no redirects, a 15 s timeout, a 1 MiB
  response cap, and a typed `ApiError` that never keeps the body. Discovery
  enforces same-origin API and gateway URLs and chooses REST v1 / gateway 1.
- **Authentication:** challenge, verify, register, refresh, and logout over the
  exact canonical bytes `HUGINN-AUTH-V1\n<nest_id>\n<challenge>`. Token pairs
  are stored in the secure store under `session.<hash>` bound to the public key
  and origin. Logout clears them regardless of the server response.
- **Directory:** flock well-known validation and `/api/v1/nests` search with
  query, limit, delisted filtering, and typed results. Direct nest addresses
  work with zero flocks configured.
- **Connect dialog:** address, username for new accounts, invite code, progress,
  errors, and directory results. The app owns the service; the dialog drives it
  through `model::ConnectionService` and never touches the network itself.
- **Gateway:** `src/core/gateway` implements the v1 lifecycle. HELLO values
  are read per connection; IDENTIFY carries the token, version `1`, and
  `media.v1`; READY resets the sequence and heartbeat state; DISPATCH applies
  only `expected` sequence values; duplicates are ignored and a gap closes and
  reconnects with the resume token. Heartbeats carry a non-decreasing `ack_seq`
  after processing. Backoff starts at 1 s, doubles to 60 s, and adds ±20%
  jitter.
- **Close handling:** 1000 stops; 1001/4004/4008/4011 reconnect; 4009 waits at
  least 10 s; 4001 marks incompatible; 4002/4010 emit an auth rejection; 4003
  is fatal; unknown 4xxx is non-retryable.
- **Connection state:** the app starts the gateway after authentication and
  maps its signals to the shell. `READY.resumed` false emits a resync request
  for C07; the gateway never resets the UI state by itself.
- **Cache:** `src/core/store/database.*` opens `<data dir>/cache.sqlite` with
  WAL, foreign keys, and schema version 1. Messages upsert by
  `(channel_id, message_id)`; drafts, read states, settings, bookmarks, and the
  outbox are local. Tokens never enter SQLite.
- **Session controller:** `src/core/session/session_controller.*` owns the
  cache and gateway. It persists `message.create`/`update`/`delete` before
  `ack_seq` advances, stores the nest sequence, clears derived data and emits
  `resyncRequired` when a resume is rejected, and flushes the outbox with
  stable nonces when online.
- **Community:** `src/core/api/nest_api.*` fetches rooms, channels, members, and
  roles with cursor paging. The session controller caches them, loads the cache
  before the socket, and applies `room.*` and `channel.*` events in memory and
  in SQLite.
- **Session continuity:** access tokens refresh one minute before expiry through
  one in-flight request. A `401 token_expired` retries once, a gateway auth
  rejection refreshes and re-identifies on a new socket, and the rotated pair is
  written back to the secure store.
- **Live directory:** `member.*`, `role.*`, and `presence.update` update the
  in-memory community and the cache (presence is never stored). The member pane
  groups the owner, online, and offline members, colors names by role, and shows
  voice status. It persists visibility and width and toggles from the View menu,
  toolbar, and `Ctrl/Cmd+Shift+M`; mute moved to `Ctrl/Cmd+Shift+U`.
- **Community management:** the Nest menu opens a Rooms/Channels/Roles dialog
  when the local owner or effective `MANAGE_CHANNELS`/`MANAGE_ROLES` resolution
  allows it. Channels cover text, voice, and video plus name, topic, position,
  NSFW, and slowmode. The nest authorizes every request.
- **Speak gating:** a voice join refreshes a stale community first, and the media
  peer attaches or detaches the microphone track when `SPEAK` changes, with a
  fresh offer. No leave/rejoin is needed.
- **Tree:** `src/model/channel_tree_model.*` builds rooms → channels in position
  order with unread, mention, topic, and kind roles; `src/ui/tree` draws the
  two-line rows. The shell uses a `QTreeView`, not a `QTreeWidget`.
- **Chat:** `NestApi::fetchMessages` and `SessionController::loadChannel` emit
  cached history first, then fetch the latest page and save it. `ChatModel` and
  `ChatDelegate` render time, author, escaped content, edited/pending/failed
  markers. Selecting a text channel opens it, loads its draft, and enables the
  composer; Enter or Send queues the message through the outbox. A successful
  POST caches and appends the returned message.
- **Threads:** the session controller, gateway, HTTP clients, and SQLite run on
  a dedicated `QThread`; UI intents and results are queued. Shutdown stops the
  socket and closes the database on that thread.
- **Disconnect:** Connection → Disconnect (Ctrl/Cmd+D) and the toolbar action
  are enabled whenever a connection is active, stop the gateway/session, clear
  the community/timeline/composer, and return to the welcome page. The stored
  identity and token pair are kept so the next Connect verifies normally.
- **Voice transport:** `NestApi::joinVoice`/`leaveVoice`/`updateVoice` parse the
  session, polite flag, ICE servers, media policy, and roster. The gateway
  forwards `VOICE_SIGNAL` with the active session ID; incoming signals for
  another session are ignored. Any non-online gateway state drops the local
  voice state because sessions are never resumed.
- **Voice media:** the libwebrtc peer publishes a local Opus track when the
  member may speak, applies the policy's DTX/FEC/bitrate to the offer, configures
  STUN/TURN, and exchanges offer/answer/ICE. It honors `polite`, rolls back on
  glare, reoffers with a fresh negotiation ID, refuses a remote description
  without a DTLS fingerprint, and discards stale candidates. A loopback test
  reaches `connected` in both directions.
- **Audio controls:** self mute/deafen are optimistic and persisted with
  `PATCH /voice`; the peer gates the local track and remote playout. Continuous,
  voice-activity (RMS plus 400 ms hangover), and push-to-talk modes are wired.
  Server mute/deafen and listen-only membership are honored. The engine
  enumerates and selects input/output devices and exposes a microphone test.
- **Voice roster:** the session seeds the join response and keeps a roster for
  every channel. `voice.state` and `voice.speaking` update the matching roster
  and emit `voiceRosterChanged(channelId, roster)`, `voiceSpeakingChanged`, and
  `selfVoiceStateChanged`. A fatal `VOICE_SIGNAL.error` leaves and deletes the
  session.
- **Release:** `scripts/package.sh`, `make package`, and
  `.github/workflows/release.yml` build, deploy, checksum, and draft a release.
  ADR 0008 records unsigned builds (ad-hoc on macOS) and manual updates.
  `docs/release.md` has the full gate and rollback process.
- **Settings and preferences:** the Settings dialog has Appearance,
  Notifications, Voice, Identity, and About pages. Theme changes apply
  immediately. Theme and notification choices live in the platform `QSettings`
  store and survive a restart without a nest connection.
- **Bookmarks:** a successful session start upserts a bookmark. The Bookmarks
  dialog lists saved nests, removes them, and reconnects through the prefilled
  Connect dialog. The toolbar and Connection menu actions are live.
- **Notifications and unread:** `Message.mentions` and `mention_everyone` are
  parsed and marked against the self user. Messages outside the active channel
  increment the tree unread count and clear when the channel opens. A
  best-effort system-tray notification fires only for enabled, non-self,
  inactive-channel messages and honors mentions-only.
- **Voice UI:** the channel tree nests participants under voice channels with a
  speaking dot and mute/deaf badges. Clicking a voice channel joins it; the
  voice strip shows the channel and count with mute, deafen, push-to-talk,
  level, and leave controls. Toolbar and menu actions mirror the state, and
  hold-to-talk works with Ctrl/Cmd+Space. The audio dialog selects input and
  output devices, transmission mode, and a microphone test. The transmission
  mode and device GUIDs persist in the local settings table. The peer and the
  WebRTC engine are released when the gateway stops, so a disconnected client
  holds no audio device.
- **Design system:** `src/ui/theme.*` holds the light and dark tokens, the
  palette roles, a small style sheet, the Fusion style, and the per-platform UI
  font. `HUGINN_THEME` and `[ui] theme` select the theme.
- **Static states:** disconnected welcome, connecting, reconnecting, offline,
  incompatible, and online. `src/model/shell_state.h` is a plain snapshot the
  test and the future session controller populate; widgets never fetch.
- **Widget tests:** `test_main_window` checks the disconnected, connected, and
  reconnecting states and compares `QWidget::grab()` against per-platform
  baselines. macOS baselines are committed; missing platforms skip. CI uploads
  mismatched screenshots.
- **Performance:** `scripts/perf.sh` measures `--startup-probe` five times and
  prints the median; the first baseline is in `docs/performance.md`.
- **Configuration:** `config.toml` with `[logging]`, `[ui]`, `[security]`,
  `[discovery]`, and `[notifications]`, plus `HUGINN_CONFIG`,
  `HUGINN_DATA_DIR`, `HUGINN_LOG_FILTER`, `HUGINN_THEME`, `HUGINN_KEY_STORE`,
  and `HUGINN_FLOCKS` overrides. Invalid values fall back safely with a warning;
  flock URLs are validated (HTTPS, or HTTP on loopback only, no userinfo,
  query, fragment, or path).
- **Logging:** stderr handler with debug/info/warning/critical filtering and
  redaction of bearer tokens, token fields, challenges, signatures, passwords,
  and token query parameters.
- **Crash log:** `crash.log` in the data directory records the time, client
  version, and signal; it does not dump the environment or configuration.
  Installed for SIGSEGV, SIGABRT, SIGBUS, SIGFPE, and SIGILL on POSIX, and for
  the Windows unhandled-exception filter.
- **Paths:** platform config and data locations with `HUGINN_*` overrides; the
  data directory is created owner-only on Unix.
- **Voice boundary:** `VoiceEngine` interface with two build-time engines. The
  default null engine reports itself unavailable. `HUGINN_VOICE=ON` compiles
  `WebRtcVoiceEngine`, which owns a `webrtc::PeerConnectionFactoryInterface`
  built with `EnableMediaWithDefaults` and reports `webrtc`.
- **Voice build:** the vcpkg `voice` feature adds the pinned `webrtc` port
  (2026-03-17#1) plus `alsa`/`pulseaudio` on Linux. `ports/pffft` serves the
  pffft copy WebRTC builds because the upstream Bitbucket workspace was
  deactivated (HTTP 410). The port exports `unofficial::webrtc::webrtc`,
  `CHROMIUM`, `WEBRTC_INCLUDE_INTERNAL_AUDIO_DEVICE`, and the framework link
  flags; the archive contains AEC/NS/AGC, Opus, and pffft.
- **Tooling:** `make build` exports `build/dev/compile_commands.json`; the
  committed `.clangd` points clangd at it. `make tidy` uses the committed
  `.clang-tidy` and is skipped when clang-tidy is missing.
- **Checks:** `scripts/check_headers.py`, `check_layers.py`, and
  `check_docs.py`, with the module boundary enforced and 113 source files
  carrying the AGPL header.
- **Tests:** build info, config/defaults/TOML/overrides/validation, log
  redaction, crash report formatting, voice engine selection/creation, and the
  widget shell with screenshot baselines.
- **Client guide:** `CLIENT_GUIDE.md` describes the protocol independently and
  maps the reference implementation to real `src/`, `tests/`, `scripts/`, and
  `.github/` paths. Non-goals are explicit; ADR 0009 records the maintenance
  rule. The quickstart, MVP walkthrough, common mistakes, glossary, and AI
  usage sections remain.
- **Documents:** ADR 0001 (Qt 6 Widgets and LGPL), ADR 0002 (libwebrtc through
  vcpkg), and ADR 0003 (CMake, vcpkg, pinned Qt) accepted. PLAN, architecture,
  README, CHANGELOG, notices, release notes, and this hand-off updated.

### What is stubbed or broken

- **libwebrtc log sink is temporary.** The engine sets `LS_WARNING` on the
  global WebRTC logger. Route WebRTC logs through the client sink with redaction
  in a later release instead of changing the global level globally.
- **Opus frame duration is fixed at 20 ms.** The public modular factory API does
  not expose `AudioEncoderOpus` frame length. The session rejects a join whose
  media policy requires 10, 40, or 60 ms with a clear error and a leave. A
  future libwebrtc port or a custom encoder factory can remove this gap.
- **The microphone test is not exercised with a real device in CI.** The dialog
  and signal path are tested with a fake device list; the audio device module
  path is only compiled. Headless runners have no input device.
- **Per-user volume is not implemented.** It needs a track-to-user mapping the
  protocol does not define. Do not infer it from RTP or invent track IDs; the
  gap is recorded for a protocol change.
- **Unread counts are session-local.** They come from dispatch events and clear
  when a channel opens; `read_states` is stored but a full read/unread
  synchronization with the nest is later polish.
- **Notification click only activates the window.** It cannot open the channel
  or reply; no protocol field defines a notification action.
- **Listen-only uses role permissions without channel overwrites.** The cached
  community state carries members and roles but no overwrite rows, so the
  SPEAK check and the owner/ADMIN bypass use the nest-wide baseline. The server
  remains authoritative; a wrong local decision can only publish a track the
  server drops or join listen-only when an overwrite would allow speaking. Add
  overwrites with the member/role UI work.
- **Linux and Windows voice builds are unverified.** The manual `voice-spike`
  workflow needs its first successful run. Linux needs `nasm`,
  `libasound2-dev` and `libltdl-dev`; macOS needs `nasm`;
  Windows gets `nasm` from vcpkg. The first Linux attempt failed on `libxcrypt`
  before the workflow installed `libltdl-dev`.
- **One text channel at a time.** The tabs are still the server/channel pair;
  per-channel tabs arrive with the chat polish. No message edit/delete, pagination
  beyond the latest page, or unread marker yet.
- **Session-thread lifecycle has no dedicated long-running test.** The app
  start/stop path and `test_session`'s thread case exercise it; a later chunk
  can add a stress/reconnect test.
- **Reconnect state is in memory only.** Resume tokens and the last sequence
  are lost on restart, so a restart always starts a fresh gateway session.
- **The live suite covers one disposable nest, not a flock.** `make live-test`
  boots a local nest and covers auth, refresh, community CRUD, permissions, and
  voice signaling. Directory search still relies on in-process flock fakes; add
  a disposable flock when the harness grows one.
- **The vault is not unlockable without its passphrase.** There is no reset; the
  recovery phrase is the only backup.
- **Keychain sync and reset policy are not implemented.** Losing the keychain
  entry while the vault has none means onboarding again; a later release adds reset.
- **Linux and Windows screenshot baselines are missing.** The widget test skips
  the comparison there; run it with `HUGINN_UPDATE_BASELINES=1` on those
  platforms and commit the images.
- **No release tag exists.** The tree is ready for `v0.1.0`, but tagging is a
  human release action; the release workflow creates a draft for review.
- **Linux and Windows archives are unverified locally.** The release workflow
  builds and packages them; the first tag run must verify the deploy tools and
  clean-profile launch.
- **Config is read-only.** Saved settings and drafts arrive with the store.
- **Company name and domain:** `Huginn` / `huginn.dev` are placeholders in
  `main.cpp` and `paths`. Confirm before release so data paths do not move.
- **Qt module set:** Qt 6.12.1 base includes Qt Svg and a large QML tree that
  is not linked. Packaging must copy only the used shared libraries.

### Traps and environment quirks

- **Qt is not a system package.** `QTDIR` must point at
  `~/.huginn/qt/6.12.1/macos` (or `gcc_64` on Linux, `msvc2022_64` on Windows).
  The Makefile and presets default to the `~/.huginn/qt` layout.
- **vcpkg lives in `external/vcpkg`.** It is gitignored. CMake triggers
  `vcpkg install` at configure time; the first configure is slow.
- **libsodium needs autoconf, autoconf-archive, automake, and libtool on
  macOS/Linux.** Install them before the first configure or the port fails:
  `brew install autoconf autoconf-archive automake libtool` on macOS,
  `apt install autoconf autoconf-archive automake libtool` on Debian/Ubuntu.
- **The `webrtc` port needs `nasm`.** It does not acquire it automatically on
  macOS or Linux. `brew install nasm` / `apt install nasm`. Without it the port
  stops with "Could not find nasm" after fetching webrtc.
- **Linux voice needs ALSA headers only.** `apt install libasound2-dev`. The
  port's `pulseaudio` feature is deliberately off: its ADM aborts on a headless
  runner before opening a device. PulseAudio and PipeWire are reached through
  the ALSA plugin.
- **The upstream `pffft` download is dead.** `bitbucket.org/jpommier/pffft`
  returns HTTP 410 because the workspace was deactivated in December 2026. The
  project overlay `ports/pffft` serves the Chromium third_party copy at the
  revision the webrtc port pins, by downloading stable Gitiles blobs and
  decoding them with `${PYTHON3}`. Do not switch to Gitiles `+archive`
  tarballs: they are regenerated per request and have no stable SHA-512. Remove
  the overlay only when a newer vcpkg baseline fixes the port.
- **The overlay and manifest feature are set from CMake.** `CMakeLists.txt`
  sets `VCPKG_OVERLAY_PORTS` and appends `voice` to `VCPKG_MANIFEST_FEATURES`
  before `project()`. Do not move these after `project()` or vcpkg ignores
  them. Do not remove `alsa`/`pulseaudio` from the `webrtc` features in
  `vcpkg.json`; they are inert on macOS/Windows and required on Linux.
- **The voice build is expensive and large.** vcpkg builds debug and release;
  `libwebrtc.a` is 449 MB debug and 15 MB release, and the installed manifest
  tree is 640 MB. The binary cache makes a fresh configure take seconds. Never
  commit `build/`, `external/`, or `vcpkg_installed`.
- **WebRTC logging is chatty at info level.** The engine sets
  `webrtc::LS_WARNING` globally; SDP bodies, candidates, and credentials are not
  emitted at that level, but a dedicated log sink with redaction is still a
  follow-up.
- **The ADM belongs to the worker thread.** Create, enumerate, select, and
  release the `AudioDeviceModule` only on the engine worker thread. Releasing it
  from the session thread trips `AudioDeviceBuffer`'s `main_thread_checker_`
  and aborts the process.
- **Release the factory on the signaling thread, then drain the worker.** The
  media engine posts its destruction to the worker; stopping the worker with
  that task pending destroys the audio buffer on the wrong thread. The engine
  destructor blocks on the signaling thread, then on the worker.
- **Use `IceCandidate::ToString()` for the wire candidate.** `candidate()
  .ToString()` returns Chrome's internal `Cand[...]` form, which the nest cannot
  parse. The wire form is `candidate:...`.
- **Perfect negotiation runs on the signaling thread.** Never call
  `PeerConnection` methods from the session or GUI thread. `WebRtcVoicePeer`
  wraps every operation in `Thread::BlockingCall`; VAD gates are posted.
- **A remote description without `a=fingerprint:` is refused.** This is the
  DTLS-SRTP guard, not an optional validation.
- **`voice.state` is authoritative and a full replacement per user.** A null
  `channel_id` removes that user from the channel roster; a different
  `voice_session_id` replaces the old peer. Do not infer leave from RTP.
- **`voiceRosterChanged` carries the channel ID.** The model keeps a roster per
  channel, and the window’s `setVoiceRoster` must receive both. The model keeps
  its own map across `setCommunity` resets; clear it on disconnect.
- **`src/ui` must not include `core/`.** Voice UI types live in
  `model/voice_state.h`; `voice_engine.h` aliases them. Keep the layer check
  green.
- **Notification gating is a pure model function.** `shouldNotifyMessage`
  enforces self, active-channel, and mentions-only rules; use it instead of
  duplicating the conditions in the app.
- **Push-to-talk is an app-wide event filter.** It only fires in PTT mode, while
  in voice, with no active modal dialog, and consumes Ctrl/Cmd+Space. The Talk
  button emits the same intent. Do not add a second global shortcut path.
- **The audio dialog is modal and owns the mic test.** Closing it emits
  `microphoneTestRequested(false)`; the session stops the test on leave/stop.
  Do not call the dialog from the session thread.
- **Screenshot baselines are exact.** C11 changed the toolbar checkable
  actions, added the level bar, and added `voice-dark.png`. Regenerate with
  `HUGINN_UPDATE_BASELINES=1 QT_QPA_PLATFORM=offscreen ./build/dev/test_main_window`.
- **macOS teardown prints `semaphore_destroy() error: 4`.** It comes from
  libwebrtc's `AudioDeviceMac` destructor when the factory is released, not from
  client code. The test still passes; do not chase it. It is at error severity,
  so the warning filter does not hide it.
- **The `voice-spike` CI job is manual and untested.** It runs on
  `workflow_dispatch` only, has a 240-minute timeout, caches the vcpkg binary
  cache, and prints configure/build time and sizes to the job summary. Run it
  from the Actions tab or `gh workflow run CI` after the first push.
- **clang-format is a Homebrew LLVM tool on macOS,** not part of Xcode.
  `make lint` skips the check when it is missing.
- **Offscreen Qt logs a font-family warning** on macOS (`Sans Serif` alias). It
  is cosmetic; C03 sets the real font stack.
- **`spec/` is a vendored snapshot.** Never hand-edit it. `make sync-spec`
  expects a built snapshot from `huginn-protocol`.
- **The contract checker is vendored in `tools/contract`.** The protocol RC.2
  tag and its source commit exist only in the local `huginn-protocol` checkout,
  not on GitHub, so CI cannot check them out. `make spec-check` runs the
  vendored checker; update it only from the protocol repository and keep the
  protocol license header.
- **`aqtinstall` is pinned to an upstream commit.** Release 3.3.0 cannot resolve
  the Qt 6.11+ split repository layout on Windows; the pinned commit
  `4c759852b1108cc801d8e24979136b895b5155d4` adds it.
- **CI pins the Linux runner to `ubuntu-24.04`.** The `ubuntu-latest` label
  rolled to the 26.04 image, whose apt sources currently expose only the
  Microsoft repository.
- **CI uses MSVC on Windows.** The bash `configure` step puts MinGW first on
  `PATH`; the workflow sets up MSVC and passes `-DCMAKE_CXX_COMPILER=cl`.
  The test step prepends `$QTDIR/bin` to `PATH`; without it a missing Qt DLL
  opens a modal dialog and hangs CTest.
- **qtkeychain is built by FetchContent, not vcpkg.** The pinned tag is
  `0.18.0`; the first configure clones it from GitHub. Linux needs
  `libsecret-1-dev` (and pkg-config) or the CMake configure fails. The vcpkg
  `qtkeychain` port is Qt 5 and must not be used.
- **The identity is loaded synchronously before the window.** qtkeychain uses a
  nested event loop. A keychain that never answers blocks startup; C06 may add
  a splash or move it. Do not call it from a paint or audio callback.
- **The chat timeline is a `QListView` with a text-document delegate.** Do not
  switch it to `QTextBrowser`; message content is escaped plain text. Pending,
  edited, and failed markers are model roles.
- **WebRTC peer calls run on the engine's signaling thread.** `WebRtcVoicePeer`
  wraps each operation in `Thread::BlockingCall`; callbacks are marshalled to
  the session thread with `QMetaObject::invokeMethod(..., QueuedConnection)`.
  Do not call `PeerConnection` methods directly from the session or GUI thread.
- **`VOICE_SIGNAL` data must include `voice_session_id`.** The gateway client
  rejects frames without it; the session controller adds it from the active
  voice session. ICE needs `negotiation_id` too.
- **The session controller now lives on a `QThread`.** UI intents are queued
  lambdas; never call its methods directly from the GUI thread. Its member
  `GatewayClient`/`HttpClient` are moved explicitly by `relocateTo` because they
  are members, not children.
- **Sends go through the outbox.** The composer never POSTs directly; the
  session controller owns the nonce and retry. A response body is cached and
  appended before the outbox row is removed.
- **The channel tree is model-driven.** `MainWindow::setCommunity` sets the
  `ChannelTreeModel` and expands it; do not reintroduce `QTreeWidgetItem`
  rendering. The screenshot baselines changed with the delegate.
- **Community sync follows cursors with a 20-page guard.** Rooms/channels/
  members/roles each page at 100. Hidden channels are omitted by the nest; do
  not synthesize them.
- **Room/channel events are applied in memory and SQLite.** A `resyncRequired`
  clears the community and refetches; member/role events are fetched by the next
  sync but not applied individually yet.
- **SQLite binds a null QString/QByteArray as NULL.** `nests.features_json` and
  `messages.edited_at` are nullable for this reason; do not make them NOT NULL
  without binding an explicit empty value. `features_json` normally carries
  `{}` from the session controller.
- **WAL creates `cache.sqlite-wal` and `-shm`.** Clearing the cache or identity
  must remove all three files; tests use temporary directories.
- **An outbox nonce is reused across retries.** The protocol deduplicates by
  `(author_id, nonce)`; generating a new nonce on retry would duplicate a
  message. Permanent 4xx drops the row; 429/5xx reschedules.
- **Ack only after the write.** `GatewayClient::setAutoAck(false)` and
  `acknowledge(seq)` exist for the session controller; do not re-enable auto-ack
  in the app path.
- **The gateway test takes about five seconds.** Backoff is 1 s with jitter and
  the test waits for a second socket; keep the suite timeout above the CTest
  five-minute default. Do not reduce backoff below the spec's 1 s minimum just
  to speed a test.
- **Do not acknowledge on receipt.** The gateway's `ack_seq` defines the resume
  point. C06 advances it after emitting the event; C07 must move the
  acknowledgement after the cache write.
- **A sequence gap must not be applied.** Close and reconnect with the resume
  token. If the resume is rejected, `READY.resumed` false and `resyncRequired`
  tell C07 to refetch through REST.
- **QWebSocket is thread-affine.** C06 keeps it on the GUI thread as ADR 0004's
  documented exception. C07 must stop the socket before moving the object to the
  session thread.
- **The fake HTTP server is loopback-only.** Integration tests use
  `FakeHttpServer` with `http://127.0.0.1:<port>`; `HttpClient` allows plain
  HTTP only on loopback. Do not weaken that check for remote test hosts.
- **Moc cannot parse `//` inside a raw string literal.** A raw JSON fixture
  containing `https://` makes `moc` report "No relevant classes found" and the
  test link fails with a missing vtable. Insert the scheme with `.arg()` or use
  a normal string; `test_flock.cpp` shows the workaround.
- **`ApiError::isError()` is true only when `code` is non-empty.** A default
  error is a success. Do not key error handling on the default `status == 0`.
- **The BIP39 wordlist is a vendored data file.** `bip39_english.inc` keeps the
  upstream MIT notice and does not carry the AGPL header; this is the only
  source-tree exception and is recorded here and in the notices.
- **The vault passphrase prompt is an input dialog.** An empty or cancelled
  passphrase aborts the unlock; the app then treats the identity as missing and
  shows onboarding. There is no passphrase retry loop yet.
- **Screenshot baselines are per platform.** `tests/widgets/baselines/<platform>/`
  is selected at compile time. A missing directory makes the screenshot cases
  skip; it is not a failure. Regenerate with
  `HUGINN_UPDATE_BASELINES=1 QT_QPA_PLATFORM=offscreen ./build/dev/test_main_window`.
  A mismatch is saved to `$HUGINN_SCREENSHOT_OUTPUT` (or the temp directory) and
  CI uploads it as an artifact.
- **The startup probe measures main() to the first event-loop turn.** It runs
  offscreen, so it excludes the native window server frame and includes Qt's
  offscreen font alias cost. Compare release against release, not against the
  Debug row.
- **clangd reads `build/dev/compile_commands.json`.** Rerun `make build` after
  changing dependencies.
- **Tool directories are skipped by the checks.** `.qt/`, `external/`, `build/`,
  and `spec/` are skipped by the header, layer, and docs checks.
- **The protocol RC.2 tag is local-only.** Pushing it is a protocol-repository
  release action; this client pins the snapshot and the vendored checker.
- **The old client is archived.** Do not open sessions in `../client-gpui`.

### Commands

```bash
./scripts/bootstrap.sh          # one-time Qt + vcpkg setup
make dev                        # build and run (null voice)
make build
make test
make lint
make check                      # voice off
make voice-check                # voice on: configures and builds libwebrtc
make docs-check
make headers-check
make spec-check
make sync-spec
make perf                       # startup probe median
make live-test                  # boot a disposable nest and run test_live_nest
make package                    # release build with voice + dist archive
```

The first `make voice-check` needs `nasm` and the audio headers on Linux. It
downloads and builds libwebrtc; later runs use the vcpkg binary cache.

Direct voice build:

```bash
export QTDIR="$HOME/.huginn/qt/6.12.1/macos"
export VCPKG_ROOT="$PWD/external/vcpkg"
cmake -S . -B build/voice -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="$QTDIR" \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DHUGINN_VOICE=ON
cmake --build build/voice
ctest --test-dir build/voice --output-on-failure
./build/voice/huginn-client --version
```

### Open questions and gaps

- Record the Linux and Windows voice numbers from the first manual
  `voice-spike` run in ADR 0002 and this file.
- Generate and commit Linux and Windows screenshot baselines. The macOS set is
  in `tests/widgets/baselines/macos/`.
- Resolved in C10: the media engine is created lazily on the session thread by
  `SessionController::voiceEngine()`, and the ADM lives on the engine worker.
  WebRTC log redaction remains a follow-up.
- The monolithic libwebrtc archive still contains video codecs that 0.1.0 does
  not use. The packaged macOS archive is 33 MB, inside the 60 MB budget.
- Confirm the organization name and domain (`Huginn` / `huginn.dev`) so
  `QStandardPaths` locations are stable before the first release.
- Signing and automatic updates are deferred and need a new ADR; 0.1.0 is
  unsigned (ad-hoc on macOS) with manual updates (ADR 0008).
- Decide whether to ship a system-wide push-to-talk hotkey. The first release
  uses an in-application shortcut only.
- ICE on macOS still enumerates virtual bridges (`bridge100`, `bridge101`,
  `vmenet*`) and logs `EHOSTUNREACH` for unreachable candidate pairs. This is
  harmless when an `en0` pair connects, but filtering virtual interfaces is
  deferred until it can be tested against Internet Sharing and VPN setups.
- Per-user volume needs a normative track-to-user mapping or a nest track ID
  convention. It is deferred until the protocol defines one.
- Cross-repo follow-up: `protocol/docs/media.md` section 6.1 names webrtc-rs
  0.21 for the release-candidate media validation. Generalize it to "the
  reference client's WebRTC stack"; this changes a released snapshot and needs
  a new candidate tag.
- The 20 ms Opus frame-duration limit is an implementation gap, not a protocol
  defect. Record it in the protocol compatibility notes only if nests begin
  advertising other durations in practice.
- No disposable nest was available for the C10–C12 live smoke test. Run it
  before the voice milestone is considered shippable.
- Cross-repo follow-up: `protocol`, `nest`, and `flock` still describe the
  client as the Rust/GPUI application in a few places.
- `protocol`, `nest`, and `flock` have local commits not pushed to GitHub
  (three, three, and two on 2026-12-10). Unrelated to this repository.

## Current state

| Item | State |
|---|---|
| Git repository | `main`, C17 complete + green, origin on GitHub |
| Protocol snapshot | `1.0.0-rc.2`, source and manifest SHA-256 recorded |
| Build system | CMake 3.25 + Ninja + vcpkg manifest + Qt 6.12.1 |
| Application | window, `--version`, `--help`, About, status bar |
| Config | TOML + environment overrides, validation |
| Logging | stderr with redaction; WebRTC logs at warning |
| Crash log | version, time, signal; 0600 in a 0700 data directory |
| Voice | REST lifecycle, polite libwebrtc peer, async signaling-thread control, reconnect rejoin with restored mute/deafen, dynamic `setCanSpeak`, audio controls, roster, device selection, voice UI |
| Hotkeys | rebindable in-app mute/deafen; Windows system-wide while in voice; null backend elsewhere; Settings → Hotkeys page |
| UI | themed shell, member list pane, community management dialog, onboarding, identity, connect, voice strip and audio dialog, hotkey capture |
| Performance | shell first frame 111 ms Debug / 110 ms release; packaged archive 33 MB |
| Tests | 14 unit + 6 integration + 7 widget targets, CTest, offscreen; token refresh, live community, member pane, community dialog, voice reconnect, candidate negotiation, hotkeys, settings, identity, and gateway close/heartbeat regressions covered; `test_live_nest` runs through `make live-test` |
| CI | three-platform check, docs, contract; manual voice-spike job |
| Docs | PLAN, PROGRESS, architecture, security, performance, UI, release, ADR 0001–0013 |
| Current chunk | C17 complete in code; manual audio and Windows hotkey smokes pending |
| Next | Owner smokes, then 0.1.0 release review and human tag |

## Chunk status

| Chunk | Status | Commit |
|---|---|---|
| Session 1 bootstrap | complete | `68caece` |
| C01 Foundation | complete | C01 commit |
| C02 Voice stack spike | complete | C02 commit |
| C03 Design system and static shell | complete | C03 commit |
| C04 Identity and onboarding | complete | C04 commit |
| C05 Discovery, authentication, directory, Connect dialog | complete | C05 commit |
| C06 Gateway client and connection state | complete | C06 commit |
| C07 Local store and session controller | complete | C07 commit |
| C08 Channel tree and community state | complete | C08 commit |
| C09 Chat view and composer | complete | C09 commit |
| C10 Voice engine | complete | `16fa4c9` |
| C11 Voice user experience | complete | `52b9a42` |
| C12 Settings, notifications, bookmarks | complete | `bbcb480` |
| C13 Performance, polish, packaging | complete | `1bf9086` |
| C14 Client guide and release readiness | complete | `6204141` |
| C15 Session continuity and community management | complete; live smoke passed 2026-12-14 | `7330dc7` |
| C16 System-wide mute and deafen hotkeys (Windows) | complete in code; manual Windows smoke pending | C16 commits |
| C17 Non-blocking voice control and reconnect recovery | complete in code; manual audio smoke pending | C17 commits |

## Session log (newest first)

### 2026-12-14 — C17 voice control and reconnect recovery
- Made every `VoicePeer` call post to the libwebrtc signaling thread instead of
  blocking the session thread; the peer is shared so queued work outlives the
  caller. Removed the negotiation-id candidate filter that dropped all valid
  candidates during a polite glare.
- Added gateway close, resume, reconnect, and session-thread stall diagnostics,
  forwarded to the app log without tokens or message bodies.
- Emit `resyncRequired` only for a non-resumed READY; a fresh connection syncs
  the community once. The client remembers the voice channel and self
  mute/deafen and rejoins after `Online`, showing a status message.
- `make check` and `make voice-check` pass 27/27; `make live-test` passes 3/3;
  `make docs-check` passes with 44 Markdown files and 90 links.
- Owner action pending: the manual audio smoke and the C16 Windows hotkey
  smoke listed in the hand-off.

### 2026-12-14 — C16 system-wide mute and deafen hotkeys
- Added the QtCore-only binding model and validation, Win32 modifier and
  virtual-key mapping, and `QSettings` persistence for bindings and the
  system-wide flag.
- Added `HotkeyService` with a fake-backend test seam and a Windows
  `RegisterHotKey` backend behind `QAbstractNativeEventFilter`; the null backend
  covers macOS and Linux. Registration follows voice state, the preference, and
  the Settings suspend window.
- Added the Settings → Hotkeys page, `HotkeyCaptureEdit`, live Help text, and a
  macOS screenshot baseline for the page.
- `make check` and `make voice-check` pass 27/27; `make docs-check` passes with
  42 Markdown files, 89 links, 21 guide sections, and protocol `1.0.0-rc.2`.
- Owner action still pending: the manual Windows smoke listed in the hand-off.

### 2026-12-14 — C15 live smoke and short-TTL refresh fix
- Added `tests/live/test_live_nest.cpp` and `scripts/live_test.sh`. The script
  boots a disposable local nest with an 8-second access-token TTL, two generated
  identities, open registration, and voice enabled; `make live-test` builds the
  voice target and runs the smoke.
- The smoke verifies proactive refresh and secure-store persistence, owner
  room/channel/role create + rename + delete, member permission denial, operator
  `CONNECT` assignment, voice join, `SPEAK` grant, and renegotiation without a
  rejoin. It passed 3/3 in 5.4 s on macOS arm64.
- Changed `SessionController::scheduleTokenRefresh` to refresh at half the
  lifetime for tokens expiring within two minutes, preventing a one-second
  hot loop against nests that issue very short access tokens.
- `make check` and `make voice-check` pass 26/26; `make docs-check` passes with
  40 Markdown files, 88 links, 21 guide sections, and protocol `1.0.0-rc.2`.
- Code commits: `f05dbb9` (refresh timing) and `7330dc7` (live harness).

### 2026-12-11 — C15 session continuity and community management
- Added single-flight token refresh one minute before expiry, one retry after
  `401 token_expired`, secure-store persistence of the rotated pair, and
  refresh + re-identify after a gateway auth rejection.
- Applied `member.add`, `member.update`, `member.remove`, `role.create`,
  `role.update`, `role.delete`, and `presence.update` to the live community and
  cache. Presence is ephemeral and is never written to SQLite.
- Added `MemberListModel` and a right-edge member pane with owner/online/offline
  groups, role colors, and voice status; toggled from the View menu, the
  toolbar, and `Ctrl/Cmd+Shift+M`. Mute moved to `Ctrl/Cmd+Shift+U`. Visibility
  and width persist in `QSettings`.
- Made voice joins refresh a stale community, retry `401`, and attach or detach
  the microphone track when `SPEAK` changes. Participant names resolve from the
  member directory, not raw user IDs.
- Added room, channel, and role REST create/update/delete with local permission
  gating and the Rooms/Channels/Roles community dialog. The nest remains
  authoritative.
- Added `test_member_list_model`, `test_community_dialog`, session token and
  community dispatch/CRUD tests, and a main-window member-pane test. Refreshed
  all screenshot baselines.
- `make check` and `make voice-check` pass 26/26 tests. `make docs-check` passes
  with 40 Markdown files and 88 links.
- Live smoke against the deployed nest was pending at that hand-off; it was
  completed against a disposable nest on 2026-12-14 (see above).

### 2026-12-11 — Windows release package runtime DLLs
- Fixed `scripts/package.sh` to copy `build-release/*.dll` into the Windows
  stage. The dynamic `x64-windows` triplet leaves `libsodium.dll`,
  `tomlplusplus-3.dll`, `opus.dll`, `srtp2.dll`, OpenSSL, and Abseil DLLs next
  to the build binary; the previous package copied only the exe and Qt files.
- Added a clear failure if the staged `huginn-client.exe --version` does not
  start.
- Release run `48787286972` is green on macOS, Linux, and Windows. The Windows
  job completed in 1h6m, including WebRTC, and uploaded a 61 MB archive with 85
  files. SHA-256:
  `6d935d83f449088443446795abdb83ef3315adb4527c30c46826d1e4b7436da6`.
- The archive was downloaded and checked locally; it carries both the heartbeat
  and bookmark fixes and the voice-enabled release build.

### 2026-12-11 — Bookmarks survive disconnect
- Fixed `SessionController::requestBookmarks()` and `removeBookmark()` to reopen
  the local cache when the session is stopped. `stop()` still closes the
  database, but bookmark operations are local and no longer depend on a live
  connection.
- Added `ensureCacheOpen()` and reused it in `start()`, so cache open errors have
  one path.
- Extended `test_session::bookmarksRoundTrip` to disconnect, read the bookmark,
  remove it while disconnected, and verify the list updates.
- `make check` is green with 24/24 targets.
- Known ICE noise: libwebrtc still enumerates macOS virtual bridges
  (`bridge100`, `bridge101`, `vmenet*`) and logs `EHOSTUNREACH` for candidate
  pairs that cannot reach the nest. Filtering virtual interfaces is deferred
  until it can be tested against Internet Sharing and VPN setups.

### 2026-12-11 — Gateway idle-heartbeat reconnect fix
- Fixed `GatewayClient` to answer every server `HEARTBEAT` with
  `ack_seq = acknowledgedSequence_`, even when the sequence has not advanced.
  The previous code only acked when `lastSequence_ > acknowledgedSequence_`, so
  an idle session never replied and the nest closed with `4008` after one
  interval plus timeout.
- Removed the `ackSeq = lastSequence_` assignment from the sender, so a dispatch
  that was emitted but not persisted cannot be acknowledged.
- Added `scheduleAck` pacing and a monotonic `QElapsedTimer`: client
  `HEARTBEAT` frames are now at least one second apart, avoiding the nest's
  `4009` heartbeat rate-limit close.
- Added `test_gateway` regressions for idle heartbeat acknowledgement,
  unpersisted dispatch, and one-second ack pacing. `make check` is green with
  24/24 targets; `make docs-check` is green.
- Live smoke: a temporary harness using the real `GatewayClient` and a
  throwaway identity stayed online for 95 seconds against the disposable
  `huginn-test` nest, with one gateway connection and zero reconnects. The
  harness was not committed.

### 2026-12-11 — C14 guide and release readiness complete
- Rewrote the C++/Qt reference-implementation notes and the section 19 map;
  removed Rust/GPUI crate references and corrected non-goal claims.
- Added ADR 0009, completed the release readiness checklist, and updated
  README, PLAN, CHANGELOG, and this hand-off.
- Confirmed the 0.1.0 artifact, checksum, signature, and startup numbers.
- No release tag was created; `v0.1.0` is a human action.
- `make check` and `make voice-check` are green with 24/24 targets each.

### 2026-12-11 — C13 packaging and polish complete
- Added `scripts/package.sh` and a real `make package`: voice release build,
  macOS app bundle, deployed Qt, notices, ad-hoc signature, archive, and
  `SHA256SUMS`.
- Added the tag-driven release workflow and ADR 0008; completed `release.md`.
- Moved the shell first frame before the identity keychain read and removed the
  offscreen `Sans Serif` alias cost; debug and release both measure about
  110 ms.
- Made Tools/Open data folder live, fixed the Settings tooltip, and replaced
  the Nest menu placeholder with a Bookmarks entry.
- Verified the archive: `plutil`, `codesign`, packaged `--version`, and checksum.
- `make check` and `make voice-check` are green with 24/24 targets each.

### 2026-12-11 — C12 settings, notifications, bookmarks complete
- Added the app preference store (`QSettings`) for theme and notification
  choices and the Settings dialog with Appearance, Notifications, Voice,
  Identity, and About pages. Theme changes apply live.
- Added bookmark upsert on session start, a bookmarks dialog with connect and
  remove, and a prefilled Connect dialog from a bookmark.
- Parsed `mentions` and `mention_everyone`, added `mentionedMe`, and marked
  unread channels in the tree; opening a channel clears its marker.
- Added a best-effort system-tray notifier, gated by preferences, self ID,
  active channel, and mentions-only.
- Added `test_preferences`, `test_settings_dialog`, and
  `test_bookmarks_dialog`; extended chat, tree, session, and main-window tests.
- `make check` and `make voice-check` are green with 24/24 targets each.

### 2026-12-11 — C11 voice user experience complete
- Added per-channel voice rosters to the session controller; `voiceRosterChanged`
  now carries the channel ID and speaking updates no longer reset the model.
- Added participant child rows to `ChannelTreeModel` with speaking, self/server
  mute, and self/server deafen roles, and a participant delegate with a
  speaking dot and mute/deaf badges.
- Added the live voice strip, toolbar and menu mute/deafen/leave actions,
  hold-to-talk with Ctrl/Cmd+Space, and the Talk button.
- Added `VoiceAudioDialog` for input/output devices, transmission mode, and a
  microphone test; persisted the mode and device GUIDs in the settings table.
- Wired every voice signal and intent through queued session calls; voice
  errors now use the status bar instead of flipping the gateway state.
- Added `test_voice_audio_dialog`, extended `test_main_window`,
  `test_channel_tree_model`, and `test_session`, and added `voice-dark.png`.
- `make check` and `make voice-check` are green with 21/21 targets each.

### 2026-12-11 — C10 voice engine complete
- Implemented the polite libwebrtc peer: local Opus track, Opus DTX/FEC/bitrate
  policy, STUN/TURN, offer/answer/ICE, rollback plus reoffer on glare, stale
  candidate filtering, end-of-candidates, DTLS fingerprint guard, and teardown.
- Added the engine worker-thread ADM owner, input/output device enumeration and
  selection, and the microphone-test path.
- Added self mute/deafen with optimistic state and `PATCH /voice` reconciliation,
  continuous/voice-activity/push-to-talk gating, server mute/deafen reflection,
  listen-only joins when SPEAK is absent, and the `voice.state`/`voice.speaking`
  roster signals.
- Added the loopback and glare tests to `test_voice_engine`, the media-policy
  and PATCH tests to `test_nest_api`, the effective feature-flag test to
  `test_discovery`, and the self-state, roster, speaking, and fatal-error tests
  to `test_session`, including a listen-only join that offers `recvonly` and
  publishes no track.
- `make check` and `make voice-check` are green with 20/20 tests each.

### 2026-12-11 — C10 voice groundwork
- Added gateway `sendVoiceSignal`/`voiceSignalReceived` and tests.
- Added `NestApi::joinVoice`/`leaveVoice`, `ApiVoiceSession`, and the session
  controller voice state; signals are tagged/filtered by session ID and the
  session is dropped on any non-online state.
- Added the fake-gateway and fake-nest voice tests.
- Added the `VoiceEngine` peer boundary and the libwebrtc peer: local audio
  track, offer/ICE, remote offer/answer/ICE, negotiation IDs, and signaling-thread
  confinement. The voice-build session test asserts a real SDP offer.
- Created `plans/10-voice-engine.md`; polite rollback, Opus policy, audio
  controls, and device selection remain.

### 2026-12-10 — Disconnect action
- Enabled Connection → Disconnect and added it to the toolbar whenever a nest
  connection is active.
- The action stops the session controller on its thread; the shell returns to
  the disconnected welcome, clears the tree/timeline/composer, and keeps the
  stored identity for the next connect.
- Widget test covers the action state and the emitted disconnect intent.

### 2026-12-10 — C09 Chat view and composer
- Added `NestApi::fetchMessages` and `SessionController::loadChannel` with
  cache-first history and a REST refresh.
- Added `src/model/chat_model.*` and `src/ui/chat/chat_delegate.*`; the channel
  tab is now a `QListView` timeline with escaped wrapped rows and
  edited/pending/failed markers.
- Added composer send (Enter/Shift+Enter), draft save/load, text-channel
  selection, and outbox-backed sends; a successful POST caches and appends the
  message.
- Moved the session controller, gateway, HTTP clients, and SQLite to a
  `QThread` with queued intents; `test_session` covers the thread lifecycle.
- Added `test_chat_model` and composer signal tests; `make check` is green with
  20 tests. Regenerated the chat baselines. ADR 0007 is accepted.

### 2026-12-10 — C08 Channel tree and community state
- Added `src/core/api/nest_api.*` with cursor-paged rooms, channels, members,
  and roles; `test_nest_api` covers paging and errors.
- Added `src/model/community_state.h`, cached room/channel/member/role rows, and
  session-controller hydration plus room/channel event application.
- Added `src/model/channel_tree_model.*` and `src/ui/tree/channel_tree_delegate.*`;
  the shell now uses a model-driven `QTreeView` with a two-line delegate and
  unread/mention rendering. Baselines regenerated.
- Added `test_channel_tree_model`; `make check` is green with 19 tests.
- Added ADR 0011 (session thread lands with the C09 ClientService).

### 2026-12-10 — C07 Local store and session controller
- Added `src/core/store/database.*` with schema version 1, WAL, foreign keys,
  message upsert/order, drafts, read states, settings, bookmarks, and outbox.
- Added `src/core/session/session_controller.*`: opens the cache, saves nest
  metadata, persists message dispatches before acknowledging, stores the nest
  sequence, clears derived data on a rejected resume, and flushes the outbox.
- Added `GatewayClient::setAutoAck`/`acknowledge` so the session owns the ack
  point.
- Wired the app to the session controller; the shell still follows gateway
  states.
- Added `test_store` and `test_session`; `make check` is green with 17 tests.
- Added ADR 0005 (cache and outbox) and ADR 0010 (session-thread timing).

### 2026-12-10 — C06 Gateway client and connection state
- Added `src/core/gateway/gateway_client.*`: HELLO validation, IDENTIFY,
  READY, heartbeat acknowledgements, DISPATCH sequence gating, duplicate
  suppression, resume, backoff, payload limits, and close-code handling.
- Added `ConnectService::sessionEstablished` so the app starts the gateway
  without exposing tokens to the model/UI layer.
- Wired gateway states to the shell; `READY.resumed` false emits
  `resyncRequired` for C07.
- Added a fake `QWebSocketServer` and `test_gateway` covering handshake,
  dispatch, heartbeat ack, gap reconnect, auth stop, resume, and unsupported
  version. `make check` is green with 15 tests.
- Wrote ADR 0004 for the session thread and service ownership.

### 2026-12-10 — C05 Discovery, authentication, Connect dialog
- Generalised the secure store to named secrets; the vault is now
  `<data dir>/secure/<name>.vault` and keychain keys are `huginn.<name>`.
- Added `src/core/api`: HTTPS-only HTTP client with typed errors, discovery and
  version negotiation, challenge/verify/register/refresh/logout with token
  storage, and flock well-known/search.
- Added `model::ConnectionService`, the core `ConnectService`, the Connect
  dialog, and app wiring. A successful connect updates the shell to the online
  state.
- Added a loopback fake HTTP server and `test_discovery`, `test_auth`,
  `test_flock`, and `test_connect_dialog`. `make check` is green with 14 tests.
- Documented the live-test gap: no disposable nest or flock is available.

### 2026-12-10 — C04 Identity and onboarding
- Added `src/core/identity/mnemonic.*` and `identity.*`: libsodium Ed25519,
  BIP39 24-word encode/decode with the official 256-bit vectors, base64url
  public keys, detached signatures, and zeroization.
- Vendored the BIP39 English wordlist as `bip39_english.inc` with its upstream
  MIT notice.
- Added the qtkeychain 0.18.0 store through `FetchContent` and the Argon2id +
  XChaCha20-Poly1305 vault with atomic 0600 writes. ADR 0006 records it.
- Added `src/model/identity_service.h`, the core `IdentityManager`, the
  onboarding dialog (create, phrase, confirm 5/13/21, restore, done), and the
  identity dialog; wired startup and Tools/Identity.
- Added `test_identity`, `test_secure_store`, `test_identity_manager`, and
  `test_onboarding`. `make check` is green with 10 tests; a fresh offscreen
  start shows onboarding without a crash.
- Added `libsecret-1-dev` to the Linux CI images for qtkeychain. The C03/C04
  push run is green on macOS, Linux, and Windows.

### 2026-12-10 — C03 Design system and static shell
- Added `src/ui/theme.*`: light and dark tokens, a full `QPalette`, a small
  style sheet, the Fusion style, and the per-platform UI font. Config and
  `HUGINN_THEME` select the theme.
- Replaced the placeholder window with the themed shell: five menus, the
  toolbar, tree and chat split, tabs, composer, voice strip, and status bar.
  Disconnected, connecting, reconnecting, offline, incompatible, and online
  states render from `src/model/shell_state.h`.
- Added `test_main_window` with offscreen widget assertions and screenshot
  baselines for four macOS states; CI uploads mismatched screenshots.
- Added `--startup-probe`, `scripts/perf.sh`, and `make perf`. The first
  baseline is 311 ms median (dev Debug, offscreen) in `docs/performance.md`.
- Updated `docs/ui-design.md`, `docs/architecture.md`, PLAN, CHANGELOG, and
  this hand-off. `make check` is green with 6 tests.

### 2026-12-10 — C02 Voice stack spike
- Built the pinned vcpkg `webrtc` port (2026-03-17#1) on macOS arm64: about
  8 min cold for the whole graph, 4.1 min for webrtc, 7.8 s warm from the
  binary cache.
- Added `ports/pffft` after the upstream Bitbucket workspace returned HTTP 410;
  it downloads stable Chromium Gitiles blobs by SHA-512 and decodes them with
  Python. No port version changed.
- Wired `HUGINN_VOICE=ON` through `VCPKG_MANIFEST_FEATURES` and
  `VCPKG_OVERLAY_PORTS`, enabled the `alsa`/`pulseaudio` Linux backends, and
  linked `unofficial::webrtc::webrtc`.
- Added `WebRtcVoiceEngine`: peer connection factory, default media stack,
  signaling/worker threads, and quiet-by-default WebRTC logging.
- Added `test_voice_engine` for both engine builds; it passes headless and
  creates/tears down the Core Audio device.
- Added a manual three-platform `voice-spike` CI job with binary caching,
  cold and warm time summaries, and size output.
- CI iteration: scoped the concurrency group by event type after a push
  cancelled the first dispatch, installed `libltdl-dev` after the first Linux
  configure failed in `libxcrypt`, and added a warm configure measurement.
  The C02 push checks are green on all three platforms. The third manual
  dispatch passed the Ubuntu cold configure and build; its warm/test steps and
  the Windows job were still running at hand-off.
- Wrote ADR 0002 and updated PLAN, architecture, README, CHANGELOG,
  THIRD_PARTY_NOTICES, and this hand-off.
- Verified `make check`, `make voice-check`, `make docs-check`, both
  `--version` outputs, and an offscreen start of the voice build.

### 2026-12-10 — C01 Foundation
- Added the CMake 3.25 project, `CMakePresets.json`, vcpkg manifest at baseline
  `ba0a3af`, and a warning-as-error C++20 build.
- Added the application skeleton: argument handling, `QApplication` startup,
  placeholder main window, About box, and status bar.
- Added config with TOML and `HUGINN_*` overrides, validation, and fallbacks.
- Added stderr logging with token, challenge, signature, and password
  redaction.
- Added the crash log, platform paths, and owner-only data directory.
- Added the `VoiceEngine` interface and null engine; CMake rejects the voice
  feature until C02.
- Added four Qt Test targets, CTest integration, and offscreen execution.
- Added `scripts/bootstrap.sh`, `sync-spec.sh`, `check_headers.py`,
  `check_layers.py`, and `check_docs.py`, plus the Makefile targets.
- Added CI: three-platform `check`, `docs`, and pinned `contract` jobs.
- Wrote ADR 0001 and ADR 0003; updated PLAN, architecture, README, CHANGELOG,
  THIRD_PARTY_NOTICES, and this hand-off.
- Verified `make check`, `make docs-check`, `make headers-check`, the contract
  check, `--version`, `--help`, and a three-second offscreen GUI smoke.
- Installed Qt 6.12.1 with aqtinstall and vcpkg dependencies locally; needed
  Homebrew autoconf, automake, and libtool for libsodium.

### 2026-12-10 — Session 1 bootstrap
- Moved `client/` to `client-gpui/`, renamed the GitHub repository to
  `huginn-client-gpui`, added an archive notice, committed and pushed, then
  archived it.
- Created the new `client/` tree with the C++/Qt mission and boundaries:
  `AGENTS.md`, `README.md`, `LICENSE`, `CHANGELOG.md`, `SECURITY.md`,
  `THIRD_PARTY_NOTICES.md`, and the complete `docs/` set.
- Adopted `CLIENT_GUIDE.md` with an adoption notice and copied the pinned
  `1.0.0-rc.2` snapshot.
- Materialized `plans/01-foundation.md`.
- Updated the root workspace `AGENTS.md`.
- Created the GitHub repository `n45037/huginn-client` and pushed `main`.
