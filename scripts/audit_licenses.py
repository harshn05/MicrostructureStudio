#!/usr/bin/env python3
"""Inspect locally restored NuGet package licence metadata.

This is an inventory aid, not a legal compliance verdict. It reads package
.nuspec metadata and lists licence-related files from the global NuGet cache.
"""

from __future__ import annotations

import os
import xml.etree.ElementTree as ET
from pathlib import Path

PACKAGE_IDS = (
    "avalonia",
    "avalonia.desktop",
    "avalonia.themes.fluent",
    "avalonia.win32",
    "avalonia.native",
    "avalonia.skia",
    "avalonia.harfBuzz",
    "skiasharp",
    "harfbuzzsharp",
    "microcom.runtime",
    "tmds.dbus.protocol",
    "skiasharp.nativeassets.win32",
    "harfbuzzsharp.nativeassets.win32",
    "avalonia.angle.windows.natives",
)


def text_of(parent: ET.Element | None, name: str) -> str:
    if parent is None:
        return ""
    element = parent.find(name)
    return (element.text or "").strip() if element is not None else ""


def inspect_package(cache_root: Path, package_id: str) -> None:
    package_dir = cache_root / package_id.lower()
    if not package_dir.is_dir():
        print(f"NOT FOUND: {package_id}")
        return

    for version_dir in sorted(p for p in package_dir.iterdir() if p.is_dir()):
        nuspecs = sorted(version_dir.glob("*.nuspec"))
        if not nuspecs:
            print(f"\nPackage: {package_id} {version_dir.name}")
            print("  No .nuspec file found")
            continue

        root = ET.parse(nuspecs[0]).getroot()
        metadata = root.find("metadata")
        license_element = metadata.find("license") if metadata is not None else None

        print(f"\nPackage : {package_id}")
        print(f"Version : {version_dir.name}")
        print(f"License : {license_element.text.strip() if license_element is not None and license_element.text else '(not declared)'}")
        print(f"Type    : {license_element.get('type', '') if license_element is not None else ''}")
        print(f"URL     : {text_of(metadata, 'licenseUrl')}")
        print(f"Copyright: {text_of(metadata, 'copyright')}")

        licence_files = sorted(
            path for path in version_dir.rglob("*")
            if path.is_file()
            and any(token in path.name.lower() for token in ("license", "copying", "notice"))
        )
        if licence_files:
            print("Licence-related files:")
            for path in licence_files:
                print(f"  {path.relative_to(version_dir)}")
        else:
            print("Licence-related files: none found by filename")


def main() -> int:
    user_profile = os.environ.get("USERPROFILE")
    if not user_profile:
        print("ERROR: USERPROFILE environment variable is not set.")
        return 1

    cache_root = Path(user_profile) / ".nuget" / "packages"
    if not cache_root.is_dir():
        print(f"ERROR: NuGet package cache not found: {cache_root}")
        return 1

    print(f"NuGet cache: {cache_root}")
    print("NOTE: This reports metadata only; it does not determine redistribution obligations.")

    for package_id in PACKAGE_IDS:
        inspect_package(cache_root, package_id)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
