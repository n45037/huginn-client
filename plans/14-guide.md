# C14 — Client guide and release readiness

Status: complete
Goal: make `CLIENT_GUIDE.md` accurate for this C++/Qt client and close the 0.1.0
readiness checklist. This is the final chunk of M4 Release.
Prerequisites: C13 complete. Packaging, release docs, settings, chat, and voice
work.
Read first: `AGENTS.md`, `docs/PLAN.md` (especially sections 12–14),
`docs/PROGRESS.md`, `CLIENT_GUIDE.md`, `docs/release.md`, this file.

## Normative reminders

- The pinned `huginn-protocol` snapshot wins over this guide and the code.
- The guide separates protocol requirements from C++/Qt implementation choices.
- Non-goals for 0.1.0 must be labelled, not silently described as implemented.
- A protocol-visible change updates the guide in the same change set.
- Every source file starts with the AGPL header in `AGENTS.md`.

## Tasks (5 max)

- [x] **Task 1 — Rewrite the reference implementation notes.**
  Replace Rust/GPUI crate references with this client's modules, correct the
  claims for non-goals, and update the adoption notice and implementation
  choice wording. Cover discovery, HTTP, gateway, cache, chat, voice, video,
  settings, and testing. Done: the adoption notice, discovery/HTTP/gateway/
  cache/chat/voice/video/settings/testing notes, and the non-goal claims now
  describe this client.

- [x] **Task 2 — Rewrite the implementation map.**
  Replace the crate map and packaging/update map with real `src/`, `tests/`,
  `scripts/`, and `.github/` paths, and state the 0.1.0 non-goals, including
  per-user volume. Done: the map lists real `src/`, `tests/`, `scripts/`, and
  `.github/` paths and records the 0.1.0 non-goals.

- [x] **Task 3 — Release readiness.**
  Add ADR 0009 for taking over the guide, complete the README status, PLAN and
  release index, and confirm the unsigned/manual-update policy and artifact
  verification from C13. Done: ADR 0009 is accepted and README/PLAN/release
  docs state that the tag is a human action.

- [x] **Task 4 — Final verification.**
  Run `make check`, `make voice-check`, `make docs-check`, `make headers-check`,
  `make perf`, and `make package`; verify the packaged `--version` and checksum.
  Done: all checks pass and the packaged archive verifies.

- [x] **Task 5 — Hand-off.**
  Update PLAN, PROGRESS, CHANGELOG, README, and this file. Stop at the C14
  boundary; do not create or push a release tag without an explicit user
  request. Done: PLAN, PROGRESS, CHANGELOG, README, and this file are updated;
  no tag was created.

## Acceptance criteria

- `CLIENT_GUIDE.md` has no Rust/GPUI implementation map and no claim that a
  0.1.0 non-goal is implemented.
- The guide still contains the quickstart, MVP walkthrough, common mistakes,
  glossary, and AI usage sections.
- The release readiness checklist matches the scripts and workflow.
- All checks are green and the local archive verifies.
- No release tag is created automatically.

## Verification

- `make check`, `make voice-check`, `make docs-check`, `make headers-check`,
  `make perf`, `make package`.
- Search the guide for `crates/`, `GPUI`, `Tokio`, `clippy`, and stale crate
  names.
- `plutil -lint`, `codesign --verify --deep --strict`, packaged `--version`,
  and the SHA-256 checksum.

## Known gaps

- The project is ready for a 0.1.0 tag but the tag is a human release action.
- Linux and Windows archives are built by the release workflow and have not
  been verified locally.
- The identity keychain read still happens after the first frame and can freeze
  the shell on a slow keychain.
- No disposable nest or flock was available for the live suite.

## Stop rule

This is the last chunk in the plan. Update `docs/PROGRESS.md` with a complete
hand-off, but do not push a release tag.
