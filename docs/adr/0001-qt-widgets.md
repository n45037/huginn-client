# ADR 0001 — Qt 6 Widgets as the UI toolkit

- Status: Accepted
- Date: 2026-12-10
- Decision owners: Huginn client maintainers

## Context

The retired client was built on GPUI 0.2.2 and failed on exactly the surfaces
this product needs: a real text input, a tree, tabs, menus, rich text, and
predictable behavior on all three desktop platforms. The user asked for a
TeamSpeak 3-style interface and for performance.

TeamSpeak 3 itself is a Qt Widgets application. Qt Widgets provides, in stock
code and with decades of desktop use:

- `QTreeView` with two-line delegates and drag-free keyboard navigation.
- `QTabWidget`, `QToolBar`, `QStatusBar`, `QMenuBar`, and native menus.
- A mature plain-text editor and rich-text documents (only for trusted,
  locally generated content).
- Native input methods, accessibility, high-DPI scaling, and platform
  conventions.
- Shared libraries under the LGPLv3, compatible with an AGPL application.

The alternatives were re-evaluated in December 2026:

- **Slint 1.19** has the smallest footprint, but no built-in tree view and open
  layout defects with wrapped, variable-height rows, which is exactly what a
  chat log is.
- **GPUI** has no first-party widget set and stalls between releases.
- **Flutter** bundles Google's WebRTC engine, but its runtime is much heavier
  and slower to start.
- **Tauri or QML** add a web or scripting layer the product does not need.

## Decision

1. Use **Qt 6.12 Widgets**, implemented in C++20.
2. Use only these Qt modules: Core, Gui, Widgets, Network, Svg, Test, and DBus
   on Linux. All are available under LGPLv3.
3. Never use QML, Qt Quick, a webview, Qt Charts, Qt Graphs, Qt gRPC, Qt HTTP
   Server, Qt Quick 3D, or any other GPL-only module.
4. Distribute Qt as separate shared libraries. Do not statically link Qt in
   official builds.
5. Include the LGPLv3 and GPLv3 texts, a prominent statement that Qt is used,
   and the written source offer in every release, as recorded in
   `THIRD_PARTY_NOTICES.md`.
6. Keep all widget code in `src/ui`. `src/core` and `src/model` never include a
   QtWidgets header; a script enforces the boundary.
7. Pin Qt to `6.12.x`. A minor upgrade needs a new ADR and a three-platform
   smoke test.

## Consequences

- The interface uses stock widgets and a small number of delegates, so the
  TeamSpeak-style layout is cheap to build and behaves natively.
- Application archives carry the Qt shared libraries, roughly 25–40 MB
  compressed depending on platform. This is within the packaging budget.
- The LGPL requires the source offer, license texts, and a re-linking path.
  `THIRD_PARTY_NOTICES.md` and `docs/release.md` own that obligation.
- Qt is a second toolchain next to vcpkg and CMake. `scripts/bootstrap.sh`
  installs it with aqtinstall; CI installs the same version.
- No QML or designer files enter the repository. Layouts are code and are
  reviewed and tested like code.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Slint 1.19 | No tree view; wrapped-row layout defects; weaker desktop widget coverage |
| GPUI | No first-party widgets; pre-1.0 churn; the retired client's failure mode |
| Flutter | Bundled Chromium-class runtime, higher memory and slower startup |
| Tauri | Webview, JavaScript, and a second security surface |
| QML | Scripting and a declarative runtime not needed for this layout |
| GTK4 | Weaker Windows and macOS integration and packaging story |

## References

- `docs/ui-design.md`
- `docs/architecture.md`
- `THIRD_PARTY_NOTICES.md`
- Qt licensing: <https://doc.qt.io/qt-6/licensing.html>
