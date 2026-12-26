@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0run-native-phase-2d-experiment.ps1" %*
exit /b %ERRORLEVEL%
