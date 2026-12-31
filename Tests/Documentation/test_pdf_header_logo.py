from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path

import pymupdf

SCRIPT = Path(__file__).resolve().parents[2] / "tools" / "docs" / "add_pdf_header_logo.py"
SPEC = importlib.util.spec_from_file_location("microstructure_pdf_logo", SCRIPT)
logo = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(logo)


class PdfHeaderLogoTests(unittest.TestCase):
    def test_adds_png_mark_to_each_non_cover_page(self):
        self.assertTrue(logo.DEFAULT_LOGO.is_file(), f"Missing logo asset: {logo.DEFAULT_LOGO}")
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "manual.pdf"
            doc = pymupdf.open()
            doc.new_page()
            for _ in range(2):
                page = doc.new_page()
                page.insert_text((51, 28.8), logo.HEADER_TITLE, fontsize=8)
                page.insert_text((50, 100), "Page content", fontsize=10)
            doc.save(path)
            doc.close()

            self.assertEqual(logo.add_header_logo(path), 2)
            result = pymupdf.open(path)
            try:
                self.assertFalse(result[0].get_images())
                self.assertGreater(len(result[1].get_images()), 0)
                self.assertGreater(len(result[2].get_images()), 0)
                self.assertTrue(result[1].search_for(logo.HEADER_TITLE))
                self.assertTrue(result[2].search_for(logo.HEADER_TITLE))
            finally:
                result.close()

    def test_fails_if_running_header_is_missing(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "manual.pdf"
            doc = pymupdf.open()
            doc.new_page()
            page = doc.new_page()
            page.insert_text((50, 100), "Unexpected body text", fontsize=10)
            doc.save(path)
            doc.close()

            with self.assertRaisesRegex(RuntimeError, "Header title .* was not found"):
                logo.add_header_logo(path)


if __name__ == "__main__":
    unittest.main()
