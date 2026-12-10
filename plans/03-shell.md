# C03 — Design system and static shell

Status: complete
Goal: replace the placeholder window with the TeamSpeak-style static shell, the
light and dark theme tokens, the first offscreen widget tests with screenshot
baselines, and the first performance baseline.
Prerequisites: C02 complete. `make check` is green with `VOICE=0`.
Read first: `AGENTS.md`, `docs/PLAN.md`, `docs/PROGRESS.md`,
`docs/ui-design.md`, `docs/performance.md`, `docs/architecture.md`, this file.

## Normative reminders

- Qt Widgets only. No QML, Qt Quick, webview, or second UI framework.
- All widget code lives in `src/ui`. `src/core` and `src/model` never include a
  QtWidgets header.
- Widgets render model data and emit intents; they do not call REST, the
  gateway, the store, or the voice engine.
- Use only LGPL Qt modules.
- Every source file starts with the AGPL header in `AGENTS.md`.
- A user interface change updates the screenshot baselines in the same commit.
- No endpoint, opcode, field, or event may be invented.

## Tasks (5 max)

- [x] **Task 1 — Theme tokens and palette.**
  Add `src/ui/theme.*` with the light and dark tokens from `docs/ui-design.md`,
  a `QPalette` for every role, a small style sheet for the custom surfaces, the
  per-platform UI font, and `applyTheme()`. Read the theme from config and
  `HUGINN_THEME`; default to dark. Use the Fusion style so the palette is
  honored consistently on all three platforms.

- [x] **Task 2 — Static main window shell.**
  Replace the placeholder central label with the menu bar, toolbar, splitter,
  channel tree, tab strip, chat welcome, composer, voice strip, and status bar
  from `docs/ui-design.md`. Add a small `src/model/shell_state.h` value type so
  tests and the future session controller can populate the shell without
  widgets touching services. Disconnected controls are disabled with a tooltip
  that explains why. Every region has an object name and an accessible name.

- [x] **Task 3 — Widget tests and screenshot baselines.**
  Add `tests/widgets/test_main_window.cpp` registered with CTest. It applies
  both themes, checks the disconnected and connected states, and compares
  `QWidget::grab()` against per-platform baselines under
  `tests/widgets/baselines/<platform>/`. Missing baselines skip with an
  instruction; `HUGINN_UPDATE_BASELINES=1` writes them. Generate and commit the
  macOS baselines; Linux and Windows baselines are generated on those platforms
  and uploaded on failure.

- [x] **Task 4 — Performance baseline.**
  Add a hidden `--startup-probe` mode that prints `startup_ms=` after the first
  event-loop turn and exits. Add `scripts/perf.sh` and make `perf` measure the
  median of five runs offscreen. Record the first baseline in
  `docs/performance.md`.

- [x] **Task 5 — Verification and hand-off.**
  Run `make check`, `make ui-test`, `make perf`, and `make docs-check`. Update
  `docs/PLAN.md`, `docs/architecture.md`, `docs/ui-design.md` if a decision
  changed, `CHANGELOG.md`, `docs/PROGRESS.md`, and this file.

## Acceptance criteria

- The window shows the shell at 1024x700 with a 760x500 minimum, the five
  menus, the toolbar, the tree/chat split, the composer, the voice strip, and
  the status bar.
- Both themes apply the documented tokens and the UI font; switching via
  `HUGINN_THEME` works.
- The disconnected state shows the welcome page and disabled composer and voice
  controls; a connected state renders sample tree rows, tabs, and messages
  without network access.
- Widget tests pass offscreen and compare against committed baselines on macOS;
  missing platform baselines skip with an actionable message.
- `make perf` prints a median startup time and `docs/performance.md` records it.
- `make check` is green and no protocol-visible behavior changed.

## Stop rule

Do not start C04. Update `docs/PROGRESS.md` with a complete hand-off and stop.

## Verification

- `make check` — green locally on macOS arm64; 6 of 6 tests pass.
- `make ui-test` — the offscreen widget test passes with the four macOS
  baselines; missing platform baselines skip with an instruction.
- `make perf` — startup median 311 ms over five runs (dev Debug, offscreen).
- `make docs-check` — 20 Markdown files, 75 links, 21 guide sections.
- The connected shell renders rooms, channels, unread badges, a mention, a
  voice channel with two participants, chat messages, and the status bar with
  no network access.
- Both themes and the disconnected, reconnecting, and online states are
  captured in `tests/widgets/baselines/macos/`.

## Notes

- Linux and Windows baselines still need a run on those platforms with
  `HUGINN_UPDATE_BASELINES=1`; until then the screenshot cases skip there.
- The two-line tree row and the chat delegate arrive with C08 and C09. The
  shell uses stock `QTreeWidget` rows and a plain-text `QTextBrowser`.
