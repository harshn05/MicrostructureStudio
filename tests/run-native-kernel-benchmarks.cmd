@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0run-native-kernel-benchmarks.ps1" %*
exit /b %ERRORLEVEL%
