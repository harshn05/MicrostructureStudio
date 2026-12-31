#!/usr/bin/env python3
"""Stage repository Markdown and prepare optional explicit MkDocs navigation."""

from __future__ import annotations

import json
import os
import posixpath
import re
import shutil
from pathlib import Path
from urllib.parse import quote, unquote, urlsplit, urlunsplit

import yaml

REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
EXCLUDED_DIRS = {
    ".git", ".hg", ".svn", "__pycache__", ".venv", "venv",
    "node_modules", "Build-Output", "site", ".github", "build", "build_msvc", "build_mingw",
}
MARKDOWN_LINK_RE = re.compile(r"(?P<prefix>!?\[[^\]]*\]\(\s*<?)(?P<url>[^)\s>]+)")
REFERENCE_LINK_RE = re.compile(r"(?P<prefix>^\s*\[[^\]]+\]:\s*<?)(?P<url>[^\s>]+)", re.MULTILINE)
HTML_LINK_RE = re.compile(r"""(?P<prefix>(?:src|href)\s*=\s*["'])(?P<url>[^"']+)""", re.IGNORECASE)
FENCED_BLOCK_RE = re.compile(r"(^|\n)(?P<fence>```|~~~)[^\n]*\n.*?\n(?P=fence)[ \t]*(?=\n|$)", re.DOTALL)
FRONT_MATTER_RE = re.compile(r"\A(?:\ufeff)?---[ \t]*\r?\n(?P<body>.*?)(?:\r?\n)---[ \t]*(?:\r?\n|$)", re.DOTALL)
H1_RE = re.compile(r"^[ \t]{0,3}#(?!#)[ \t]+(.+?)[ \t]*#*[ \t]*$", re.MULTILINE)
FENCE_LINE_RE = re.compile(r"^[ \t]{0,3}(`{3,}|~{3,})")

BASE_LABELS = {
    "_gnu_utils": "Command-Line Utilities", "_busybox_64u": "BusyBox Utilities",
    "_msys2": "MSYS2 Utilities", "_ohmyposh": "Oh My Posh", "_fonts": "Fonts",
    "_themes": "Themes", "_toolchains": "Toolchain Helpers", "_tools": "Portable Development Tools",
    "tests": "Testing and Verification", "native": "Native Engine", "managed": "Managed Application",
    "scripts": "Build and Developer Scripts", "benchmarks": "Benchmarks", "profiling": "Profiling",
    "rendering": "Rendering", "spatial": "Spatial Tests", "reference": "Reference Tests",
    "vscode": "Visual Studio Code", "frozen-extensions": "Frozen Extensions",
    "alacritty": "Alacritty and Zellij", "conemu": "ConEmu", "terminal": "Windows Terminal",
}


def _display_segment(segment: str) -> str:
    return BASE_LABELS.get(segment.casefold(), segment.replace("-", " ").replace("_", " ").title())


def breadcrumb_for(source: Path, root: Path = REPOSITORY_ROOT, title: str | None = None):
    relative = source.relative_to(root).as_posix()
    directories = source.relative_to(root).parts[:-1]
    filename = source.name
    file_label = title or Path(filename).stem.replace("-", " ").replace("_", " ").title()
    if relative.casefold() == "readme.md":
        return ["MicrostructureStudio", "Project Overview"], relative
    labels = ["MicrostructureStudio"]
    labels.extend(_display_segment(part) for part in directories)
    if filename.casefold() == "readme.md":
        file_label = "Project Overview" if not directories else file_label
    labels.append(file_label)
    return labels, relative


def _front_title(markdown: str):
    match = FRONT_MATTER_RE.match(markdown)
    if not match:
        return None, None
    found = re.search(r"^[ \t]*title[ \t]*:[ \t]*(.*?)\s*$", match.group("body"), re.MULTILINE)
    if not found:
        return None, match
    value = found.group(1).strip()
    if len(value) >= 2 and value[0] == value[-1] and value[0] in {"'", '"'}:
        value = value[1:-1]
    return value or None, match


def _first_h1(markdown: str):
    fm = FRONT_MATTER_RE.match(markdown)
    in_fence, fence_char, fence_len = False, "", 0
    for line in (markdown[fm.end():] if fm else markdown).splitlines():
        fence = FENCE_LINE_RE.match(line)
        if fence:
            marker = fence.group(1)
            if not in_fence:
                in_fence, fence_char, fence_len = True, marker[0], len(marker)
            elif marker[0] == fence_char and len(marker) >= fence_len:
                in_fence = False
            continue
        if not in_fence:
            heading = H1_RE.match(line)
            if heading:
                return heading.group(1).strip() or None
    return None


