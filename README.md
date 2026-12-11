# Huginn Client

The reference desktop client for the Huginn network: a fast, native,
TeamSpeak-style application written in C++20 with Qt 6 Widgets. It connects
directly to self-hosted nests, discovers communities through replaceable flocks,
and works without a central account service.

The pinned protocol specification in [`spec/`](spec/) is normative. The client
implements that contract; it does not define it.

## Status

C01–C14 are complete against protocol `1.0.0-rc.2`; the tree is ready for a human `v0.1.0` tag. The repository builds a
C++20/Qt 6.12 application with the themed TeamSpeak-style shell, a portable
Ed25519 identity with a 24-word recovery phrase and keychain or vault storage,
settings and notifications, bookmarks, chat, a polite libwebrtc voice path,
`--version` and `--help`, TOML configuration with environment overrides, stderr
logging with secret redaction, a crash log, twenty-four Qt Test targets,
offscreen screenshot baselines, a startup probe, local release packaging, and
CI on macOS, Linux, and Windows. `HUGINN_VOICE=ON` adds the pinned libwebrtc
engine; the default build stays light with the null engine. First run creates or
restores the identity. ADR 0001, ADR 0002, ADR 0003, and ADR 0008 record the
toolkit, voice, build, and release decisions.

The release candidate is `0.1.0`. `make package` produces a local archive under
`dist/`; the tag-driven workflow creates a draft GitHub release. Builds are
unsigned (ad-hoc on macOS) and updates are manual. The tag is a human release
action. See [`docs/release.md`](docs/release.md) for verification and rollback,
and [`CLIENT_GUIDE.md`](CLIENT_GUIDE.md) for the third-party implementation
guide.
[`docs/PLAN.md`](docs/PLAN.md) is the chunk index and
[`docs/PROGRESS.md`](docs/PROGRESS.md) is the session hand-off.

The retired Rust/GPUI client is archived at
[`huginn-client-gpui`](https://github.com/n45037/huginn-client-gpui). Nothing in
that repository is developed further.

## First-release scope

In scope: identity with a 24-word recovery phrase, connect by address or invite,
bookmarks, directory (flock) search, channel tree, message history, send,
typing, and voice with push-to-talk, voice activity, mute, and deafen.
Message edit/delete, attachments, reactions, and per-user volume remain later
work; per-user volume needs a protocol-defined track-to-user mapping.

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
- On macOS and Linux, `autoconf`, `automake`, and `libtool` for the libsodium
  port.
- A voice build (`HUGINN_VOICE=ON`) also needs `nasm`, the vcpkg `webrtc`
  port, and on Linux the ALSA and PulseAudio development headers
  (`libasound2-dev`). The first build compiles libwebrtc and is
  slow; later builds use the vcpkg binary cache.
- On Linux, qtkeychain needs `libsecret-1-dev`; macOS uses the Security
  framework and Windows uses Credential Manager.

Run `./scripts/bootstrap.sh` once to install Qt and vcpkg into known locations
(`~/.huginn/qt` and `external/vcpkg`). The Makefile and presets assume that
layout; set `QTDIR` and `VCPKG_ROOT` to override it.

## Commands

```bash
make dev          # build and run the app
make build        # cmake --build
make test         # ctest
make ui-test      # offscreen widget and screenshot tests
make lint         # clang-format check
make tidy         # clang-tidy over src and tests
make check        # lint + test + build; VOICE=0 skips voice
make voice-check  # build and tests with the voice feature
make live-test    # disposable nest and flock, then the live suite
make perf         # startup probe median
make docs-check   # links, anchors, guide sections, spec version
make headers-check
make package      # release build with voice + archive under dist/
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
Preferences saved from the Settings pane will be stored in the local SQLite
cache in a later chunk and will override the config and environment defaults.

Implemented keys:

```toml
[logging]
filter = "info"

[ui]
theme = "dark"          # or "light"

[security]
key_store = "keychain"  # or "file"

[discovery]
flocks = []

[notifications]
desktop = true
```

Voice device, transmission, and push-to-talk keys arrive with C11; unknown
sections are ignored until then.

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

The `src/`, `tests/`, `scripts/`, and `.github/` trees exist at C01. `assets/`
arrives with the theme and icons in C03. See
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
