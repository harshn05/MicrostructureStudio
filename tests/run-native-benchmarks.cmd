@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0run-native-benchmarks.ps1" %*
exit /b %ERRORLEVEL%
