# ADR 0003 — CMake, vcpkg, and a pinned Qt

- Status: Accepted
- Date: 2026-12-10
- Decision owners: Huginn client maintainers

## Context

The client must build on Windows, macOS, and Linux with one source tree, one
dependency set, and a reproducible CI. Qt is installed separately from the
application's third-party libraries because:

- Qt is large and its binary layout is platform-specific.
- The vcpkg `qtkeychain` port depends on Qt 5, so keychain support is built
  from source against Qt 6 instead.
- Building Qt from source in every clean build is not practical.

The third-party set for the first release is small: libsodium, SQLite,
nlohmann/json, toml++, yaml-cpp, and later QtKeychain and libwebrtc.

## Decision

1. **CMake 3.25 or newer** with Ninja and `CMakePresets.json`. Presets are a
   convenience for local development; CI invokes CMake directly with the same
   cache variables.
2. **vcpkg manifest mode** with `vcpkg.json` and a pinned `builtin-baseline`
   commit. The manifest declares the base dependencies and a `voice` feature
   for libwebrtc.
3. **Qt 6.12.1 installed with aqtinstall** into `$HUGINN_QT_ROOT` (default
   `~/.huginn/qt`) and exported as `QTDIR`. CI installs the same version with
   the same tool.
4. **Compiler warnings are errors** on every target. MSVC uses `/W4 /WX`; GCC
   and Clang use `-Wall -Wextra -Wpedantic -Werror`.
5. **Version facts are compile definitions**: `HUGINN_CLIENT_VERSION` comes
   from the CMake project version, and `HUGINN_SPEC_VERSION` is read from the
   pinned `SPEC_VERSION` file and validated at configure time.
6. **Tests are CTest targets** using Qt Test. They run headless with
   `QT_QPA_PLATFORM=offscreen`.
7. **No FetchContent for production dependencies.** A dependency is either in
   the vcpkg manifest or vendored with a notice.

## Consequences

- A fresh checkout needs `scripts/bootstrap.sh` or the documented manual steps
  before `make check`.
- vcpkg installs dependencies during the first CMake configure. CI caches the
  vcpkg downloads and build artifacts; without a cache the first run is slow.
- The libsodium port needs autoconf, automake, and libtool on macOS and Linux.
  The bootstrap script and CI must install or document them. On this machine
  they were installed with Homebrew.
- Qt and vcpkg pins move together with `docs/architecture.md` and
  `THIRD_PARTY_NOTICES.md`. Changing either is a reviewed change.
- The `voice` feature is declared but rejected by CMake until C02 proves the
  WebRTC build. This prevents a build that silently ships a null engine.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Conan | Another lockfile, generator, and cache to maintain; no advantage for this set |
| FetchContent per dependency | Network required at configure; no binary cache; weaker pinning |
| System packages only | Different versions on every host; CI drift |
| Build Qt from source | Hours per clean build; not reproducible for contributors |
| Static Qt | Larger archives and harder LGPL re-linking story |

## References

- `vcpkg.json`
- `CMakeLists.txt`
- `CMakePresets.json`
- `scripts/bootstrap.sh`
- `.github/workflows/ci.yml`
