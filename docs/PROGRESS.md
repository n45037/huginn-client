# PROGRESS.md — Huginn Client

Updated: 2026-12-10 by OpenCode (C01 Foundation)

## Hand-off

- **Last session:** 2026-12-10 — completed C01 Foundation: CMake/Qt project,
  application skeleton, config, logging, crash handling, null voice boundary,
  tests, CI, scripts, and ADRs.
- **Current chunk:** C01 — Foundation. **Status: complete.**
- **Next chunk:** C02 — Voice stack spike.
- **Exact next task:** materialize `plans/02-voice-spike.md` from the chunk
  index in `docs/PLAN.md`, then C02 Task 1 — build the vcpkg `webrtc` port and
  record cold and warm build times on the three platforms.
- **Build/test:** `make check` is green locally on macOS arm64:
  - `make lint`: headers, layers, and clang-format pass.
  - `make test`: 4 of 4 Qt Test targets pass.
  - `make docs-check`: 17 Markdown files, 69 links, 21 guide sections, protocol
    `1.0.0-rc.2` pinned.
  - Contract check against the pinned protocol snapshot passes: `1.0.0-rc.2`,
    99 golden, 94 invalid, 93 schemas covered.
  - `./build/dev/huginn-client --version` prints client 0.1.0, Qt 6.12.1, and
    protocol 1.0.0-rc.2.
  - Offscreen GUI smoke stayed alive for three seconds and created `crash.log`
    with mode 0600 and a 0700 data directory.
  - `clangd --check=src/ui/main_window.cpp` reports `All checks completed,
    0 errors` against `build/dev/compile_commands.json`.
