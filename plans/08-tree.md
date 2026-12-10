# C08 — Channel tree and community state

Status: complete
Goal: fetch the nest community (rooms, channels, members, roles), keep it live
from gateway events, cache it, and render the TeamSpeak-style tree with a
two-line delegate and unread badges.
Prerequisites: C07 complete. The cache and session controller work; 17 tests pass.
Read first: `AGENTS.md`, `docs/PLAN.md` sections 8–9, `docs/PROGRESS.md`,
`docs/ui-design.md` (Channel tree, Tree rows), `docs/architecture.md`,
`spec/docs/events.md`, `spec/schemas/nest/{room,channel,member,role}.yaml`,
`spec/schemas/common/page.yaml`, this file.

## Normative reminders

- Rooms order by ascending position; channels order by room and position.
  Unknown channel types render as an unknown kind, not an error.
- Hidden channels are omitted by the nest; the client renders what it receives.
- Event payloads are canonical JSON; unknown events are ignored but advance the
  sequence.
- Widgets render model data and never fetch. The tree model is QtCore-only.
- Every source file starts with the AGPL header in `AGENTS.md`.
- No endpoint, field, or event may be invented.

## Tasks (5 max)

- [x] **Task 1 — Community REST sync.**
  Add `src/core/api/nest_api.*`: fetch `/nest/rooms`, `/nest/channels`,
  `/nest/members`, and `/nest/roles` with a bearer token, follow opaque cursors,
  and parse the schemas. Tests cover paging and errors against the fake HTTP
  nest.

- [x] **Task 2 — Community state and cache.**
  Add `src/model/community_state.h` and store room/channel/member/role rows.
  The session controller loads the cached community before the socket, saves
  each sync, and maps API values to the model.

- [x] **Task 3 — Tree model and delegate.**
  Add `src/model/channel_tree_model.*` (rooms → channels, unread, mention,
  topic, kind) and `src/ui/tree/channel_tree_delegate.*` (icon, two-line row,
  unread count, selection). Replace the static `QTreeWidget` in the shell with
  a `QTreeView`; update the screenshot baselines.

- [x] **Task 4 — Live events.**
  Apply `room.create`/`update`/`delete` and `channel.create`/`update`/`delete`
  to the in-memory state, cache, and tree. A `resyncRequired` clears the
  community and refetches.

- [x] **Task 5 — Verification and hand-off.**
  Run `make check`, `make voice-check`, and `make docs-check`. Update PLAN,
  architecture, CHANGELOG, README, PROGRESS, and this file. Record the
  session-thread timing in ADR 0011.

## Acceptance criteria

- The community sync follows at least one cursor and parses rooms, channels,
  members, and roles.
- Rooms render in position order; channels render under their room; topics use
  the second line; unread counts show on the right; mentions are highlighted.
- Unknown channel types render with the unknown kind.
- Room and channel events update the tree without a REST refetch.
- The tree is driven by `ChannelTreeModel`; widgets do not call the API.
- `make check` is green and `make docs-check` passes.

## Verification

- `make check` — green locally with 19 tests.
- `test_nest_api` — cursor paging, fields, and error propagation.
- `test_channel_tree_model` — room ordering, channel roles, unknown kind, and
  channel ID lookup.
- `test_main_window` — connected shell now asserts the model has two rooms and
  the first room has channels; baselines regenerated for the delegate.
- Live run against a disposable nest: not available; the fake nest covers the
  flows.

## Stop rule

Do not start C09. Update `docs/PROGRESS.md` with a complete hand-off and stop.
