# PROGRESS.md — Huginn Client

Updated: 2026-12-10 by OpenCode (Session 1 bootstrap)

## Hand-off

- **Last session:** 2026-12-10 — Session 1 bootstrap. Renamed and archived the
  retired GPUI client, created this C++/Qt repository, adopted
  `CLIENT_GUIDE.md`, and vendored the pinned protocol snapshot.
- **Current chunk:** none started. Session 1 is complete.
- **Next chunk:** C01 — Foundation (`plans/01-foundation.md`).
- **Exact next task:** C01 Task 1 — CMake project and app window.
- **Build/test:** no code exists. `make check`, CI, and screenshot baselines
  arrive in C01 and C03.
- **Git:** `main` has the bootstrap commit. `origin` is
  `git@github.com:n45037/huginn-client.git`.
- **Archived client:** the retired Rust/GPUI repository is
  `n45037/huginn-client-gpui` (archived, read-only) and the local folder is
  `../client-gpui`. Do not open chunk sessions there.

### What works

- The repository documents exist and agree with the approved blueprint:
  `AGENTS.md`, `docs/PLAN.md`, `docs/architecture.md`, `docs/security.md`,
  `docs/performance.md`, `docs/ui-design.md`, `docs/release.md`, the ADR
  index, `README.md`, `CHANGELOG.md`, `SECURITY.md`, and
  `THIRD_PARTY_NOTICES.md`.
- `plans/01-foundation.md` is materialized.
- `CLIENT_GUIDE.md` is adopted from the retired client with an adoption notice.
  The protocol requirements are unchanged and valid for any client.
- `spec/` is the complete `1.0.0-rc.2` snapshot. `SPEC_VERSION` and
  `SPEC_SOURCE` match it. Manifest SHA-256:
  `f58f136f7768613de5a270ee012cf51714d40c39804e05d4781bc9271a571f20`.
- The root workspace `AGENTS.md` lists this repository and the archived one.

### What is stubbed or broken

- No application code, CMake project, CI, Makefile, or scripts exist yet. C01
  creates them.
- `docs/release.md` is a stub; C13 completes it and adds packaging and the
  release workflow.
- The `CLIENT_GUIDE.md` reference-implementation paragraphs and section 19
  implementation map still describe the retired GPUI client. C14 rewrites
  them. The adoption notice says so.
- `docs/adr/README.md` lists ADR 0001–0009 as not started. Each chunk writes
  its own.
- `make sync-spec` and `make docs-check` do not exist until C01. Re-vendor the
  snapshot manually until then, or copy the same commands from the archived
  repository.

### Traps and environment quirks

- **The new client name is `huginn-client`.** The old repository is
  `huginn-client-gpui` and is archived. A GitHub redirect exists, but use the
  new URL in documentation.
- **`spec/` is a vendored snapshot.** Never hand-edit it. C01 adds
  `make sync-spec`.
- **Qt 6.12 is not installed on this machine yet.** C01 Task 2 installs it
  with aqtinstall into `~/.huginn/qt`. Do not assume a system Qt.
- **The vcpkg `webrtc` port is new (May 2026).** C02 proves it before anything
  depends on it. The fallback is libdatachannel.
- **Qt licensing.** Use only LGPL modules. GPL-only modules such as Qt Charts,
  Qt Graphs, Qt gRPC, Qt HTTP Server, and Qt Quick 3D are forbidden.
- **No QML and no `.ui` files.** Layouts are written in C++.
- **No blocking work on the GUI thread.** The session thread owns network,
  database, and gateway work.
- **Message text is escaped plain text.** Never load user content as HTML.
- **Screenshot baselines are per platform.** C03 creates them.
- **Live tests are mandatory before a feature chunk is done.** The retired
  client shipped untested features; do not repeat that.

Traps carried over from the retired client (fixed by design here):

- Features were never tested against a running nest. Every chunk now ends with
  a live smoke test.
- Widget primitives were hand-built on an immature toolkit and looked and
  behaved poorly. This client uses stock Qt widgets.
- Windows and Linux were never verified. CI is green on all three platforms
  from C01.
- Chat requests did not refresh an expired access token. The HTTP client
  refreshes once and retries once from the start.
- Voice had no echo cancellation. C02 decides the stack with that as an exit
  criterion.
- A send crash came from changing a widget from inside its own callback. Model
  changes from view callbacks are queued.
- The interface did not estimate permissions, so controls failed only after the
  request. The client hides or disables an action when it can determine the
  permission and otherwise relies on the nest's `403` or `404`.

### Commands

```bash
make dev          # build and run
make build        # cmake --build
make test         # ctest
make ui-test      # offscreen widget and screenshot tests
make lint         # clang-format check and clang-tidy
make check        # lint + test + build; VOICE=0 skips voice
make voice-check  # build and tests with the voice feature
make live-test    # disposable nest and flock, then the live suite
make perf         # measure against the budget
make docs-check   # links, anchors, guide sections, spec version
make headers-check
make package      # local release archive
make sync-spec    # re-vendor the pinned protocol snapshot
make spec-check   # verify the vendored snapshot
```

Until C01 creates them, treat the list as targets, not guarantees.

### Open questions and gaps

- C01 must confirm that aqtinstall works on the three CI systems with the
  installed compilers.
- C01 must confirm that qtkeychain builds against Qt 6 from a pinned tag. The
  vcpkg port depends on Qt 5, so it is not used.
- C02 must confirm the vcpkg `webrtc` port's build time, artifacts, and desktop
  audio device modules.
- C02 must confirm whether libwebrtc allows a volume change on a remote audio
  track. If not, per-user volume is applied in a custom audio sink.
- C03 must confirm that the item views keep the scrolling budget with rich text
  rows.
- Cross-repo follow-up: `protocol/docs/media.md` §6.1 names webrtc-rs 0.21 for
  the release-candidate media validation. Generalize it to "the reference
  client's WebRTC stack" after C02. This changes a released snapshot and needs
  a new candidate tag.
- Cross-repo follow-up: `protocol`, `nest`, and `flock` describe the client as
  the Rust/GPUI application in a few places. Update the wording when convenient.
- `protocol`, `nest`, and `flock` have local commits not pushed to GitHub
  (three, three, and two on 2026-12-10). Unrelated to this repository.

## Current state

| Item | State |
|---|---|
| Git repository | `main`, Session 1 bootstrap commit, origin on GitHub |
| Protocol snapshot | `1.0.0-rc.2`, source and manifest SHA-256 recorded |
| Application code | none |
| Build system | planned in C01 |
| CI | planned in C01 |
| Client guide | adopted; reference sections pending C14 |
| Archived client | `huginn-client-gpui`, archived, local `../client-gpui` |
| Current chunk | none |
| Next | C01 Task 1 |

## Chunk status

| Chunk | Status | Commit |
|---|---|---|
| Session 1 bootstrap | complete | bootstrap commit |
| C01 Foundation | not started | — |
| C02 Voice stack spike | not started | — |
| C03 Design system and static shell | not started | — |
| C04 Identity and onboarding | not started | — |
| C05 Discovery, authentication, directory, Connect dialog | not started | — |
| C06 Gateway client and connection state | not started | — |
| C07 Local store and session controller | not started | — |
| C08 Channel tree and community state | not started | — |
| C09 Chat view and composer | not started | — |
| C10 Voice engine | not started | — |
| C11 Voice user experience | not started | — |
| C12 Settings, notifications, bookmarks | not started | — |
| C13 Performance, polish, packaging | not started | — |
| C14 Client guide and release readiness | not started | — |

## Session log (newest first)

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