def resolve_document_title(markdown: str, source: Path, root: Path = REPOSITORY_ROOT):
    title, _ = _front_title(markdown)
    if title:
        return title
    heading = _first_h1(markdown)
    if heading:
        return heading
    relative = source.relative_to(root)
    if source.name.casefold() == "readme.md":
        return "MicrostructureStudio Documentation" if relative.as_posix().casefold() == "readme.md" else relative.parent.name.replace("-", " ").replace("_", " ").title()
    return source.stem.replace("-", " ").replace("_", " ").title()


def add_generated_title(markdown: str, title: str):
    existing, match = _front_title(markdown)
    if existing:
        return markdown
    yaml_title = f"title: {json.dumps(title, ensure_ascii=False)}"
    if match:
        return markdown[:match.start("body")] + yaml_title + "\n" + match.group("body") + markdown[match.end("body"):]
    return f"---\n{yaml_title}\n---\n\n{markdown}"


def source_breadcrumb(source: Path, root: Path = REPOSITORY_ROOT, markdown: str | None = None):
    if markdown is None:
        markdown = source.read_text(encoding="utf-8-sig")
    title = resolve_document_title(markdown, source, root)
    labels, relative = breadcrumb_for(source, root, title=title)
    return f"> **YOU ARE HERE**\n>\n> {' / '.join(labels)}\n>\n> Source: `{relative}`\n\n"


def is_excluded(path: Path, root: Path = REPOSITORY_ROOT):
    try:
        relative = path.relative_to(root)
    except ValueError:
        return True
    return bool(relative.parts and relative.parts[0] == "docs") or any(p in EXCLUDED_DIRS for p in relative.parts)


def discover_markdown_files(root: Path = REPOSITORY_ROOT) -> list[Path]:
    """Walk top-down and prune excluded directories before descending into them.

    The repository-root docs/ directory is generated output and is pruned.
    Nested source directories named docs remain eligible for discovery.
    """
    root = root.resolve()
    found: list[Path] = []
    for current, dirs, filenames in os.walk(root, topdown=True, followlinks=False):
        current_path = Path(current)
        relative_dir = current_path.relative_to(root)
        dirs[:] = sorted(
            (name for name in dirs
             if name not in EXCLUDED_DIRS
             and not (not relative_dir.parts and name.casefold() == "docs")),
            key=str.casefold,
        )
        for filename in filenames:
            candidate = current_path / filename
            if candidate.suffix.lower() == ".md":
                found.append(candidate)
    return sorted(found, key=lambda p: p.relative_to(root).as_posix().casefold())


def destination_for(source: Path, root: Path = REPOSITORY_ROOT):
    relative = source.relative_to(root)
    return root / "docs" / (Path("index.md") if relative.as_posix().casefold() == "readme.md" else relative.with_suffix(".md"))


def _markdown_index(files: list[Path], root: Path):
    return {p.relative_to(root).as_posix().casefold(): destination_for(p, root) for p in files}


def _resolve_markdown_target(raw_url: str, source: Path, root: Path, index: dict[str, Path]):
    parsed = urlsplit(raw_url)
    if parsed.scheme or parsed.netloc or not parsed.path:
        return None
    decoded = unquote(parsed.path).replace("\\", "/")
    candidate = (root / decoded.lstrip("/")) if decoded.startswith("/") else (source.parent / decoded)
    try:
        candidate = candidate.resolve()
        relative = candidate.relative_to(root.resolve()).as_posix()
    except (ValueError, OSError):
        return None
    candidates = [relative]
    if candidate.is_dir():
        prefix = "" if relative == "." else relative.rstrip("/") + "/"
        candidates.extend([prefix + "README.md", prefix + "index.md"])
    elif not Path(relative).suffix:
        candidates.extend([relative + ".md", relative.rstrip("/") + "/README.md", relative.rstrip("/") + "/index.md"])
    elif Path(relative).suffix.lower() == ".md":
        candidates = [relative]
    return next((index[item.casefold()] for item in candidates if item.casefold() in index), None)


