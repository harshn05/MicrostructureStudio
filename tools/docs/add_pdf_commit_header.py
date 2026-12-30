#!/usr/bin/env python3
"""Add a centered, clickable source-commit identifier to each PDF content page."""
import argparse, os, subprocess, tempfile
from pathlib import Path
import pymupdf
ROOT=Path(__file__).resolve().parents[2]
REPO_URL="https://github.com/harshn05/MicrostructureStudio"
PREFIX="Source commit: "
def resolve(value=None):
    sha=value or os.environ.get("GITHUB_SHA")
    if not sha:
        sha=subprocess.run(["git","rev-parse","HEAD"],cwd=ROOT,check=True,capture_output=True,text=True).stdout.strip()
    sha=sha.strip().lower()
    if len(sha)!=40 or any(c not in "0123456789abcdef" for c in sha): raise ValueError("Expected a full 40-character commit SHA.")
    return sha
def main():
    p=argparse.ArgumentParser(); p.add_argument("--pdf",type=Path,required=True); p.add_argument("--commit-sha"); a=p.parse_args()
    sha=resolve(a.commit_sha); short=sha[:7]; path=a.pdf.resolve()
    with pymupdf.open(path) as doc:
        if len(doc)<2: raise ValueError("Expected a cover and at least one content page.")
        for page in list(doc)[1:]:
            fs=7.5; pw=page.rect.width
            w1=pymupdf.get_text_length(PREFIX,fontname="helv",fontsize=fs)
            w2=pymupdf.get_text_length(short,fontname="hebo",fontsize=fs)
            x=(pw-w1-w2)/2; y=28.8
            page.insert_text((x,y),PREFIX,fontname="helv",fontsize=fs,color=(.396,.451,.561),overlay=True)
            page.insert_text((x+w1,y),short,fontname="hebo",fontsize=fs,color=(.204,.271,.420),overlay=True)
            page.draw_line((x+w1,y+1.1),(x+w1+w2,y+1.1),color=(.204,.271,.420),width=.45,overlay=True)
            rect=pymupdf.Rect(x+w1-1,y-fs-1,x+w1+w2+1,y+2)
            page.insert_link({"kind":pymupdf.LINK_URI,"from":rect,"uri":f"{REPO_URL}/tree/{sha}"})
        fd,tmp=tempfile.mkstemp(suffix=".pdf",dir=path.parent); os.close(fd)
        doc.save(tmp,garbage=4,deflate=True)
    os.replace(tmp,path)
    print(f"Added clickable source commit {short} to PDF content pages.")
if __name__=="__main__": main()
