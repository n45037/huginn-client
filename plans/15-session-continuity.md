# C15 — Session continuity and community management

Status: complete; live smoke passed 2026-12-14
Goal: keep long-lived sessions authenticated, keep the member directory live,
make voice joins reliably capture the microphone, and let owners and permitted
members manage rooms, channels, and roles from the client.
Prerequisites: C14 complete. The nest already exposes room, channel, role, and
member REST endpoints; `huginn-protocol` 1.0.0-rc.2 is pinned.
Read first: `AGENTS.md`, `docs/PLAN.md`, `docs/PROGRESS.md`,
`CLIENT_GUIDE.md` sections 5, 7, 8, 12, and 13, this file.

## Normative reminders

- The pinned `huginn-protocol` snapshot wins over this plan.
- Access tokens are short-lived and refresh tokens rotate. Clients must
  refresh before expiry, retry once after `401 token_expired`, and persist the
  rotated pair. Gateway IDENTIFY always uses a current access token.
- `member.*`, `role.*`, and `presence.update` are authoritative and must be
  applied to the cached community. Presence is ephemeral and is never written
  to SQLite.
- Channel types are open. The client renders known `text`, `voice`, and
  `video` types and an unknown kind for future values.
- Permission checks are server-side. The client only hides or disables
  controls it knows are forbidden.
- Member role assignment and per-channel permission overwrites stay deferred:
  the pinned protocol has no member-role assignment endpoint and no channel
  overwrite endpoint.
- Every source file starts with the AGPL header in `AGENTS.md`.

## Tasks (5 max)

- [x] **Task 1 — Token lifecycle.**
  Add a single-flight refresh path to the session controller, a proactive timer
  before `access_expires_at`, a one-shot retry after `401 token_expired`, and
  rotated-token persistence through a signal the app stores in the secure
  store. Teach the gateway to accept fresh tokens and re-identify after an
  auth rejection.

- [x] **Task 2 — Live member state and member list.**
  Apply `member.add`, `member.update`, `member.remove`, `role.create`,
  `role.update`, `role.delete`, and `presence.update` to the cached community,
  with cache deletes for removed members and roles. Add a member list model
  and a foldable third pane at the right edge of the window, with owner,
  online, and offline groups, role colors, and voice status.

- [x] **Task 3 — Voice join reliability.**
  Re-evaluate speak permission when community or role state changes, add a
  dynamic `setCanSpeak` path to the media peer so a stale role cache cannot
  leave a joined session permanently listen-only, and resolve voice
  participant names from the live member directory instead of showing raw
  user IDs.

- [x] **Task 4 — Community management.**
  Add REST calls for room, channel, and role create/update/delete, gate them on
  the effective `MANAGE_CHANNELS`, `MANAGE_ROLES`, or `ADMINISTRATOR`
  permission, and add a community dialog with Channels, Rooms, and Roles tabs.
  Channel editing covers text, voice, and video types plus name, topic,
  position, NSFW, and slowmode.

- [x] **Task 5 — Verification and documentation.**
  Extend unit, integration, widget, and screenshot tests; update
  `CLIENT_GUIDE.md` for token refresh and live community events; update
  `docs/PLAN.md`, `docs/PROGRESS.md`, and this file; run `make check` and, when
  an audio device is available, `make voice-check`.

## Acceptance criteria

- A session with an expiring access token refreshes once, persists the rotated
  pair, and keeps using the new token. A `401 token_expired` response triggers
  exactly one retry.
- A gateway auth rejection refreshes the pair and reconnects with the new
  access token.
- `member.*`, `role.*`, and `presence.update` change the member list, voice
  participant names, role colors, and speak gating without a restart.
- A member whose role gains `SPEAK` can publish without leaving and rejoining
  voice; a member without `SPEAK` does not publish a microphone track.
- The member pane is toggled from the View menu and a toolbar button, remembers
  visibility and width, and sits opposite the channel tree.
- Rooms, text/voice/video channels, and roles can be created, edited, and
  deleted through the client when the effective permissions allow it.
- Server permission failures are shown as errors and never crash or leave
  stale local state.
- `make check` is green and screenshot baselines are refreshed.

## Verification

- Unit: member list grouping, role color, presence, voice status; channel tree
  participant name fallback.
- Integration: token refresh and 401 retry; member/role/presence dispatch;
  room/channel/role REST bodies; permission denial; gateway re-identify.
- Widgets: member pane toggle and data, community dialog forms and signals,
  screenshot baselines.
- Live: `make live-test` booted a disposable nest with 8-second access tokens
  and two generated identities. The smoke passed: the rotated pair was stored,
  the owner created/renamed/deleted a room, voice channel, and role, the second
  member was denied management and voice until the operator granted `CONNECT`,
  and adding `SPEAK` produced a fresh offer/answer without a rejoin. The test
  asserts signaling; audible audio was previously confirmed manually between
  two machines.

## Known gaps

- Member role assignment and channel permission overwrites are not in the
  pinned protocol; the dialog only edits role permissions. The live test uses
  the nest operator CLI for the one assignment it needs.
- Voice/video channels share the voice join path; video publishing remains a
  future chunk.
- `make live-test` needs `../nest/bin/nest` and covers one nest, not a flock.
  Directory search still relies on the in-process flock fakes.

## Stop rule

Stop after the C15 boundary. Update `docs/PROGRESS.md` with a complete hand-off
and do not open a C16 session.
