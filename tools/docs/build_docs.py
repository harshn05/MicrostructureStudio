#!/usr/bin/env python3
"""Stage repository Markdown and referenced assets for MkDocs and PDF export."""

from __future__ import annotations

import os
import re
import shutil
from pathlib import Path
from urllib.parse import quote, unquote, urlsplit, urlunsplit

ROOT = Path(__file__).resolve().parents[2]
DOCS = ROOT / "docs"
EXCLUDED = {".git", ".github", ".venv", "venv", "__pycache__", "build", "build_msvc", "build_mingw", "site", "docs"}
LINK_RE = re.compile(r"(?P<prefix>!?\[[^\]]*\]\(\s*<?)(?P<url>[^)\s>]+)")
REF_RE = re.compile(r"(?P<prefix>^\s*\[[^\]]+\]:\s*<?)(?P<url>[^\s>]+)", re.MULTILINE)
HTML_RE = re.compile(r"""(?P<prefix>(?:src|href)\s*=\s*["'])(?P<url>[^"']+)""", re.IGNORECASE)
FENCE_RE = re.compile(r"(^|\n)(?P<fence>```|~~~)[^\n]*\n.*?\n(?P=fence)[ \t]*(?=\n|$)", re.DOTALL)


def discover() -> list[Path]:
    found = []
    for current, dirs, names in os.walk(ROOT):
        rel = Path(current).relative_to(ROOT)
        dirs[:] = sorted(d for d in dirs if d not in EXCLUDED and not (not rel.parts and d == "docs"))
        for name in names:
            p = Path(current) / name
            if p.suffix.lower() == ".md":
                found.append(p)
    return sorted(found, key=lambda p: p.relative_to(ROOT).as_posix().casefold())


def destination(source: Path) -> Path:
    rel = source.relative_to(ROOT)
    return DOCS / ("index.md" if rel.as_posix().casefold() == "readme.md" else rel)


def stage_file(source: Path, markdown_index: dict[str, Path]) -> None:
    text = source.read_text(encoding="utf-8-sig")
    dest = destination(source)

    def replace(match: re.Match) -> str:
        raw = match.group("url")
        parsed = urlsplit(raw)
        if parsed.scheme or parsed.netloc or not parsed.path:
            return match.group(0)
        decoded = unquote(parsed.path).replace("\\", "/")
        candidate = (ROOT / decoded.lstrip("/")) if decoded.startswith("/") else (source.parent / decoded)
        try:
            candidate = candidate.resolve()
            relative = candidate.relative_to(ROOT).as_posix()
        except (ValueError, OSError):
            return match.group(0)
        target = markdown_index.get(relative.casefold())
        if target:
            new_path = Path(__import__("os").path.relpath(target, dest.parent)).as_posix()
            if not new_path.startswith("."):
                new_path = "./" + new_path
            new_url = urlunsplit(("", "", new_path, parsed.query, parsed.fragment))
        elif candidate.is_file() and candidate.suffix.lower() != ".md":
            asset = DOCS / candidate.relative_to(ROOT)
            asset.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(candidate, asset)
            new_path = Path(__import__("os").path.relpath(asset, dest.parent)).as_posix()
            new_url = urlunsplit(("", "", new_path, parsed.query, parsed.fragment))
        elif candidate.exists():
            kind = "tree" if candidate.is_dir() else "blob"
            new_url = urlunsplit(("https", "github.com", f"/harshn05/MicrostructureStudio/{kind}/main/{quote(relative, safe='/')}", parsed.query, parsed.fragment))
        else:
            return match.group(0)
        return match.group("prefix") + new_url

    blocks: list[str] = []
    def stash(match: re.Match) -> str:
        blocks.append(match.group(0))
        return f"\x00FENCE{len(blocks)-1}\x00"
    protected = FENCE_RE.sub(stash, text)
    for pattern in (LINK_RE, REF_RE, HTML_RE):
        protected = pattern.sub(replace, protected)
    for i, block in enumerate(blocks):
        protected = protected.replace(f"\x00FENCE{i}\x00", block)
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_text(protected, encoding="utf-8", newline="\n")


def build() -> int:
    if DOCS.exists():
        shutil.rmtree(DOCS)
    DOCS.mkdir(parents=True)
    sources = discover()
    index = {p.relative_to(ROOT).as_posix().casefold(): destination(p) for p in sources}
    for source in sources:
        stage_file(source, index)
    assets = ROOT / "assets"
    if assets.is_dir():
        shutil.copytree(assets, DOCS / "assets", dirs_exist_ok=True)

    # MkDocs Exporter resolves print assets from the documentation root.
    for relative in ("tools/docs/pdf.css", "tools/docs/pdf-build.css", "tools/docs/pdf-toc.css", "tools/docs/pdf-justify.css", "tools/docs/covers/front.html.j2", "tools/docs/pdf-toc.html.j2"):
        source = ROOT / relative
        target = DOCS / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)

    print(f"Staged {len(sources)} Markdown files and referenced assets into docs/.")
    return 0


if __name__ == "__main__":
    raise SystemExit(build())
