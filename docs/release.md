# Release process

Status: C13 implements the local packaging script, the tag-driven release
workflow, and the 0.1.0 policy. The first release is ready to tag; no tag has
been pushed from this session.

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
- A bad release gets a patch version. Tags are never moved, force-updated, or
  deleted.

## Policy for 0.1.0

- Builds are **unsigned** and not notarized. macOS Gatekeeper and Windows
  SmartScreen may warn. The macOS bundle receives an ad-hoc signature only so
  it can launch on Apple Silicon; that is not a Developer ID signature. See
  [ADR 0008](adr/0008-unsigned-builds.md).
- Updates are **manual**. The client does not check for updates, download an
  installer, or execute a remote update.
- Release artifacts are built from a clean `v*` tag by
  `.github/workflows/release.yml`. The workflow verifies the tag, builds with
  `HUGINN_VOICE=ON`, tests `--version`, packages the host platform, and
  uploads the archive and checksum.
- The GitHub release is created as a **draft**. Review the artifacts and notes
  before publishing.
- Every archive contains `README.md`, `LICENSE`, and `THIRD_PARTY_NOTICES.md`.
- A combined `SHA256SUMS` file is published with the archives.

## Platform artifacts

| Platform | File | Contents |
|---|---|---|
| macOS | `huginn-client-<version>-macos-<arch>.zip` | `Huginn.app` with the binary, Info.plist, deployed Qt frameworks/plugins, notices |
| Linux | `huginn-client-<version>-linux-<arch>.tar.gz` | binary, notices; the release runner uses a deploy tool when available |
| Windows | `huginn-client-<version>-windows-<arch>.zip` | binary, Qt DLLs/plugins from `windeployqt`, notices |
| All | `SHA256SUMS` | SHA-256 of every archive |

The macOS archive is also staged as a `.app`; its `Info.plist` carries the
version, bundle identifier `dev.huginn.client`, the microphone usage string,
and the minimum system version. `macdeployqt` deploys the Qt frameworks and
platform/image plugins. Unneeded SQL drivers are removed before the ad-hoc
signature.

## Local packaging

```bash
make package                 # release build with voice + dist archive
# or, with an existing release tree:
./scripts/package.sh build/release
```

`make package` configures `build/release` with `HUGINN_VOICE=ON` by default. Set
`PACKAGE_VOICE=OFF` for a light archive. Artifacts and checksums are written to
`dist/`, which is gitignored.

Verification performed for the local macOS arm64 archive:

```text
version           0.1.0
Qt                6.12.1
protocol          1.0.0-rc.2
archive           dist/huginn-client-0.1.0-macos-arm64.zip
archive size      about 33 MB compressed
app size          about 83 MB uncompressed
Info.plist        plutil -lint: OK
signature         codesign --verify --deep --strict: OK (ad-hoc)
packaged --version prints 0.1.0 / Qt 6.12.1 / 1.0.0-rc.2
```

Linux and Windows archives are built by the release workflow on their runners.
The local script uses `linuxdeployqt`/`windeployqt` when present and otherwise
falls back to the installed Qt runtime. The first tag run must verify both.

## Release workflow

1. Move the `Unreleased` changelog entries into a `0.1.0` section.
2. Run the gate: `make check`, `make voice-check`, `make docs-check`,
   `make headers-check`, `make package`, and `make perf`.
3. Verify the archive on a clean machine/profile:
   - macOS: `plutil -lint`, `codesign --verify`, extract and run `--version`.
   - Linux: extract on a clean distribution and run `--version`.
   - Windows: extract on a clean user profile and run `--version`.
4. Commit the release notes and tag `v0.1.0` from that commit.
5. Let the release workflow create the draft with all archives and
   `SHA256SUMS`.
6. Download each asset, verify the checksum, publish the draft.
7. Announce the release and the unsigned/manual-update policy.

## Pre-release gate

```bash
make check
make voice-check
make docs-check
make headers-check
make package
make perf
```

The release workflow additionally verifies the tag, builds with voice, and
runs the packaged `--version` before uploading.

## Signing and notarization

First-release builds are unsigned. Do not describe them as signed, notarized,
or verified by the operating system. Ad-hoc signing on macOS only satisfies the
runtime requirement. A future signing decision needs its own ADR, CI secrets,
and a reproducible signing and notarization step. Never commit a certificate
or private signing key.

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
