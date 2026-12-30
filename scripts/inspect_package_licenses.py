#!/usr/bin/env python3
"""Print licence and third-party notice files from selected NuGet packages."""

from __future__ import annotations

import os
from pathlib import Path

PACKAGES = (
    ("skiasharp", "3.119.4"),
    ("skiasharp.nativeassets.win32", "3.119.4"),
    ("harfbuzzsharp", "8.3.1.3"),
    ("harfbuzzsharp.nativeassets.win32", "8.3.1.3"),
    ("avalonia.angle.windows.natives", "2.1.27548.20260419"),
)

KEYWORDS = ("license", "licence", "notice", "copying")


def main() -> int:
    profile = os.environ.get("USERPROFILE")
    if not profile:
        print("ERROR: USERPROFILE environment variable is not set.")
        return 1

    cache = Path(profile) / ".nuget" / "packages"
    if not cache.is_dir():
        print(f"ERROR: NuGet package cache not found: {cache}")
        return 1

    for package, version in PACKAGES:
        folder = cache / package / version
        print(f"\n{'=' * 72}\n{package} {version}")

        if not folder.is_dir():
            print(f"Package version not found: {folder}")
            continue

        files = sorted(
            path for path in folder.rglob("*")
            if path.is_file()
            and any(word in path.name.lower() for word in KEYWORDS)
        )

        if not files:
            print("No licence/notice files found by filename.")
            continue

        for path in files:
            print(f"\n--- {path.relative_to(folder)} ---")
            try:
                print(path.read_text(encoding="utf-8-sig", errors="replace"))
            except OSError as exc:
                print(f"Could not read file: {exc}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
