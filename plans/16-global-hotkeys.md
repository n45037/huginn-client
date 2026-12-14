# C16 — System-wide mute and deafen hotkeys (Windows)

Status: complete in code; manual Windows smoke pending
Goal: let a member toggle microphone mute and deafen with a rebindable key that
works while Huginn is not focused. Windows is required; Linux and macOS are out
of scope for this chunk.
Prerequisites: C15 complete. Voice mute/deafen already round-trip through
`PATCH /voice`. Qt 6.12.1 has no global-shortcut API.
Read first: `AGENTS.md`, `docs/PLAN.md`, `docs/PROGRESS.md`,
`docs/ui-design.md` (Shortcuts), `src/ui/main_window.*`, `src/app/main.cpp`,
`src/app/preferences.*`, `src/ui/dialogs/settings_dialog.*`, this file.

## Normative reminders

- The pinned `huginn-protocol` snapshot wins over this plan. Hotkeys are a
  client choice; no shortcut is part of the protocol.
- `src/ui` never includes `core/` or `app/`. Native platform code lives only in
  `src/app`; `src/core` and `src/model` never include a QtWidgets header.
- `src/model` stays QtCore-only, so a binding is stored as portable
  `QKeySequence` text and parsed only in `src/ui` and `src/app`.
- The in-app push-to-talk filter is unchanged. C16 adds a native hotkey path,
  not a second `QShortcut` path.
- Global hotkeys are registered only while the member is in voice, and only on
  Windows.
- Every source file starts with the AGPL header in `AGENTS.md`.

## Tasks (5 max)

- [x] **Task 1 — Model, key mapping, preferences.**
  Add `src/model/hotkeys.h` with the action enum, binding list, settings
  snapshot, defaults, and a QtCore-only validity rule (non-modifier key plus at
  least one of Ctrl/Alt/Shift; no Win key; no multi-step sequences). Add
  `src/app/hotkeys/key_mapping.*` mapping Qt keys and modifiers to Win32
  `MOD_*` and virtual-key codes with a whitelist, and extend
  `src/app/preferences.*` with the bindings and the system-wide flag in
  `QSettings`. Unit-test the mapping, validation, and round-trip.

- [x] **Task 2 — Service and Windows backend.**
  Add `src/app/hotkeys/hotkey_backend.h`, `hotkey_service.*`,
  `windows_hotkey_backend.cpp`, and `null_hotkey_backend.cpp`. The Windows
  backend registers `RegisterHotKey(nullptr, id, mods | MOD_NOREPEAT, vk)` on
  the GUI thread and consumes `WM_HOTKEY` through
  `QAbstractNativeEventFilter`, reporting `ERROR_HOTKEY_ALREADY_REGISTERED` as a
  conflict. Unregister on rebind, suspend, leave, and destruction. Wire the
  service in `src/app/main.cpp`: active between `voiceJoined` and `voiceLeft`,
  suspended while Settings is open, failures shown in the status bar.

- [x] **Task 3 — Hotkeys settings page.**
  Add `src/ui/widgets/hotkey_capture_edit.*`, a Hotkeys tab in
  `src/ui/dialogs/settings_dialog.*`, `MainWindow::triggerHotkey` /
  `setHotkeyBindings`, and the wider `openSettingsDialog` signature. The page
  shows both actions, the system-wide toggle, platform support, and
  registration failures. Update Help → Keyboard shortcuts.

- [x] **Task 4 — Tests.**
  Add `tests/unit/test_hotkeys.cpp` covering the mapping, validation,
  preferences, and the service lifecycle against a fake backend. Extend
  `tests/widgets/test_settings_dialog.cpp` for the new page and capture
  behavior, and `tests/widgets/test_main_window.cpp` for `triggerHotkey` and
  `setHotkeyBindings`. Keep `make check` and `make voice-check` green.

- [x] **Task 5 — Documentation and verification.**
  Add ADR 0012, update `docs/PLAN.md`, `docs/architecture.md`,
  `docs/ui-design.md`, `CHANGELOG.md`, and the reference-client shortcut line in
  `CLIENT_GUIDE.md`, and record the Windows smoke result in
  `docs/PROGRESS.md`. Run `make check`, `make voice-check`, `make docs-check`,
  and `make headers-check`.

## Acceptance criteria

- With Huginn unfocused and a voice channel joined, the bound key toggles mute
  and deafen, the nest receives `PATCH /voice`, and the toolbar and voice strip
  follow.
- Hotkeys are registered only while in voice and are released on leave, on
  rebind, while Settings is open, and at exit.
- Holding the key produces one toggle.
- A combination owned by another application reports the conflict, leaves the
  in-app shortcut working, and never crashes.
- On macOS and Linux the page says the feature is unavailable and nothing is
  registered.
- `make check` is green with the new targets; every new source file carries the
  AGPL header.

## Verification

- Unit: key mapping and validation; preferences round-trip; service lifecycle
  (activate, deactivate, suspend, rebind, duplicate bindings, conflict, null
  backend).
- Widgets: Hotkeys page values and signals; capture accept/reject; main-window
  hotkey toggles and rebinding.
- Manual Windows smoke (owner gate, recorded in `PROGRESS.md`): voice-enabled
  build, join voice, focus another app, press both hotkeys, hold for one
  toggle, force a conflict, leave voice, and quit.

## Known gaps

- Linux X11 (`XGrabKey`) and the XDG GlobalShortcuts portal are a later chunk;
  native Wayland sessions have no path yet.
- macOS global hotkeys are not implemented; the page reports the feature as
  unavailable.
- System-wide push-to-talk is deferred because `WM_HOTKEY` is key-down only.
- A disabled system-wide toggle keeps the in-app shortcuts on the persisted
  bindings.

## Stop rule

Stop after the C16 boundary. Update `docs/PROGRESS.md` with a complete hand-off
and do not open the Linux hotkey chunk.
