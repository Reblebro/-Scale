param(
  [Parameter(Mandatory=$true)][string]$OpenXRInclude,
  [string]$OutputDirectory = (Join-Path $PWD 'openxr-lab')
)
$ErrorActionPreference='Stop'
$OpenXRInclude=(Resolve-Path -LiteralPath $OpenXRInclude).Path
if (!(Test-Path -LiteralPath (Join-Path $OpenXRInclude 'openxr/openxr_platform.h'))) { throw 'Use official Khronos OpenXR SDK include directory.' }
if (!(Get-Command cl.exe -ErrorAction SilentlyContinue) -or $env:VSCMD_ARG_TGT_ARCH -ne 'x64') { throw 'Use Visual Studio x64 Native Tools prompt.' }
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$OutputDirectory=(Resolve-Path -LiteralPath $OutputDirectory).Path
Push-Location $OutputDirectory
try {
  & cl.exe /nologo /std:c++20 /permissive- /utf-8 /O2 /EHsc /MT "/I$OpenXRInclude" (Join-Path $PSScriptRoot 'tools/openxr-pc-lab.cpp') /Fe:Scale-OpenXR-Lab.exe /link /STACK:16777216 d3d12.lib dxgi.lib d3dcompiler.lib
  if ($LASTEXITCODE -ne 0) { throw 'PC OpenXR lab build failed.' }
  Write-Host 'Optional standalone PC OpenXR lab only. No game installation or save changed. Provide explicit official openxr_loader.dll path to run.'
} finally { Pop-Location }
