from __future__ import annotations

import importlib.util
import unittest
from datetime import datetime, timezone
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "tools" / "docs" / "generate_pdf_timestamp.py"
SPEC = importlib.util.spec_from_file_location("microstructure_pdf_timestamp", SCRIPT)
timestamp = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(timestamp)


class PdfTimestampTests(unittest.TestCase):
    def test_aware_datetime_is_converted_to_ist(self):
        fixed = datetime(2026, 12, 6, 15, 15, tzinfo=timezone.utc)
        self.assertIn("Build: 06 December 2026, 20:45 IST", timestamp.generate(fixed))

    def test_naive_datetime_is_interpreted_as_ist(self):
        fixed = datetime(2026, 12, 6, 20, 45)
        self.assertIn("Build: 06 December 2026, 20:45 IST", timestamp.generate(fixed))


if __name__ == "__main__":
    unittest.main()
