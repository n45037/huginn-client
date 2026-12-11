# ADR 0002 — Voice media stack: libwebrtc through vcpkg

- Status: Accepted
- Date: 2026-12-10
- Decision owners: Huginn client maintainers

## Context

The client needs real-time voice with a desktop audio device module, echo
cancellation, noise suppression, automatic gain control, and Opus at 48 kHz in
20 ms frames on Windows, macOS, and Linux. Video, screen sharing, and data
channels are out of scope for 0.1.0, but the media stack must be stable enough
to build and ship without a separate product effort.

The constraints are:

- A native C++20 build, no webview and no second UI toolkit.
- A static media engine that links into the Qt application.
- BSD-compatible licensing and a patent grant acceptable for an AGPL client.
- A build that fits CI time and an archive budget of 60 MB per platform.
- `HUGINN_VOICE=OFF` must keep producing the normal chat client without the
  media dependency, so unrelated chunks stay fast to build and test.

C02 evaluated the pinned vcpkg `webrtc` port (2026-03-17#1, source commit
`aa217206b9ce8b929dc56d112d670a5931ef8cc1`) on macOS arm64, and set up a manual
three-platform CI job to record Linux and Windows. The alternative was the
libdatachannel stack named in `docs/PLAN.md`.

## Decision

1. Use **libwebrtc** through the vcpkg `webrtc` port at the pinned vcpkg
   baseline `ba0a3af9dbabc56fb515bf9d43f0ab12f95668f0`.
2. Select it with the `voice` manifest feature. `HUGINN_VOICE=ON` maps to that
   feature and compiles `WebRtcVoiceEngine`; `OFF` compiles the null engine.
3. Enable the port's `alsa` feature on Linux. It is inert on macOS and Windows
   and gives Linux a real audio device module; PulseAudio and PipeWire are
   reached through the ALSA plugin. The port's `pulseaudio` feature is not
   enabled: its ADM aborts on a headless runner with no PulseAudio server
   (`audio_device_pulse_linux.cc` thread check) before any device is opened. No
   X11 or PipeWire screen-capture paths are enabled; video is not used.
4. Keep the `VoiceEngine` boundary. C02 proves construction of the peer
   connection factory and the default media stack; C10 adds the session,
   signaling, and device lifecycle behind the same interface.
5. Serve `pffft` from the project overlay `ports/pffft`. The pinned upstream
   Bitbucket workspace was deactivated in December 2026 and returns HTTP 410.
   The overlay builds the pffft copy that WebRTC itself uses, downloaded from
   the Chromium third_party mirror and pinned by SHA-512. This is a source
   relocation, not a version bump; it is removed when vcpkg fixes the port.
6. Do not build QML, examples, tests, or tools from the port. Do not call
   video APIs from the client.
7. Treat a port upgrade as a reviewed change: rerun the manual voice-spike CI
   job, record numbers in this ADR, and verify the factory smoke test.

## Consequences

- The default build and CI stay light with `HUGINN_VOICE=OFF`. The voice build
  is a separate local target and a manual CI job, not a pull-request gate.
- The cold macOS build of the whole dependency graph is about eight minutes;
  Linux and Windows numbers come from the manual `voice-spike` workflow. The
  vcpkg binary cache makes follow-up configures take under ten seconds.
- libwebrtc is statically linked; the release archive grows by the engine and
  its codec dependencies. C13 measures the shipped archive against the 60 MB
  budget and may drop unused codec binaries.
- `THIRD_PARTY_NOTICES.md` gains libwebrtc, its patent grant, pffft, Abseil,
  libsrtp, libvpx, libyuv, AOM, jsoncpp, and OpenSSL notices.
- Linux needs `libasound2-dev` at build time, plus `nasm`
  for the codec assembly on all three platforms. macOS installs `nasm` with
  Homebrew; the Windows runner gets it from vcpkg.
- The engine uses libwebrtc's threads, not Qt threads. Callbacks are forwarded
  to the session thread by the C10 controller; the boundary stays QtCore-only.
- The spike test does not open a device or a socket. It creates the factory
  with the default media stack and passes on headless CI runners.

### C02 measurements (macOS arm64, Apple M1 Max)

