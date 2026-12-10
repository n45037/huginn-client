# Release process

Status: bootstrap stub. C13 completes this file and adds the packaging scripts
and the tag-driven workflow.

## Versioning

- The client version is the project version in `CMakeLists.txt`, currently
  `0.1.0`.
- A release tag is `v<client version>`. The release workflow refuses a tag that
  does not match the project version.
- The protocol version is independent and lives in [`SPEC_VERSION`](../SPEC_VERSION).
  A client release never changes the pinned protocol version implicitly; use
  `make sync-spec` in a separate, reviewed change.
- `CHANGELOG.md` follows Keep a Changelog. Move `Unreleased` entries into a new
  version section before tagging.

## Policy for 0.1.0

- Builds are **unsigned** and not notarized. macOS Gatekeeper and Windows
  SmartScreen may warn.
- Updates are **manual**. The client does not check for updates, download an
  installer, or execute a remote update.
- Release artifacts are built from a clean `v*` tag by CI.
- Every archive contains `README.md`, `LICENSE`, and `THIRD_PARTY_NOTICES.md`.
- A combined `SHA256SUMS` file is published with the archives.
- The tag is immutable. A bad build gets a patch version.

## Platform artifacts (planned)

| Platform | File | Contents |
|---|---|---|
| macOS | `huginn-client-<version>-macos-<arch>.zip` | `Huginn.app` with the binary, `Info.plist`, notices |
| Linux | `huginn-client-<version>-linux-<arch>.tar.gz` | binary, notices |
| Windows | `huginn-client-<version>-windows-<arch>.zip` | binary, Qt libraries, notices |
| All | `SHA256SUMS` | SHA-256 of every archive |

## Pre-release gate

To be completed by C13:

```bash
make check
make ui-test
make docs-check
make headers-check
make package
```

Verify the macOS bundle with `plutil -lint`, run `--version` from the packaged
binary, and verify the checksums. Test the Linux archive on a clean
distribution and the Windows zip from a clean user profile.

## Signing and notarization

First-release builds are unsigned. Do not describe them as signed, notarized,
or verified by the operating system. A future signing decision needs its own
ADR, CI secrets, and a reproducible signing and notarization step. Never commit
a certificate or private signing key.

## Rollback and bad releases

- Never move, force-update, or delete a tag used for a release.
- If an artifact is broken, mark the release as a pre-release or remove the
  asset, publish a patch version immediately, and update the release notes.
- If a security issue is involved, follow [`../SECURITY.md`](../SECURITY.md).
- If the protocol pin changes, cut a new client version; do not retag.

## Qt distribution

Qt is distributed as separate shared libraries with the application. Every
archive includes the LGPL and GPL license texts, a statement that Qt is used,
and the written offer for the Qt source required by the LGPL. The exact wording
is recorded in [`../THIRD_PARTY_NOTICES.md`](../THIRD_PARTY_NOTICES.md).