def rewrite_markdown_links(markdown: str, source: Path, root: Path, index: dict[str, Path]):
    source_dest = destination_for(source, root)

    def replace(match):
        raw = match.group("url")
        if match.group("prefix").startswith("!["):
            return match.group(0)
        target = _resolve_markdown_target(raw, source, root, index)
        parsed = urlsplit(raw)
        if target is None:
            if parsed.scheme or parsed.netloc or not parsed.path:
                return match.group(0)
            decoded = unquote(parsed.path).replace("\\", "/")
            candidate = (root / decoded.lstrip("/")) if decoded.startswith("/") else (source.parent / decoded)
            try:
                candidate = candidate.resolve()
                relative = candidate.relative_to(root.resolve()).as_posix()
            except (ValueError, OSError):
                return match.group(0)
            if not candidate.exists():
                return match.group(0)
            kind = "tree" if candidate.is_dir() else "blob"
            url = urlunsplit(("https", "github.com", f"/harshn05/MicrostructureStudio/{kind}/main/{quote(relative, safe='/')}", parsed.query, parsed.fragment))
            return match.group("prefix") + url
        rel = posixpath.relpath(target.relative_to(root / "docs").as_posix(), source_dest.parent.relative_to(root / "docs").as_posix())
        if not rel.startswith("."):
            rel = "./" + rel
        return match.group("prefix") + urlunsplit(("", "", rel, parsed.query, parsed.fragment))

    blocks = []
    def stash(match):
        blocks.append(match.group(0))
        return f"\x00FENCED{len(blocks)-1}\x00"
    protected = FENCED_BLOCK_RE.sub(stash, markdown)
    for pattern in (MARKDOWN_LINK_RE, REFERENCE_LINK_RE, HTML_LINK_RE):
        protected = pattern.sub(replace, protected)
    for i, block in enumerate(blocks):
        protected = protected.replace(f"\x00FENCED{i}\x00", block)
    return protected


def referenced_local_assets(markdown: str):
    return {m.group("url") for pattern in (MARKDOWN_LINK_RE, REFERENCE_LINK_RE, HTML_LINK_RE) for m in pattern.finditer(markdown)}


def copy_referenced_assets(source: Path, markdown: str, root: Path = REPOSITORY_ROOT):
    copied = 0
    for raw in referenced_local_assets(markdown):
        parsed = urlsplit(raw.strip())
        if parsed.scheme or parsed.netloc or not parsed.path:
            continue
        rel = unquote(parsed.path)
        candidate = (root / rel.lstrip("/")) if rel.startswith("/") else (source.parent / rel)
        try:
            candidate = candidate.resolve()
            candidate.relative_to(root.resolve())
        except (ValueError, OSError):
            continue
        if not candidate.is_file() or candidate.suffix.lower() == ".md" or is_excluded(candidate, root):
            continue
        target = root / "docs" / candidate.relative_to(root)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(candidate, target)
        copied += 1
    return copied


def insert_breadcrumb_after_front_matter(markdown: str, breadcrumb: str):
    match = FRONT_MATTER_RE.match(markdown)
    return markdown[:match.end()] + "\n" + breadcrumb + markdown[match.end():].lstrip("\n") if match else breadcrumb + markdown


def _manifest_source_to_docs(source: str):
    normalized = source.replace("\\", "/")
    return "index.md" if normalized == "README.md" else str(Path(normalized).with_suffix(".md")).replace("\\", "/")


def _auto_nav_tree(paths: list[str]):
    tree: dict = {}
    for path in sorted(paths, key=str.casefold):
        node = tree
        for part in path.split("/")[:-1]:
            node = node.setdefault(part, {})
        node[path.split("/")[-1]] = path

    def emit(node):
        result = []
        for key in sorted(node, key=str.casefold):
            value = node[key]
            if isinstance(value, dict):
                children = emit(value)
                index = next((x for x in children if isinstance(x, str) and Path(x).name.casefold() == "readme.md"), None)
                if index:
                    children.remove(index)
                    children.insert(0, index)
                result.append({key: children})
            else:
                result.append(value)
        return result
    return emit(tree)


