# UI design

Status: C03 implements the shell, the theme tokens, and the first screenshot
baselines; C13 polishes. It follows TeamSpeak 3's layout, not Discord's.

## Window

- Default size 1024 × 700 logical pixels.
- Minimum 760 × 500.
- Title: `Huginn — <nest name>`, or `Huginn` when disconnected.
- The splitter between the left and right panes can be dragged. The layout is
  otherwise fixed; there are no floating docks in the first release.

```text
+------------------------------------------------------------------------------+
| Huginn  Connection  Nest  Tools  Help                                        |
+------------------------------------------------------------------------------+
| [Connect] [Bookmarks] [Members] | [Nest name v] | [Mute] [Deafen] | [Settings]|
+----------------------+---------------------------------------+---------------+
| Nest name            | Server | Channel | # general | # off  | Members       |
|   Room               +---------------------------------------+  OWNER        |
|     # channel        | [12:04] Ada: message text continues   |   Zoe         |
|       topic text     |         wraps under the text, not the |  ONLINE       |
|     > voice channel  | [12:05] Ben: another message          |   ● Ada       |
|         Ada  (mic)   |                                       |   ● Ben       |
|         Ben  (muted) |                                       |  OFFLINE      |
|                      |                                       |   ○ Cy        |
|   Another room       +---------------------------------------+               |
|     # channel   (3)  | Ada is typing...                      |               |
+----------------------+---------------------------------------+---------------+
| Voice: Lounge (2)    | Type a message...            [Send]   |               |
| [mic] [headphones]   |                                       |               |
+----------------------+---------------------------------------+---------------+
| * Connected  Ada on Nest name       2 online   43 ms   Huginn 0.1.0         |
+------------------------------------------------------------------------------+
```

When no nest is connected, the tree shows only the Connect prompt, the right
pane shows a welcome page, and the composer and voice controls are disabled.

## Regions

| Region | Behavior |
|---|---|
| Menu bar | Huginn (About, Settings, Quit), Connection (Connect, Disconnect, Bookmarks), Nest (saved nests, Manage community), Tools (Identity, Audio settings, Open data folder), Help (Shortcuts, Report an issue). On macOS the first menu is the application menu. |
| Toolbar | Large icons with labels below: Connect, Bookmarks, the member list toggle, the current nest, microphone mute, deafen, Settings. Bookmarks opens saved nests; the member list toggle folds the right pane; Settings opens the settings dialog with Appearance, Notifications, Hotkeys, Voice, Identity, and About. Disabled controls explain why in a tooltip. |
| Channel tree | Rooms in bold with an expander. Text channels with a `#` icon, voice channels with a speaker icon, unknown types with a generic icon. The topic is a second gray line, elided. Voice participants are nested rows under their channel. Unread counts sit at the right of text channels and turn bold on a mention. The selected row has a blue highlight. A single click on a voice channel joins it. |
| Member list | The third pane at the right edge, opposite the channel tree. Group headers for Owner, Online (online, idle, dnd), and Offline; member names use the highest positioned assigned role color. Voice members show their channel and mute or deafen state, and speaking is rendered by the delegate. The pane can be folded from the View menu, the toolbar toggle, or Ctrl/Cmd+Shift+M, and remembers its visibility and width. |
| Tabs | A Server tab, a Channel tab, then one tab per open text channel. Tabs are closable except the first two. An inactive tab with new messages shows a bold title and a count. |
| Voice strip | Below the tree. Shows the connected voice channel and participant count, with microphone mute, deafen, a push-to-talk button in that mode, a local level meter, and leave. |
| Composer | Bottom right. An editor that grows to eight lines, a typing line above it, and a Send button. |
| Status bar | Connection lamp and text on the left, the user and nest in the middle, online count, last-request round-trip time, and versions on the right. |

## Theme tokens

