#!/usr/bin/env python3
"""Inject the development-documentation notice into the website homepage only."""
from __future__ import annotations
import argparse
import re
from html import escape
from pathlib import Path

START = "<!-- MICROSTRUCTURE-RELEASE-NOTICE:START -->"
END = "<!-- MICROSTRUCTURE-RELEASE-NOTICE:END -->"
CONTENT_OPEN_RE = re.compile(r'<(?:div|article)\b(?=[^>]*\bclass=["\'][^"\']*\bmd-content__inner\b)[^>]*>', re.I)

def render_notice(url: str) -> str:
    safe = escape(url, quote=True)
    return f'''{START}
<aside class="microstructure-release-notice" aria-label="MicrostructureStudio development documentation">
  <div class="microstructure-release-notice__copy">
    <strong>MicrostructureStudio Development Documentation</strong>
    <span>This site tracks the latest documentation from the <code>main</code> branch. For a version-specific snapshot, see the project's GitHub releases.</span>
  </div>
  <a class="microstructure-release-notice__link" href="{safe}">GitHub Releases</a>
</aside>
{END}'''

def inject(site_dir: Path, url: str) -> Path:
    home = site_dir / "index.html"
    if not home.is_file(): raise FileNotFoundError(home)
    html = home.read_text(encoding="utf-8")
    a, b = html.find(START), html.find(END)
    if a >= 0 and b >= a:
        # Remove the separator newline with the previous notice so reinsertion
        # is byte-for-byte idempotent rather than accumulating blank lines.
        if a > 0 and html[a - 1] == chr(10):
            a -= 1
        html = html[:a] + html[b+len(END):]
    match = CONTENT_OPEN_RE.search(html)
    if not match: raise ValueError("MkDocs Material homepage content container was not found.")
    html = html[:match.end()] + "\n" + render_notice(url) + html[match.end():]
    home.write_text(html, encoding="utf-8", newline="\n")
    return home

def main() -> int:
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--site-dir", type=Path, default=Path("site"))
    p.add_argument("--release-url", default="https://github.com/harshn05/MicrostructureStudio/releases")
    a=p.parse_args()
    inject(a.site_dir,a.release_url)
    print("Injected development notice into the website homepage only.")
    return 0

if __name__ == "__main__": raise SystemExit(main())
