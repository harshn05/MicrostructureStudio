@echo off
setlocal
cd /d "%~dp0"

echo.
echo ==========================================
echo   MicrostructureStudio Documentation PDF
echo ==========================================
echo.

echo [1/8] Installing documentation dependencies...
python -m pip install -r requirements-docs.txt
if errorlevel 1 goto :error
python -m pip install -r requirements-docs-pdf.txt
if errorlevel 1 goto :error

echo.
echo [2/8] Running documentation regression tests...
call Tests\Documentation\Run-Tests.cmd
if errorlevel 1 goto :error

echo.
echo [3/8] Installing Playwright Chromium...
python -m playwright install chromium
if errorlevel 1 goto :error

echo.
echo [4/8] Staging documentation and generating build timestamp...
python tools\docs\build_docs.py
if errorlevel 1 goto :error
python tools\docs\generate_pdf_timestamp.py
if errorlevel 1 goto :error

echo.
echo [5/8] Building website and consolidated PDF...
set "MKDOCS_EXPORTER_PDF=true"
python -m mkdocs build --strict --config-file mkdocs.generated.yml
if errorlevel 1 goto :error
if not exist "site\pdf\MicrostructureStudio-Documentation.pdf" goto :missing

echo.
echo [6/8] Repairing PDF pagination and table-of-contents navigation...
python tools\docs\remove_blank_cover_page.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error
python tools\docs\add_pdf_toc_links.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error

echo.
echo [7/8] Applying PDF branding and source hyperlinks...
python tools\docs\add_pdf_header_logo.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error
python tools\docs\add_pdf_commit_header.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error
python tools\docs\fix_pdf_cover_documentation_link.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error

echo.
echo [8/8] Validating PDF and injecting website notice...
python tools\docs\validate_pdf_layout.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error
python tools\docs\inject_release_notice.py --site-dir site --release-url https://github.com/harshn05/MicrostructureStudio/releases/
if errorlevel 1 goto :error

echo.
echo ==========================================
echo SUCCESS: PDF generated and validated.
echo ==========================================
echo.
echo PDF: site\pdf\MicrostructureStudio-Documentation.pdf
echo Website: site\index.html
exit /b 0

:missing
echo ERROR: PDF output was not generated.
exit /b 1

:error
echo ERROR: Documentation build failed.
exit /b 1
