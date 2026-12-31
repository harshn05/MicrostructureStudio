from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class PdfCommandLayoutTests(unittest.TestCase):
    def test_local_pdf_command_runs_tests_before_build(self):
        command = (ROOT / "Build-PDF.cmd").read_text(encoding="utf-8")
        self.assertIn("Tests\\Documentation\\Run-Tests.cmd", command)
        self.assertLess(command.index("Run-Tests.cmd"), command.index("playwright install"))
        self.assertLess(command.index("build_docs.py"), command.index("mkdocs build"))

    def test_local_pipeline_contains_all_pdf_post_processing_steps(self):
        command = (ROOT / "Build-PDF.cmd").read_text(encoding="utf-8")
        steps = (
            "remove_blank_cover_page.py",
            "add_pdf_toc_links.py",
            "add_pdf_header_logo.py",
            "add_pdf_commit_header.py",
            "fix_pdf_cover_documentation_link.py",
            "validate_pdf_layout.py",
            "inject_release_notice.py",
        )
        positions = [command.index(step) for step in steps]
        self.assertEqual(positions, sorted(positions))
        for step in steps:
            self.assertIn(step, command)

    def test_ci_runs_same_regression_suite_and_pdf_pipeline(self):
        workflow = (ROOT / ".github" / "workflows" / "docs.yml").read_text(encoding="utf-8")
        self.assertIn('python -m unittest discover -s Tests/Documentation -p "test_*.py" -v', workflow)
        for step in ("remove_blank_cover_page.py", "add_pdf_toc_links.py",
                     "add_pdf_header_logo.py", "add_pdf_commit_header.py",
                     "fix_pdf_cover_documentation_link.py", "validate_pdf_layout.py"):
            self.assertIn(step, workflow)


if __name__ == "__main__":
    unittest.main()
