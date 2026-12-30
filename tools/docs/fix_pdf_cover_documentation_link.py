#!/usr/bin/env python3
"""Ensure the PDF cover documentation address opens the live documentation website."""
from __future__ import annotations
import argparse, os, tempfile
from pathlib import Path
import pymupdf

TEXT="harshn05.github.io/MicrostructureStudio/"
URL="https://harshn05.github.io/MicrostructureStudio/"

def fix(path: Path) -> int:
    path=path.resolve()
    if not path.is_file(): raise FileNotFoundError(path)
    doc=pymupdf.open(path)
    if not doc.page_count: doc.close(); raise ValueError("PDF has no cover.")
    page=doc[0]; matches=page.search_for(TEXT)
    if len(matches)!=1: doc.close(); raise RuntimeError(f"Expected one cover occurrence of {TEXT!r}; found {len(matches)}.")
    rect=pymupdf.Rect(matches[0]); rect.x0-=1; rect.x1+=1; rect.y0-=1; rect.y1+=1
    page.insert_link({"kind":pymupdf.LINK_URI,"from":rect,"uri":URL})
    fd,tmp=tempfile.mkstemp(suffix=".pdf",dir=path.parent); os.close(fd)
    try: doc.save(tmp,garbage=4,deflate=True)
    finally: doc.close()
    os.replace(tmp,path)
    return 1

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument("--pdf",required=True,type=Path); a=p.parse_args()
    print(f"Restored cover documentation hyperlink: {fix(a.pdf)}")
if __name__=="__main__": main()
