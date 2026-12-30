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
            page.insert_textbox(pymupdf.Rect(39.0,20.2,48.0,28.7),"M",fontname="hebo",fontsize=7.4,color=(.439,.835,.898),align=1,overlay=True)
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
