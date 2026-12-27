# Builds a Windows x64 development game executable and candidate ZIP assets.
# Run from the x64 Native Tools Command Prompt for Visual Studio on Windows.
param(
    [Parameter(Mandatory=$true)][string]$LinuxZip,
    [string]$OutputDirectory = (Join-Path $PWD 'release-candidate'),
    [string]$WorldReferenceZip = '',
    [ValidateSet('stable','preview')][string]$Channel = 'stable',
    [switch]$RunDirectXValidation,
    [string]$StreamlineInclude = ''
)
$ErrorActionPreference = 'Stop'
$versionHeader = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'src/scale-version.hpp') -Raw
if ($versionHeader -cnotmatch 'Current\s*=\s*"([0-9]+\.[0-9]+\.[0-9]+)"') { throw 'Cannot read the executable version from src/scale-version.hpp' }
$Release = 'v' + $Matches[1]
# This packager creates files only. Promotion to Latest requires verified release gates on real Windows hardware.
$LinuxZip = (Resolve-Path -LiteralPath $LinuxZip).Path
if ($WorldReferenceZip) { $WorldReferenceZip = (Resolve-Path -LiteralPath $WorldReferenceZip).Path }
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
[IO.Directory]::CreateDirectory($OutputDirectory) | Out-Null
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue) -or $env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
    throw 'Install Visual Studio Desktop development with C++ and open its x64 Native Tools Command Prompt.'
}
$python = Get-Command python.exe -ErrorAction SilentlyContinue
if (-not $python) { throw 'Python 3 is required to produce validated GitHub release archives.' }
$work = Join-Path ([IO.Path]::GetTempPath()) ('scale-win-release-' + [guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($work) | Out-Null
Push-Location $work
try {
    # Pin SDL2 SDK and verify its vendor-provided archive before building.
    $sdl = '2.32.10'
    $sdkUrl = "https://github.com/libsdl-org/SDL/releases/download/release-$sdl/SDL2-devel-$sdl-VC.zip"
    Invoke-WebRequest -UseBasicParsing $sdkUrl -OutFile 'sdl.zip'
    if ((Get-FileHash -LiteralPath 'sdl.zip' -Algorithm SHA256).Hash.ToLowerInvariant() -ne
        'af347939395a58b365846aaea27391e69f9ec9d4dd650d6ac40802159b418a6e') {
        throw 'SDL2 developer ZIP checksum mismatch. No release produced.'
    }
    Expand-Archive -LiteralPath 'sdl.zip' -DestinationPath '.'
    $sdk = Join-Path $work "SDL2-$sdl"
    $lib = Join-Path $sdk 'lib/x64'
    $package = Join-Path $work 'raw-package'
    Expand-Archive -LiteralPath $LinuxZip -DestinationPath $package
    Remove-Item -LiteralPath (Join-Path $package 'scale-frontier') -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath (Join-Path $package 'Play-!Scale.sh') -ErrorAction SilentlyContinue
    $units = @('dx-native','dx-sdl-window','main','net-transport','net-lobby','net-session','voice-engine','lobby-signaling','lobby-browser','discord-presence','contact-rig','world-picker','world','shovel','render','game','game-coop','micro',
        'expedition','game-expedition','terrain-tests','atmosphere','settlement','game-settlement','leviathan-desktop')
    $sources = @($units | ForEach-Object { Join-Path $PSScriptRoot "src/$_.cpp" })
    $exe = Join-Path $package '!Scale.exe'
    $streamlineArgs = @()
    $streamlineLibs = @()
    if ($StreamlineInclude) {
        $StreamlineInclude = (Resolve-Path -LiteralPath $StreamlineInclude).Path
        if (-not (Test-Path -LiteralPath (Join-Path $StreamlineInclude 'sl_dlss.h'))) { throw 'Official Streamline SDK headers required.' }
        $streamlineArgs = @('/DSCALE_ENABLE_STREAMLINE', "/I$StreamlineInclude")
        $streamlineLibs = @('wintrust.lib', 'crypt32.lib', 'bcrypt.lib')
    }
    & cl.exe /nologo /std:c++20 /permissive- /EHsc /O2 /MT /utf-8 "/I$(Join-Path $sdk 'include')" @streamlineArgs @sources "/Fe:$exe" /link /MACHINE:X64 /STACK:16777216 (Join-Path $lib 'SDL2.lib') user32.lib ws2_32.lib d3d11.lib d3d12.lib dxgi.lib d3dcompiler.lib @streamlineLibs
    if ($LASTEXITCODE -ne 0) { throw 'Windows compiler/linker failed.' }
    Copy-Item -LiteralPath (Join-Path $lib 'SDL2.dll') -Destination $package
    Copy-Item -LiteralPath (Join-Path $sdk 'LICENSE.txt') -Destination (Join-Path $package 'SDL2-LICENSE.txt')
    "!Scale $Release`r`nWindows x64 stable candidate. Latest promotion requires validated Windows gameplay and updater." |
        Set-Content -LiteralPath (Join-Path $package 'README.txt')
    & $exe --check-install
    if ($LASTEXITCODE -ne 0) { throw 'Windows executable failed installation verification.' }
    $identity = (& $exe --version | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $identity -cne ('!Scale '+$Release.Substring(1))) { throw 'Unexpected executable identity; stopping release.' }
    & $exe --coop-voice-device-proof
    if ($LASTEXITCODE -ne 0) { throw 'Dummy-only SDL voice lifecycle proof failed.' }
    & $exe --self-test
    if ($LASTEXITCODE -ne 0) { throw 'Windows model/terrain self-tests failed.' }
    # Portable DirectX scene validation before touching the Windows GPU API.
    & $exe --dx-scene-report
    if ($LASTEXITCODE -ne 0) { throw 'Native DirectX scene-packet preparation failed.' }
    if ($RunDirectXValidation) {
        & $exe --dx-shader-check
        if ($LASTEXITCODE -ne 0) { throw 'Native strict SM5 runtime shader compilation failed.' }
        # Real native DXGI+shader+GPU submissions. WARP avoids dependence on
        # GPU passthrough in a build VM. These are not full scene tests.
        & $exe --dx-preview d3d11 --dx-warp --dx-hidden --dx-frames 6
        if ($LASTEXITCODE -ne 0) { throw 'Native D3D11 software-adapter smoke test failed.' }
        & $exe --dx-preview d3d12 --dx-warp --dx-hidden --dx-frames 6
        if ($LASTEXITCODE -ne 0) { throw 'Native D3D12 software-adapter smoke test failed.' }
    }
    $raw = Join-Path $work 'game-unwrapped.zip'
    Compress-Archive -Path (Join-Path $package '*') -DestinationPath $raw -Force
    $full = Join-Path $OutputDirectory "Scale-$Release-Windows-x64.zip"
    & $python.Source (Join-Path $PSScriptRoot 'package_release.py') --input $raw --output $full --platform windows --version $Release --kind bootstrap --channel $Channel
    if ($LASTEXITCODE -ne 0) { throw 'Full GitHub release packaging failed.' }
    # A compact inherited-world asset is only allowed when the supplied baseline
    # proves identical terrain rows. Otherwise, the full ZIP is the update asset.
    if ($WorldReferenceZip) {
        $small = Join-Path $OutputDirectory "Scale-$Release-Windows-x64-update.zip"
        & $python.Source (Join-Path $PSScriptRoot 'package_release.py') --input $raw --output $small --platform windows --version $Release --kind update --channel $Channel --reuse-world --world-reference $WorldReferenceZip
        if ($LASTEXITCODE -ne 0) { throw 'Small update failed terrain equality check; do not publish it.' }
    }
    Get-ChildItem -LiteralPath $OutputDirectory -Filter '*.zip' |
        Get-FileHash -Algorithm SHA256 |
        ForEach-Object { Write-Host ($_.Hash.ToLowerInvariant() + '  ' + $_.Path) }
    Write-Host "Windows $Release local build prepared. NOT YET PUBLISHED: run Windows gameplay and update rollback tests before Latest promotion."
} finally {
    Pop-Location
    Remove-Item -Recurse -Force -LiteralPath $work
}
