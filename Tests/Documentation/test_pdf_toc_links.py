from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path

import pymupdf

SCRIPT = Path(__file__).resolve().parents[2] / "tools" / "docs" / "add_pdf_toc_links.py"
SPEC = importlib.util.spec_from_file_location("microstructure_pdf_toc_links", SCRIPT)
toc_links = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(toc_links)


class PdfTocLinkTests(unittest.TestCase):
    def test_inserted_links_are_visible_after_page_reload_and_saved(self):
        with tempfile.TemporaryDirectory() as temp:
            pdf_path = Path(temp) / "toc.pdf"
            document = pymupdf.open()
            document.new_page(width=595, height=842)  # Cover.
            toc_page = document.new_page(width=595, height=842)
            toc_page.insert_text((520, 100), "3", fontsize=11)
            document.new_page(width=595, height=842)  # First content page.
            document.set_toc([[1, "First section", 3]])
            document.save(pdf_path)
            document.close()

            count = toc_links.add_toc_links(pdf_path)

            self.assertEqual(count, 1)
            with pymupdf.open(pdf_path) as result:
                links = [
                    link for link in result[1].get_links()
                    if link.get("kind") == pymupdf.LINK_GOTO
                ]
                self.assertEqual(len(links), 1)
                self.assertEqual(links[0].get("page"), 2)


if __name__ == "__main__":
    unittest.main()
