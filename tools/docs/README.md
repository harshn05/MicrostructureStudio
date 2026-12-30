# Documentation Build Tools

This directory contains the staging, styling and validation tools used by the MicrostructureStudio documentation website and consolidated PDF manual.

## Pipeline

Run from the repository root:

```bat
Build-PDF.cmd
```

The command installs the documentation dependencies, installs Playwright Chromium, stages the repository's Markdown sources and referenced assets into the generated `docs/` directory, builds the MkDocs site and PDF, and validates the resulting manual.

The generated website is written to `site/`. The PDF is written to:

```text
site/pdf/MicrostructureStudio-Documentation.pdf
```

## Files

| File | Responsibility |
|---|---|
| `build_docs.py` | Discovers Markdown files, stages them under `docs/`, rewrites local Markdown links for the staged layout, copies referenced local assets, and sends links to non-Markdown source files to GitHub. |
| `pdf.css` | Print layout, typography, code-block and table styling. |
| `covers/front.html.j2` | PDF cover page template. |
| `validate_pdf_layout.py` | Checks the generated PDF for readable text, required reference sections and a table of contents. |

## Source-of-truth policy

Project documentation remains in its existing locations: the root README, scientific model contract, component guides, test guides, roadmap and third-party notices. The `docs/` directory is generated staging output and must not be edited manually or committed.

The website and PDF are generated from the same staged Markdown sources. Update the relevant source document instead of maintaining a separate website or PDF copy.

## CI deployment

The GitHub Actions workflow at `.github/workflows/docs.yml` runs the same staging and MkDocs build pipeline on pushes to `main`, validates the PDF, and publishes the website and PDF together through GitHub Pages.