def _manifest_nav_node(node, discovered, used, where):
    allowed = {"title", "source", "pages", "children"}
    if not isinstance(node, dict) or set(node) - allowed:
        keys = sorted(node) if isinstance(node, dict) else type(node).__name__
        raise ValueError(f"Invalid navigation entry at {where}: expected title, source, pages and/or children; received {keys}.")
    title, source = node.get("title"), node.get("source")
    pages, children = node.get("pages"), node.get("children", [])
    if title is not None and (not isinstance(title, str) or not title.strip()):
        raise ValueError(f"Invalid title at {where}: expected a non-empty string.")
    if pages is not None:
        if not isinstance(pages, list) or children:
            raise ValueError(f"Invalid pages/children at {where}.")
        children = [{"source": item} for item in pages]
    page = None
    if source is not None:
        if not isinstance(source, str) or not source.strip():
            raise ValueError(f"Invalid source at {where}.")
        page = _manifest_source_to_docs(source)
        key = page.casefold()
        if key not in discovered:
            raise ValueError(f"Navigation source does not exist or is not discovered: {source}")
        if key in used:
            raise ValueError(f"Duplicate navigation source: {source}")
        # Resolve to the discovered repository spelling. This matters on
        # case-insensitive filesystems, where the manifest may use a different
        # casing than the tracked path, while generated MkDocs paths remain
        # case-sensitive on Linux.
        page = discovered[key]
        used.add(key)
    if not isinstance(children, list):
        raise ValueError(f"Invalid children at {where}.")
    child_nodes = [_manifest_nav_node(item, discovered, used, f"{where}.children[{i}]") for i, item in enumerate(children)]
    label = title or (Path(source).stem.replace("-", " ").replace("_", " ").title() if source else None)
    if page and child_nodes:
        return {label: [page, *child_nodes]}
    if page:
        return {label: page} if title else page
    if label and child_nodes:
        return {label: child_nodes}
    raise ValueError(f"Navigation entry at {where} must define a source or titled pages/children.")


def prepare_navigation(root: Path = REPOSITORY_ROOT, manifest_path: Path | None = None,
                       markdown_files: list[Path] | None = None):
    manifest_path = manifest_path or root / "tools" / "docs" / "docs-order.yml"
    generated = root / "mkdocs.generated.yml"
    if generated.exists():
        generated.unlink()
    if not manifest_path.exists():
        return None
    try:
        manifest = yaml.safe_load(manifest_path.read_text(encoding="utf-8")) or {}
    except yaml.YAMLError as exc:
        raise ValueError(f"Invalid documentation ordering YAML: {exc}") from exc
    if not isinstance(manifest, dict) or set(manifest) - {"version", "defaults", "sections"}:
        raise ValueError(f"Invalid documentation ordering manifest: {manifest_path.resolve()}")
    if manifest.get("version", 1) != 1:
        raise ValueError("Unsupported documentation ordering manifest version; expected version: 1.")
    defaults = manifest.get("defaults", {})
    if not isinstance(defaults, dict) or set(defaults) - {"ordering"}:
        raise ValueError("defaults must contain only the ordering property.")
    default_mode = defaults.get("ordering", "auto")
    if not isinstance(default_mode, str) or default_mode not in {"auto", "manual", "mixed"}:
        raise ValueError(f"Invalid default ordering mode: {default_mode}")
    sections = manifest.get("sections", [])
    if not isinstance(sections, list):
        raise ValueError("sections must be a list.")
    files = markdown_files if markdown_files is not None else discover_markdown_files(root)
    discovered = {_manifest_source_to_docs(p.relative_to(root).as_posix()).casefold(): _manifest_source_to_docs(p.relative_to(root).as_posix()) for p in files}
    used, nav, has_non_auto = set(), [], default_mode != "auto"
    for i, section in enumerate(sections):
        if not isinstance(section, dict):
            raise ValueError(f"sections[{i}] must be a mapping.")
        mode = section.get("ordering", default_mode)
        if not isinstance(mode, str) or mode not in {"auto", "manual", "mixed"}:
            raise ValueError(f"Invalid ordering mode at sections[{i}]: {mode}")
        if mode != "auto":
            has_non_auto = True
            nav.append(_manifest_nav_node({k: v for k, v in section.items() if k != "ordering"}, discovered, used, f"sections[{i}]"))
    if not has_non_auto:
        return None
    if default_mode == "manual" and all(s.get("ordering", default_mode) == "manual" for s in sections):
        missing = sorted(set(discovered) - used)
        if missing:
            raise ValueError("Manual ordering leaves discovered Markdown files unlisted: " + ", ".join(discovered[k] for k in missing[:20]))
    remaining = [path for key, path in discovered.items() if key not in used]
    if remaining:
        nav.extend(_auto_nav_tree(remaining))
    nav_yaml = yaml.safe_dump({"nav": nav}, sort_keys=False, allow_unicode=True, default_flow_style=False)
    base = (root / "mkdocs.yml").read_text(encoding="utf-8")
    anchor = re.search(r"^site_dir:[^\n]*\n", base, re.MULTILINE)
    if not anchor:
        raise ValueError("Could not locate the site_dir setting in mkdocs.yml to inject generated navigation.")
    generated.write_text(base[:anchor.end()] + "\n" + nav_yaml + base[anchor.end():], encoding="utf-8", newline="\n")
    return generated


