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
        bookmarks = document.get_toc()
        if not bookmarks:
            errors.append("PDF table of contents is missing.")
        else:
            # The book TOC occupies the pages after the cover and before the
            # first bookmarked content section. Every such page must retain
            # at least one internal link annotation after pagination repair.
            content_pages = [entry[2] for entry in bookmarks if len(entry) > 2 and entry[2] > 1]
            if content_pages:
                first_content_page = min(content_pages)
                toc_page_numbers = range(2, first_content_page)
                for page_number in toc_page_numbers:
                    page = document[page_number - 1]
                    internal_links = [
                        link for link in page.get_links()
                        if link.get("kind") == pymupdf.LINK_GOTO
                    ]
                    if not internal_links:
                        errors.append(
                            f"TOC page {page_number} has no clickable internal PDF links."
                        )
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
