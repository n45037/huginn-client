# Security policy

## Supported versions

The client has no tagged release yet. Security fixes apply to `main` and, after
the first release, to the latest release line.

## Reporting a vulnerability

Report vulnerabilities privately through GitHub's security advisory feature on
the `huginn-client` repository:

<https://github.com/n45037/huginn-client/security/advisories>

Do not open a public issue for a vulnerability. Include:

- A description of the issue and its impact.
- The affected component and version or commit.
- Reproduction steps or a proof of concept.
- Any suggested fix or mitigation.

Do not include real private keys, recovery phrases, access tokens, refresh
tokens, TURN credentials, or production message contents in the report. Use
test-only values.

## Scope

In scope:

- Identity handling, recovery phrase, keychain, and encrypted vault.
- Token storage and refresh.
- TLS and URL validation, redirect policy, and cross-origin handling.
- The REST and gateway protocol implementation.
- Voice signaling, SDP and ICE handling, and media credentials.
- Local cache contents and log or crash-record leakage.
- The Qt Widgets interface, including HTML injection through message text.
- Packaging and the release workflow.

Out of scope:

- Vulnerabilities in a nest or flock server; report those to their repositories.
- The security model of a self-hosted nest, including its ability to read
  messages and media.
- Denial of service that requires control of the local machine.
- Missing hardening that is documented as a known gap in
  [`docs/PROGRESS.md`](docs/PROGRESS.md).

## Disclosure

We aim to acknowledge a report within seven days, agree on a disclosure
timeline, and credit the reporter unless anonymity is requested. A published
tag is immutable; a fix ships as a new patch version.

## Rules for contributors

See [`docs/security.md`](docs/security.md) for the binding rules. In short:

- Never log or commit keys, tokens, recovery phrases, SDP, ICE credentials, or
  message contents.
- Treat every nest, flock, gateway, and user input as untrusted.
- Render message text as escaped plain text, never HTML.
- Never disable TLS verification, including in development builds.
- Keep Qt to LGPL modules and keep the notices current.
