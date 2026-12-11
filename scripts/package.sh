#!/bin/sh
# Huginn Client — the native, TeamSpeak-style desktop client for the Huginn network.
# Copyright (C) 2026 Artemii Fedotov (n45037)
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as published
# by the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

# Stages a distribution archive for the host platform. The caller builds the
# release tree (see `make package`). Unsigned builds are the 0.1.0 policy.
set -eu

ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD_DIR=${1:-build/release}
case "$BUILD_DIR" in
    /*) ;;
    *) BUILD_DIR="$ROOT/$BUILD_DIR" ;;
esac

BINARY="$BUILD_DIR/huginn-client"
if [ ! -x "$BINARY" ] && [ -x "$BINARY.exe" ]; then
    BINARY="$BINARY.exe"
fi
VERSION=$(sed -n 's/^project(HuginnClient VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")
[ -n "$VERSION" ] || { echo "package: cannot read the project version" >&2; exit 1; }
[ -x "$BINARY" ] || { echo "package: $BINARY is missing; run make build first" >&2; exit 1; }

OS=$(uname -s)
ARCH=$(uname -m)
case "$OS" in
    Darwin) PLATFORM=macos ;;
    Linux) PLATFORM=linux ;;
    MINGW*|MSYS*|CYGWIN*) PLATFORM=windows ;;
    *) echo "package: unsupported host $OS" >&2; exit 1 ;;
esac
case "$ARCH" in
    x86_64|AMD64) ARCH=x86_64 ;;
    arm64|aarch64) ARCH=arm64 ;;
esac

DIST="$ROOT/dist"
STAGE="$DIST/.stage-$$"
NAME="huginn-client-$VERSION-$PLATFORM-$ARCH"
ARCHIVE="$DIST/$NAME"
mkdir -p "$DIST"
trap 'rm -rf "$STAGE"' EXIT INT TERM
rm -rf "$STAGE"
mkdir -p "$STAGE"

copy_docs() {
    target=$1
    mkdir -p "$target"
    cp "$ROOT/README.md" "$ROOT/LICENSE" "$ROOT/THIRD_PARTY_NOTICES.md" "$target/"
}

if [ "$PLATFORM" = macos ]; then
    APP="$STAGE/Huginn.app"
    mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
    cp "$BINARY" "$APP/Contents/MacOS/huginn-client"
    copy_docs "$APP/Contents/Resources"
    cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key><string>Huginn</string>
    <key>CFBundleDisplayName</key><string>Huginn Client</string>
    <key>CFBundleIdentifier</key><string>dev.huginn.client</string>
    <key>CFBundleExecutable</key><string>huginn-client</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>$VERSION</string>
    <key>CFBundleVersion</key><string>$VERSION</string>
    <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
    <key>LSMinimumSystemVersion</key><string>13.0</string>
    <key>NSHighResolutionCapable</key><true/>
    <key>NSMicrophoneUsageDescription</key><string>Huginn uses the microphone only while you are in a voice channel or testing audio.</string>
</dict>
</plist>
PLIST
    DEPLOYQT="${QTDIR:-$HOME/.huginn/qt/6.12.1/macos}/bin/macdeployqt"
    if [ -x "$DEPLOYQT" ]; then
        "$DEPLOYQT" "$APP" -always-overwrite -no-codesign -appstore-compliant
        rm -f "$APP/Contents/PlugIns/sqldrivers/libqsqlodbc.dylib" \
              "$APP/Contents/PlugIns/sqldrivers/libqsqlpsql.dylib" \
              "$APP/Contents/PlugIns/sqldrivers/libqsqlmimer.dylib"
        find "$APP" -name '._*' -delete
        if command -v codesign >/dev/null 2>&1; then
            codesign --force --deep --sign - "$APP" >/dev/null
        fi
    else
        echo "package: macdeployqt not found; the app relies on the local Qt install" >&2
    fi
    ARCHIVE="$ARCHIVE.zip"
    rm -f "$ARCHIVE"
    ditto -c -k --keepParent --norsrc "$APP" "$ARCHIVE"
    VERIFY="$APP/Contents/MacOS/huginn-client"
elif [ "$PLATFORM" = linux ]; then
    DIR="$STAGE/$NAME"
    mkdir -p "$DIR"
    cp "$BINARY" "$DIR/huginn-client"
    copy_docs "$DIR"
    if command -v linuxdeployqt >/dev/null 2>&1; then
        linuxdeployqt "$DIR/huginn-client" -bundle-non-qt-libs || true
    else
        echo "package: linuxdeployqt not found; Qt 6.12 runtime is a prerequisite" >&2
    fi
    ARCHIVE="$ARCHIVE.tar.gz"
    tar -czf "$ARCHIVE" -C "$STAGE" "$NAME"
    VERIFY="$DIR/huginn-client"
else
    DIR="$STAGE/$NAME"
    mkdir -p "$DIR"
    cp "$BINARY" "$DIR/huginn-client.exe"
    copy_docs "$DIR"
    # vcpkg's x64-windows triplet is dynamic; CMake's applocal deployment puts
    # those DLLs next to the build binary, so carry them into the package too.
    for dll in "$BUILD_DIR"/*.dll; do
        [ -f "$dll" ] || continue
        cp "$dll" "$DIR/"
    done
    if command -v windeployqt >/dev/null 2>&1; then
        windeployqt --release "$DIR/huginn-client.exe" || true
    else
        echo "package: windeployqt not found; Qt 6.12 runtime is a prerequisite" >&2
    fi
    ARCHIVE="$ARCHIVE.zip"
    (cd "$STAGE" && cmake -E tar cf "$ARCHIVE" --format=zip "$NAME")
    VERIFY="$DIR/huginn-client.exe"
fi

if [ ! -f "$ARCHIVE" ]; then
    echo "package: archive was not created" >&2
    exit 1
fi
if ! "$VERIFY" --version; then
    echo "package: staged binary did not start; check the runtime DLLs" >&2
    exit 1
fi
CHECKSUMS="$DIST/SHA256SUMS"
if [ -f "$CHECKSUMS" ]; then
    grep -v "  $(basename "$ARCHIVE")$" "$CHECKSUMS" > "$CHECKSUMS.tmp" || true
    mv "$CHECKSUMS.tmp" "$CHECKSUMS"
fi
if command -v sha256sum >/dev/null 2>&1; then
    (cd "$DIST" && sha256sum "$(basename "$ARCHIVE")" >> SHA256SUMS)
elif command -v shasum >/dev/null 2>&1; then
    (cd "$DIST" && shasum -a 256 "$(basename "$ARCHIVE")" >> SHA256SUMS)
else
    python3 - "$ARCHIVE" "$CHECKSUMS" <<'PY'
import hashlib
import os
import sys

digest = hashlib.sha256()
with open(sys.argv[1], "rb") as archive:
    for chunk in iter(lambda: archive.read(1024 * 1024), b""):
        digest.update(chunk)
with open(sys.argv[2], "a", encoding="utf-8") as checksums:
    checksums.write(f"{digest.hexdigest()}  {os.path.basename(sys.argv[1])}\n")
PY
fi
echo "package: $(basename "$ARCHIVE")"
ls -lh "$ARCHIVE"
