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
NL = chr(10)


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
            old_root = build_docs.ROOT
            try:
                build_docs.ROOT = root
                found = build_docs.discover()
            finally:
                build_docs.ROOT = old_root
            relative = {p.relative_to(root).as_posix() for p in found}
            self.assertEqual(relative, {"README.md", "tests/native/README.md"})

    def test_breadcrumb_contains_project_hierarchy_and_source(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "tests" / "native" / "README.md"
            source.parent.mkdir(parents=True)
            old_root = build_docs.ROOT
            try:
                build_docs.ROOT = root
                breadcrumb = build_docs._source_breadcrumb(source, "# Native Tests")
            finally:
                build_docs.ROOT = old_root
            self.assertIn("MicrostructureStudio / Testing and Verification / Native Engine / Native Tests", breadcrumb)
            self.assertIn("Source: `tests/native/README.md`", breadcrumb)

    def test_readme_breadcrumb_uses_document_heading_instead_of_test_directory_alias(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            old_root = build_docs.ROOT
            try:
                build_docs.ROOT = root
                native = root / "native" / "README.md"
                managed = root / "managed" / "README.md"
                native.parent.mkdir(parents=True)
                managed.parent.mkdir(parents=True)
                native_breadcrumb = build_docs._source_breadcrumb(native, "# Native Simulation Engine")
                managed_breadcrumb = build_docs._source_breadcrumb(managed, "# Managed Application Layer")
            finally:
                build_docs.ROOT = old_root

            self.assertIn("MicrostructureStudio / Native Engine / Native Simulation Engine", native_breadcrumb)
            self.assertIn("MicrostructureStudio / Managed Application / Managed Application Layer", managed_breadcrumb)
            self.assertNotIn("Native Tests", native_breadcrumb)
            self.assertNotIn("Managed Tests", managed_breadcrumb)

    def test_staging_rewrites_local_markdown_links_and_preserves_fenced_code(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "README.md"
            target = root / "guide.md"
            source_text = "# Home" + NL * 2 + "[Guide](guide.md)" + NL * 2 + "```text" + NL + "[Literal](guide.md)" + NL + "```" + NL
            source.write_text(source_text, encoding="utf-8")
            target.write_text("# Guide" + NL, encoding="utf-8")
            old_root, old_docs = build_docs.ROOT, build_docs.DOCS
            try:
                build_docs.ROOT, build_docs.DOCS = root, root / "docs"
                index = {p.relative_to(root).as_posix().casefold(): build_docs.destination(p) for p in (source, target)}
                build_docs.DOCS.mkdir()
                build_docs.stage_file(source, index)
                staged = (root / "docs" / "index.md").read_text(encoding="utf-8")
            finally:
                build_docs.ROOT, build_docs.DOCS = old_root, old_docs
            self.assertIn("[Guide](./guide.md)", staged)
            self.assertIn("[Literal](guide.md)", staged)
            self.assertIn("YOU ARE HERE", staged)

    def test_build_fails_with_clear_message_when_required_staging_asset_is_missing(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "README.md").write_text("# Home" + NL, encoding="utf-8")
            (root / "assets").mkdir()
            (root / "assets" / "google5561831836238fe9.html").write_text("verified", encoding="utf-8")
            old_root, old_docs = build_docs.ROOT, build_docs.DOCS
            try:
                build_docs.ROOT, build_docs.DOCS = root, root / "docs"
                with self.assertRaisesRegex(FileNotFoundError, "MicrostructureStudio-icon.svg"):
                    build_docs.build()
            finally:
                build_docs.ROOT, build_docs.DOCS = old_root, old_docs

    def test_website_staging_copies_master_png_and_favicon_from_root_assets(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            assets = root / "assets"
            assets.mkdir()
            for name, content in (
                ("MicrostructureStudio-icon.svg", "<svg/>"),
                ("MicrostructureStudio-icon.png", "png-bytes"),
                ("favicon.ico", "ico-bytes"),
            ):
                (assets / name).write_bytes(content.encode("utf-8"))
            tools_docs = root / "tools" / "docs"
            (tools_docs / "covers").mkdir(parents=True)
            (tools_docs / "site.css").write_text("/* site */", encoding="utf-8")
            (tools_docs / "mathjax.js").write_text("// mathjax", encoding="utf-8")
            (tools_docs / "covers" / "front.html.j2").write_text("<div/>", encoding="utf-8")

            copied = build_docs.stage_website_assets(root)

            self.assertEqual(copied, 6)
            for name in ("MicrostructureStudio-icon.svg", "MicrostructureStudio-icon.png", "favicon.ico"):
                self.assertEqual(
                    (root / "docs" / "assets" / name).read_bytes(),
                    (assets / name).read_bytes(),
                )

    def test_staging_does_not_modify_source_markdown(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "README.md"
            original = "# Original" + NL * 2 + "[Guide](guide.md)" + NL
            source.write_text(original, encoding="utf-8")
            target = root / "guide.md"
            target.write_text("# Guide" + NL, encoding="utf-8")
            old_root, old_docs = build_docs.ROOT, build_docs.DOCS
            try:
                build_docs.ROOT, build_docs.DOCS = root, root / "docs"
                build_docs.DOCS.mkdir()
                index = {p.relative_to(root).as_posix().casefold(): build_docs.destination(p) for p in (source, target)}
                build_docs.stage_file(source, index)
            finally:
                build_docs.ROOT, build_docs.DOCS = old_root, old_docs
            self.assertEqual(source.read_text(encoding="utf-8"), original)

    def test_front_matter_title_is_preserved_and_missing_title_is_generated(self):
        source = Path("guide.md")
        markdown = "---" + NL + "title: \"Custom Guide\"" + NL + "---" + NL + "# Different Heading" + NL
        self.assertEqual(build_docs.resolve_document_title(markdown, source, Path(".")), "Custom Guide")
        generated = build_docs.add_generated_title("# A Guide" + NL, "A Guide")
        self.assertTrue(generated.startswith("---" + NL + 'title: "A Guide"' + NL + "---"))

    def test_directory_and_extensionless_markdown_links_resolve_to_index(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "README.md"
            target = root / "guide" / "README.md"
            target.parent.mkdir()
            target.write_text("# Guide" + NL, encoding="utf-8")
            source.write_text("[Directory](guide/)" + NL + "[Extensionless](guide)" + NL, encoding="utf-8")
            index = build_docs._markdown_index([source, target], root)
            rewritten = build_docs.rewrite_markdown_links(source.read_text(encoding="utf-8"), source, root, index)
            self.assertIn("[Directory](./guide/README.md)", rewritten)
            self.assertIn("[Extensionless](./guide/README.md)", rewritten)

    def test_reference_style_links_are_rewritten(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "README.md"
            target = root / "guide.md"
            source.write_text("[guide]: guide.md" + NL, encoding="utf-8")
            target.write_text("# Guide" + NL, encoding="utf-8")
            index = build_docs._markdown_index([source, target], root)
            rewritten = build_docs.rewrite_markdown_links(source.read_text(encoding="utf-8"), source, root, index)
            self.assertIn("[guide]: ./guide.md", rewritten)

    def test_navigation_manifest_generates_mkdocs_configuration(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "tools" / "docs").mkdir(parents=True)
            (root / "mkdocs.yml").write_text("site_name: Test" + NL + "site_dir: site" + NL, encoding="utf-8")
            (root / "README.md").write_text("# Home" + NL, encoding="utf-8")
            (root / "guide.md").write_text("# Guide" + NL, encoding="utf-8")
            (root / "tools" / "docs" / "docs-order.yml").write_text(
                "version: 1" + NL + "defaults:" + NL + "  ordering: mixed" + NL
                + "sections:" + NL + "  - title: Start" + NL + "    ordering: manual" + NL
                + "    source: README.md" + NL,
                encoding="utf-8",
            )
            generated = build_docs.prepare_navigation(root, markdown_files=[root / "README.md", root / "guide.md"])
            self.assertIsNotNone(generated)
            content = generated.read_text(encoding="utf-8")
            self.assertIn("index.md", content)
            self.assertIn("guide.md", content)


    def _write_navigation_fixture(self, root, manifest_text, files):
        (root / "tools" / "docs").mkdir(parents=True, exist_ok=True)
        (root / "mkdocs.yml").write_text(
            "site_name: Test" + NL + "site_dir: site" + NL, encoding="utf-8"
        )
        paths = []
        for name in files:
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("# " + Path(name).stem + NL, encoding="utf-8")
            paths.append(path)
        (root / "tools" / "docs" / "docs-order.yml").write_text(
            manifest_text, encoding="utf-8"
        )
        return paths

    def test_mixed_navigation_preserves_manual_order_and_appends_unlisted_pages(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            files = self._write_navigation_fixture(
                root,
                "version: 1" + NL + "defaults:" + NL + "  ordering: mixed" + NL
                + "sections:" + NL + "  - title: Curated" + NL
                + "    ordering: manual" + NL + "    pages:" + NL
                + "      - second.md" + NL + "      - first.md" + NL,
                ["first.md", "second.md", "extra.md"],
            )
            generated = build_docs.prepare_navigation(root, markdown_files=files)
            nav = build_docs.yaml.safe_load(generated.read_text(encoding="utf-8"))["nav"]
            self.assertEqual(nav, [{"Curated": ["second.md", "first.md"]}, "extra.md"])

    def test_duplicate_navigation_source_is_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            files = self._write_navigation_fixture(
                root,
                "version: 1" + NL + "defaults:" + NL + "  ordering: mixed" + NL
                + "sections:" + NL + "  - title: First" + NL
                + "    ordering: manual" + NL + "    source: guide.md" + NL
                + "  - title: Duplicate" + NL + "    ordering: manual" + NL
                + "    source: guide.md" + NL,
                ["guide.md"],
            )
            with self.assertRaisesRegex(ValueError, "Duplicate navigation source: guide.md"):
                build_docs.prepare_navigation(root, markdown_files=files)

    def test_missing_navigation_source_is_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            files = self._write_navigation_fixture(
                root,
                "version: 1" + NL + "defaults:" + NL + "  ordering: mixed" + NL
                + "sections:" + NL + "  - title: Missing" + NL
                + "    ordering: manual" + NL + "    source: absent.md" + NL,
                ["guide.md"],
            )
            with self.assertRaisesRegex(ValueError, "does not exist or is not discovered: absent.md"):
                build_docs.prepare_navigation(root, markdown_files=files)

    def test_manual_navigation_rejects_unlisted_discovered_pages(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            files = self._write_navigation_fixture(
                root,
                "version: 1" + NL + "defaults:" + NL + "  ordering: manual" + NL
                + "sections:" + NL + "  - title: Curated" + NL
                + "    source: guide.md" + NL,
                ["guide.md", "unlisted.md"],
            )
            with self.assertRaisesRegex(ValueError, "Manual ordering leaves discovered Markdown files unlisted: unlisted.md"):
                build_docs.prepare_navigation(root, markdown_files=files)

    def test_invalid_navigation_yaml_and_manifest_shape_are_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            files = self._write_navigation_fixture(
                root, "version: [invalid" + NL, ["guide.md"]
            )
            with self.assertRaisesRegex(ValueError, "Invalid documentation ordering YAML"):
                build_docs.prepare_navigation(root, markdown_files=files)

        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            files = self._write_navigation_fixture(
                root,
                "version: 1" + NL + "unexpected: true" + NL,
                ["guide.md"],
            )
            with self.assertRaisesRegex(ValueError, "Invalid documentation ordering manifest"):
                build_docs.prepare_navigation(root, markdown_files=files)

    def test_invalid_default_ordering_type_is_rejected_cleanly(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            files = self._write_navigation_fixture(
                root,
                "version: 1" + NL + "defaults:" + NL + "  ordering: [manual]" + NL,
                ["guide.md"],
            )
            with self.assertRaisesRegex(ValueError, "Invalid default ordering mode"):
                build_docs.prepare_navigation(root, markdown_files=files)

    def test_invalid_section_ordering_type_is_rejected_cleanly(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            files = self._write_navigation_fixture(
                root,
                "version: 1" + NL + "defaults:" + NL + "  ordering: mixed" + NL
                + "sections:" + NL + "  - title: Curated" + NL
                + "    ordering: [manual]" + NL + "    source: guide.md" + NL,
                ["guide.md"],
            )
            with self.assertRaisesRegex(ValueError, r"Invalid ordering mode at sections\[0\]"):
                build_docs.prepare_navigation(root, markdown_files=files)

    def test_nested_navigation_pages_preserve_parent_and_child_order(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            files = self._write_navigation_fixture(
                root,
                "version: 1" + NL + "defaults:" + NL + "  ordering: manual" + NL
                + "sections:" + NL + "  - title: Reference" + NL
                + "    children:" + NL + "      - title: Native" + NL
                + "        source: native/README.md" + NL
                + "      - title: Managed" + NL
                + "        pages:" + NL + "          - managed/api.md" + NL
                + "          - managed/guide.md" + NL,
                ["native/README.md", "managed/api.md", "managed/guide.md"],
            )
            generated = build_docs.prepare_navigation(root, markdown_files=files)
            nav = build_docs.yaml.safe_load(generated.read_text(encoding="utf-8"))["nav"]
            self.assertEqual(
                nav,
                [{"Reference": [
                    {"Native": "native/README.md"},
                    {"Managed": ["managed/api.md", "managed/guide.md"]},
                ]}],
            )

    def test_navigation_entry_rejects_invalid_children_structure(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            files = self._write_navigation_fixture(
                root,
                "version: 1" + NL + "defaults:" + NL + "  ordering: mixed" + NL
                + "sections:" + NL + "  - title: Broken" + NL
                + "    children: invalid" + NL,
                ["guide.md"],
            )
            with self.assertRaisesRegex(ValueError, "Invalid children at sections"):
                build_docs.prepare_navigation(root, markdown_files=files)

    def test_repository_manifest_covers_every_discovered_document_exactly_once(self):
        repository = build_docs.REPOSITORY_ROOT
        manifest_source = repository / "tools" / "docs" / "docs-order.yml"
        discovered_sources = build_docs.discover_markdown_files(repository)

        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "tools" / "docs").mkdir(parents=True)
            (root / "mkdocs.yml").write_text(
                "site_name: Test" + NL + "site_dir: site" + NL, encoding="utf-8"
            )
            (root / "tools" / "docs" / "docs-order.yml").write_text(
                manifest_source.read_text(encoding="utf-8"), encoding="utf-8"
            )
            copied_sources = []
            for source in discovered_sources:
                relative = source.relative_to(repository)
                target = root / relative
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text("# Fixture" + NL, encoding="utf-8")
                copied_sources.append(target)

            generated = build_docs.prepare_navigation(root, markdown_files=copied_sources)
            nav = build_docs.yaml.safe_load(generated.read_text(encoding="utf-8"))["nav"]

        def leaves(node):
            if isinstance(node, str):
                return [node]
            if isinstance(node, list):
                return [item for child in node for item in leaves(child)]
            if isinstance(node, dict):
                return [item for child in node.values() for item in leaves(child)]
            self.fail(f"Unexpected generated navigation node: {node!r}")

        actual = leaves(nav)
        expected = sorted(
            (build_docs._manifest_source_to_docs(
                source.relative_to(repository).as_posix()
            ) for source in discovered_sources),
            key=str.casefold,
        )
        self.assertEqual(len(actual), len(set(actual)), "Generated navigation contains duplicate pages.")
        self.assertEqual(sorted(actual, key=str.casefold), expected)
        self.assertEqual(
            [next(iter(section)) for section in nav[:4]],
            [
                "Project Overview",
                "Scientific and Technical Reference",
                "Testing and Verification",
                "Project Information",
            ],
        )

    def test_repository_mkdocs_navigation_is_owned_by_manifest(self):
        config = build_docs.REPOSITORY_ROOT / "mkdocs.yml"
        source = config.read_text(encoding="utf-8")
        self.assertNotIn("\nnav:", "\n" + source)

        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "tools" / "docs").mkdir(parents=True)
            (root / "mkdocs.yml").write_text(
                "site_name: Test" + NL + "site_dir: site" + NL,
                encoding="utf-8",
            )
            (root / "README.md").write_text("# Home" + NL, encoding="utf-8")
            (root / "guide.md").write_text("# Guide" + NL, encoding="utf-8")
            (root / "tools" / "docs" / "docs-order.yml").write_text(
                "version: 1" + NL + "defaults:" + NL + "  ordering: mixed" + NL
                + "sections:" + NL + "  - title: Start" + NL
                + "    ordering: manual" + NL + "    source: README.md" + NL,
                encoding="utf-8",
            )
            generated = build_docs.prepare_navigation(
                root, markdown_files=[root / "README.md", root / "guide.md"]
            )
            self.assertIsNotNone(generated)
            parsed = build_docs.yaml.safe_load(generated.read_text(encoding="utf-8"))
            self.assertEqual(
                parsed["nav"],
                [{"Start": "index.md"}, "guide.md"],
            )


if __name__ == "__main__":
    unittest.main()
