@echo off
setlocal
cd /d "%~dp0"

echo.
echo ==========================================
echo   MicrostructureStudio Documentation PDF
echo ==========================================
echo.

echo [1/7] Installing documentation dependencies...
python -m pip install -r requirements-docs.txt
if errorlevel 1 goto :error
python -m pip install -r requirements-docs-pdf.txt
if errorlevel 1 goto :error

echo.
echo [2/7] Installing Playwright Chromium...
python -m playwright install chromium
if errorlevel 1 goto :error

echo.
echo [3/7] Generating PDF timestamp and staging documentation...
python tools\docs\generate_pdf_timestamp.py
if errorlevel 1 goto :error
python tools\docs\build_docs.py
if errorlevel 1 goto :error

echo.
echo [4/7] Building website and consolidated PDF...
set "MKDOCS_EXPORTER_PDF=true"
python -m mkdocs build --strict
if errorlevel 1 goto :error
if not exist "site\pdf\MicrostructureStudio-Documentation.pdf" goto :missing

echo.
echo [5/7] Removing accidental blank cover page and adding header mark...
python tools\docs\remove_blank_cover_page.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error
python tools\docs\add_pdf_toc_links.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error
python tools\docs\add_pdf_header_logo.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error

echo.
echo [6/7] Adding source links and fixing cover hyperlink...
python tools\docs\add_pdf_commit_header.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error
python tools\docs\fix_pdf_cover_documentation_link.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error

echo.
echo [7/7] Validating PDF and injecting website notice...
python tools\docs\validate_pdf_layout.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error
python tools\docs\inject_release_notice.py --site-dir site --release-url https://github.com/harshn05/MicrostructureStudio/releases/
if errorlevel 1 goto :error

echo.
echo SUCCESS: site\pdf\MicrostructureStudio-Documentation.pdf
echo Website: site\index.html
exit /b 0

:missing
echo ERROR: PDF output was not generated.
exit /b 1

:error
echo ERROR: Documentation build failed.
exit /b 1
