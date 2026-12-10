# C01 — Foundation

Status: complete
Goal: create a buildable, testable C++20/Qt 6 project with CI, the repository
documents, and the vendored spec. The app opens an empty window.
Prerequisites: Session 1 bootstrap complete. No application code exists.
Read first: `AGENTS.md`, `docs/PLAN.md`, `docs/PROGRESS.md`,
`docs/architecture.md`, `docs/security.md`, `docs/performance.md`,
`docs/ui-design.md`, this file.

## Normative reminders

- Qt is pinned to `6.12.x`. No QML, Qt Quick, webview, or second UI framework.
- All widget code lives in `src/ui`; `src/core` never includes a QtWidgets
  header.
- Never block the GUI thread. Network, database, crypto, and voice work runs on
  the session thread.
- Use only LGPL Qt modules. GPL-only modules are forbidden.
- No endpoint, opcode, field, or event may be invented. The pinned spec in
  `spec/` is normative.
- Every source file starts with the AGPL header in `AGENTS.md`.

## Tasks (5 max)

- [x] **Task 1 — CMake project and app window.**
  Add `CMakeLists.txt`, `CMakePresets.json` (dev, test, release), and
  `vcpkg.json` with the base dependencies and a `voice` feature. Target
  `huginn-client` links Qt Core, Gui, Widgets, Network, and Svg. `src/app`
  creates `QApplication`, handles `--version` and `--help` before any GUI, and
  opens a placeholder `MainWindow` reading "Not connected". Add the
  `VoiceEngine` interface and a `NullVoiceEngine` so `-DHUGINN_VOICE=OFF`
  builds without libwebrtc. `--version` prints the client, Qt, and pinned spec
  versions.

- [x] **Task 2 — Tooling and commands.**
  Add `scripts/bootstrap.sh` to install Qt 6.12 with aqtinstall into
  `$HUGINN_QT_ROOT` (default `~/.huginn/qt`) and clone vcpkg at a pinned commit
  into `external/vcpkg`. Add the Make targets in `AGENTS.md` and
  `docs/architecture.md`. Add `.clang-format`, `.clang-tidy`, `.clangd`,
  `.gitignore`, `.gitattributes` (LF), `.editorconfig`, and
  `scripts/check_headers.py`. Export `compile_commands.json` from the Makefile
  and presets. Fail the build on compiler warnings.

- [x] **Task 3 — Runtime plumbing.**
  Add TOML config with `HUGINN_*` environment overrides (`HUGINN_CONFIG`,
  `HUGINN_DATA_DIR`, `HUGINN_LOG_FILTER`, `HUGINN_KEY_STORE`, `HUGINN_FLOCKS`),
  categorized logging to stderr with redaction helpers, a crash handler that
  records only time, version, signal, and location, and platform paths from
  `QStandardPaths`. Store no secrets in config or logs.

- [x] **Task 4 — Tests and CI.**
  Add one Qt Test target registered with CTest. Add CI `check` on macOS,
  Ubuntu, and Windows with `QT_QPA_PLATFORM=offscreen` and `VOICE=0`. Add a
  `contract` job using the vendored checker in `tools/contract` and a `docs`
  job running `make docs-check` and `make headers-check`. Add
  `scripts/check_docs.py` for relative links, anchors, the 21 guide sections,
  and the pinned spec version.

- [x] **Task 5 — Documents and spec.**
  Confirm `README.md`, `docs/architecture.md`, `docs/security.md`,
  `docs/performance.md`, `docs/ui-design.md`, `docs/release.md`, ADR 0001, and
  ADR 0003 exist and are accurate. Confirm `CHANGELOG.md`, `SECURITY.md`,
  `THIRD_PARTY_NOTICES.md` (with the Qt notice and source offer), the adopted
  `CLIENT_GUIDE.md`, the spec snapshot, `SPEC_VERSION`, and `SPEC_SOURCE`.
  Record the dependency pins from `vcpkg.json` in `docs/architecture.md`.

## Acceptance criteria

- `make check` is green locally on macOS and CI is green on macOS, Linux, and
  Windows, or a platform exception is recorded in `docs/PROGRESS.md`.
- `./huginn-client --version` prints the client, Qt, and spec versions, and
  `--help` exits before GUI startup.
- The window opens with "Not connected" and exits cleanly.
- `make docs-check` and `make headers-check` are green.
- The vendored snapshot passes the contract check.
- No endpoint, opcode, field, or event is invented.
- No secret, token, key, or production data is committed.

## Verification

- `make check` — green locally on macOS arm64; 4 of 4 tests pass.
- `make docs-check` — green: 17 files, 67 links, 21 guide sections.
- `make headers-check` — green: 26 source files.
- `python3 scripts/check_layers.py` — green.
- `clang-format` — green with the repository `.clang-format`.
- `clangd --check=src/ui/main_window.cpp` — `All checks completed, 0 errors`
  using `build/dev/compile_commands.json`.
- `make tidy` — clang-tidy with `.clang-tidy` over 12 source files; zero
  user-code warnings.
- `./build/dev/huginn-client --version` — prints client 0.1.0, Qt 6.12.1,
  protocol 1.0.0-rc.2.
- `./build/dev/huginn-client --help` — prints usage before GUI startup.
- Offscreen GUI smoke — process stayed alive for three seconds and created the
  crash log in an owner-only data directory.
- Contract check — `make spec-check` runs the vendored checker in
  `tools/contract` against `spec/`; it passed with `1.0.0-rc.2`, 99 golden,
  94 invalid, 93 schemas covered, and a verified manifest.
- CI — green on macOS, Linux, and Windows for commit `2bdb8db` (run
  [48602775737](https://github.com/n45037/huginn-client/actions/runs/48602775737)):
  the three-platform `check` matrix, `docs`, and pinned `contract` jobs pass.
- `cmake --preset dev` — requires `QTDIR` and `external/vcpkg`; the Makefile
  passes both explicitly and is the supported local path.

## Stop rule

Do not start C02. Update `docs/PROGRESS.md` with a complete hand-off and stop.
