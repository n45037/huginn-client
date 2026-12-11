# ADR 0008 — Unsigned builds and manual updates for 0.1.0

- Status: Accepted
- Date: 2026-12-11
- Decision owners: Huginn client maintainers

## Context

The first public release is a desktop client built by a small project with no
code-signing identities, notarization accounts, or update infrastructure. The
release process must still produce verifiable archives, avoid implying an OS
trust guarantee it does not have, and leave room for signing and automatic
updates later without changing the application architecture.

The platform realities are:

- macOS refuses to launch an unsigned arm64 binary after modification; the
  packaging step must apply an ad-hoc signature. An ad-hoc signature is not a
  Developer ID signature and is not notarized.
- Windows SmartScreen warns for an unsigned executable.
- Linux distributions have no single signing or update mechanism.
- The client already has a pinned protocol snapshot, reproducible builds, and
  a tag-driven release workflow.

## Decision

1. 0.1.0 builds are **unsigned**: no Developer ID, Authenticode, or distribution
   package signature. The macOS bundle receives an **ad-hoc** signature only so
   it can launch on Apple Silicon, and the documentation says it is not
   notarized.
2. Updates are **manual**. The client does not check for updates, download an
   installer, or execute remote update code. There is no update endpoint.
3. Release artifacts are built from an immutable `v<version>` tag by
   `.github/workflows/release.yml`. The tag must equal the CMake project
   version. The workflow builds with `HUGINN_VOICE=ON`, packages the host
   platform, and uploads the archive and checksum.
4. Every archive contains the binary or app bundle, `README.md`, `LICENSE`, and
   `THIRD_PARTY_NOTICES.md`. A combined `SHA256SUMS` file is published with the
   release.
5. The release is created as a GitHub **draft** first. A human reviews the
   artifacts, download sizes, checksum file, and release notes before
   publishing.
6. Signing, notarization, an update check, and automatic installation each need
   a new ADR, CI secrets, and a verified end-to-end run. Do not add them
   informally.

## Consequences

- Users may see Gatekeeper or SmartScreen warnings. The release notes and
  README state this explicitly.
- The macOS archive is ad-hoc signed but not notarized; `codesign --verify`
  passes and `spctl` will not treat it as a trusted Developer ID app.
- The project can still verify integrity through SHA-256 and a tag-pinned build.
- Linux archives rely on the host Qt for the local package until a deploy tool
  is added to the release runner. The release workflow records the tool it
  used; the local `make package` falls back to the installed Qt runtime.
- A bad release is fixed with a patch version; tags are never moved or deleted.
- The first implementation of signing or auto-update must also define key
  custody, revocation, rollback, and a privacy review for update telemetry
  (none is planned for 0.1.0).

## References

- `docs/release.md`
- `scripts/package.sh`
- `.github/workflows/release.yml`
- `THIRD_PARTY_NOTICES.md`
- `SECURITY.md`
