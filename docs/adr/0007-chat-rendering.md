# ADR 0007 — Chat rendering with item delegates and text documents

- Status: Accepted
- Date: 2026-12-10
- Decision owners: Huginn client maintainers

## Context

A chat channel must show thousands of compact, wrapped rows with a timestamp,
author, and message text. The text comes from other users and is untrusted; it
must never be interpreted as HTML. TeamSpeak 3-style rows wrap under the text
column, not under the author name, and the first unread row needs a marker.

`QTextBrowser` with one big document is simple but repaints and relayouts the
whole document on every append, has no per-row model, and makes pending state and
scrolling to the last row awkward. A `QListView` with a delegate keeps the row
count and layout bounded and matches the channel model architecture.

## Decision

1. Use a `QAbstractListModel` (`ChatModel`) with one value row per message and a
   `QListView` with `ChatDelegate`. The model is QtCore-only.
2. Build each row from escaped plain text: `[HH:mm] Author: message`. The
   delegate constructs an escaped QTextDocument per row for wrapping and
   painting. User content is escaped with `toHtmlEscaped`; no remote resource,
   link, or HTML is loaded.
3. The delegate draws the time in the placeholder color, the author in the
   primary text color (role colors later), and the message text after it. Pending
   rows append `sending…`; edited rows append `(edited)`; failed rows append
   `not sent` in the error color.
4. `rowCount` is the visible timeline. Older pages are loaded on demand; the
   session controller will bound the model in C13. The cache keeps canonical
   JSON; the model never parses protocol payloads.
5. A date separator, first-unread marker, author role color, attachments, and
   embeds are added on this foundation in later chunks without changing the row
   contract.

## Consequences

- Appending one message does not relayout the whole channel.
- The delegate allocates a `QTextDocument` for each visible row on paint; C13
  measures and may cache documents per row.
- Message text is escaped twice (model value, then HTML); no message content is
  ever interpreted as markup.
- The view exposes roles for the composer and future unread marker.
- The chat list is read-only; selection, copy, edit, and delete are later work.

## Alternatives considered

| Alternative | Why not |
|---|---|
| One `QTextBrowser` document | Whole-document relayout, no per-row state, awkward pending rows |
| `QTextEdit` with rich text per message | Same document cost and temptation to render HTML |
| Web view | Forbidden by the architecture and a security surface |
| `QTableView` | Chat rows are variable-height and not tabular |

## References

- `docs/ui-design.md` — Chat line style
- `docs/security.md` — URLs and external content
- ADR 0001 — Qt Widgets
