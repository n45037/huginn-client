# Huginn Client

The reference desktop client for the Huginn network: a fast, native,
TeamSpeak-style application written in C++20 with Qt 6 Widgets. It connects
directly to self-hosted nests, discovers communities through replaceable flocks,
and works without a central account service.

The pinned protocol specification in [`spec/`](spec/) is normative. The client
implements that contract; it does not define it.

## Status

Session 1 bootstrap is complete against protocol `1.0.0-rc.2`. The repository
contains the governing documents, the adopted `CLIENT_GUIDE.md`, the vendored
spec snapshot, and the C01 chunk plan. No application code exists yet.

C01 creates the CMake project, the first window, the Make targets, and CI on
macOS, Linux, and Windows. See [`docs/PLAN.md`](docs/PLAN.md) for the chunk
index and [`docs/PROGRESS.md`](docs/PROGRESS.md) for the exact next task.

The retired Rust/GPUI client is archived at
[`huginn-client-gpui`](https://github.com/n45037/huginn-client-gpui). Nothing in
that repository is developed further.

## First-release scope

In scope: identity with a 24-word recovery phrase, connect by address or invite,
bookmarks, directory (flock) search, channel tree, message history, send, edit,
delete, typing, and voice with push-to-talk, voice activity, mute, deafen, and
per-user volume.

Out of scope: attachments, reactions, emoji picker, GIF picker, several nests at
once, camera video, screen sharing, direct messages, mobile, and web.

## Requirements

- A C++20 compiler:
  - MSVC 2022 on Windows
  - Apple Clang from Xcode 27 on macOS
  - GCC 13 or Clang 18 on Linux
- CMake 3.25 or newer and Ninja.
- Qt 6.12 (Widgets, Network, Svg, Test) installed with aqtinstall or a system
  package.
- vcpkg for libsodium, sqlite3, nlohmann-json, tomlplusplus, and yaml-cpp.
- A voice build also needs the vcpkg `webrtc` port and its toolchain.

C01 adds `scripts/bootstrap.sh` to install Qt and vcpkg into known locations.
Until then, these are targets, not guarantees.

## Commands

```bash
make dev          # build and run the app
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
make package      # build a local release archive under dist/
make sync-spec    # re-vendor the pinned protocol snapshot
make spec-check   # verify the vendored snapshot against the protocol repo
```

Direct equivalents:

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset test
./build/dev/huginn-client --version
```

Release builds are unsigned and updates are manual. Verify the published
`SHA256SUMS` before running a downloaded archive.

## Configuration

The client reads `config.toml` from the platform configuration directory
resolved by `QStandardPaths`. Every key has a default, so the file is optional.
Preferences saved from the Settings pane are stored in the local SQLite cache
and override the config and environment defaults on the next start.

Planned keys:

```toml
[logging]
filter = "info"

[ui]
theme = "dark"          # or "light"

[voice]
input_device = ""       # empty uses the system default
output_device = ""
transmission = "voice_activity" # or "continuous", "push_to_talk"
push_to_talk_key = ""
self_mute = false
self_deaf = false

[discovery]
flocks = []

[notifications]
desktop = true
```

Environment overrides:

| Variable | Meaning |
|---|---|
| `HUGINN_CONFIG` | Path to `config.toml` |
| `HUGINN_DATA_DIR` | Directory for the cache, crash log, and vault |
| `HUGINN_LOG_FILTER` | Overrides `logging.filter` |
| `HUGINN_KEY_STORE` | `keychain` or `file` |
| `HUGINN_FLOCKS` | Comma-separated flock URLs |

Logs go to stderr. The crash log records the time, client version, signal, and
location; it does not dump the environment, configuration, or message contents.

## Repository layout

```text
src/app       entry point, config, logging, crash log, paths
src/core      protocol, API, gateway, store, session, identity, voice
src/model     UI-facing types and ClientService
src/ui        Qt Widgets views, theme, delegates
tests/        unit, integration, widget, live
spec/         vendored huginn-protocol snapshot
docs/         PLAN, PROGRESS, architecture, security, performance, UI, ADRs
plans/        one chunk per session
```

C01 creates the `src/`, `tests/`, `assets/`, and `scripts/` trees. See
[`docs/architecture.md`](docs/architecture.md) for the module boundaries.

## Documentation

- [`CLIENT_GUIDE.md`](CLIENT_GUIDE.md) — implementation guide for third-party
  clients.
- [`docs/PLAN.md`](docs/PLAN.md) — stable plan and chunk index.
- [`docs/architecture.md`](docs/architecture.md) — module boundaries and
  runtime model.
- [`docs/security.md`](docs/security.md) — binding security rules.
- [`docs/performance.md`](docs/performance.md) — measurable performance budget.
- [`docs/ui-design.md`](docs/ui-design.md) — TeamSpeak-style layout and theme.
- [`docs/release.md`](docs/release.md) — packaging, verification, signing
  status, and rollback.
- [`SECURITY.md`](SECURITY.md) — vulnerability reporting and scope.
- [`CHANGELOG.md`](CHANGELOG.md) — user-visible changes.
- [`docs/PROGRESS.md`](docs/PROGRESS.md) — session hand-off.

## License

AGPL-3.0-or-later. See [`LICENSE`](LICENSE). Every source file carries the
project notice defined in [`AGENTS.md`](AGENTS.md). Qt is used under the LGPLv3
and is distributed as separate shared libraries; see
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
