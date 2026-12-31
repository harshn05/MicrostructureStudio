#!/usr/bin/env python3
"""Stage repository Markdown, referenced assets and documentation tooling for MkDocs."""
from __future__ import annotations
import os, re, shutil
from pathlib import Path
from urllib.parse import quote, unquote, urlsplit, urlunsplit

ROOT=Path(__file__).resolve().parents[2]
DOCS=ROOT/"docs"
EXCLUDED={".git",".github",".venv","venv","__pycache__","build","build_msvc","build_mingw","site","docs"}
LINK_RE=re.compile(r"(?P<prefix>!?\[[^\]]*\]\(\s*<?)(?P<url>[^)\s>]+)")
REF_RE=re.compile(r"(?P<prefix>^\s*\[[^\]]+\]:\s*<?)(?P<url>[^\s>]+)",re.MULTILINE)
HTML_RE=re.compile(r"""(?P<prefix>(?:src|href)\s*=\s*["'])(?P<url>[^"']+)""",re.I)
FENCE_RE=re.compile(r"(^|\n)(?P<fence>```|~~~)[^\n]*\n.*?\n(?P=fence)[ \t]*(?=\n|$)",re.S)

def discover():
    found=[]
    for current,dirs,names in os.walk(ROOT):
        rel=Path(current).relative_to(ROOT)
        dirs[:]=sorted(d for d in dirs if d not in EXCLUDED and not (not rel.parts and d=="docs"))
        for name in names:
            p=Path(current)/name
            if p.suffix.lower()==".md": found.append(p)
    return sorted(found,key=lambda p:p.relative_to(ROOT).as_posix().casefold())

def destination(source):
    rel=source.relative_to(ROOT)
    return DOCS/("index.md" if rel.as_posix().casefold()=="readme.md" else rel)

def _display_segment(segment: str) -> str:
    labels = {
        "tests": "Testing and Verification",
        "native": "Native Engine",
        "managed": "Managed Application",
        "scripts": "Build and Developer Scripts",
        "tools": "Documentation and Tooling",
        "benchmarks": "Benchmarks",
        "profiling": "Profiling",
        "rendering": "Rendering",
        "spatial": "Spatial Tests",
        "reference": "Reference Tests",
    }
    return labels.get(segment.casefold(), segment.replace("-", " ").replace("_", " ").title())


def _document_title(source: Path, markdown: str) -> str:
    for line in markdown.splitlines():
        if line.startswith("# "):
            return line[2:].strip().strip("#").strip()
    if source.name.casefold() == "readme.md":
        return source.parent.name.replace("-", " ").replace("_", " ").title() or "Project Overview"
    return source.stem.replace("-", " ").replace("_", " ").title()


def _source_breadcrumb(source: Path, markdown: str) -> str:
    relative = source.relative_to(ROOT).as_posix()
    directories = source.relative_to(ROOT).parts[:-1]
    if relative.casefold() == "readme.md":
        labels = ["MicrostructureStudio", "Project Overview"]
    else:
        labels = ["MicrostructureStudio"]
        labels.extend(_display_segment(part) for part in directories)
        labels.append(_document_title(source, markdown))
    return (
        "> **YOU ARE HERE**\n"
        ">\n"
        f"> {' / '.join(labels)}\n"
        ">\n"
        f"> Source: `{relative}`\n\n"
    )


def _insert_breadcrumb(markdown: str, breadcrumb: str) -> str:
    pattern = r"\A(?:\ufeff)?---[ \t]*\r?\n.*?\r?\n---[ \t]*(?:\r?\n|$)"
    front_matter = re.match(pattern, markdown, re.DOTALL)
    if front_matter:
        return markdown[:front_matter.end()] + "\n" + breadcrumb + markdown[front_matter.end():].lstrip("\n")
    return breadcrumb + markdown

