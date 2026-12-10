# C02 — Voice stack spike

Status: complete
Goal: prove or reject the vcpkg `webrtc` port before any product code depends on
it: measure the build, confirm the exported API, wire `HUGINN_VOICE=ON`, and
record the decision in ADR 0002. C02 does not implement the voice session.
Prerequisites: C01 complete. `make check` is green with `VOICE=0`.
Read first: `AGENTS.md`, `docs/PLAN.md`, `docs/PROGRESS.md`,
`docs/architecture.md` (Voice), `docs/performance.md`, this file, and the vcpkg
port under `external/vcpkg/ports/webrtc`.

## Normative reminders

- The engine choice is frozen here; C10 implements the session controller and
  C11 the user experience. Do not build product voice features in C02.
- The `VoiceEngine` boundary stays QtCore-only. `src/core` never includes a
  QtWidgets header and the UI never calls libwebrtc.
- `HUGINN_VOICE=OFF` must keep building and testing without libwebrtc. CI keeps
  using `VOICE=0`; the voice build is a separate, opt-in check.
- Never invent wire behavior. The spike touches no protocol surface.
- Every source file starts with the AGPL header in `AGENTS.md`.
- libwebrtc is BSD-3-Clause with its own patent grant; record it in
  `THIRD_PARTY_NOTICES.md`. Only LGPL Qt modules are linked.

## Tasks (5 max)

- [x] **Task 1 — Measure the vcpkg `webrtc` port.**
  Build `webrtc` with the pinned vcpkg baseline on this machine (macOS arm64),
  cold and warm, and record wall time, install size, and the static archive
  size. Confirm the export set: `unofficial::webrtc::webrtc`, transitive
  dependencies, include paths, and the exported compile definitions. Confirm
  that the built library contains the desktop audio device module (Core Audio
  on macOS), echo cancellation, noise suppression, automatic gain control, and
  Opus. Record the numbers in ADR 0002 and `docs/PROGRESS.md`.

- [x] **Task 2 — Wire the voice build.**
  Remove the CMake guard that rejects `HUGINN_VOICE=ON`. Map the option to the
  vcpkg manifest `voice` feature, find `unofficial-webrtc`, link
  `unofficial::webrtc::webrtc`, and select the real engine at compile time.
  Add `WebRtcVoiceEngine` behind the existing boundary: it owns a
  `webrtc::PeerConnectionFactoryInterface` and answers `available()` and
  `backendName()` from the factory, without acquiring a device or opening a
  network socket. Keep `NullVoiceEngine` for `HUGINN_VOICE=OFF`.

- [x] **Task 3 — Voice engine smoke test.**
  Add `test_voice_engine` to the normal CTest run for both engine builds. With
  the voice feature it constructs the engine, asserts a non-null factory, and
  checks that the factory reports a usable audio device module only when one
  exists; the test must pass on a headless CI runner with no audio hardware.
  The `VOICE=0` build asserts the null engine reports itself unavailable.

- [x] **Task 4 — ADR 0002 and a manual CI spike job.**
  Write ADR 0002 with the measured numbers, the platform matrix, the range of
  supported triplets, licensing, packaging impact, and the fallback
  (libdatachannel) with a re-plan note for C10/C11. Add a manual
  `workflow_dispatch` voice-spike job that builds the port on macOS, Linux, and
  Windows, records cold and warm wall time plus installed size, and does not
  gate pull requests.

- [x] **Task 5 — Verification and hand-off.**
  Run `make check` (voice off) and `make voice-check` (voice on). Update
  `docs/architecture.md`, `docs/performance.md` if a budget changed,
  `THIRD_PARTY_NOTICES.md`, `CHANGELOG.md`, `docs/PROGRESS.md`, and this file.

## Acceptance criteria

- `-DHUGINN_VOICE=ON` configures, builds, and passes CTest with the pinned
  vcpkg baseline; `-DHUGINN_VOICE=OFF` still builds and tests without libwebrtc.
- `test_voice_engine` passes with and without the feature and does not require
  an audio device.
- macOS cold and warm build numbers, install size, and archive size are
  recorded. Linux and Windows numbers are recorded from CI or listed as a
  platform exception with the exact command that will produce them.
- ADR 0002 is accepted and names the engine, version, license, and fallback.
- `make check` is green; no protocol-visible behavior changed.
- No secret, token, key, or production data is committed.

## Verification

- `make voice-check` — configured, built, and linked against the pinned port;
  CTest passes 5 of 5, including `test_voice_engine` (1.2 s, creates and tears
  down the Core Audio device offscreen).
- `make check` — green with `VOICE=0`; 5 of 5 tests, headers, layers, and
  clang-format pass.
- `make docs-check` — 19 Markdown files, 71 links, 21 guide sections.
- macOS arm64 cold build of the whole graph — about 8 minutes; warm configure
  with the vcpkg binary cache — 7.8 s.
- `libwebrtc.a` — 15 MB release, 449 MB debug. Installed debug and release
  manifest tree — 640 MB.
- `huginn-client` with `HUGINN_VOICE=ON` — 76 MB debug; 23 MB release,
  19 MB stripped.
- Both binaries print client 0.1.0, Qt 6.12.1, protocol 1.0.0-rc.2. The voice
  build reports `voice backend: webrtc available: true` and starts offscreen.
- Linux and Windows numbers are pending the first manual `voice-spike` CI run;
  the workflow is committed.
- The pinned pffft download (bitbucket.org/jpommier/pffft) returned HTTP 410
  because the workspace was deactivated. `ports/pffft` serves the Chromium
  third_party copy that WebRTC builds, pinned by SHA-512; no version was
  changed.

## Stop rule

Do not start C03. Update `docs/PROGRESS.md` with a complete hand-off and stop.
