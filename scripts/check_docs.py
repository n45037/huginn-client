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

"""Checks Markdown links, anchors, the 21 guide sections, and the pinned spec."""

from __future__ import annotations

import hashlib
import json
import pathlib
import re
import sys
import unicodedata
import urllib.parse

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
LINK_RE = re.compile(r"!?\[[^\]]*\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)")
HEADING_RE = re.compile(r"^(#{1,6})\s+(.*?)\s*#*\s*$")
GUIDE_SECTION_RE = re.compile(r"^##\s+(\d+)\.\s+\S", re.MULTILINE)
FENCE_RE = re.compile(r"^```")


def strip_fences(text: str) -> str:
    lines: list[str] = []
    inside = False
    for line in text.splitlines():
        if FENCE_RE.match(line.strip()):
            inside = not inside
            lines.append("")
            continue
        lines.append("" if inside else line)
    return "\n".join(lines)


def plain_heading(text: str) -> str:
    text = re.sub(r"!\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"<[^>]+>", "", text)
    text = text.replace("`", "")
    text = text.replace("*", "").replace("_", "")
    return text


def slugify(text: str) -> str:
    text = plain_heading(text).strip().lower()
    out: list[str] = []
    for char in text:
        if char == " " or char == "-":
            out.append("-")
        elif char in {"_"}:
            out.append(char)
        else:
            category = unicodedata.category(char)
            if category.startswith("L") or category.startswith("N"):
                out.append(char)
    return "".join(out).strip("-")


def anchors_for(text: str) -> set[str]:
    seen: dict[str, int] = {}
    anchors: set[str] = set()
    for line in strip_fences(text).splitlines():
        match = HEADING_RE.match(line)
        if not match:
            continue
        base = slugify(match.group(2))
        if not base:
            continue
        count = seen.get(base, 0)
        slug = base if count == 0 else f"{base}-{count}"
        seen[base] = count + 1
        anchors.add(slug)
    return anchors


def main() -> int:
    root = pathlib.Path(__file__).resolve().parent.parent
    errors: list[str] = []
    files: list[pathlib.Path] = []
    for path in sorted(root.rglob("*.md")):
        if any(part in SKIP_DIRS for part in path.relative_to(root).parts):
            continue
        files.append(path)

    link_count = 0
    for path in files:
        text = strip_fences(path.read_text(encoding="utf-8"))
        own_anchors: set[str] | None = None
        for raw_target in LINK_RE.findall(text):
            link_count += 1
            if raw_target.startswith(("http://", "https://", "mailto:")):
                continue
            target_part, _, anchor = raw_target.partition("#")
            anchor = urllib.parse.unquote(anchor)
            target_part = urllib.parse.unquote(target_part)
            target = path if not target_part else (path.parent / target_part).resolve()
            try:
                target.relative_to(root)
            except ValueError:
                continue
            if not target.exists():
                errors.append(f"{path}: broken link to {raw_target}")
                continue
            if not anchor or target.suffix != ".md":
                continue
            if any(part in SKIP_DIRS for part in target.relative_to(root).parts):
                continue
            if target == path:
                if own_anchors is None:
                    own_anchors = anchors_for(text)
                available = own_anchors
            else:
                available = anchors_for(target.read_text(encoding="utf-8"))
            if anchor not in available:
                errors.append(f"{path}: missing anchor #{anchor} in {target.relative_to(root)}")

    guide = root / "CLIENT_GUIDE.md"
    if not guide.exists():
        errors.append("CLIENT_GUIDE.md is missing")
    else:
        sections = {
            int(number)
            for number in GUIDE_SECTION_RE.findall(
                strip_fences(guide.read_text(encoding="utf-8"))
            )
        }
        missing = sorted(set(range(1, 22)) - sections)
        if missing:
            errors.append(f"CLIENT_GUIDE.md is missing sections {missing}")

    version = (root / "SPEC_VERSION").read_text(encoding="utf-8").strip()
    spec_version = (root / "spec" / "SPEC_VERSION").read_text(encoding="utf-8").strip()
    manifest_path = root / "spec" / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if version != spec_version:
        errors.append(f"SPEC_VERSION ({version}) does not match spec/SPEC_VERSION ({spec_version})")
    if version != manifest.get("spec_version"):
        errors.append(
            f"SPEC_VERSION ({version}) does not match manifest spec_version "
            f"({manifest.get('spec_version')})"
        )

    source = {}
    for line in (root / "SPEC_SOURCE").read_text(encoding="utf-8").splitlines():
        key, _, value = line.partition(":")
        source[key.strip()] = value.strip()
    digest = hashlib.sha256(manifest_path.read_bytes()).hexdigest()
    if source.get("manifest_sha256") != digest:
        errors.append("SPEC_SOURCE manifest_sha256 does not match spec/manifest.json")
    if source.get("spec_version") != version:
        errors.append("SPEC_SOURCE spec_version does not match SPEC_VERSION")

    if errors:
        print("docs-check: failed")
        for error in errors:
            print(f"  {error}")
        return 1

    print(
        f"docs-check: {len(files)} Markdown files, {link_count} links, "
        f"21 guide sections, protocol {version} pinned"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
