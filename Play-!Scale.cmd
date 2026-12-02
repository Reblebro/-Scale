@echo off
setlocal DisableDelayedExpansion
rem The persistent Windows entry point. Game arguments pass through unchanged.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0updater\Scale-Updater.ps1" -Root "%~dp0." -Launch %*
exit /b %ERRORLEVEL%
