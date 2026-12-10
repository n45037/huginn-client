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

# Installs the pinned Qt and vcpkg toolchains for local development.
#
# Usage:
#   ./scripts/bootstrap.sh
#   HUGINN_QT_ROOT=/path/to/qt ./scripts/bootstrap.sh
#
# Supported hosts: macOS and Linux. Windows developers should install Qt with
# aqtinstall and vcpkg manually; CI runs that path for every platform.

set -eu

root_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
qt_version=6.12.1
vcpkg_commit=ba0a3af9dbabc56fb515bf9d43f0ab12f95668f0
qt_root=${HUGINN_QT_ROOT:-$HOME/.huginn/qt}
tools_root=${HUGINN_TOOLS_ROOT:-$HOME/.huginn}
aqt_venv=$tools_root/aqt-venv

uname_s=$(uname -s)
case "$uname_s" in
    Darwin) qt_host=mac; qt_arch=clang_64 ;;
    Linux) qt_host=linux; qt_arch=gcc_64 ;;
    *)
        echo "bootstrap: unsupported host '$uname_s'; use the CI setup" >&2
        exit 1
        ;;
esac

if ! command -v python3 >/dev/null 2>&1; then
    echo "bootstrap: python3 is required" >&2
    exit 1
fi

if [ ! -x "$aqt_venv/bin/aqt" ]; then
    echo "bootstrap: creating aqtinstall environment in $aqt_venv"
    python3 -m venv "$aqt_venv"
    "$aqt_venv/bin/pip" install --quiet --upgrade pip
    "$aqt_venv/bin/pip" install --quiet \
        "aqtinstall @ git+https://github.com/miurahr/aqtinstall.git@4c759852b1108cc801d8e24979136b895b5155d4"
fi

if [ ! -f "$qt_root/$qt_version/$qt_arch/lib/cmake/Qt6/Qt6Config.cmake" ]; then
    echo "bootstrap: installing Qt $qt_version ($qt_arch) into $qt_root"
    "$aqt_venv/bin/aqt" install-qt "$qt_host" desktop "$qt_version" "$qt_arch" \
        --outputdir "$qt_root" \
        --modules qtwebsockets
else
    echo "bootstrap: Qt $qt_version already present in $qt_root"
fi

vcpkg_dir=$root_dir/external/vcpkg
if [ ! -x "$vcpkg_dir/vcpkg" ]; then
    if [ ! -d "$vcpkg_dir/.git" ]; then
        echo "bootstrap: cloning vcpkg"
        git clone --filter=blob:none https://github.com/microsoft/vcpkg.git "$vcpkg_dir"
    fi
    git -C "$vcpkg_dir" checkout --quiet "$vcpkg_commit"
    if [ -x "$vcpkg_dir/bootstrap-vcpkg.sh" ]; then
        "$vcpkg_dir/bootstrap-vcpkg.sh" -disableMetrics
    fi
else
    echo "bootstrap: vcpkg already bootstrapped"
fi

echo
echo "bootstrap: done"
echo "  export QTDIR=\"$qt_root/$qt_version/$qt_arch\""
echo "  export VCPKG_ROOT=\"$vcpkg_dir\""
echo "  make check"
