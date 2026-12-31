"""Remove an accidental empty page after the cover and repair printed pagination."""
from __future__ import annotations

import argparse
import os
import tempfile
from pathlib import Path

import pymupdf


def _link_signature(link):
    """Return a stable signature for a PDF link annotation."""
    rect = link.get("from")
    coordinates = tuple(round(float(value), 2) for value in rect) if rect else ()
    target = link.get("to")
    target_coordinates = tuple(round(float(value), 2) for value in target) if target else ()
    return (
        link.get("kind"), coordinates, link.get("page"), target_coordinates,
        link.get("uri"), link.get("nameddest"), link.get("name"),
        round(float(link.get("zoom") or 0.0), 4),
    )


def _restore_removed_links(page, original_links):
    """Restore link annotations removed by text redaction without duplicating survivors."""
    current = {_link_signature(link) for link in page.get_links()}
    restored = 0
    for original in original_links:
        if _link_signature(original) in current:
            continue
        link = dict(original)
        # xref is a document-local annotation identifier, not an insert_link
        # parameter. PyMuPDF allocates a fresh annotation when inserting.
        link.pop("xref", None)
        page.insert_link(link)
        current.add(_link_signature(original))
        restored += 1
    return restored


def _repair_pagination(doc):
    total = doc.page_count
    for index, page in enumerate(doc):
        # Keep the branded cover clean: no printed page number on page one.
        if index == 0:
            continue

        # The exporter footer counter is disabled in mkdocs.yml. Paint one
        # authoritative counter after removing the accidental cover page.
        label = f"Page {index + 1} of {total}"
        fontsize = 8.0
        right = page.rect.width - 50.0
        width = pymupdf.get_text_length(label, fontname="hebo", fontsize=fontsize)
        x = right - width
        page.draw_rect(
            pymupdf.Rect(x - 3, 808, right + 2, 825),
            color=None,
            fill=(1, 1, 1),
            overlay=True,
        )
        page.insert_text(
            (x, 821.5),
            label,
            fontname="hebo",
            fontsize=fontsize,
            color=(.204, .271, .420),
            overlay=True,
        )

        spans = [
            span
            for block in page.get_text("dict")["blocks"]
            if "lines" in block
            for line in block["lines"]
            for span in line["spans"]
        ]
        is_toc = any("Table of contents" in span["text"] for span in spans)
        if not is_toc:
            continue

        # Collect page-number spans from the book TOC. Group spans that occupy
        # the same visual row: this also collapses remnants from older builds
        # where a number was painted over, rather than removed.
        numbers = []
        for span in spans:
            text = span["text"].strip()
            x0, y0, x1, y1 = span["bbox"]
            if text.isdigit() and x0 > 500 and 30 < y0 < 790:
                numbers.append({
                    "span": span,
                    "value": int(text),
                    "x0": x0,
                    "y0": y0,
                    "x1": x1,
                    "y1": y1,
                    "center_y": (y0 + y1) / 2,
                })

        numbers.sort(key=lambda item: (item["center_y"], item["x1"]))
        groups = []
        for item in numbers:
            group = next(
                (
                    candidate
                    for candidate in groups
                    if abs(item["center_y"] - candidate["center_y"]) <= 2.0
                    and abs(item["x1"] - candidate["right"]) <= 3.0
                ),
                None,
            )
            if group is None:
                groups.append({
                    "items": [item],
                    "center_y": item["center_y"],
                    "right": item["x1"],
                })
            else:
                group["items"].append(item)
                group["center_y"] = sum(
                    member["center_y"] for member in group["items"]
                ) / len(group["items"])
                group["right"] = max(
                    member["x1"] for member in group["items"]
                )

        replacements = []
        for group in groups:
            members = group["items"]
            # Use the pre-repair value, then subtract one after removing the
            # blank page. This also collapses old/corrected duplicates safely.
            source = max(members, key=lambda item: item["value"])
            rect = pymupdf.Rect(
                min(item["x0"] for item in members) - 0.8,
                min(item["y0"] for item in members) - 0.8,
                max(item["x1"] for item in members) + 0.8,
                max(item["y1"] for item in members) + 0.8,
            )
            dark = source["x0"] < 520
            fill = (.106, .192, .341) if dark else (1, 1, 1)
            ink = (1, 1, 1) if dark else (.204, .271, .420)
            page.add_redact_annot(rect, fill=fill)

            font = (
                "hebo"
                if "Bold" in source["span"].get("font", "")
                or "T3" in source["span"].get("font", "")
                else "helv"
            )
            replacements.append({
                "value": max(1, source["value"] - 1),
                "right": max(item["x1"] for item in members),
                "baseline": source["span"].get(
                    "origin", (source["x1"], source["y1"])
                )[1],
                "size": source["span"].get("size", 8.0),
                "font": font,
                "color": ink,
            })

        if not replacements:
            continue

        # Redaction removes the old text from the PDF content stream. Save
        # link annotations first because PyMuPDF may remove annotations whose
        # rectangles overlap a redaction rectangle. The exporter uses these
        # annotations for clickable TOC entries, so restore any removed links
        # immediately after the text repair.
        original_links = page.get_links()
        # Remove the current annotations before text redaction, then restore
        # the complete set. This avoids link duplication and prevents
        # redaction from silently discarding the TOC's navigation annotations.
        for link in original_links:
            page.delete_link(link)

        page.apply_redactions(images=0, graphics=0, text=0)
        for link in original_links:
            restored = dict(link)
            restored.pop("xref", None)
            page.insert_link(restored)

        for item in replacements:
            label = str(item["value"])
            width = pymupdf.get_text_length(
                label,
                fontname=item["font"],
                fontsize=item["size"],
            )
            page.insert_text(
                (item["right"] - width, item["baseline"]),
                label,
                fontname=item["font"],
                fontsize=item["size"],
                color=item["color"],
                overlay=True,
            )


def remove_blank_cover_page(path: Path) -> bool:
    path = path.resolve()
    if not path.is_file():
        raise FileNotFoundError(path)

    doc = pymupdf.open(path)
    if len(doc) < 2:
        doc.close()
        return False

    page = doc[1]
    text = " ".join(page.get_text("text").split())
    if text or page.get_images(full=True) or page.get_links() or not page.get_drawings():
        doc.close()
        return False

    doc.delete_page(1)
    _repair_pagination(doc)

    fd, tmp = tempfile.mkstemp(suffix=".pdf", dir=path.parent)
    os.close(fd)
    try:
        doc.save(tmp, garbage=4, deflate=True)
    finally:
        doc.close()
    os.replace(tmp, path)
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pdf", required=True, type=Path)
    args = parser.parse_args()
    changed = remove_blank_cover_page(args.pdf)
    if changed:
        print("Removed blank cover page and repaired printed page numbers.")
    else:
        print("No accidental blank page found after cover.")


if __name__ == "__main__":
    raise SystemExit(main())
