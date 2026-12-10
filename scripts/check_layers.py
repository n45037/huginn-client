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

"""Enforces the module boundaries documented in docs/architecture.md."""

from __future__ import annotations

import pathlib
import re
import sys

FORBIDDEN_IN_CORE = re.compile(
    r"#\s*include\s*[<\"](QtWidgets|QWidget|QMainWindow|QDialog|QApplication)"
)
FORBIDDEN_IN_UI = re.compile(r'#\s*include\s*[<"](core|app)/')


def scan(root: pathlib.Path, directories: list[str], pattern: re.Pattern[str]) -> list[str]:
    errors: list[str] = []
    for directory in directories:
        base = root / directory
        if not base.exists():
            continue
        for path in sorted(base.rglob("*")):
            if not path.is_file() or path.suffix not in {".cpp", ".h", ".hpp"}:
                continue
            for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
                if pattern.search(line):
                    errors.append(f"{path}:{number}: violates the module boundary: {line.strip()}")
    return errors


def main() -> int:
    root = pathlib.Path(__file__).resolve().parent.parent
    errors = scan(root, ["src/core", "src/model"], FORBIDDEN_IN_CORE)
    errors += scan(root, ["src/ui"], FORBIDDEN_IN_UI)

    if errors:
        print("layers-check: failed")
        for error in errors:
            print(f"  {error}")
        return 1

    print("layers-check: core stays free of QtWidgets; ui stays free of core includes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
