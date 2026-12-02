@echo off
setlocal DisableDelayedExpansion
rem Manual rollback of a failed, pending update. Never modifies world saves.
powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%~dp0updater\Scale-Updater.ps1" -Root "%~dp0." -Rollback
exit /b %ERRORLEVEL%
