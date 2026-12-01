# Build a separate Windows x64 RTX test overlay. Never replace the stable game.
param([Parameter(Mandatory=$true)][string]$Shader,
      [Parameter(Mandatory=$true)][string]$VulkanRoot,
      [string]$OutputDirectory = 'rtx-windows')
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$Shader = (Resolve-Path -LiteralPath $Shader).Path
$VulkanRoot = (Resolve-Path -LiteralPath $VulkanRoot).Path
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue) -or $env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
    throw 'MSVC x64 environment required'
}
$include = Join-Path $VulkanRoot 'include'
$vkLib = Get-ChildItem -LiteralPath (Join-Path $VulkanRoot 'lib') -Filter 'vulkan-1.lib' | Select-Object -First 1
if (-not $vkLib) {
    $manual = Join-Path $VulkanRoot 'lib/manual-link'
    if (Test-Path $manual) { $vkLib = Get-ChildItem -LiteralPath $manual -Filter 'vulkan-1.lib' | Select-Object -First 1 }
}
if (-not $vkLib) { throw 'Vulkan import library missing' }
if (-not (Test-Path (Join-Path $include 'vulkan/vulkan.h'))) { throw 'Vulkan headers missing' }
$work = Join-Path ([IO.Path]::GetTempPath()) ('scale-rtx-win-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
Push-Location $work
try {
    $sdl = '2.32.10'
    Invoke-WebRequest -UseBasicParsing "https://github.com/libsdl-org/SDL/releases/download/release-$sdl/SDL2-devel-$sdl-VC.zip" -OutFile 'sdl.zip'
    if ((Get-FileHash 'sdl.zip' -Algorithm SHA256).Hash.ToLowerInvariant() -ne 'af347939395a58b365846aaea27391e69f9ec9d4dd650d6ac40802159b418a6e') { throw 'SDL SDK checksum mismatch' }
    Expand-Archive 'sdl.zip' .
    $sdk = Join-Path $work "SDL2-$sdl"
    $lib = Join-Path $sdk 'lib/x64'
    $package = Join-Path $work 'overlay'
    New-Item -ItemType Directory -Path (Join-Path $package 'experiments/rtx') -Force | Out-Null
    $units = @('dx-native','main','contact-rig','world-picker','world','shovel','render','game','micro','expedition','game-expedition','terrain-tests','atmosphere','settlement','game-settlement')
    $sources = @($units | ForEach-Object { Join-Path $root "src/$_.cpp" })
    $sources += Join-Path $root 'experiments/rtx/ray-query.cpp'
    $exe = Join-Path $package 'Scale-RTX-experimental.exe'
    & cl.exe /nologo /std:c++20 /permissive- /EHsc /O2 /MT /utf-8 /MP /DSCALE_EXPERIMENTAL_RT /DSCALE_RT_LIBRARY "/I$include" @sources "/Fe:$exe" /link /MACHINE:X64 (Join-Path $lib 'SDL2.lib') $vkLib.FullName user32.lib d3d11.lib d3d12.lib dxgi.lib d3dcompiler.lib
    if ($LASTEXITCODE -ne 0) { throw 'RTX Windows compile/link failed' }
    Copy-Item (Join-Path $lib 'SDL2.dll') $package
    Copy-Item (Join-Path $sdk 'LICENSE.txt') (Join-Path $package 'SDL2-LICENSE.txt')
    # The host graphics driver normally installs the Vulkan loader. Include
    # the redistributable Khronos loader only if available from this SDK.
    $loader = Join-Path $VulkanRoot 'bin/vulkan-1.dll'
    if (Test-Path $loader) {
        Copy-Item $loader $package
        $license = Join-Path $VulkanRoot 'share/vulkan-loader/copyright'
        if (-not (Test-Path $license)) { throw 'Vulkan loader license missing' }
        Copy-Item $license (Join-Path $package 'Vulkan-Loader-LICENSE.txt')
    }
    Copy-Item $Shader (Join-Path $package 'experiments/rtx/game-shadow.spv')
    Copy-Item (Join-Path $root 'Play-Scale-RTX-experimental.cmd') $package
    & $exe --version
    if ($LASTEXITCODE -ne 0) { throw 'Windows RTX executable startup failed' }
    New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
    $zip=Join-Path $OutputDirectory 'Scale-RTX-Windows-experimental.zip'
    Compress-Archive -Path (Join-Path $package '*') -DestinationPath $zip -Force
    Get-FileHash -Algorithm SHA256 -LiteralPath $zip | Format-List
    Write-Host 'Windows RTX build verified for compilation and startup only. Physical GPU rendering is not verified.'
} finally {
    Pop-Location
    Remove-Item -Recurse -Force -LiteralPath $work
}
