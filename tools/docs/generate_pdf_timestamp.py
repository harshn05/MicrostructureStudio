#!/usr/bin/env python3
"""Generate the transient PDF build-timestamp stylesheet in IST."""
from datetime import datetime, timedelta, timezone
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
OUTPUT = Path(__file__).resolve().with_name("pdf-build.css")
IST = timezone(timedelta(hours=5, minutes=30), name="IST")
def generate(now=None):
    current = now or datetime.now(IST)
    current = current.replace(tzinfo=IST) if current.tzinfo is None else current.astimezone(IST)
    stamp = current.strftime("%d %B %Y, %H:%M IST")
    return ("/* Generated automatically for this PDF build. */\n@page { @bottom-center { "
            f'content: "Build: {stamp}"; color: #65738f; font-size: 7.5pt; '
            'font-family: "DejaVu Sans", Arial, sans-serif; } }\n')
if __name__ == "__main__":
    OUTPUT.write_text(generate(), encoding="utf-8", newline="\n")
    print(f"Generated {OUTPUT.relative_to(ROOT)}")
