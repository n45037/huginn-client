# C13 — Performance, polish, packaging

Status: complete
Goal: produce a local release archive, finish the release process, and remove
the remaining placeholder surfaces. This is the second half of M4 Release.
Prerequisites: C12 complete. Settings, bookmarks, notifications, and voice work.
Read first: `AGENTS.md`, `docs/PLAN.md` sections 11–14, `docs/PROGRESS.md`,
`docs/release.md`, `docs/performance.md`, `THIRD_PARTY_NOTICES.md`, this file.

## Normative reminders

- Release builds come from a clean tag; the tag must match the project version.
- Builds are unsigned and updates are manual for 0.1.0 (ADR 0008).
- Every archive includes `README.md`, `LICENSE`, and `THIRD_PARTY_NOTICES.md`.
- Never commit a certificate, signing key, build tree, or packaged archive.
- Never statically link Qt in official builds.
- Every source file starts with the AGPL header in `AGENTS.md`.

## Tasks (5 max)

- [x] **Task 1 — Packaging.**
  Add `scripts/package.sh` and a real `make package` target. Build a release
  tree, stage a macOS `Huginn.app` or the platform equivalent, run
  `macdeployqt`/`windeployqt` when present, include the license and notices,
  write `SHA256SUMS`, and keep artifacts under `dist/`. Done:
  `scripts/package.sh` and `make package` build a release with voice by
  default. The local macOS arm64 archive is about 33 MB compressed, 83 MB
  uncompressed, with a valid ad-hoc signature and `Info.plist`.

- [x] **Task 2 — Release workflow and docs.**
  Add the tag-driven release workflow, complete `docs/release.md`, write ADR
  0008 for unsigned builds and manual updates, and update the README/PLAN/
  CHANGELOG release notes. Done: `.github/workflows/release.yml` verifies the
  tag, builds with voice on three platforms, uploads archives, combines
  checksums, and creates a draft release. ADR 0008 is accepted.

- [x] **Task 3 — Polish.**
  Remove remaining C-chunk placeholders, implement Tools/Open data folder, fix
  the Settings tooltip, and review disabled controls and empty states. Keep the
  widgets model-driven. Done: the Settings tooltip, bookmarks menu entry, and
  Tools/Open data folder are live; no chunk placeholder remains in the UI.

- [x] **Task 4 — Performance and package verification.**
  Build the release binary, run the startup probe, inspect idle resource use
  where practical, package an archive, verify `--version` from the package,
  check the SHA-256, and record the numbers in `docs/performance.md` and
  PROGRESS. Done: release startup is 110 ms median (shell first frame, before
  the identity keychain read), debug is 111 ms, and the offscreen `Sans Serif`
  alias cost was removed. The full cold start still includes a variable
  keychain read after the first frame.

- [x] **Task 5 — Verification and hand-off.**
  `make check`, `make voice-check`, `make docs-check`, `make headers-check`, and
  `make package`. Update PLAN, architecture, release, performance, CHANGELOG,
  PROGRESS, and this file. Done: 24/24 tests in both builds, docs-check and
  headers-check green, package verified, and the hand-off updated.

## Acceptance criteria

- `make package` produces a platform archive under `dist/` with the binary,
  README, LICENSE, notices, and a checksum.
- The packaged binary reports the client, Qt, and protocol versions.
- The release docs and tag workflow match the actual artifacts.
- No `C12`/`C13` placeholder text remains in the UI.
- `make check` and `make voice-check` are green, and the release startup probe
  is recorded.

## Verification

- `make check`, `make voice-check`, `make docs-check`, `make headers-check`.
- `make package`; inspected the archive (33 MB), ran the packaged `--version`,
  verified `codesign --verify --deep --strict`, `plutil -lint`, and the
  SHA-256 checksum.
- `scripts/perf.sh <release binary>`.

## Known gaps

- Linux and Windows archives are produced by the release workflow on their
  runners; only the host platform is verified locally. The script uses the
  platform deploy tool when it exists and documents the fallback. The first tag
  run must verify both.
- The shell first frame is 110 ms release, but the synchronous keychain read
  happens after it and can still freeze the window for seconds. Move it to a
  worker and add a loading state in a later release.
- `macdeployqt` prints a non-fatal Mimer SQL driver dependency error while
  removing unavailable plugins. The archive keeps only `libqsqlite` and passes
  the signature check.
- Notarization and Authenticode signing are out of scope for 0.1.0 (ADR 0008).
- A live nest smoke test is still unavailable.

## Stop rule

Do not start C14. Update `docs/PROGRESS.md` with a complete hand-off and stop.
