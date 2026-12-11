# C11 — Voice user experience

Status: complete
Goal: make the C10 voice engine usable from the shell: join and leave from the
channel tree, see who is in voice, see who is speaking, and control mute,
deafen, transmission mode, devices, and the microphone test.
Prerequisites: C10 complete. The session controller exposes `voiceJoined`,
`voiceLeft`, `voiceRosterChanged`, `voiceSpeakingChanged`,
`selfVoiceStateChanged`, `microphoneLevel`, and the peer/device API.
Read first: `AGENTS.md`, `docs/PLAN.md` section 10, `docs/PROGRESS.md`,
`docs/ui-design.md` (voice strip and tree), `docs/architecture.md` (Voice),
`plans/10-voice-engine.md`, this file.

## Normative reminders

- Widgets render model data and emit intents. They never call REST, the gateway,
  the database, the voice peer, or the engine directly.
- The session controller owns voice state. The window owns presentation.
- A member without SPEAK is listen-only; do not show a working microphone
  control for that member.
- Server mute/deafen are authoritative and must be visible as such.
- Never log SDP, ICE, TURN credentials, tokens, or `voice_session_id`.
- Every source file starts with the AGPL header in `AGENTS.md`.
- A user interface change updates the screenshot baselines in the same commit.

## Tasks (5 max)

- [x] **Task 1 — Voice roster in the channel tree.**
  Extend `ChannelTreeModel` with participant child rows under voice channels,
  including self/server mute and deafen flags and a speaking flag. Keep a
  per-channel roster map across `setCommunity` resets. Extend the delegate with
  a speaking dot and mute/deafen badges. The session controller keeps rosters
  for every channel, not only the active one, and emits the channel ID with
  each roster change.

- [x] **Task 2 — Voice strip and controls.**
  Joining a voice channel from the tree, leaving, microphone mute, deafen, and
  push-to-talk. The toolbar mute/deafen placeholders are live checkable actions
  with shortcuts and are mirrored in the strip and the Connection menu. The
  strip shows the channel name, participant count, self state, a level meter,
  and a Talk button in push-to-talk mode. Ctrl/Cmd+Space is hold-to-talk.

- [x] **Task 3 — Voice audio dialog.**
  Input and output device selection, transmission mode (continuous, voice
  activity, push-to-talk), and a microphone test with a level meter. Persist
  the transmission mode and selected device GUIDs in the local settings table.
  The dialog receives data from the app and emits intents; it never touches the
  engine. Done: `VoiceAudioDialog`, `voiceAudioSettingsLoaded`, saved input and
  output GUIDs, saved transmission mode, and a live level meter. C12 replaces
  the placeholder Settings entry with the full settings page.

- [x] **Task 4 — Application wiring and errors.**
  Connect `voiceJoined`, `voiceLeft`, `voiceRosterChanged`,
  `selfVoiceStateChanged`, `microphoneLevel`, and yes `errorOccurred` to the
  window. Voice errors surface in the status bar without flipping the gateway
  state. Leave voice on disconnect and clear the tree/strip. Open the audio
  dialog from Tools/Audio settings and the Settings toolbar action. Done: the
  app forwards every voice intent through queued session calls; voice errors
  use the status bar and no longer flip the gateway state to Offline. The
  active voice channel is selected in the tree and re-selected after a
  community refresh.

- [x] **Task 5 — Verification and hand-off.**
  Widget tests for the voice strip, participant rows, speaking, mute/deafen,
  push-to-talk visibility, and the audio dialog. Add a voice screenshot row and
  regenerate the macOS baselines. Done: 21 test targets pass in both builds;
  `voice-dark.png` is the new baseline; `make perf` reports 595 ms median on a
  busy host. PLAN, architecture, UI design, CHANGELOG, PROGRESS, and this file
  were updated.

## Acceptance criteria

- Clicking a voice channel joins it; the strip and tree show the channel and its
  participants. Leaving clears both.
- Speaking changes light the participant row; mute, server mute, server deafen,
  and self deafen/deafen are visible.
- The toolbar and voice strip mute/deafen actions stay in sync with the session.
  Push-to-talk gates audio only while held and is visible only in that mode.
- The audio dialog lists devices, changes them, saves the selection, switches
  the transmission mode, and drives the microphone meter.
- A voice error is shown without changing the online state.
- `make check` and `make voice-check` are green; screenshots are updated.
- No GUI-thread blocking.

## Verification

- `test_channel_tree_model` covers participant rows, speaking updates, and
  roster changes across `setCommunity`.
- `test_main_window` covers join/leave intents, mute/deafen toggles, the strip,
  participant rows, PTT visibility, and the audio-settings intent.
- `test_voice_audio_dialog` covers device population, device and mode changes,
  the microphone-test signal, the level meter, in-voice disabling, missing
  devices, and the `voice-audio-dark.png` baseline.
- `test_session` covers multi-channel rosters, speaking in a non-active channel,
  and loading/saving the transmission-mode setting.
- `make check` and `make voice-check`: 21/21 in both builds.
- `make docs-check`: 34 Markdown files, 83 links, 21 guide sections, protocol
  `1.0.0-rc.2` pinned.
- `make perf`: 595 ms median, dev Debug offscreen on a busy host.

## Known gaps

- Per-user volume needs a track-to-user mapping the protocol does not define.
  It stays out of C11 instead of inventing track IDs.
- The microphone test opens a second ADM. It is not exercised by automated
  tests because CI has no input device; the dialog and signal path are tested
  with a fake device list.
- The Settings toolbar entry opens the focused audio dialog until C12 adds the
  full settings page.
- C12 owns the full settings page and notification preferences; C11 adds only
  the focused voice audio dialog.
- No disposable nest is available for a live smoke test.

## Stop rule

Do not start C12. Update `docs/PROGRESS.md` with a complete hand-off and stop.
