#!/usr/bin/env python3
"""Insert the master-derived MicrostructureStudio PNG mark in each PDF running header."""
from __future__ import annotations

import argparse
import os
import tempfile
from pathlib import Path

import pymupdf

REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
LOGO_PATH = REPOSITORY_ROOT / "assets" / "MicrostructureStudio-icon.png"


def add_logo(path: Path) -> int:
    path = path.resolve()
    if not path.is_file():
        raise FileNotFoundError(path)
    if not LOGO_PATH.is_file():
        raise FileNotFoundError(f"PDF header logo asset is missing: {LOGO_PATH}")

    doc = pymupdf.open(path)
    if len(doc) < 2:
        doc.close()
        raise ValueError("Expected a cover and content pages.")

    count = 0
    tmp = None
    try:
        for page in list(doc)[1:]:
            # The running header's left slot is intentionally image-only. The
            # section title remains in the right slot and is rendered by CSS.
            header_text = [
                block[4].strip()
                for block in page.get_text("blocks")
                if len(block) > 4 and block[1] < 42 and block[3] < 42 and block[4].strip()
            ]
            if not header_text:
                raise RuntimeError(f"Running header missing on page {page.number + 1}.")

            rect = pymupdf.Rect(38.5, 18.5, 51.5, 31.5)
            page.insert_image(rect, filename=str(LOGO_PATH), keep_proportion=True, overlay=True)
            count += 1

        fd, tmp = tempfile.mkstemp(suffix=".pdf", dir=path.parent)
        os.close(fd)
        doc.save(tmp, garbage=4, deflate=True)
    finally:
        doc.close()

    os.replace(tmp, path)
    return count


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pdf", required=True, type=Path)
    args = parser.parse_args()
    print(f"Added MicrostructureStudio image mark to {add_logo(args.pdf)} content pages.")


if __name__ == "__main__":
    main()
