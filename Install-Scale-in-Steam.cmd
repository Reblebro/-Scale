@echo off
setlocal DisableDelayedExpansion
where py.exe >nul 2>&1
if errorlevel 1 goto python
py -3 "%~dp0tools\install_to_steam.py" %*
goto done
:python
where python.exe >nul 2>&1
if errorlevel 1 (
    echo Install Python 3 from python.org and run this installer again.
    pause
    exit /b 2
)
python "%~dp0tools\install_to_steam.py" %*
:done
set "result=%errorlevel%"
if "%~1"=="" pause
exit /b %result%
