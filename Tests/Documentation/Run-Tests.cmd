@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Run-Tests.ps1" %*
exit /b %ERRORLEVEL%