| Token | Light | Dark |
|---|---|---|
| Window background | `#f0f0f0` | `#2b2b2b` |
| Panel background | `#ffffff` | `#323232` |
| Primary text | `#1a1a1a` | `#dcdcdc` |
| Secondary text (topics, timestamps) | `#6b6b6b` | `#9a9a9a` |
| Selection background | `#3c7fb1` | `#2f5d8a` |
| Selection text | `#ffffff` | `#ffffff` |
| Accent | `#2f6fa7` | `#4a90d9` |
| Link | `#0563c1` | `#7ab4f0` |
| Border | `#c8c8c8` | `#4a4a4a` |
| Mention highlight | `#faeaa6` | `#5a4a12` |
| Speaking indicator | `#3fa34d` | `#4fc25e` |
| Error | `#b3261e` | `#f28b82` |

Typography:

- System user-interface font.
- 13 px on macOS, 9 pt on Windows, 10 pt on Linux.
- Tree rows are 24 px high for one line, 38 px with a topic.
- Chat lines are 18 px high.
- Timestamps use a tabular width.

Both themes must pass a 4.5:1 contrast ratio for body text. The palette roles
are published through `QPalette` so stock widgets paint consistently.

## Chat line style

Each message is one row:

```text
[12:04] Ada: message text continues here and
              wraps under the text, not the name
```

- The timestamp is gray with a fixed width.
- The author name is colored by the highest-position role that has a color.
- The text follows the name and wraps to the text column.
- A date separator appears when the day changes.
- A colored line marks the first unread message.
- An edited message ends with a gray `(edited)`.
- A pending message is dimmed and shows `sending…`.
- A failed message shows `not sent` in the error color and a Retry action.
- Attachments and embeds from other clients appear as a read-only chip with
  name and size, or `GIF` for a GIF embed.
- Hovering a row reveals Copy, Edit, and Delete where allowed.

## Tree rows

- One line for a text channel; two lines when a topic exists.
- Type icon at the left, name, then the badge at the right.
- Voice participants are 22 px nested rows under the voice channel. A small
  dot is green while the member speaks, gray when muted or deafened, and faint
  otherwise. `muted` and `deaf` badges appear at the right; server mute and
  deafen use the same badges as self mute and deafen.
- A speaking participant's name is bold and green.
- A single click selects a row; a double click or Enter opens a channel. A
  single click on a voice channel joins it. Clicking the active voice channel
  again is idempotent.
- Voice mute and deafen are mirrored in the toolbar, the strip, and the
  Connection menu. Push-to-talk is held with Ctrl/Cmd+Space or the Talk button.
- A context menu offers Copy name, Mark as read, and Show info.

## Member list

- Owner rows first, then online members (online, idle, and dnd), then offline
  and unknown presence. Empty groups are omitted.
- Group headers are uppercase and bold in the delegate; member names use the
  highest positioned assigned role color. The default role color applies when
  no assigned role has a color.
- A member in voice shows `● Name · Channel` (or `◐`/`○` for idle/offline),
  with a `(muted)` or `(deafened)` suffix. The speaking and mute state come
  from `voice.state`; the nest remains authoritative.
- `presence.update` refreshes the rows without a restart. Presence is ephemeral
  and is not cached; a full resync defaults members without an event to
  offline until the nest resends presence.
- The pane remembers visibility and width across restarts. It never blocks
  joining voice when collapsed.

## Community management

- Nest → Manage community is enabled only when the local owner,
  `ADMINISTRATOR`, `MANAGE_CHANNELS`, or `MANAGE_ROLES` resolution allows the
  corresponding tab. The nest still authorizes every request.
- Rooms: create, rename, reposition, and delete. Deleting a room also removes
  its channels, matching the server.
- Channels: create, rename, retype, reposition, and delete. Types are `text`,
  `voice`, `video`, or a custom value; fields are name, topic, position, NSFW,
  and slowmode.
- Roles: create, rename, recolor, change permissions, reposition, and delete.
  The default `@everyone` role cannot be renamed or deleted; its save and delete
  buttons are disabled locally.
- A server error is shown in the status bar and never leaves optimistic local
  state behind: the dialog waits for the authoritative event or response.

## Settings and bookmarks

- Appearance switches between the dark and light palettes immediately and
  persists locally.
