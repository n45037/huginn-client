# Performance

Status: C03 recorded the first shell baseline. The budget below is binding from
C01; C13 tunes against it.

## Budget

Measured on the development machine (Apple M1 Max, macOS). CI records the same
numbers on every run and fails only when a value doubles; a single slow run is
reported, not fatal.

| Measure | Target | How measured |
|---|---|---|
| Cold start to first frame | ≤ 300 ms | `scripts/perf.sh`: process start to the first painted frame marker |
| Idle memory, connected, one chat tab, no voice | ≤ 60 MB | Resident set after 60 idle seconds |
| Idle memory while in voice | ≤ 120 MB | Resident set after 60 idle seconds in a voice channel |
| Idle CPU | ≤ 0.5% of one core | Average over 60 idle seconds |
| Wake-ups while idle | None faster than once per second | Timer and event counters in a debug build |
| Scrolling a 10,000-message channel | 60 fps, ≤ 8 ms per frame | Frame timing while scrolling at a constant speed |
| Opening a channel with 1,000 cached messages | ≤ 100 ms | Click to first painted frame |
| Keystroke to paint in the composer | ≤ 10 ms | Input timestamp to paint timestamp |
| Enter to visible pending message | ≤ 16 ms | Key event to optimistic row painted |
| Voice, mouth to ear on a local network | ≤ 150 ms | Loopback probe with an impulse marker |
| Voice CPU on the development machine | ≤ 8% of one core | Average over 60 seconds of active speech |
| Memory growth over one hour of active chat | ≤ 10 MB | Resident set delta |
| Downloaded archive per platform | ≤ 60 MB | Release artifact size |

The network round-trip time shown in the status bar is the duration of the most
recent REST request. The client sends no keep-alive requests for it.

## Design rules that protect the budget

1. Never block the GUI thread. Network, database, crypto, and voice run on the
   session or engine threads.
2. The chat timeline keeps a bounded window of rows in the view. Older pages are
   loaded on demand and pruned from the widget model, not only from the cache.
3. The tree updates in place. A full rebuild happens only on a full resync.
4. Message text is rendered with a cached document per row. Parse once, reuse
   while the row is visible.
5. Icons are loaded once and shared through an icon registry.
6. No polling. Timers exist only for heartbeat supervision, typing expiry, and
   status animation, and none fire faster than once per second while idle.
7. The status bar shows a value only when something changed.
8. Logging is disabled below `info` in release builds unless the user enables
   debug logging.

## Baseline log

C03 appends the first measured baseline to this file. Later chunks append a row
when their feature is expected to move a number.

| Date | Build | Start | Idle RSS | Voice RSS | Idle CPU | Scroll | Notes |
|---|---|---|---|---|---|---|---|
| 2026-12-10 | dev Debug, macOS arm64 (M1 Max), offscreen | 311 ms | — | — | — | — | initial shell probe; about 200 ms was Qt font alias population. |
| 2026-12-11 | dev Debug, macOS arm64, offscreen | 111 ms | — | — | — | — | `Sans Serif` alias removed for the offscreen platform; probe measures the shell first frame before identity and services. |
| 2026-12-11 | release, macOS arm64, offscreen, voice ON | 110 ms | — | — | — | — | median of 5; packaged binary reports 0.1.0 / Qt 6.12.1 / 1.0.0-rc.2. |

## Regressions

A regression above the target is recorded in `docs/PROGRESS.md` with the
measurement, the suspected cause, and a follow-up task. Do not hide a
regression by changing the target; change the target only with an ADR.

## Startup probe

`make perf` builds the dev binary and runs `scripts/perf.sh`, which starts
`huginn-client --startup-probe` five times with `QT_QPA_PLATFORM=offscreen`.
The app shows the shell, processes the first paint without user input, prints
`startup_ms=N`, and exits. The number covers process startup through the first
shell frame and deliberately excludes the OS keychain identity read and the
session service setup, which happen after the first frame. The release build is
the one compared against the 300 ms budget.

The navigation identity read is the largest variable in the full cold start.
It moves after the first frame in C13; a slow keychain can still freeze the
shell while it completes, and a future release should move it to a worker and
show a loading state.
