from __future__ import annotations
import argparse, sys
from pathlib import Path
import pymupdf

def validate_pdf(path: Path) -> list[str]:
    if not path.is_file(): return [f"PDF does not exist: {path}"]
    errors=[]
    with pymupdf.open(path) as document:
        if document.page_count<3: errors.append(f"Expected cover, table of contents and content pages; got {document.page_count}.")
        texts=[page.get_text("text") for page in document]
        full="\n".join(texts)
        if "\ufffd" in full: errors.append("PDF text contains Unicode replacement characters.")
        for marker in ("Scientific Model Contract","Native Simulation Engine","Tests and Measurement Tools"):
            if marker not in full: errors.append(f"Expected documentation section is missing: {marker}")
        if not document.get_toc(): errors.append("PDF table of contents is missing.")
        if len(texts)>1 and "Table of contents" not in texts[1]:
            errors.append("Page 2 must be the table of contents; an empty or unexpected page follows the cover.")
        if not texts[0].strip(): errors.append("PDF cover page contains no extractable text.")
        if len(texts)>1 and not texts[1].strip(): errors.append("PDF page 2 is blank.")
    return errors

def main():
    p=argparse.ArgumentParser(description="Validate MicrostructureStudio PDF structure and content.")
    p.add_argument("--pdf",required=True,type=Path); a=p.parse_args()
    errors=validate_pdf(a.pdf)
    if errors:
        for e in errors: print(f"ERROR: {e}",file=sys.stderr)
        return 1
    print("PDF validation passed: cover, page-2 table of contents, text integrity, required sections and bookmarks.")
    return 0
if __name__=="__main__": raise SystemExit(main())