- Notifications are opt-in, can be limited to mentions, and never fire for the
  active channel or the user's own messages.
- Hotkeys has one capture row for mute and one for deafen. Click a field,
  press a combination, and the portable form is shown; Escape cancels and
  Backspace or Delete clears the binding. A system-wide checkbox is available
  on Windows. The page reports unsupported platforms and registration
  conflicts, and the same binding always drives the in-app shortcut.
- Voice links to the audio dialog for devices, transmission mode, and the
  microphone test.
- Identity shows the display name and the portable public key read-only. It
  never shows private material.
- About shows the client, Qt, and protocol versions, the license, and notices.
- Bookmarks lists saved nests with Connect and Remove. A bookmark is added
  after a successful connection; connecting from one opens the Connect dialog
  with the address prefilled.

## States

Every major surface has explicit empty, loading, error, and disconnected
states. Required messages:

| State | Message |
|---|---|
| No nests yet | `Connect to a nest to get started.` |
| Connecting | `Connecting to <host>…` |
| Reconnecting | `Connection lost. Reconnecting in Ns…` |
| Offline | `Offline. Messages will be sent when the connection returns.` |
| Incompatible | `This nest and this client share no supported version.` |
| Voice disabled | `Voice is disabled on this nest.` |
| Voice full | `This voice channel is full.` |
| Voice permission | `You do not have permission to join this channel.` |
| Registration closed | `This nest requires an invite.` |
| Invalid invite | `This invite is invalid, expired, or already used.` |
| Unreachable | `The nest could not be reached. Check the address and TLS.` |

## Shortcuts

| Action | Windows and Linux | macOS |
|---|---|---|
| Connect | Ctrl+O | Cmd+O |
| Disconnect | Ctrl+D | Cmd+D |
| Settings | Ctrl+, | Cmd+, |
| Toggle microphone mute | Ctrl+Shift+U | Cmd+Shift+U |
| Toggle deafen | Ctrl+Shift+D | Cmd+Shift+D |
| Toggle the member list | Ctrl+Shift+M | Cmd+Shift+M |
| Next and previous chat tab | Ctrl+Tab, Ctrl+Shift+Tab | Ctrl+Tab, Ctrl+Shift+Tab |
| Focus the composer | Ctrl+T | Cmd+T |
| Leave voice | Ctrl+Shift+L | Cmd+Shift+L |
| Push to talk (hold) | Ctrl+Space | Cmd+Space |

These are the defaults. The mute and deafen bindings are rebindable in
Settings → Hotkeys, and empty text disables a binding. On Windows the same
bindings are registered system-wide while a voice channel is joined, so they
work when another application has focus; holding a key produces one toggle.
macOS and Linux currently use the bindings only while Huginn has focus, and the
Settings page reports the system-wide feature as unavailable. Push-to-talk
remains an in-application hold key; a system-wide push-to-talk path would need
a different platform decision.

## Accessibility

- Every control has an accessible name and a keyboard path.
- Tab order follows visual order.
- Focus rings are visible in both themes.
- The tree and the chat timeline are fully usable from the keyboard.
- Status changes are announced through the accessible status mechanism where
  the platform supports it.

## Screenshot baselines

C03 captures these states in both themes:

1. Empty welcome, disconnected.
2. Main window connected, one chat tab, member rows.
3. Main window with unread badges and a mention.
4. Voice channel selected with two participants and a speaking row.
5. Connect dialog with directory results.
6. Settings, audio page.
7. Composer focused with a draft.
8. Error banner while reconnecting.
9. Settings, appearance page.
10. Settings, hotkeys page.

Each baseline is stored per platform under `tests/widgets/baselines/`.
C03 commits the macOS baselines for the disconnected, connected (dark and
light), and reconnecting states; C11 adds the voice-connected state; C16 adds
the hotkeys settings page. Run the widget test with
`HUGINN_UPDATE_BASELINES=1` on Linux and Windows to add those baselines; a
missing platform baseline skips with an actionable message, and CI uploads
mismatched screenshots as artifacts.
