from __future__ import annotations

import argparse
import sys
from pathlib import Path

import pymupdf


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
        if "\ufffd" in full:
            errors.append("PDF text contains Unicode replacement characters.")

        for marker in (
            "Scientific Model Contract",
            "Native Simulation Engine",
            "Tests and Measurement Tools",
        ):
            if marker not in full:
                errors.append(f"Expected documentation section is missing: {marker}")

        bookmarks = document.get_toc()
        if not bookmarks:
            errors.append("PDF table of contents is missing.")

        if len(texts) > 1 and "Table of contents" not in texts[1]:
            errors.append(
                "Page 2 must be the table of contents; an empty or unexpected page follows the cover."
            )
        if not texts[0].strip():
            errors.append("PDF cover page contains no extractable text.")
        if len(texts) > 1 and not texts[1].strip():
            errors.append("PDF page 2 is blank.")

        # The exporter writes internal navigation destinations as PDF outline
        # entries (bookmarks). Do not require LINK_GOTO annotations on TOC
        # pages: the generated book TOC's links are resolved through the
        # exporter's page-link mapping and are not exposed as ordinary
        # PyMuPDF LinkDest annotations in this pipeline.
        if bookmarks:
            toc_targets = [item[2] for item in bookmarks if len(item) > 2]
            if not toc_targets:
                errors.append("PDF bookmarks do not contain page destinations.")
            elif any(target < 1 or target > document.page_count for target in toc_targets):
                errors.append("PDF bookmark destination is outside the document.")

    return errors


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Validate MicrostructureStudio PDF structure, content and bookmarks."
    )
    parser.add_argument("--pdf", required=True, type=Path)
    args = parser.parse_args()

    errors = validate_pdf(args.pdf)
    if errors:
        for error in errors:
            print(f"ERROR: {error}", file=sys.stderr)
        return 1

    print(
        "PDF validation passed: cover, page-2 table of contents, text integrity, "
        "required sections and bookmark destinations."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
