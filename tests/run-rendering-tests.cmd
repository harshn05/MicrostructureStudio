@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0run-rendering-tests.ps1" %*
exit /b %ERRORLEVEL%
