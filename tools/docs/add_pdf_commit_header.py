#!/usr/bin/env python3
"""Add clickable source-commit and author-website links to PDF content pages."""
from __future__ import annotations
import argparse, os, subprocess, tempfile
from pathlib import Path
import pymupdf

ROOT=Path(__file__).resolve().parents[2]
REPO_URL="https://github.com/harshn05/MicrostructureStudio"
AUTHOR_NAME="Dr. Harsh Kumar Narula"
AUTHOR_URL="https://www.harshkumarnarula.com"
PREFIX="Source commit: "
FONT_SIZE=7.5
BASELINE_Y=28.8

def resolve(value=None):
    sha=value or os.environ.get("MICROSTRUCTURESTUDIO_PDF_COMMIT_SHA") or os.environ.get("GITHUB_SHA")
    if not sha:
        sha=subprocess.run(["git","rev-parse","HEAD"],cwd=ROOT,check=True,capture_output=True,text=True).stdout.strip()
    sha=sha.strip().lower()
    if len(sha)!=40 or any(c not in "0123456789abcdef" for c in sha): raise ValueError("Expected a full 40-character Git commit SHA.")
    return sha

def add_links(path: Path, sha: str) -> int:
    path=path.resolve()
    if not path.is_file(): raise FileNotFoundError(path)
    doc=pymupdf.open(path)
    if len(doc)<2: doc.close(); raise ValueError("Expected a cover followed by content pages.")
    short=sha[:7]; url=f"{REPO_URL}/tree/{sha}"; updated=0
    try:
        for page in list(doc)[1:]:
            pw=page.rect.width
            w1=pymupdf.get_text_length(PREFIX,fontname="helv",fontsize=FONT_SIZE)
            w2=pymupdf.get_text_length(short,fontname="hebo",fontsize=FONT_SIZE)
            x=(pw-w1-w2)/2; y=BASELINE_Y
            page.insert_text((x,y),PREFIX,fontname="helv",fontsize=FONT_SIZE,color=(.396,.451,.561),overlay=True)
            page.insert_text((x+w1,y),short,fontname="hebo",fontsize=FONT_SIZE,color=(.204,.271,.420),overlay=True)
            page.draw_line((x+w1,y+1.1),(x+w1+w2,y+1.1),color=(.204,.271,.420),width=.45,overlay=True)
            page.insert_link({"kind":pymupdf.LINK_URI,"from":pymupdf.Rect(x+w1-1,y-FONT_SIZE-1,x+w1+w2+1,y+2),"uri":url})
            author=page.search_for(AUTHOR_NAME)
            if not author: raise RuntimeError(f"Author footer {AUTHOR_NAME!r} missing on page {page.number+1}.")
            for rect in author:
                rect.x0-=1; rect.x1+=1; rect.y0-=1; rect.y1+=1
                page.insert_link({"kind":pymupdf.LINK_URI,"from":rect,"uri":AUTHOR_URL})
            updated+=1
        fd,tmp=tempfile.mkstemp(suffix=".pdf",dir=path.parent); os.close(fd)
        doc.save(tmp,garbage=4,deflate=True)
    finally: doc.close()
    os.replace(tmp,path)
    return updated

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--pdf",required=True,type=Path); p.add_argument("--commit-sha")
    a=p.parse_args(); sha=resolve(a.commit_sha)
    n=add_links(a.pdf,sha)
    print(f"Added clickable source commit {sha[:7]} and author website links to {n} content pages.")
if __name__=="__main__": main()
