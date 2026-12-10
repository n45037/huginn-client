#!/usr/bin/env python3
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

"""Checks the AGPL header on every source file in the repository."""

from __future__ import annotations

import pathlib
import sys

DESCRIPTION = (
    "Huginn Client — the native, TeamSpeak-style desktop client for the "
    "Huginn network."
)
COPYRIGHT = "Copyright (C) 2026 Artemii Fedotov (n45037)"
SKIP_DIRS = {
    ".git",
    ".qt",
    "build",
    "dist",
    "external",
    "node_modules",
    "spec",
    "vcpkg",
    "vcpkg_installed",
    ".cache",
}
SOURCE_SUFFIXES = {".cpp", ".h", ".hpp", ".c", ".cc", ".sh", ".py"}
SHEBANG_SUFFIXES = {".sh", ".py"}


def comment_prefix(path: pathlib.Path) -> str | None:
    if path.suffix in {".cpp", ".h", ".hpp", ".c", ".cc"}:
        return "//"
    if path.suffix in SHEBANG_SUFFIXES:
        return "#"
    if path.name in {"Makefile", "CMakeLists.txt"} or path.suffix == ".cmake":
        return "#"
    return None


def is_source(path: pathlib.Path) -> bool:
    if path.suffix in SOURCE_SUFFIXES:
        return True
    return path.name in {"Makefile", "CMakeLists.txt"} or path.suffix == ".cmake"


def main() -> int:
    root = pathlib.Path(__file__).resolve().parent.parent
    errors: list[str] = []
    checked = 0

    for path in sorted(root.rglob("*")):
        if not path.is_file() or any(part in SKIP_DIRS for part in path.parts):
            continue
        if not is_source(path):
            continue
        prefix = comment_prefix(path)
        if prefix is None:
            continue

        checked += 1
        lines = path.read_text(encoding="utf-8").splitlines()
        start = 0
        if path.suffix in SHEBANG_SUFFIXES and lines and lines[0].startswith("#!"):
            start = 1

        expected_header = f"{prefix} {DESCRIPTION}"
        expected_copyright = f"{prefix} {COPYRIGHT}"
        if len(lines) <= start + 1:
            errors.append(f"{path}: file is too short to carry the header")
            continue
        if lines[start] != expected_header:
            errors.append(f"{path}:{start + 1}: missing header first line")
        if lines[start + 1] != expected_copyright:
            errors.append(f"{path}:{start + 2}: missing copyright line")

    if errors:
        print("headers-check: failed")
        for error in errors:
            print(f"  {error}")
        return 1

    print(f"headers-check: {checked} source files carry the AGPL header")
    return 0


if __name__ == "__main__":
    sys.exit(main())
