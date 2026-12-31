from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path

import pymupdf

SCRIPT = Path(__file__).resolve().parents[2] / "tools" / "docs" / "fix_pdf_cover_documentation_link.py"
SPEC = importlib.util.spec_from_file_location("microstructure_cover_link", SCRIPT)
cover = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(cover)


class CoverDocumentationLinkTests(unittest.TestCase):
    def test_adds_live_documentation_url_to_cover_text(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "manual.pdf"
            document = pymupdf.open()
            page = document.new_page()
            page.insert_text((50, 100), cover.TEXT)
            document.new_page()
            document.save(path)
            document.close()

            self.assertEqual(cover.fix(path), 1)

            result = pymupdf.open(path)
            links = result[0].get_links()
            self.assertEqual(sum(link.get("uri") == cover.URL for link in links), 1)
            result.close()

    def test_replaces_only_overlapping_link_and_preserves_unrelated_links(self):
        repository_url = "https://github.com/harshn05/MicrostructureStudio"
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "manual.pdf"
            document = pymupdf.open()
            document.new_page(width=595, height=842)
            document.new_page(width=595, height=842)
            # Reacquire the page after creating all pages because PyMuPDF
            # invalidates earlier Page wrappers when the document is changed.
            cover_page = document[0]

            cover_page.insert_text((50, 100), cover.TEXT, fontsize=10)
            documentation_rect = cover_page.search_for(cover.TEXT)[0]
            cover_page.insert_link({
                "kind": pymupdf.LINK_GOTO,
                "from": documentation_rect,
                "page": 1,
                "to": pymupdf.Point(50, 50),
            })

            cover_page.insert_text((50, 150), "GitHub repository", fontsize=10)
            cover_page.insert_link({
                "kind": pymupdf.LINK_URI,
                "from": pymupdf.Rect(49, 138, 160, 153),
                "uri": repository_url,
            })

            cover_page.insert_text((50, 200), "Internal contents link", fontsize=10)
            cover_page.insert_link({
                "kind": pymupdf.LINK_GOTO,
                "from": pymupdf.Rect(49, 188, 180, 203),
                "page": 1,
                "to": pymupdf.Point(50, 50),
            })
            document[1].insert_text((50, 100), "Content")
            document.save(path)
            document.close()

            self.assertEqual(cover.fix(path), 1)

            result = pymupdf.open(path)
            links = result[0].get_links()
            target_rect = pymupdf.Rect(result[0].search_for(cover.TEXT)[0])
            overlapping = [
                link for link in links
                if pymupdf.Rect(link["from"]).intersects(target_rect)
            ]
            self.assertEqual(len(overlapping), 1)
            self.assertEqual(overlapping[0]["kind"], pymupdf.LINK_URI)
            self.assertEqual(overlapping[0]["uri"], cover.URL)

            self.assertEqual(
                sum(link.get("uri") == repository_url for link in links),
                1,
            )
            internal_links = [
                link for link in links
                if link["kind"] == pymupdf.LINK_GOTO
            ]
            self.assertEqual(len(internal_links), 1)
            self.assertEqual(internal_links[0]["page"], 1)
            result.close()

    def test_fails_when_cover_text_is_missing(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "manual.pdf"
            document = pymupdf.open()
            document.new_page()
            document.save(path)
            document.close()

            with self.assertRaisesRegex(RuntimeError, "found 0"):
                cover.fix(path)


if __name__ == "__main__":
    unittest.main()
