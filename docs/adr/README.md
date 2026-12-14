# Architecture decisions

Status: C01 and C02 decisions are accepted. Each chunk writes the ADRs
assigned below before or with the code it governs.

New ADRs start at 0001 in this repository. The retired GPUI client's ADRs are
history and are not copied; they are reachable in the archived
`huginn-client-gpui` repository.

| ADR | Title | Written in | Status |
|---|---|---|---|
| [0001](0001-qt-widgets.md) | Qt 6 Widgets as the UI toolkit, with LGPL compliance | C01 | accepted |
| [0002](0002-voice-stack.md) | Voice media stack: libwebrtc through vcpkg | C02 | accepted |
| [0003](0003-build-toolchain.md) | CMake, vcpkg manifest, and pinned Qt | C01 | accepted |
| [0004](0004-threads-session.md) | Threads and the session controller | C06 | accepted |
| [0005](0005-cache-outbox.md) | Cache schema and outbox | C07 | accepted |
| [0006](0006-keychain-vault.md) | Keychain with an encrypted-file fallback | C04 | accepted |
| [0007](0007-chat-rendering.md) | Chat rendering with item delegates and text documents | C09 | accepted |
| 0008 | Unsigned builds and manual updates | C13 | not started |
| 0009 | Taking over `CLIENT_GUIDE.md` | C14 | not started |
| [0010](0010-session-thread-timing.md) | Session-thread move deferred to C08 | C07 | accepted |
| [0011](0011-session-thread-c09.md) | Session-thread move lands with ClientService in C09 | C08 | accepted |
| [0012](0012-global-hotkeys.md) | System-wide voice hotkeys with Win32 RegisterHotKey | C16 | accepted |
| [0013](0013-voice-control-thread.md) | Voice control never blocks the session thread | C17 | accepted |

## Format

Each ADR uses:

```text
# ADR NNNN — Title

- Status: Proposed | Accepted | Superseded
- Date: YYYY-MM-DD
- Decision owners: Huginn client maintainers

## Context
## Decision
## Consequences
## Alternatives considered
## References
```

Never rewrite an accepted ADR to hide a reversal. Add a new ADR and mark the old
one superseded.
