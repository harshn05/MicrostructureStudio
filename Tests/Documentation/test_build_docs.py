from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "tools" / "docs" / "build_docs.py"
SPEC = importlib.util.spec_from_file_location("microstructure_build_docs", SCRIPT)
build_docs = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(build_docs)


class DocumentationStagingTests(unittest.TestCase):
    def test_discovery_prunes_generated_and_build_directories(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "README.md").write_text("# Home", encoding="utf-8")
            (root / "tests" / "native").mkdir(parents=True)
            (root / "tests" / "native" / "README.md").write_text("# Native", encoding="utf-8")
            for name in ("docs", "site", ".git", "build", "build_msvc", "build_mingw"):
                (root / name).mkdir()
                (root / name / "ignored.md").write_text("ignored", encoding="utf-8")
            found = build_docs.discover()
            # Use the real repository only for module-level behaviour; exercise
            # the traversal with a temporary root by patching its constant.
            original = build_docs.ROOT
            try:
                build_docs.ROOT = root
                found = build_docs.discover()
            finally:
                build_docs.ROOT = original
            relative = {p.relative_to(root).as_posix() for p in found}
            self.assertEqual(relative, {"README.md", "tests/native/README.md"})

    def test_breadcrumb_contains_project_hierarchy_and_source(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "tests" / "native" / "README.md"
            source.parent.mkdir(parents=True)
            markdown = "# Native Tests\\n"
            breadcrumb = build_docs._source_breadcrumb(source, markdown)
            self.assertIn("MicrostructureStudio / Testing and Verification / Native Engine / Native Tests", breadcrumb)
            self.assertIn("Source: `tests/native/README.md`", breadcrumb)

    def test_staging_rewrites_local_markdown_links_and_preserves_fenced_code(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "README.md"
            target = root / "guide.md"
            source.write_text("# Home\\n\\n[Guide](guide.md)\\n\\n```text\\n[Literal](guide.md)\\n```\\n", encoding="utf-8")
            target.write_text("# Guide\\n", encoding="utf-8")
            original_root, original_docs = build_docs.ROOT, build_docs.DOCS
            try:
                build_docs.ROOT, build_docs.DOCS = root, root / "docs"
                index = {p.relative_to(root).as_posix().casefold(): build_docs.destination(p) for p in (source, target)}
                build_docs.DOCS.mkdir()
                build_docs.stage_file(source, index)
                staged = (root / "docs" / "index.md").read_text(encoding="utf-8")
            finally:
                build_docs.ROOT, build_docs.DOCS = original_root, original_docs
            self.assertIn("[Guide](./guide.md)", staged)
            self.assertIn("[Literal](guide.md)", staged)
            self.assertIn("YOU ARE HERE", staged)

    def test_staging_does_not_modify_source_markdown(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "README.md"
            original = "# Original\\n\\n[Guide](guide.md)\\n"
            source.write_text(original, encoding="utf-8")
            target = root / "guide.md"
            target.write_text("# Guide\\n", encoding="utf-8")
            old_root, old_docs = build_docs.ROOT, build_docs.DOCS
            try:
                build_docs.ROOT, build_docs.DOCS = root, root / "docs"
                build_docs.DOCS.mkdir()
                index = {p.relative_to(root).as_posix().casefold(): build_docs.destination(p) for p in (source, target)}
                build_docs.stage_file(source, index)
            finally:
                build_docs.ROOT, build_docs.DOCS = old_root, old_docs
            self.assertEqual(source.read_text(encoding="utf-8"), original)


if __name__ == "__main__":
    unittest.main()
