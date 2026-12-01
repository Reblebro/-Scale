@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-Scale-to-Steam.ps1" %*
if errorlevel 1 (
    echo.
    echo Installation did not finish. The previous game remains unchanged.
    pause
)
exit /b %ERRORLEVEL%
