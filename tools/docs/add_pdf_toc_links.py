"""Add clickable internal navigation to every visible row in the consolidated PDF TOC."""
from __future__ import annotations

import argparse
import os
import tempfile
from pathlib import Path

import pymupdf


def _toc_page_indices(document: pymupdf.Document) -> range:
    """Return zero-based TOC page indices between the cover and first content page."""
    bookmarks = document.get_toc()
    content_pages = [
        entry[2]
        for entry in bookmarks
        if len(entry) > 2 and isinstance(entry[2], int) and entry[2] > 1
    ]
    if not content_pages:
        raise RuntimeError("PDF bookmarks do not expose content-page destinations.")

    first_content_page = min(content_pages)
    # Page 1 is the cover. The printed TOC ends immediately before the first
    # bookmarked content page. Bookmark page numbers are one-based.
    return range(1, first_content_page - 1)


def _toc_page_number_spans(page: pymupdf.Page) -> list[dict]:
    """Find the right-aligned printed page-number spans on a TOC page."""
    threshold = page.rect.width * 0.84
    bottom_limit = page.rect.height - 45.0
    found = []

    for block in page.get_text("dict")["blocks"]:
        if "lines" not in block:
            continue
        for line in block["lines"]:
            for span in line["spans"]:
                label = span["text"].strip()
                x0, y0, x1, y1 = span["bbox"]
                if (
                    label.isdigit()
                    and x0 >= threshold
                    and y0 > 30.0
                    and y1 < bottom_limit
                ):
                    found.append({
                        "page_number": int(label),
                        "bbox": pymupdf.Rect(span["bbox"]),
                    })

    return sorted(found, key=lambda item: (item["bbox"].y0, item["bbox"].x0))


def _insert_row_link(page: pymupdf.Page, target_page: int, row: pymupdf.Rect) -> None:
    """Make the full TOC row clickable, not just the small page-number glyph."""
    hit_area = pymupdf.Rect(
        32.0,
        max(32.0, row.y0 - 4.0),
        page.rect.width - 32.0,
        min(page.rect.height - 48.0, row.y1 + 4.0),
    )

    # Replace an overlapping internal link if a future exporter version starts
    # emitting one. Leave external header/footer links untouched.
    for link in page.get_links():
        if (
            link.get("kind") == pymupdf.LINK_GOTO
            and pymupdf.Rect(link["from"]).intersects(hit_area)
        ):
            page.delete_link(link)

    page.insert_link({
        "kind": pymupdf.LINK_GOTO,
        "from": hit_area,
        "page": target_page,
    })


def add_toc_links(pdf_path: Path) -> int:
    """Add and verify one internal PDF link for every visible TOC page number."""
    pdf_path = pdf_path.resolve()
    if not pdf_path.is_file():
        raise FileNotFoundError(pdf_path)

    document = pymupdf.open(pdf_path)
    temporary_path: Path | None = None
    total_added = 0

    try:
        toc_pages = list(_toc_page_indices(document))
        if not toc_pages:
            raise RuntimeError("No printed table-of-contents pages were identified.")

        for page_index in toc_pages:
            page = document[page_index]
            rows = _toc_page_number_spans(page)
            if not rows:
                raise RuntimeError(
                    f"No TOC page-number rows were detected on page {page_index + 1}."
                )

            for row in rows:
                # The visible page number is one-based; PyMuPDF LINK_GOTO uses
                # a zero-based page index. The blank cover page has already
                # been removed and the printed page numbers repaired.
                target_page = row["page_number"] - 1
                if not 0 <= target_page < document.page_count:
                    raise RuntimeError(
                        f"TOC page {page_index + 1} points outside the PDF: "
                        f"{row['page_number']}."
                    )

                _insert_row_link(page, target_page, row["bbox"])
                total_added += 1

            # PyMuPDF caches page annotations. Reload the page before reading
            # links back, otherwise get_links() may return the pre-insertion
            # annotation state and falsely report that no links were added.
            document.reload_page(page)

        # Verify every visible page-number row has exactly one matching
        # internal destination before saving the modified PDF.
        for page_index in toc_pages:
            page = document[page_index]
            links = [
                link for link in page.get_links()
                if link.get("kind") == pymupdf.LINK_GOTO
            ]
            rows = _toc_page_number_spans(page)
            if len(links) != len(rows):
                raise RuntimeError(
                    f"TOC page {page_index + 1}: expected {len(rows)} internal "
                    f"links, found {len(links)}."
                )

            for row in rows:
                expected_page = row["page_number"] - 1
                row_center = pymupdf.Point(
                    (row["bbox"].x0 + row["bbox"].x1) / 2.0,
                    (row["bbox"].y0 + row["bbox"].y1) / 2.0,
                )
                matching = [
                    link for link in links
                    if pymupdf.Rect(link["from"]).contains(row_center)
                    and link.get("page") == expected_page
                ]
                if len(matching) != 1:
                    raise RuntimeError(
                        f"TOC page {page_index + 1}: page number "
                        f"{row['page_number']} does not have exactly one "
                        "matching internal destination."
                    )

        with tempfile.NamedTemporaryFile(
            prefix=f"{pdf_path.stem}.",
            suffix=".tmp.pdf",
            dir=pdf_path.parent,
            delete=False,
        ) as temporary:
            temporary_path = Path(temporary.name)

        document.save(temporary_path, garbage=4, deflate=True)
    finally:
        document.close()

    assert temporary_path is not None
    os.replace(temporary_path, pdf_path)
    return total_added


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pdf", required=True, type=Path)
    args = parser.parse_args(argv)

    count = add_toc_links(args.pdf)
    print(f"Added and verified {count} clickable PDF table-of-contents rows.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
