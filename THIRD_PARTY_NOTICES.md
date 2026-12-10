# Third-party notices and licenses

This file lists the third-party components distributed with the Huginn Client
and the notices their licenses require. It is a required part of every release
archive. The exact versions are pinned in `vcpkg.json`, `CMakeLists.txt`, and
the build documentation in C01; update this file in the same change that adds,
removes, or upgrades a component.

## Qt

The Huginn Client uses Qt 6.12.1 under the **GNU Lesser General Public
License, version 3 (LGPLv3)**.

Qt is Copyright (C) The Qt Company Ltd. and other contributors.
<https://www.qt.io/>

Qt modules used:

- Qt Core
- Qt Gui
- Qt Widgets
- Qt Network
- Qt Svg
- Qt Test (tests only)
- Qt DBus (Linux only)

Qt is distributed as separate shared libraries alongside the application. It is
not statically linked in official builds.

In accordance with the LGPLv3:

- The complete corresponding source code of the Qt libraries used is available
  from The Qt Company at <https://download.qt.io/> and from the Qt source
  repository at <https://code.qt.io/>.
- The written offer for the Qt source ships in the release notes and can be
  obtained by contacting the maintainer.
- You may replace the Qt libraries with modified, interface-compatible versions
  and re-run the application with them.
- The LGPLv3 and GPLv3 license texts are included in the release archive.

Nothing in the Huginn Client's license (AGPL-3.0-or-later) restricts the rights
granted by the LGPLv3 for the Qt libraries.

## Bundled and linked libraries

The following components are planned for the first release. Each entry records
the license that applies; the build and release checks verify that the notice
is present.

| Component | Version | License | Use |
|---|---|---|---|
| libsodium | 1.0.22 | ISC | Ed25519, BLAKE2b, and secure memory |
| SQLite | 3.55.0 | Public domain | Local cache |
| nlohmann/json | 3.12.0 | MIT | JSON parsing and generation |
| toml++ | 3.5.1 | MIT | Configuration |
| yaml-cpp | 0.9.0 | MIT | Fixture manifests in tests |
| Lucide icons | vendored subset | ISC | Interface icons (SVG subset) |
| qtkeychain | 0.18.0 | BSD-3-Clause | OS keychain integration |
| libwebrtc | 2026-03-17#1 (vcpkg port) | BSD-3-Clause with patent grant | Voice media engine |
| libopus | 1.6.1, through libwebrtc | BSD-3-Clause | Opus codec |
| Abseil | through libwebrtc | Apache-2.0 | libwebrtc dependency |
| libsrtp | through libwebrtc | BSD-3-Clause | libwebrtc dependency |
| libvpx | through libwebrtc | BSD-3-Clause | libwebrtc dependency; video is out of scope for 0.1.0 |
| pffft | Chromium third_party `7048751`, through libwebrtc | FFTPACK BSD-like | FFT for audio processing |
| BIP39 English wordlist | vendored, 2048 words | MIT | Recovery phrase encoding |
| libyuv | through libwebrtc | BSD-3-Clause | libwebrtc dependency; video is out of scope for 0.1.0 |
| AOM | through libwebrtc | BSD-3-Clause with patent grant | libwebrtc dependency; video is out of scope for 0.1.0 |
| jsoncpp | through libwebrtc | MIT | libwebrtc dependency |
| OpenSSL | through libwebrtc and vcpkg | Apache-2.0 | TLS for REST, gateway, and media transports |

libwebrtc is statically linked into the application. Its BSD-3-Clause license
and the WebRTC patent grant are reproduced in the release archive. `pffft` is
fetched by the project overlay `ports/pffft` from the Chromium source mirror
because the upstream Bitbucket workspace was deactivated in December 2026; the
overlay pins the exact blobs by SHA-512.

The vcpkg baseline is `ba0a3af9dbabc56fb515bf9d43f0ab12f95668f0`; exact
versions are locked by `vcpkg.json` and the baseline commit.

Fallback voice stack, used only if C02 rejects libwebrtc:

| Component | Version | License | Use |
|---|---|---|---|
| libdatachannel | planned, C02 fallback | MPL-2.0 | Peer connection and media transport |
| miniaudio | planned | Unlicense or MIT-0 | Audio capture and playback |
| webrtc-audio-processing | planned | BSD-3-Clause | Echo cancellation, noise suppression, gain control |

## Test-only tools

| Component | License | Use |
|---|---|---|
| Qt Test | LGPLv3 | Test harness |
| aqtinstall | MIT | Development and CI Qt installation |
| vcpkg | MIT | Dependency builds |

Test-only tools are not distributed with the application.

## Protocol snapshot

The `spec/` directory is a vendored snapshot of `huginn-protocol`, licensed
AGPL-3.0-or-later. It is normative for wire behavior and is not modified by
this repository.

## Maintainer note

This notice is written before the dependency set is final because C01 and C02
must not add a component without its license text. When a dependency changes:

1. Add or update its row here.
2. Add its license text to the release archive's notice bundle.
3. Confirm the change with `make headers-check` and the release check.
