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
    def test_adds_vector_mark_to_each_non_cover_page(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "manual.pdf"
            doc = pymupdf.open()
            doc.new_page()
            for _ in range(2):
                page = doc.new_page()
                page.insert_text((51, 28.8), "MicrostructureStudio Documentation", fontsize=8)
            doc.save(path)
            doc.close()
            self.assertEqual(logo.add_logo(path), 2)
            result = pymupdf.open(path)
            self.assertFalse(result[0].get_drawings())
            self.assertGreater(len(result[1].get_drawings()), 0)
            self.assertGreater(len(result[2].get_drawings()), 0)
            result.close()

    def test_fails_if_running_header_is_missing(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "manual.pdf"
            doc = pymupdf.open()
            doc.new_page()
            page = doc.new_page()
            page.insert_text((50, 100), "Unexpected header")
            doc.save(path)
            doc.close()
            with self.assertRaisesRegex(RuntimeError, "Running header missing"):
                logo.add_logo(path)


if __name__ == "__main__":
    unittest.main()
