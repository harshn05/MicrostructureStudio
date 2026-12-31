from __future__ import annotations

import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class PdfVisualParityTests(unittest.TestCase):
    def test_cover_uses_shared_author_identity_and_contact_details(self):
        cover = (ROOT / "tools" / "docs" / "covers" / "front.html.j2").read_text(encoding="utf-8")
        for expected in (
            "Dr. Harsh Kumar Narula",
            "Ph.D. · IIT Bombay",
            "mailto:harsh.narula@iitbombay.org",
            "https://www.harshkumarnarula.com",
            "Project repository",
            "Project documentation",
            "cover-logo",
            "../../../assets/MicrostructureStudio-icon.png",
            "github.com/harshn05/MicrostructureStudio",
            "harshn05.github.io/MicrostructureStudio/",
        ):
            with self.subTest(expected=expected):
                self.assertIn(expected, cover)

    def test_pdf_running_header_uses_microstructure_mark_on_left(self):
        stylesheet = (ROOT / "tools" / "docs" / "pdf.css").read_text(encoding="utf-8")
        self.assertNotIn('content: "";', stylesheet)
        self.assertNotIn("width: 12pt;", stylesheet)
        self.assertNotIn("height: 12pt;", stylesheet)
        self.assertNotIn("vertical-align: middle;", stylesheet)
        script = (ROOT / "tools" / "docs" / "add_pdf_header_logo.py").read_text(encoding="utf-8")
        self.assertIn('DEFAULT_LOGO = REPOSITORY_ROOT / "assets" / "MicrostructureStudio-icon.png"', script)
        self.assertIn("page.insert_image(LOGO_RECT, filename=str(logo_path)", script)
        config = (ROOT / "mkdocs.yml").read_text(encoding="utf-8")
        self.assertIn('right: "{page_title}"', config)

    def test_website_uses_png_logo_and_ico_favicon(self):
        config = (ROOT / "mkdocs.yml").read_text(encoding="utf-8")
        self.assertIn("logo: assets/MicrostructureStudio-icon.png", config)
        self.assertIn("favicon: assets/favicon.ico", config)

    def test_pdf_toc_chapter_page_numbers_have_strong_contrast(self):
        stylesheet = (ROOT / "tools" / "docs" / "pdf-toc.css").read_text(encoding="utf-8")
        self.assertIn(
            ".mkdocs-exporter-toc-level-2 > a .mkdocs-exporter-toc-page",
            stylesheet,
        )
        self.assertIn("color: #1b3157;", stylesheet)
        self.assertIn("font-weight: 700;", stylesheet)

    def test_pdf_footer_has_author_timestamp_and_page_number(self):
        config = (ROOT / "mkdocs.yml").read_text(encoding="utf-8")
        self.assertIn("- tools/docs/pdf-build.css", config)
        self.assertIn('left: "Dr. Harsh Kumar Narula"', config)
        self.assertIn('right: "Page {page} of {pages}"', config)


if __name__ == "__main__":
    unittest.main()
