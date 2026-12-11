# C12 — Settings, notifications, bookmarks

Status: complete
Goal: make the shell configurable, remember nests, and surface new messages
outside the active channel. This is the first half of M4 Release.
Prerequisites: C11 complete. The shell, session, store, and voice controls work.
Read first: `AGENTS.md`, `docs/PLAN.md` sections 8–10, `docs/PROGRESS.md`,
`docs/ui-design.md`, `docs/security.md` (Settings and notifications), this file.

## Normative reminders

- The config file and environment are startup defaults, not the source of
  truth for mutable preferences.
- Never persist private keys, recovery phrases, tokens, or passwords.
- Desktop notifications are optional, local only, and never sent to a nest.
- Message text is plain text. Do not render HTML in a notification or dialog.
- Widgets emit intents through the app; they do not touch the database.
- Every source file starts with the AGPL header in `AGENTS.md`.

## Tasks (5 max)

- [x] **Task 1 — Preferences and the settings dialog.**
  Add an app preferences store for theme and notification choices, a Settings
  dialog with Appearance, Notifications, Voice, Identity, and About pages, and
  live theme switching. The dialog receives values and emits intents; the app
  applies and persists them.

- [x] **Task 2 — Bookmarks.**
  Save a bookmark when a session starts, list bookmarks in a dialog, remove
  them, and reconnect from a bookmark by opening the Connect dialog with the
  address prefilled. Enable the Bookmarks toolbar and menu actions.

- [x] **Task 3 — Mention parsing and unread markers.**
  Parse `mentions` and `mention_everyone` from `Message`, mark the self mention,
  update unread counts in the tree for messages outside the active channel, and
  clear the marker when the channel opens.

- [x] **Task 4 — Desktop notifications.**
  Add a local notifier (system tray where available), gate it on the preferences,
  ignore self-authored messages and the active channel, support mentions-only,
  and include only the channel, author, and a short plain-text body.

- [x] **Task 5 — Tests, screenshots, verification, hand-off.**
  Widget tests for the settings and bookmarks dialogs, a session test for
  bookmark persistence, chat-model tests for mentions, updated baselines, and
  `make check`, `make voice-check`, `make docs-check`, and `make perf`. Done:
  24/24 test targets pass in both builds; the settings, bookmarks, preferences,
  mention, unread, and notification-gating tests cover the new behavior. PLAN,
  architecture, security, UI design, CHANGELOG, PROGRESS, and this file were
  updated.

## Acceptance criteria

- Theme and notification choices survive a restart and apply without a
  reconnect.
- The Settings dialog shows the public identity and version information and can
  open the voice audio dialog.
- A connected nest appears in Bookmarks; removing it persists; connecting from
  a bookmark opens the prefilled Connect dialog.
- New messages outside the active channel raise an unread marker, and mentions
  can drive a desktop notification when enabled.
- Self messages and the active channel never notify.
- `make check` and `make voice-check` are green; screenshots are updated.

## Verification

- `test_settings_dialog`, `test_bookmarks_dialog`, `test_main_window`, and
  `test_session` cover the new behavior.
- `test_chat_model` covers mention parsing.
- `test_preferences` — config defaults and QSettings round trip.
- `test_settings_dialog` — current values, theme, notifications, audio intent.
- `test_bookmarks_dialog` — list, connect, remove, empty state.
- `test_session` — bookmark save, list, and remove.
- `test_chat_model` — mention parsing and notification gating.
- `test_channel_tree_model` and `test_main_window` — unread counts and clearing.
- `make check` and `make voice-check`: 24/24 both builds.
- `make docs-check`: 36 Markdown files, 84 links, 21 guide sections.
- `make perf`: recorded in PROGRESS; C13 owns release tuning.

## Known gaps

- Full unread synchronization with `read_states` is C13 polish; C12 tracks
  session-local counts from dispatch events and clears them when a channel
  opens. A community refresh may reset them to the nest's advisory values.
- Notification actions (reply, open channel) are not defined by the protocol
  and are not added; clicking the notification only activates the window.
- The tray icon is best-effort. Headless and tray-less environments get no
  desktop notification and must not fail.

## Stop rule

Do not start C13. Update `docs/PROGRESS.md` with a complete hand-off and stop.
