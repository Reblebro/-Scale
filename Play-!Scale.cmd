@echo off
setlocal
rem The persistent Windows entry point. Game arguments pass through unchanged.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0updater\Scale-Updater.ps1" -Launch %*
exit /b %ERRORLEVEL%
