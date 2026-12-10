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

### Changed

- The client is now the native, TeamSpeak-style C++/Qt application. The retired
  Rust/GPUI client is archived as
  [`huginn-client-gpui`](https://github.com/n45037/huginn-client-gpui).
