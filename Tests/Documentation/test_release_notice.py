from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "tools" / "docs" / "inject_release_notice.py"
SPEC = importlib.util.spec_from_file_location("microstructure_release_notice", SCRIPT)
notice = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(notice)


class ReleaseNoticeTests(unittest.TestCase):
    def test_injects_notice_only_into_homepage_and_is_idempotent(self):
        with tempfile.TemporaryDirectory() as temp:
            site = Path(temp)
            home = site / "index.html"
            page = site / "other.html"
            home.write_text('<main><div class="md-content__inner md-typeset">Home</div></main>', encoding="utf-8")
            page.write_text('<main><div class="md-content__inner md-typeset">Other</div></main>', encoding="utf-8")
            notice.inject(site, "https://github.com/harshn05/MicrostructureStudio/releases/")
            first = home.read_text(encoding="utf-8")
            notice.inject(site, "https://github.com/harshn05/MicrostructureStudio/releases/")
            second = home.read_text(encoding="utf-8")
            self.assertEqual(first, second)
            self.assertEqual(first.count(notice.START), 1)
            self.assertNotIn(notice.START, page.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
