from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "tools" / "docs" / "validate_pdf_layout.py"
SPEC = importlib.util.spec_from_file_location("microstructure_pdf_validator", SCRIPT)
validator = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(validator)


class PdfTextIntegrityTests(unittest.TestCase):
    def test_reports_missing_pdf(self):
        with tempfile.TemporaryDirectory() as temp:
            errors = validator.validate_pdf(Path(temp) / "missing.pdf")
            self.assertTrue(any("does not exist" in error for error in errors))

    def test_detects_u0002_control_character(self):
        errors = validator._text_integrity_errors("Normal text\x02unexpected control")
        self.assertEqual(len(errors), 1)
        self.assertIn("U+0002", errors[0])

    def test_detects_unicode_replacement_character(self):
        errors = validator._text_integrity_errors("Normal text\ufffd corrupted")
        self.assertEqual(len(errors), 1)
        self.assertIn("U+FFFD", errors[0])

    def test_accepts_clean_unicode_text(self):
        self.assertEqual(
            validator._text_integrity_errors("Grain growth, microstructure, ΔG and λ"),
            [],
        )

    def test_validator_requires_project_specific_scientific_sections(self):
        source = SCRIPT.read_text(encoding="utf-8")
        for required in (
            "Scientific Model Contract",
            "Native Simulation Engine",
            "Tests and Measurement Tools",
        ):
            self.assertIn(required, source)

    def test_validator_checks_text_integrity_and_clickable_toc_destinations(self):
        source = SCRIPT.read_text(encoding="utf-8")
        self.assertIn("_text_integrity_errors(full)", source)
        self.assertIn("_validate_toc_links(document)", source)
        self.assertIn("document.get_toc()", source)


if __name__ == "__main__":
    unittest.main()
