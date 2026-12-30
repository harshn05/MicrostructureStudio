#!/usr/bin/env python3
"""Draw the MicrostructureStudio mark beside the PDF running header."""
from __future__ import annotations
import argparse, os, tempfile
from pathlib import Path
import pymupdf

def add_logo(path: Path) -> int:
    path=path.resolve()
    if not path.is_file(): raise FileNotFoundError(path)
    doc=pymupdf.open(path)
    if len(doc)<2: doc.close(); raise ValueError("Expected a cover and content pages.")
    count=0
    try:
        for page in list(doc)[1:]:
            if not page.search_for("MicrostructureStudio Documentation"):
                raise RuntimeError(f"Running header missing on page {page.number+1}.")
            rect=pymupdf.Rect(38.5,19.3,48.5,29.3)
            page.draw_rect(rect,color=(.153,.659,.835),fill=(.063,.102,.208),width=.8,overlay=True)
            page.draw_line((40.5,27.0),(40.5,21.5),color=(.439,.835,.898),width=1.0,overlay=True)
            page.draw_line((40.5,21.5),(43.5,25.0),color=(.439,.835,.898),width=1.0,overlay=True)
            page.draw_line((43.5,25.0),(46.5,21.5),color=(.439,.835,.898),width=1.0,overlay=True)
            page.draw_line((46.5,21.5),(46.5,27.0),color=(.439,.835,.898),width=1.0,overlay=True)
            count+=1
        fd,tmp=tempfile.mkstemp(suffix=".pdf",dir=path.parent); os.close(fd)
        doc.save(tmp,garbage=4,deflate=True)
    finally: doc.close()
    os.replace(tmp,path)
    return count

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument("--pdf",required=True,type=Path); a=p.parse_args()
    print(f"Added MicrostructureStudio header mark to {add_logo(a.pdf)} content pages.")
if __name__=="__main__": main()
