# ADR 0009 — Maintaining CLIENT_GUIDE.md as the reference client

- Status: Accepted
- Date: 2026-12-11
- Decision owners: Huginn client maintainers

## Context

The repository inherited `CLIENT_GUIDE.md` from the retired Rust/GPUI client.
The protocol content was still correct, but the implementation notes and the
section 19 map described crates that no longer ship. The guide is a required
deliverable for 0.1.0: another person or AI must be able to build a client from
it without reading this repository's source.

The guide also has to separate two kinds of information:

- The pinned `huginn-protocol` snapshot is normative.
- C++/Qt file names, threads, and library choices are implementation notes for
  this particular client.

## Decision

1. `CLIENT_GUIDE.md` is maintained in this repository as a required deliverable
   and is updated in the same change set as any protocol-visible behavior.
2. The adoption notice names the C++20/Qt 6 Widgets reference client. The
   protocol requirements remain independent of the implementation.
3. Every reference-implementation paragraph describes this client. When 0.1.0
   does not implement a surface (attachments, reactions, GIFs, video, screen
   sharing, per-user volume), the guide says so explicitly and keeps the
   protocol requirements for a future client.
4. Section 19 is the implementation map. It lists real files under `src/`,
   `tests/`, `scripts/`, and `.github/`, plus the obligations that live in
   `spec/`. It is kept current when a module moves.
5. The guide retains a quickstart, a minimum viable client walkthrough, common
   mistakes, a glossary, and an AI usage section. The document checks verify
   links, anchors, required sections, and the pinned protocol version.
6. A third-party client may choose another stack. The guide describes wire
   behavior first and this client's choices second.

## Consequences

- The guide no longer names Rust crates or GPUI views as the reference
  implementation.
- The protocol snapshot remains authoritative; changing this guide cannot
  change wire behavior.
- A guide update is part of the definition of done for protocol-visible
  changes.
- The map can become stale if a module moves without a guide update; the
  documentation check catches broken links, not semantic drift. Reviewers must
  check both.

## References

- `CLIENT_GUIDE.md`
- `docs/PLAN.md` section 13
- `docs/architecture.md`
- `spec/`
