#!/usr/bin/env python3
"""Remove an accidental empty exporter page immediately after the PDF cover."""
from __future__ import annotations
import argparse
import os
import tempfile
from pathlib import Path
import pymupdf

def remove_blank_cover_page(path: Path) -> bool:
    path=path.resolve()
    if not path.is_file(): raise FileNotFoundError(path)
    doc=pymupdf.open(path)
    if len(doc)<2: doc.close(); return False
    page=doc[1]
    text=" ".join(page.get_text("text").split())
    images=page.get_images(full=True)
    links=page.get_links()
    drawings=page.get_drawings()
    # The exporter can leave a full-page background drawing on an otherwise empty page.
    # Only remove it when it contains no text, raster images, or links.
    if text or images or links:
        doc.close()
        return False
    if not drawings:
        doc.close()
        return False
    doc.delete_page(1)
    fd,tmp=tempfile.mkstemp(suffix=".pdf",dir=path.parent); os.close(fd)
    try:
        doc.save(tmp,garbage=4,deflate=True)
    finally:
        doc.close()
    os.replace(tmp,path)
    return True

def main() -> int:
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--pdf",required=True,type=Path)
    a=p.parse_args()
    changed=remove_blank_cover_page(a.pdf)
    print("Removed accidental blank page after cover." if changed else "No empty page found immediately after cover.")
    return 0
if __name__=="__main__": raise SystemExit(main())