| Measure | Value |
|---|---|
| vcpkg baseline | `ba0a3af9dbabc56fb515bf9d43f0ab12f95668f0` |
| webrtc port | `2026-03-17#1`, source `aa217206b9ce8b929dc56d112d670a5931ef8cc1` |
| Cold build, whole graph | about 8 min: 3.8 min for the other 12 ports, 4.1 min for webrtc, 0.3 min for pffft/GN/Ninja |
| Warm configure, binary cache | 7.8 s wall; vcpkg restored 22 packages in 3.7 s |
| webrtc port build alone | 4.1 min |
| Installed manifest tree, debug and release | 640 MB (release libs 44 MB, debug libs 571 MB, headers 19 MB) |
| `libwebrtc.a`, release | 15 MB |
| `libwebrtc.a`, debug | 449 MB |
| `huginn-client`, `HUGINN_VOICE=ON`, debug | 76 MB |
| `huginn-client`, `HUGINN_VOICE=ON`, release | 23 MB unstripped, 19 MB stripped |
| `test_voice_engine`, voice build | passes in 1.2 s offscreen; the factory creates and tears down the Core Audio device |
| Linux x64, GitHub Actions | cold configure and dependencies 1494 s; app build 52 s; warm configure 7 s; 10/10 tests; installed tree 1.1 GB; `libwebrtc.a` 27 MB release, 764 MB debug |
| macOS arm64, GitHub Actions | cold configure and dependencies 768 s; app build 12 s; warm configure 8 s; 10/10 tests; installed tree 636 MB; `libwebrtc.a` 15 MB release, 446 MB debug |
| Windows x64, GitHub Actions | cold configure and dependencies 3456 s; app build 68 s; warm configure 56 s; 10/10 tests; `webrtc.lib` 75 MB release, 666 MB debug |

Cold numbers include source downloads and both debug and release
configurations, which vcpkg builds by default. The hosted runs use the filesystem
vcpkg cache, so the warm configure is seconds. The Linux test failure in the
PulseAudio ADM is fixed by the ALSA-only feature. The Windows tree size includes
vcpkg build and package staging, so it is not comparable with the installed-only
numbers above; the library sizes are.

## C10 implementation notes

- The engine creates the `AudioDeviceModule` itself and owns it through the
  factory. The ADM lives on the engine's worker thread: creation, enumeration,
  selection, and release all run there. Releasing it from the session thread
  trips libwebrtc's `AudioDeviceBuffer` thread check.
- Peer connections, offers, answers, and ICE use the engine signaling thread.
  Session-controller callbacks are marshalled to the session thread with queued
  invocations.
- The peer is the polite endpoint. A server offer that arrives while a local
  offer is outstanding rolls the local offer back, answers the server, and
  sends a fresh offer with a new negotiation ID.
- Opus DTX, FEC, and `maxaveragebitrate` are written into the offer SDP from the
  media policy. The public factory API does not expose a frame duration other
  than 20 ms; a nest that requires 10, 40, or 60 ms receives a clean error and
  leave.
- Remote audio is rendered by libwebrtc's audio mixer. The peer keeps the
  received audio tracks so deafen and server-deafen can disable playout.
- The microphone test uses a separate, short-lived ADM and does not start
  during automated tests.

## Alternatives considered

| Alternative | Why not |
|---|---|
| libdatachannel + libopus + miniaudio + webrtc-audio-processing | Viable fallback, but four libraries to integrate and a weaker desktop audio device story; kept in PLAN as the fallback if the port fails on a platform |
| Building libwebrtc with GN outside vcpkg | More control, much more maintenance, and a second build system; the port already builds both configurations and exports a CMake target |
| GStreamer | Heavier runtime, plugin discovery, and packaging; AEC/NS quality is weaker for this use case |
| Qt Multimedia | No echo cancellation, noise suppression, or AGC; not sufficient for voice chat |
| Raw Opus over UDP | No NAT traversal, jitter buffer, or congestion control; would require inventing transport behavior the protocol does not define |

## References

- `docs/PLAN.md` sections 3 and 10
- `docs/architecture.md` — Voice
- `docs/performance.md`
- `THIRD_PARTY_NOTICES.md`
- vcpkg port: `external/vcpkg/ports/webrtc`
- Overlay: `ports/pffft`
- WebRTC license and patent grant: <https://webrtc.googlesource.com/src/+/refs/heads/main/LICENSE>
