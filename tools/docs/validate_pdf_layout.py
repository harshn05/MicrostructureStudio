from __future__ import annotations

import argparse
import sys
from pathlib import Path

import pymupdf


def validate_pdf(path: Path) -> list[str]:
    if not path.is_file():
        return [f"PDF does not exist: {path}"]
    errors: list[str] = []
    with pymupdf.open(path) as document:
        if document.page_count < 2:
            errors.append(f"Expected a multi-page manual, got {document.page_count} page(s).")
        text = "\n".join(page.get_text("text") for page in document)
        if "\ufffd" in text:
            errors.append("PDF text contains Unicode replacement characters.")
        for marker in ("Scientific Model Contract", "Native Simulation Engine", "Tests and Measurement Tools"):
            if marker not in text:
                errors.append(f"Expected documentation section is missing: {marker}")
        if not document.get_toc():
            errors.append("PDF table of contents is missing.")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate the generated MicrostructureStudio PDF.")
    parser.add_argument("--pdf", required=True, type=Path)
    args = parser.parse_args()
    errors = validate_pdf(args.pdf)
    if errors:
        for error in errors:
            print(f"ERROR: {error}", file=sys.stderr)
        return 1
    print("PDF validation passed: page count, text integrity, required sections and table of contents.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
