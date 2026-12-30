@echo off
setlocal
cd /d "%~dp0"

echo.
echo ==========================================
echo   MicrostructureStudio Documentation PDF
echo ==========================================
echo.

echo [1/5] Installing documentation dependencies...
python -m pip install -r requirements-docs.txt
if errorlevel 1 goto :error
python -m pip install -r requirements-docs-pdf.txt
if errorlevel 1 goto :error

echo.
echo [2/5] Installing Playwright Chromium...
python -m playwright install chromium
if errorlevel 1 goto :error

echo.
echo [3/6] Generating PDF build timestamp...
python tools\docs\generate_pdf_timestamp.py
if errorlevel 1 goto :error

echo.
echo [4/6] Staging Markdown documentation...
python tools\docs\build_docs.py
if errorlevel 1 goto :error

echo.
echo [5/6] Building consolidated PDF...
set "MKDOCS_EXPORTER_PDF=true"
python -m mkdocs build --strict
if errorlevel 1 goto :error

if not exist "site\pdf\MicrostructureStudio-Documentation.pdf" goto :missing

echo.
echo [6/6] Adding source commit and validating PDF...
python tools\docs\add_pdf_commit_header.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error
python tools\docs\validate_pdf_layout.py --pdf site\pdf\MicrostructureStudio-Documentation.pdf
if errorlevel 1 goto :error

echo.
echo SUCCESS: site\pdf\MicrostructureStudio-Documentation.pdf
exit /b 0

:missing
echo ERROR: PDF output was not generated.
exit /b 1

:error
echo ERROR: Documentation build failed.
exit /b 1
