#!/usr/bin/env python3
"""Restore the cover's project-documentation hyperlink as an external PDF URI."""

from __future__ import annotations

import argparse
import os
import tempfile
from pathlib import Path

import pymupdf

TEXT = "harshn05.github.io/MicrostructureStudio/"
URL = "https://harshn05.github.io/MicrostructureStudio/"


def fix(path: Path) -> int:
    """Replace only an incorrect link overlapping the cover documentation text."""
    path = path.resolve()
    if not path.is_file():
        raise FileNotFoundError(path)

    document = pymupdf.open(path)
    temporary_path: Path | None = None
    try:
        if not document.page_count:
            raise ValueError("PDF has no cover.")

        page = document[0]
        text_rects = page.search_for(TEXT)
        if len(text_rects) != 1:
            raise RuntimeError(
                f"Expected one cover occurrence of {TEXT!r}; found {len(text_rects)}."
            )

        target_rect = pymupdf.Rect(text_rects[0])
        target_rect.x0 -= 1.0
        target_rect.x1 += 1.0
        target_rect.y0 -= 1.0
        target_rect.y1 += 1.0

        # Replace only annotations that overlap this label. Preserve all other
        # cover links, including repository and internal table-of-contents links.
        for link in page.get_links():
            link_rect = pymupdf.Rect(link.get("from", (0, 0, 0, 0)))
            if link_rect.intersects(target_rect):
                page.delete_link(link)

        page.insert_link({
            "kind": pymupdf.LINK_URI,
            "from": target_rect,
            "uri": URL,
        })

        with tempfile.NamedTemporaryFile(
            prefix=f"{path.stem}.",
            suffix=".tmp.pdf",
            dir=path.parent,
            delete=False,
        ) as temporary:
            temporary_path = Path(temporary.name)
        document.save(temporary_path, garbage=4, deflate=True)
    finally:
        document.close()

    assert temporary_path is not None
    os.replace(temporary_path, path)
    return 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pdf", required=True, type=Path)
    args = parser.parse_args()
    fix(args.pdf)
    print(f"Restored external cover documentation hyperlink: {URL}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
