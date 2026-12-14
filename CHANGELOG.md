# Changelog

All notable changes to the Huginn Client are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses
semantic versions for the client build. The pinned protocol version is tracked
separately in [`SPEC_VERSION`](SPEC_VERSION).

No release has been tagged from this tree yet. The release process is in
[`docs/release.md`](docs/release.md).

## [Unreleased]

### Added

- Bootstrap of the C++20 / Qt 6 Widgets client repository: governing documents,
  the adopted third-party client guide, the C01 chunk plan, and the pinned
  `1.0.0-rc.2` protocol snapshot.
- C01 foundation: CMake 3.25 and vcpkg build with Qt 6.12.1, a warning-as-error
  C++20 toolchain, and presets for development, tests, and release.
- Placeholder main window with File/Quit and Help/About, `--version`, and
  `--help`, all before GUI startup where possible.
- TOML configuration with `HUGINN_*` environment overrides, validation,
  safe fallbacks, and flock URL checks.
- stderr logging with redaction of bearer tokens, token fields, challenges,
  signatures, and passwords.
- Crash log with the client version, UTC time, and signal, in an owner-only
  data directory.
- `VoiceEngine` boundary with a null engine; the WebRTC build is gated until
  C02.
- Four Qt Test targets, CTest integration, and offscreen execution.
- Repository checks for documentation links and anchors, AGPL headers, and
  module boundaries.
- Compile database export, a committed `.clangd` for clangd, and a `make tidy`
  target backed by `.clang-tidy`.
- CI for macOS, Linux, and Windows, plus documentation and pinned protocol
  contract jobs.
- ADR 0001 (Qt 6 Widgets and LGPL) and ADR 0003 (CMake, vcpkg, pinned Qt).
- C02 voice stack: `HUGINN_VOICE=ON` builds the pinned vcpkg libwebrtc port and
  the `WebRtcVoiceEngine`, which creates a peer connection factory with the
  default media stack (desktop audio device, echo cancellation, noise
  suppression, gain control, Opus).
- `test_voice_engine` covers both engine builds, including headless runs with
  no audio device.
- A manual three-platform `voice-spike` CI job records cold and warm build
  time, installed size, and test results for the voice build.
- ADR 0002 (libwebrtc through vcpkg) and the `ports/pffft` overlay for the
  deactivated upstream download.
- C10 voice engine: REST join/leave/update, session-tagged `VOICE_SIGNAL`,
  the polite libwebrtc media peer with DTX/FEC/bitrate policy, STUN/TURN,
  loopback negotiation and glare rollback, self mute/deafen, voice-activity and
  push-to-talk gating, server mute/deafen reflection, listen-only joins, device
  enumeration/selection, a microphone test path, and the `voice.state` /
  `voice.speaking` roster. A member without SPEAK publishes no audio track.
- C11 voice UI: participant and speaking rows under voice channels, a voice
  strip with mute/deafen/leave and a level meter, toolbar and menu voice
  actions, hold-to-talk, the audio dialog with input/output devices,
  transmission mode and a microphone test, persisted voice preferences, and
  per-channel rosters. The Settings toolbar entry opens the focused audio
  dialog until C12 adds the full settings page.
- C12 settings, notifications, and bookmarks: the Settings dialog with live
  dark/light switching, notification preferences, identity and About pages, a
  local `QSettings` preference store, saved-nest bookmarks with reconnect and
  removal, mention and mention-everyone parsing, channel unread markers, and
  best-effort desktop notifications gated on mention and active-channel state.
- C13 release packaging: `make package` builds a voice release and stages a
  macOS app bundle with deployed Qt frameworks, notices, an ad-hoc signature,
  and `SHA256SUMS`; a tag-driven release workflow drafts three-platform
  archives; release docs and ADR 0008 define unsigned builds and manual
  updates. The offscreen font-alias startup cost was removed, the shell first
  frame measures 110 ms in release, and the data-folder and settings
  placeholders are gone.
- C14 client guide and release readiness: the reference implementation notes and
  section 19 map now describe the C++20/Qt 6 Widgets client, non-goals are
  explicit, ADR 0009 records guide maintenance, and the 0.1.0 release checklist
  is complete. No release tag is created automatically.
- C16 global voice hotkeys: rebindable mute and deafen shortcuts, a Hotkeys
  settings page with a capture field, persisted bindings, and a Windows
  `RegisterHotKey` backend that is active only while in voice and suspended
  while Settings is open. macOS and Linux report the system-wide path as
  unavailable through a null backend. ADR 0012 records the decision.

### Fixed

- C17 voice reconnect recovery: media control no longer blocks the session
  thread that owns the gateway socket, so voice work cannot starve gateway
  reads and heartbeat acknowledgements. Gateway closes, resumes, and session
  stalls are logged. A fresh `READY` resyncs once; a resumed session does not
  clear the cache, and the client rejoins the last voice channel with its self
  mute/deafen state after a reconnect. Trickled ICE candidates are no longer
  discarded when the negotiation id has moved on; the ufrag decides staleness.
  ADR 0013 records the decision.

### Changed

- The client is now the native, TeamSpeak-style C++/Qt application. The retired
  Rust/GPUI client is archived as
  [`huginn-client-gpui`](https://github.com/n45037/huginn-client-gpui).
