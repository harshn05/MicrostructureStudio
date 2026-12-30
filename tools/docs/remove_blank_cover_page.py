"""Remove an accidental empty page after the cover and repair printed pagination."""
from __future__ import annotations
import argparse, os, tempfile
from pathlib import Path
import pymupdf

def _replace_span(page, span, text):
    rect=pymupdf.Rect(span["bbox"])
    center=pymupdf.Point((rect.x0+rect.x1)/2,(rect.y0+rect.y1)/2)
    background=(1,1,1)
    for drawing in page.get_drawings():
        box=drawing.get("rect")
        fill=drawing.get("fill")
        if box and fill and pymupdf.Rect(box).contains(center):
            background=fill
            break
    dark=sum(background)<1.2
    ink=(1,1,1) if dark else (.204,.271,.420)
    page.draw_rect(rect,color=None,fill=background,overlay=True)
    size=span.get("size",8.0)
    origin=span.get("origin",(rect.x0,rect.y1))
    font="hebo" if ("Bold" in span.get("font","") or "T3" in span.get("font","")) else "helv"
    width=pymupdf.get_text_length(text,fontname=font,fontsize=size)
    page.insert_text((rect.x1-width,origin[1]),text,fontname=font,fontsize=size,color=ink,overlay=True)

def _repair_pagination(doc):
    total=doc.page_count
    for index,page in enumerate(doc):
        spans=[s for b in page.get_text("dict")["blocks"] if "lines" in b for line in b["lines"] for s in line["spans"]]
        for span in spans:
            txt=span["text"].strip()
            if txt.startswith("Page ") and " of " in txt:
                _replace_span(page,span,f"Page {index+1} of {total}")
        # TOC page references are right-aligned numeric spans in the TOC pages.
        is_toc=any("Table of contents" in s["text"] for s in spans)
        if is_toc:
            for span in spans:
                txt=span["text"].strip()
                box=span["bbox"]
                if txt.isdigit() and box[0]>500 and 100<box[1]<790:
                    value=int(txt)
                    if value>1:
                        _replace_span(page,span,str(value-1))

def remove_blank_cover_page(path: Path) -> bool:
    path=path.resolve()
    if not path.is_file(): raise FileNotFoundError(path)
    doc=pymupdf.open(path)
    if len(doc)<2: doc.close(); return False
    page=doc[1]
    text=" ".join(page.get_text("text").split())
    if text or page.get_images(full=True) or page.get_links() or not page.get_drawings():
        doc.close(); return False
    doc.delete_page(1)
    _repair_pagination(doc)
    fd,tmp=tempfile.mkstemp(suffix=".pdf",dir=path.parent); os.close(fd)
    try: doc.save(tmp,garbage=4,deflate=True)
    finally: doc.close()
    os.replace(tmp,path)
    return True

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument("--pdf",required=True,type=Path); a=p.parse_args()
    changed=remove_blank_cover_page(a.pdf)
    print("Removed blank cover page and repaired printed page numbers." if changed else "No accidental blank page found after cover.")
if __name__=="__main__": raise SystemExit(main())
