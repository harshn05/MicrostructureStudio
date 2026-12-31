from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path

import pymupdf

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "tools" / "docs" / "add_pdf_commit_header.py"
SPEC = importlib.util.spec_from_file_location("microstructure_pdf_commit_header", SCRIPT)
commit_header = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(commit_header)

TEST_SHA = "54bb17e6ef7592e15aef1a33b8f353eb7423f877"


class PdfCommitHeaderTests(unittest.TestCase):
    def make_pdf(self, path: Path, include_author: bool = True) -> None:
        document = pymupdf.open()
        for label in ("Cover page", "Content page one", "Content page two"):
            page = document.new_page(width=595, height=842)
            page.insert_text((51, 28.8), "MicrostructureStudio Documentation", fontsize=8)
            page.insert_text((63, 65), label, fontsize=11)
            if label != "Cover page" and include_author:
                page.insert_text((51, 810), commit_header.AUTHOR_NAME, fontsize=7.5)
        document.save(path)
        document.close()

    def test_rejects_short_commit_sha(self):
        with self.assertRaises(ValueError):
            commit_header.resolve("54bb17e")

    def test_adds_clickable_commit_and_author_links_to_each_content_page(self):
        with tempfile.TemporaryDirectory() as temporary:
            pdf_path = Path(temporary) / "manual.pdf"
            self.make_pdf(pdf_path)

            updated = commit_header.add_links(pdf_path, TEST_SHA)
            self.assertEqual(updated, 2)

            document = pymupdf.open(pdf_path)
            self.assertNotIn("Source commit:", document[0].get_text())
            expected_commit_url = f"{commit_header.REPO_URL}/tree/{TEST_SHA}"

            for page in document[1:]:
                self.assertIn("Source commit:", page.get_text())
                self.assertIn(TEST_SHA[:7], page.get_text())

                commit_links = [
                    link for link in page.get_links()
                    if link.get("uri") == expected_commit_url
                ]
                self.assertEqual(len(commit_links), 1)

                commit_rect = pymupdf.Rect(commit_links[0]["from"])
                self.assertGreater(commit_rect.x0, page.rect.width / 2)
                self.assertLess(commit_rect.x1, page.rect.width / 2 + 60)

                author_links = [
                    link for link in page.get_links()
                    if link.get("uri") == commit_header.AUTHOR_URL
                ]
                self.assertEqual(len(author_links), 1)
                author_rect = pymupdf.Rect(author_links[0]["from"])
                self.assertTrue(author_rect.contains(page.search_for(commit_header.AUTHOR_NAME)[0]))

            document.close()

    def test_fails_when_author_footer_is_missing(self):
        with tempfile.TemporaryDirectory() as temporary:
            pdf_path = Path(temporary) / "manual.pdf"
            self.make_pdf(pdf_path, include_author=False)

            with self.assertRaisesRegex(RuntimeError, "Author footer .* missing"):
                commit_header.add_links(pdf_path, TEST_SHA)


if __name__ == "__main__":
    unittest.main()
