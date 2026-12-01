@echo off
setlocal
cd /d "%~dp0"
if not exist "Scale-RTX-experimental.exe" exit /b 1
if not exist "experiments\rtx\game-shadow.spv" exit /b 1
if not exist "world\" (
  echo Extract into an existing !Scale installation.
  exit /b 1
)
set "SCALE_RT_SHADER=%CD%\experiments\rtx\game-shadow.spv"
set "SCALE_RT_REQUIRE_NVIDIA=1"
if /i "%~1"=="--verify-hardware" (
  if not exist "%LOCALAPPDATA%\Scale-RTX" mkdir "%LOCALAPPDATA%\Scale-RTX"
  "Scale-RTX-experimental.exe" --no-save --preview-rt "%LOCALAPPDATA%\Scale-RTX\rtx"
  if errorlevel 1 exit /b 1
  exit /b 0
)
"Scale-RTX-experimental.exe" --no-save --windowed %*
exit /b %errorlevel%