def stage_file(source,index):
    text=source.read_text(encoding="utf-8-sig"); text=_insert_breadcrumb(text,_source_breadcrumb(source,text)); dest=destination(source)
    def replace(match):
        raw=match.group("url"); parsed=urlsplit(raw)
        if parsed.scheme or parsed.netloc or not parsed.path: return match.group(0)
        decoded=unquote(parsed.path).replace("\\","/")
        candidate=(ROOT/decoded.lstrip("/")) if decoded.startswith("/") else source.parent/decoded
        try: candidate=candidate.resolve(); relative=candidate.relative_to(ROOT).as_posix()
        except (ValueError,OSError): return match.group(0)
        target=index.get(relative.casefold())
        if target:
            new_path=Path(os.path.relpath(target,dest.parent)).as_posix()
            if not new_path.startswith("."): new_path="./"+new_path
            url=urlunsplit(("","",new_path,parsed.query,parsed.fragment))
        elif candidate.is_file() and candidate.suffix.lower()!=".md":
            asset=DOCS/candidate.relative_to(ROOT); asset.parent.mkdir(parents=True,exist_ok=True); shutil.copy2(candidate,asset)
            url=urlunsplit(("","",Path(os.path.relpath(asset,dest.parent)).as_posix(),parsed.query,parsed.fragment))
        elif candidate.exists():
            kind="tree" if candidate.is_dir() else "blob"
            url=urlunsplit(("https","github.com",f"/harshn05/MicrostructureStudio/{kind}/main/{quote(relative,safe='/')}",parsed.query,parsed.fragment))
        else: return match.group(0)
        return match.group("prefix")+url
    blocks=[]
    def stash(m): blocks.append(m.group(0)); return f"\x00FENCE{len(blocks)-1}\x00"
    protected=FENCE_RE.sub(stash,text)
    for pattern in (LINK_RE,REF_RE,HTML_RE): protected=pattern.sub(replace,protected)
    for i,block in enumerate(blocks): protected=protected.replace(f"\x00FENCE{i}\x00",block)
    dest.parent.mkdir(parents=True,exist_ok=True); dest.write_text(protected,encoding="utf-8",newline="\n")

def build():
    if DOCS.exists(): shutil.rmtree(DOCS)
    DOCS.mkdir(parents=True)
    sources=discover(); index={p.relative_to(ROOT).as_posix().casefold():destination(p) for p in sources}
    for source in sources: stage_file(source,index)
    assets=ROOT/"assets"
    if assets.is_dir(): shutil.copytree(assets,DOCS/"assets",dirs_exist_ok=True)

    # Publish the Google Search Console verification file at the site root.
    verification_source=assets/"google5561831836238fe9.html"
    if not verification_source.is_file():
        raise FileNotFoundError(f"Google verification file missing: {verification_source}")
    shutil.copy2(verification_source,DOCS/verification_source.name)

    # MkDocs Exporter resolves PDF assets from docs_dir.
    # Stage only assets that are present in this project. PDF assets are kept
    # under tools/docs and are resolved by MkDocs Exporter from docs_dir.
    required_assets = (
        "tools/docs/pdf.css",
        "tools/docs/pdf-toc.css",
        "tools/docs/pdf-justify.css",
        "tools/docs/pdf-toc.html.j2",
        "tools/docs/site.css",
        "tools/docs/mathjax.js",
    )
    missing = [relative for relative in required_assets if not (ROOT / relative).is_file()]
    if missing:
        raise FileNotFoundError("Required documentation asset(s) are missing: " + ", ".join(missing))

    for relative in required_assets:
        source = ROOT / relative
        target = (
            DOCS / "stylesheets/site.css"
            if relative == "tools/docs/site.css"
            else DOCS / "javascripts/mathjax.js"
            if relative == "tools/docs/mathjax.js"
            else DOCS / relative
        )
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
    print(f"Staged {len(sources)} Markdown files, referenced assets and documentation tooling into docs/.")
    return 0
if __name__=="__main__": raise SystemExit(build())