def stage_documentation(root: Path = REPOSITORY_ROOT, markdown_files: list[Path] | None = None):
    docs = root / "docs"
    if docs.exists():
        shutil.rmtree(docs)
    docs.mkdir(parents=True)
    files = markdown_files if markdown_files is not None else discover_markdown_files(root)
    index = _markdown_index(files, root)
    assets = 0
    for source in files:
        target = destination_for(source, root)
        target.parent.mkdir(parents=True, exist_ok=True)
        original = source.read_text(encoding="utf-8-sig")
        rewritten = rewrite_markdown_links(original, source, root, index)
        titled = add_generated_title(rewritten, resolve_document_title(original, source, root))
        breadcrumb = source_breadcrumb(source, root, markdown=original)
        target.write_text(insert_breadcrumb_after_front_matter(titled, breadcrumb), encoding="utf-8", newline="\n")
        assets += copy_referenced_assets(source, original, root)
    if not (docs / "index.md").exists():
        (docs / "index.md").write_text('---\ntitle: "MicrostructureStudio Documentation"\n---\n\n# MicrostructureStudio Documentation\n', encoding="utf-8")
    return len(files), assets


def stage_website_assets(root: Path = REPOSITORY_ROOT):
    """Stage MicrostructureStudio branding and the shared documentation CSS."""
    docs = root / "docs"
    required = {
        root / "assets" / "MicrostructureStudio-icon.svg": docs / "assets" / "MicrostructureStudio-icon.svg",
        root / "assets" / "MicrostructureStudio-icon.png": docs / "assets" / "MicrostructureStudio-icon.png",
        root / "assets" / "favicon.ico": docs / "assets" / "favicon.ico",
        root / "tools" / "docs" / "site.css": docs / "stylesheets" / "site.css",
        root / "tools" / "docs" / "mathjax.js": docs / "javascripts" / "mathjax.js",
        root / "tools" / "docs" / "covers" / "front.html.j2": docs / "tools" / "docs" / "covers" / "front.html.j2",
    }
    missing = [source for source in required if not source.is_file()]
    if missing:
        formatted = ", ".join(str(path.relative_to(root)) for path in missing)
        raise FileNotFoundError("Required website asset source file(s) are missing: " + formatted)
    for source, destination in required.items():
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, destination)
    return len(required)


# Compatibility entry points retained for the existing test suite and scripts.
ROOT = REPOSITORY_ROOT
DOCS = ROOT / "docs"


def discover():
    return discover_markdown_files(ROOT)


def destination(source: Path):
    return destination_for(source, ROOT)


def _source_breadcrumb(source: Path, markdown: str):
    return source_breadcrumb(source, ROOT, markdown)


def stage_file(source: Path, index: dict[str, Path]):
    original = source.read_text(encoding="utf-8-sig")
    rewritten = rewrite_markdown_links(original, source, ROOT, index)
    titled = add_generated_title(rewritten, resolve_document_title(original, source, ROOT))
    breadcrumb = source_breadcrumb(source, ROOT, markdown=original)
    target = destination_for(source, ROOT)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(insert_breadcrumb_after_front_matter(titled, breadcrumb), encoding="utf-8", newline="\n")
    copy_referenced_assets(source, original, ROOT)


def build():
    files = discover_markdown_files(ROOT)
    prepare_navigation(ROOT, markdown_files=files)
    stage_documentation(ROOT, markdown_files=files)
    stage_website_assets(ROOT)
    return 0


def main():
    try:
        # One pruned traversal; reuse its inventory for navigation and staging.
        markdown_files = discover_markdown_files()
        config = prepare_navigation(markdown_files=markdown_files)
        count, assets = stage_documentation(markdown_files=markdown_files)
        website_assets = stage_website_assets()
    except (ValueError, OSError) as exc:
        print(f"ERROR: {exc}")
        return 1
    print(f"Discovered and staged {count} Markdown files with source breadcrumbs and document titles.")
    print(f"Copied {assets} locally referenced assets.")
    print(f"Staged {website_assets} website branding and stylesheet assets.")
    if config:
        print(f"Prepared explicit MkDocs navigation: {config.name}")
    else:
        print("Using native MkDocs automatic navigation (unchanged).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
