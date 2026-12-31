from __future__ import annotations

import argparse
import sys
from pathlib import Path

import pymupdf


def _text_integrity_errors(full_text: str) -> list[str]:
    """Report control characters and failed Unicode decoding in extracted PDF text."""
    errors = []
    if "\x02" in full_text:
        errors.append(
            "PDF text contains U+0002 control characters; check print-time "
            "hyphenation and code wrapping."
        )
    if "\ufffd" in full_text:
        errors.append("PDF text contains Unicode replacement characters (U+FFFD).")
    return errors


def _toc_page_indices(document: pymupdf.Document) -> range:
    bookmarks = document.get_toc()
    content_pages = [
        entry[2]
        for entry in bookmarks
        if len(entry) > 2 and isinstance(entry[2], int) and entry[2] > 1
    ]
    if not content_pages:
        return range(0)
    return range(1, min(content_pages) - 1)


def _toc_page_number_spans(page: pymupdf.Page) -> list[dict]:
    threshold = page.rect.width * 0.84
    bottom_limit = page.rect.height - 45.0
    rows = []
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
                    rows.append({
                        "page_number": int(label),
                        "bbox": pymupdf.Rect(span["bbox"]),
                    })
    return rows


def _validate_toc_links(document: pymupdf.Document) -> list[str]:
    errors = []
    toc_pages = list(_toc_page_indices(document))
    if not toc_pages:
        return ["Could not identify the printed table-of-contents pages."]

    for page_index in toc_pages:
        page = document[page_index]
        rows = _toc_page_number_spans(page)
        links = [
            link for link in page.get_links()
            if link.get("kind") == pymupdf.LINK_GOTO
        ]

        if not rows:
            errors.append(
                f"TOC page {page_index + 1} has no detectable page-number rows."
            )
            continue
        if len(links) != len(rows):
            errors.append(
                f"TOC page {page_index + 1}: expected {len(rows)} internal links, "
                f"found {len(links)}."
            )
            continue

        for row in rows:
            expected_page = row["page_number"] - 1
            center = pymupdf.Point(
                (row["bbox"].x0 + row["bbox"].x1) / 2.0,
                (row["bbox"].y0 + row["bbox"].y1) / 2.0,
            )
            matching = [
                link for link in links
                if pymupdf.Rect(link["from"]).contains(center)
                and link.get("page") == expected_page
            ]
            if len(matching) != 1:
                errors.append(
                    f"TOC page {page_index + 1}: printed page number "
                    f"{row['page_number']} does not have exactly one matching "
                    "internal PDF destination."
                )
    return errors


def validate_pdf(path: Path) -> list[str]:
    if not path.is_file():
        return [f"PDF does not exist: {path}"]

    errors = []
    with pymupdf.open(path) as document:
        if document.page_count < 3:
            errors.append(
                f"Expected cover, table of contents and content pages; got {document.page_count}."
            )

        texts = [page.get_text("text") for page in document]
        full = "\n".join(texts)
        errors.extend(_text_integrity_errors(full))

        for marker in (
            "Scientific Model Contract",
            "Native Simulation Engine",
            "Tests and Measurement Tools",
        ):
            if marker not in full:
                errors.append(f"Expected documentation section is missing: {marker}")

        if not document.get_toc():
            errors.append("PDF bookmarks are missing.")
        else:
            toc_targets = [
                item[2] for item in document.get_toc()
                if len(item) > 2
            ]
            if not toc_targets:
                errors.append("PDF bookmarks do not contain page destinations.")
            elif any(
                target < 1 or target > document.page_count
                for target in toc_targets
            ):
                errors.append("PDF bookmark destination is outside the document.")

        if len(texts) > 1 and "Table of contents" not in texts[1]:
            errors.append(
                "Page 2 must be the table of contents; an empty or unexpected page follows the cover."
            )
        if not texts[0].strip():
            errors.append("PDF cover page contains no extractable text.")
        if len(texts) > 1 and not texts[1].strip():
            errors.append("PDF page 2 is blank.")

        errors.extend(_validate_toc_links(document))

    return errors


def main() -> int:
    parser = argparse.ArgumentParser(
        description=(
            "Validate MicrostructureStudio PDF structure, content, bookmarks "
            "and clickable table-of-contents destinations."
        )
    )
    parser.add_argument("--pdf", required=True, type=Path)
    args = parser.parse_args()

    errors = validate_pdf(args.pdf)
    if errors:
        for error in errors:
            print(f"ERROR: {error}", file=sys.stderr)
        return 1

    print(
        "PDF validation passed: cover, TOC, text integrity, required sections, "
        "bookmarks and clickable TOC destinations."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
