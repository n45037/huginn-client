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

"""Decodes Gitiles base64 blobs from pairs of source and destination paths."""

from __future__ import annotations

import base64
import pathlib
import sys


def main() -> int:
    pairs = sys.argv[1:]
    if len(pairs) % 2 != 0:
        print("usage: decode.py SRC DST [SRC DST ...]", file=sys.stderr)
        return 2
    for source, destination in zip(pairs[0::2], pairs[1::2]):
        data = base64.b64decode(pathlib.Path(source).read_bytes())
        pathlib.Path(destination).write_bytes(data)
    return 0


if __name__ == "__main__":
    sys.exit(main())
