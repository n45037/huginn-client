# C05 — Discovery, authentication, directory, Connect dialog

Status: complete
Goal: connect to a nest from an address or invite (or through a flock), validate
its discovery document, authenticate the local identity with the challenge
protocol, and store the token pair securely. Add the Connect dialog.
Prerequisites: C04 complete. Identity works and `make check` is green with 10
tests.
Read first: `AGENTS.md`, `docs/PLAN.md`, `docs/PROGRESS.md`,
`docs/security.md`, `docs/architecture.md`, `spec/openapi/nest.v1.yaml`
(Discovery and Auth), `spec/openapi/flock.v1.yaml` (Discovery and Directory),
`spec/schemas/nest/well-known.yaml`, `spec/docs/conventions.md` sections 5–7,
`spec/docs/flock.md`, `spec/docs/errors.md`, this file.

## Normative reminders

- The protocol snapshot in `spec/` is normative. Never invent an endpoint,
  field, error code, or event.
- The user-entered origin is the trust anchor. Reject a discovery document that
  moves the API or gateway to another origin. HTTPS only, except loopback HTTP
  for tests and development.
- Never disable TLS verification and never follow redirects on authenticated
  requests.
- Tokens and private keys live only in the encrypted security boundary. Never
  log or persist them in plaintext.
- `src/core` never includes QtWidgets. Widgets talk to `model` interfaces.
- Every source file starts with the AGPL header in `AGENTS.md`.
- API v1 is additive: ignore unknown fields and feature-gate optional behavior
  on discovery metadata.

## Tasks (5 max)

- [x] **Task 1 — HTTP client and discovery.**
  Add `src/core/api/http_client.*` on `QNetworkAccessManager`: HTTPS-only
  remote URLs (loopback HTTP allowed), no redirects, request timeout, JSON
  limits, and a typed `ApiError` carrying status, code, details, and request ID
  without the body. Add `src/core/api/discovery.*`: fetch
  `/.well-known/huginn`, validate same-origin `api.base_url` and gateway URL,
  parse versions, features, and limits, and choose the highest common REST
  version. Tests use an in-process loopback fake nest.

- [x] **Task 2 — Authentication and token storage.**
  Add `src/core/api/auth.*`: challenge, verify, register, refresh, and logout.
  Build the canonical signing bytes exactly as
  `HUGINN-AUTH-V1\n<nest_id>\n<challenge>`, sign with the identity, and validate
  the token pair schema. Store the token pair through the secure store, bound to
  the public key and nest origin; serialize refreshes and clear both on logout.
  Never retain the response body or tokens in `ApiError`.

- [x] **Task 3 — Flock directory.**
  Add `src/core/api/flock.*`: fetch `/.well-known/huginn-flock.json` and search
  `/api/v1/nests` with `q`, `tag`, `feature`, `limit`, and opaque cursors.
  Validate the flock origin, ignore unknown fields, and map errors to the same
  `ApiError`. The client works with zero flocks configured.

- [x] **Task 4 — Connect dialog and wiring.**
  Add `src/ui/dialogs/connect_dialog.*`: nest address or invite input,
  directory search results, connecting progress, and the documented error
  states. Emit an intent through a `model` interface; the app owns discovery and
  authentication. Add a fake nest/flock integration test covering success,
  wrong version, bad TLS/origin, invalid invite, registration closed, and
  unreachable host. Add the first live smoke against a disposable nest if one
  is available; otherwise record the exact command and the gap.

- [x] **Task 5 — Verification and hand-off.**
  Run `make check`, `make ui-test`, `make live-test` (or record the environment
  gap), and `make docs-check`. Update PLAN, architecture, security,
  CLIENT_GUIDE if any client-visible behavior is clarified, CHANGELOG, PROGRESS,
  and this file.

## Acceptance criteria

- A discovery document is accepted only when it is same-origin, HTTPS, and has a
  common REST version; otherwise a typed error reaches the dialog.
- Challenge → sign → verify returns a token pair; the canonical bytes are
  covered by a fixture test.
- Tokens are stored in the keychain/vault bound to the public key and origin,
  are never logged, and are cleared on logout.
- Flock search returns typed results and handles an unreachable flock without
  blocking the GUI thread.
- The Connect dialog shows connecting, unreachable, incompatible, invalid
  invite, and registration-closed states from a fake nest.
- `make check` is green and `make docs-check` passes.

## Stop rule

Do not start C06. Update `docs/PROGRESS.md` with a complete hand-off and stop.

## Verification

- `make check` — green locally on macOS arm64 with 14 tests.
- `test_discovery` — valid document, same-origin API and gateway enforcement,
  unsupported REST version, malformed document, and URL policy.
- `test_auth` — canonical auth bytes, challenge → sign → verify, registration
  after `not_registered`, registration closed, refresh, logout, token
  persistence and reload, and the full `ConnectService` flow.
- `test_flock` — listed and unreachable results, delisted filtering, cross-origin
  rejection, and an unreachable flock.
- `test_connect_dialog` — empty address, success, failure text, and directory
  results.
- Live test gap: no disposable nest or flock is available in this environment,
  so `make live-test` was not run. The exact command remains `make live-test`
  with `HUGINN_LIVE_NEST_URL` and `HUGINN_LIVE_FLOCK_URL` when C07 materializes
  the harness; the fake in-process servers cover the flows above.
