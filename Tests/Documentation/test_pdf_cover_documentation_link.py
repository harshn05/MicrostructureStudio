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
            doc = pymupdf.open()
            page = doc.new_page()
            page.insert_text((50, 100), cover.TEXT)
            doc.new_page()
            doc.save(path)
            doc.close()
            self.assertEqual(cover.fix(path), 1)
            result = pymupdf.open(path)
            links = result[0].get_links()
            self.assertEqual(sum(link.get("uri") == cover.URL for link in links), 1)
            result.close()

    def test_fails_when_cover_text_is_missing(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "manual.pdf"
            doc = pymupdf.open()
            doc.new_page()
            doc.save(path)
            doc.close()
            with self.assertRaisesRegex(RuntimeError, "found 0"):
                cover.fix(path)


if __name__ == "__main__":
    unittest.main()