- **CI:** `.github/workflows/ci.yml` is green on all three platforms for
  commit `01b70c6` (run
  [48610762991](https://github.com/n45037/huginn-client/actions/runs/48610762991)):
  the three-platform `check` matrix, `docs`, and pinned `contract` jobs pass.
  The first hosted runs exposed environment issues, now fixed: aqt 3.3.0
  cannot resolve the Qt 6.11+ split repository layout, the protocol RC.2 tag
  is not on GitHub, MinGW won the Windows compiler pick, the header scan walked
  the downloaded `vcpkg/` tree, libsodium needs autotools on Linux and macOS,
  and Windows tests need Qt's `bin` on `PATH`. GitHub Actions was degraded
  during the first macOS attempt; the queued job was canceled and re-run after
  recovery.
- **Git:** C01 is committed and pushed. The repository is public at
  `n45037/huginn-client`.

### What works

- **Build:** CMake 3.25 project with Qt 6.12.1 and vcpkg manifest mode,
  C++20, warnings as errors, and `CMakePresets.json` for dev/test/release.
  `make dev`, `build`, `test`, `lint`, `check`, `docs-check`, `headers-check`,
  `sync-spec`, and `spec-check` work.
- **Toolchain:** `scripts/bootstrap.sh` installs Qt 6.12.1 with aqtinstall and
  vcpkg at the pinned baseline. `scripts/sync-spec.sh` re-vendors the protocol
  snapshot and records its version and manifest hash.
- **Application skeleton:** `QApplication` startup, `--version` and `--help`
  before GUI startup, unknown-option rejection, a 1024x700 placeholder window
  with a File/Quit and Help/About menu, an About box with all three versions,
  and a "Not connected" status bar.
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
- **Voice boundary:** `VoiceEngine` interface and a null engine that reports
  itself unavailable. CMake rejects `HUGINN_VOICE=ON` until C02.
- **Tooling:** `make build` exports `build/dev/compile_commands.json`; the
  committed `.clangd` points clangd at it, and a `clangd --check` of
  `main_window.cpp` reports zero errors. `make tidy` runs clang-tidy over
  `src` and `tests` with the committed `.clang-tidy` and reports zero
  user-code warnings.
- **Checks:** `scripts/check_headers.py`, `check_layers.py`, and
  `check_docs.py`, with the module boundary enforced and 26 source files
  carrying the AGPL header.
- **Tests:** build info, config/defaults/TOML/overrides/validation, log
  redaction, and crash report formatting.
- **Documents:** ADR 0001 (Qt 6 Widgets and LGPL) and ADR 0003 (CMake, vcpkg,
  pinned Qt) accepted. PLAN, architecture, README, CHANGELOG, notices, and
  this hand-off updated.

### What is stubbed or broken

- **Voice is null.** C02 selects and proves libwebrtc before C10 wires it.
  `make voice-check` fails by design with "added in C02".
- **No protocol, network, store, identity, or session code.** C04–C09.
- **No widget tests or screenshot baselines.** C03.
- **No live suite.** `make live-test` fails by design until C05.
- **No performance baseline.** `make perf` fails by design until C03.
- **No packaging.** `make package` fails by design until C13.
- **Config is read-only.** Saved settings and drafts arrive with the store.
- **CI is green** on macOS, Linux, and Windows for commit `01b70c6`; see the
  hand-off. Keep the environment fixes in place.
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
- **vcpkg baseline is pinned** to
  `ba0a3af9dbabc56fb515bf9d43f0ab12f95668f0` in `vcpkg.json` and CI. Changing it
  is a reviewed change; update the pins in PLAN, architecture, and notices.
- **Qt uses the `signals` macro.** Never name a variable or parameter
  `signals` in a Qt translation unit.
- **C++ raw strings:** a pattern containing `)"` terminates `R"(...)"; use a
  custom delimiter such as `R"re(...)re"` (fixed in `logging.cpp`).
- **clang-format is a Homebrew LLVM tool on macOS,** not part of Xcode.
  `make lint` skips the check when it is missing; CI installs it with the
  runner image.
- **Offscreen Qt logs a font-family warning** on macOS
  (`Sans Serif` alias). It is cosmetic; C03 sets the real font stack.
- **Do not build Qt through vcpkg.** The `qtkeychain` port uses Qt 5; build
  qtkeychain from source against Qt 6 in C04.
- **`HUGINN_VOICE=ON` is rejected by CMake.** Do not remove the guard without
  C02's ADR and a working engine.
- **`spec/` is a vendored snapshot.** Never hand-edit it. `make sync-spec`
  expects a built snapshot from `huginn-protocol`.
- **The contract checker is vendored in `tools/contract`.** The protocol
  RC.2 tag and its source commit exist only in the local `huginn-protocol`
  checkout, not on GitHub, so CI cannot check them out. `make spec-check` runs
  the vendored checker; update it only from the protocol repository and keep
  the protocol license header.
- **`aqtinstall` is pinned to an upstream commit.** Release 3.3.0 cannot
  resolve the Qt 6.11+ split repository layout on Windows; the pinned commit
  `4c759852b1108cc801d8e24979136b895b5155d4` adds it. Do not replace it with
  the release until a newer release contains the fix.
- **CI pins the Linux runner to `ubuntu-24.04`.** The `ubuntu-latest` label
  rolled to the 26.04 image, whose apt sources currently expose only the
  Microsoft repository, so system packages cannot be installed. Move the pin
  only after that image is fixed.
- **CI uses MSVC on Windows.** The bash `configure` step puts MinGW first on
  `PATH`; the workflow sets up MSVC and passes `-DCMAKE_CXX_COMPILER=cl`.
  Keep both. The test step also prepends `$QTDIR/bin` to `PATH`; without it a
  missing Qt DLL opens a modal Windows error dialog and hangs CTest. The test
  step has a five-minute timeout as a guard.
- **clangd reads `build/dev/compile_commands.json`.** The Makefile and the
  `dev` preset export it, and the committed `.clangd` points at it. Rerun
  `make build` after changing dependencies. clangd diagnostics are a
  convenience; `make check` is the gate.
- **Tool directories are skipped by the checks.** `.qt/` and `vcpkg/` are
  downloaded into the workspace in CI; `check_headers.py` and `check_docs.py`
  skip them. Do not scan them.
- **The protocol RC.2 tag is local-only.** Pushing `spec-v1.0.0-rc.2` is a
  protocol-repository release action; this client pins the snapshot and the
  vendored checker instead.
- **The old client is archived.** Do not open sessions in `../client-gpui`.

### Commands

```bash
./scripts/bootstrap.sh          # one-time Qt + vcpkg setup
make dev                        # build and run
make build
make test
make lint
make check
make docs-check
make headers-check
make spec-check
make sync-spec
make voice-check                # fails until C02, by design
make perf                       # fails until C03, by design
make live-test                  # fails until C05, by design
make package                    # fails until C13, by design
```

Direct:

```bash
export QTDIR="$HOME/.huginn/qt/6.12.1/macos"
export VCPKG_ROOT="$PWD/external/vcpkg"
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="$QTDIR" \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build/dev
ctest --test-dir build/dev --output-on-failure
./build/dev/huginn-client --version
```

### Open questions and gaps

- C02 must confirm the vcpkg `webrtc` port on all three platforms: export set,
  desktop audio device module, echo and noise processing, build time, and
  archive size. If it fails, fall back to libdatachannel and re-plan C10/C11.
- CI needs its first observed run. Watch the Qt install step, the vcpkg cache,
  the Linux runtime libraries, and the Windows Ninja setup.
- Confirm the organization name and domain (`Huginn` / `huginn.dev`) so
  `QStandardPaths` locations are stable before the first release.
- Choose whether the first release signs builds; the current plan is unsigned
  with manual updates (ADR 0008, C13).
- Decide whether to ship a system-wide push-to-talk hotkey. The first release
  uses an in-application shortcut only.
- Cross-repo follow-up: `protocol/docs/media.md` section 6.1 names webrtc-rs
  0.21 for the release-candidate media validation. Generalize it to "the
  reference client's WebRTC stack" after C02; this changes a released snapshot
  and needs a new candidate tag.
- Cross-repo follow-up: `protocol`, `nest`, and `flock` still describe the
  client as the Rust/GPUI application in a few places.
- `protocol`, `nest`, and `flock` have local commits not pushed to GitHub
  (three, three, and two on 2026-12-10). Unrelated to this repository.

## Current state

| Item | State |
|---|---|
| Git repository | `main`, C01 commit, origin on GitHub |
| Protocol snapshot | `1.0.0-rc.2`, source and manifest SHA-256 recorded |
| Build system | CMake 3.25 + Ninja + vcpkg manifest + Qt 6.12.1 |
| Application | window, `--version`, `--help`, About, status bar |
| Config | TOML + environment overrides, validation |
| Logging | stderr with redaction |
| Crash log | version, time, signal; 0600 in a 0700 data directory |
| Voice | interface + null engine; real stack in C02 |
| Tests | 4 unit targets, CTest, offscreen |
| CI | three-platform check, docs, contract; not yet observed |
| Docs | PLAN, PROGRESS, architecture, security, performance, UI, release, ADR 0001/0003 |
| Current chunk | C01 complete |
| Next | C02 |

## Chunk status

| Chunk | Status | Commit |
|---|---|---|
| Session 1 bootstrap | complete | `68caece` |
| C01 Foundation | complete | C01 commit |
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
