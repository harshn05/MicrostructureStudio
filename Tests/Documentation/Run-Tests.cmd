@echo off
setlocal
cd /d "%~dp0\\..\\.."
echo.
echo ==========================================
echo MicrostructureStudio Documentation Tests
echo ==========================================
echo.
python -m unittest discover -s Tests/Documentation -p "test_*.py" -v
if errorlevel 1 exit /b 1
echo.
echo Documentation regression tests passed.
exit /b 0
