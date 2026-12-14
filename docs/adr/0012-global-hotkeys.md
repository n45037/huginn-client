# ADR 0012 — System-wide voice hotkeys with Win32 RegisterHotKey

- Status: Accepted
- Date: 2026-12-14
- Decision owners: Huginn client maintainers

## Context

C16 adds rebindable mute and deafen hotkeys that work while Huginn is not the
foreground application. The in-app mute (`Ctrl+Shift+U`) and deafen
(`Ctrl+Shift+D`) shortcuts already exist, but Qt 6.12 has no global-shortcut
API and the reference target for this chunk is Windows.

The feature must not behave like a keystroke logger. It only needs two toggle
chords, it should avoid consuming keys while the user is configuring other
applications, and it must keep working when the nest connection or the voice
engine handles the actual state change.

## Decision

1. **Native Win32 registration.** The Windows backend calls
   `RegisterHotKey(nullptr, id, modifiers | MOD_NOREPEAT, virtualKey)` on the
   GUI thread. A thread-bound registration survives window re-creation, so the
   main window handle is not passed. `WM_HOTKEY` is consumed by a
   `QAbstractNativeEventFilter`; both `windows_dispatcher_MSG` and
   `windows_generic_MSG` event types are accepted because Qt versions differ in
   which channel they use.
2. **No third-party hotkey library.** QHotKey and similar projects add another
   dependency, do not cover the Windows requirement better than Win32, and the
   Linux implementations are X11-only. The platform seam is small enough to
   own.
3. **One binding per action.** A binding is portable `QKeySequence` text stored
   in `QSettings`. The same value drives the in-app `QAction` shortcut and the
   system-wide registration. Empty text disables the binding.
4. **Registration policy.** Hotkeys are registered only while the member is in
   a voice channel, the system-wide preference is enabled, and the Settings
   dialog is closed. They are released on leave, rebind, suspend, disable, and
   destruction.
5. **Conservative key policy.** A binding needs a mappable key plus Ctrl or
   Alt; Shift may accompany them but cannot stand alone because it would steal
   ordinary typing. The Windows key, modifier-only chords, multi-step
   sequences, and keys outside a fixed whitelist are rejected. `MOD_NOREPEAT`
   makes holding a key produce one toggle.
6. **Windows only in C16.** macOS and Linux use a null backend that reports the
   feature as unsupported. Their in-app shortcuts still work and remain
   rebindable. Linux X11 and the XDG GlobalShortcuts portal are future work.
7. **Conflicts are reported, not fatal.** `ERROR_HOTKEY_ALREADY_REGISTERED` is
   shown as "in use by another application" in the status bar and the Hotkeys
   page. The in-app shortcut continues to work.

## Consequences

- The client gains a working system-wide toggle path without a new dependency,
  and the implementation stays inside `src/app` + `src/model`.
- The Windows backend cannot be exercised on macOS or Linux CI. A manual
  Windows smoke is required before release; the automated tests use a fake
  backend and compile the null backend on the other platforms.
- System-wide push-to-talk is deliberately absent: `WM_HOTKEY` is key-down and
  would need a low-level keyboard hook, which has a different security and
  reliability profile.
- Linux users still have only in-app shortcuts until a later chunk. Native
  Wayland requires a portal-specific design.
- A conflict leaves the persisted binding in place; the user can change it
  without losing the in-app shortcut.

## Alternatives considered

- **QHotKey**: extra dependency, X11-only on Linux, and no benefit for the
  Windows-only requirement.
- **Low-level keyboard hook (`WH_KEYBOARD_LL`)**: can implement push-to-talk,
  but intercepts all typing, is more likely to be flagged by security software,
  and is unnecessary for two toggles.
- **Global `QShortcut` or application event filter**: only receives keys while
  a Qt window has focus, so it does not satisfy the requirement.
- **XDG GlobalShortcuts portal**: the right long-term Linux path, but it is not
  available on Windows and needs a separate session-length design; deferred
  with the Linux chunk.

## References

- Qt 6 `QAbstractNativeEventFilter` and `RegisterHotKey` documentation.
- `plans/16-global-hotkeys.md`
- ADR 0001 — Qt 6 Widgets as the UI toolkit
- ADR 0004 — Threads and the session controller
