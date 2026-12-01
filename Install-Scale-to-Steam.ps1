# !Scale installer for Windows 10/11 (PowerShell 5.1, .NET Framework 4.7+).
# Installs complete releases only. Remote downloads are SHA-256 verified;
# local archives must also match official stable release metadata, fetched
# from GitHub or explicitly supplied as a trusted offline metadata file.
param(
    [string]$Archive = '',
    [string]$ReleaseMetadata = '',
    [string]$SteamLibrary = '',
    [switch]$Replace,
    [switch]$DryRun
)
$ErrorActionPreference='Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$api='https://api.github.com/repos/Reblebro/-Scale/releases/latest'

function Fail([string]$Message) { throw "INSTALL BLOCKED: $Message" }
function Get-StableWindowsAsset($release,[string]$expectedTag) {
    if (-not $release -or $release.draft -ne $false -or $release.prerelease -ne $false) {
        Fail 'Stable installer cannot install a preview package or draft release'
    }
    $tag=[string]$release.tag_name
    if ($tag -cnotmatch '^v\d+\.\d+\.\d+$' -or ($expectedTag -and $tag -cne $expectedTag)) {
        Fail 'Release metadata does not match archive version'
    }
    foreach ($name in @("!Scale-$tag-Windows-x64.zip","Scale-$tag-Windows-x64.zip")) {
        foreach ($asset in @($release.assets | Where-Object { $_.name -ceq $name -and $_.state -eq 'uploaded' })) {
            if ($asset.digest -notmatch '^sha256:[0-9a-fA-F]{64}$' -or
                [long]$asset.size -le 0 -or [long]$asset.size -gt 2000000000L) { continue }
            $expectedUrl="https://github.com/Reblebro/-Scale/releases/download/$tag/$name"
            if ($asset.browser_download_url -cne $expectedUrl) { continue }
            return $asset
        }
    }
    return $null
}
function Verify-LocalRelease([string]$path,[string]$tag) {
    if ($ReleaseMetadata) {
        # Explicitly trusted, previously obtained GitHub metadata for offline
        # use. Never take a metadata file from inside the ZIP being installed.
        $metadata=Get-Content -LiteralPath $ReleaseMetadata -Raw | ConvertFrom-Json
    } else {
        try {
            $metadata=Invoke-RestMethod -Uri "https://api.github.com/repos/Reblebro/-Scale/releases/tags/$tag" -Headers @{
                'User-Agent'='Scale-Steam-Installer/1.1';'Accept'='application/vnd.github+json'
            } -TimeoutSec 15
        } catch { Fail "Could not verify the published stable tag $tag (offline: supply trusted -ReleaseMetadata)" }
    }
    $asset=Get-StableWindowsAsset $metadata $tag
    if (-not $asset) { Fail 'No eligible complete Windows asset in stable release metadata' }
    if ((Get-Item -LiteralPath $path).Length -ne [long]$asset.size -or
        ('sha256:'+(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()) -cne ([string]$asset.digest).ToLowerInvariant()) {
        Fail 'Local archive failed published stable SHA-256 or size verification'
    }
}
function Resolve-SteamRoot {
    if ($SteamLibrary) {
        $root=[IO.Path]::GetFullPath($SteamLibrary)
        if (-not (Test-Path -LiteralPath (Join-Path $root 'steamapps') -PathType Container)) { Fail 'Steam library must contain steamapps' }
        return $root
    }
    $roots=@()
    try { $roots += (Get-ItemProperty -Path 'HKCU:\Software\Valve\Steam' -ErrorAction Stop).SteamPath } catch {}
    $roots += @( (Join-Path ${env:ProgramFiles(x86)} 'Steam'),(Join-Path $env:ProgramFiles 'Steam') )
    $libraries=New-Object 'System.Collections.Generic.List[string]'
    foreach ($root in $roots) {
        if (-not $root -or -not (Test-Path -LiteralPath $root -PathType Container)) { continue }
        $libraries.Add($root)
        $vdf=Join-Path $root 'steamapps\libraryfolders.vdf'
        if (Test-Path -LiteralPath $vdf -PathType Leaf) {
            $content=Get-Content -Raw -LiteralPath $vdf
            foreach($match in [regex]::Matches($content,'(?m)^\s*"path"\s+"([^\r\n"]+)"')) {
                $libraries.Add($match.Groups[1].Value.Replace('\\','\'))
            }
        }
    }
    $found=@($libraries | Where-Object { $_ -and (Test-Path -LiteralPath (Join-Path $_ 'steamapps') -PathType Container) } | Select-Object -Unique)
    if (-not $found.Count) { Fail 'No Steam library found; provide -SteamLibrary with its root folder' }
    foreach($root in $found) { if (Test-Path -LiteralPath (Join-Path $root 'steamapps\common\!Scale')) { return $root } }
    return $found[0]
}
function Check-SteamManaged([string]$Root) {
    foreach($file in @(Get-ChildItem -LiteralPath (Join-Path $Root 'steamapps') -Filter 'appmanifest_*.acf' -File -ErrorAction SilentlyContinue)) {
        if ((Get-Content -Raw -LiteralPath $file.FullName) -match '(?i)"installdir"\s+"!Scale"') {
            Fail 'Steam manages !Scale in this folder. Installer will not overwrite a Steam-owned game.'
        }
    }
}
function Inspect-Archive([string]$Path, [string]$ExpectedTag) {
    $zip=[IO.Compression.ZipFile]::OpenRead($Path)
    try {
        if ($zip.Entries.Count -gt 2000) { Fail 'Archive contains too many entries' }
        $total=[long]0
        $files=@{}
        $allowed=@{'scale-frontier'=1;'!Scale.exe'=1;'SDL2.dll'=1;'SDL2-LICENSE.txt'=1;'README.txt'=1;'README.md'=1;'scale-update.json'=1;'Play-!Scale.sh'=1;'Play-!Scale.cmd'=1;'Recover-!Scale.cmd'=1;'Start Here.txt'=1;'UPDATER-README.txt'=1}
        foreach($entry in $zip.Entries) {
            $name=$entry.FullName
            $segments=$name.TrimEnd('/').Split('/')
            if ($name.StartsWith('/') -or $name.Contains('\') -or $name.Contains(':') -or
                $name.Contains([char]0) -or
                ($segments | Where-Object { $_ -in @('','.','..') -or $_.EndsWith('.') -or $_.EndsWith(' ') })) {
                Fail "Unsafe archive filename: $name"
            }
            $private=@('world.save','world.save.lock','worlds','campaigns',
                'savegames','saves','profiles','playerdata','player.json',
                'inventory.json','graphics.txt','controls','controls.gamepad',
                'seed.txt','name.txt','.scale-updates')
            if ($segments | Where-Object { $_ -in $private }) {
                Fail "Release contains player-generated state: $name"
            }
            if ($segments[0] -eq 'world' -and $segments.Length -gt 1) {
                if ($segments.Length -ne 2 -or $segments[1] -notmatch '^row-(-?[0-9]+)[.]bin$') {
                    Fail "Release world/ may only contain procedural terrain rows: $name"
                }
                $row=[int]$Matches[1]
                if ($row -lt -64 -or $row -ge 64 -or $segments[1] -cne ('row-'+$row+'.bin')) {
                    Fail "Invalid procedural terrain row: $name"
                }
            }
            if ($segments.Length -eq 0 -or @('world','assets','updater') -cnotcontains $segments[0]) {
                if ($segments.Length -ne 1 -or -not $allowed.ContainsKey($name)) { Fail "Unexpected archive member: $name" }
            }
            $type=($entry.ExternalAttributes -shr 16) -band 0xF000
            if ($type -notin @(0,0x8000,0x4000)) { Fail "Unsupported archive entry: $name" }
            $key=$name.TrimEnd('/').ToLowerInvariant()
            if ($files.ContainsKey($key)) { Fail "Duplicate filename: $name" }
            $files[$key]=$entry
            $total += [long]$entry.Length
            if ($total -gt 4000000000L) { Fail 'Archive exceeds safe extraction size' }
        }
        foreach($name in @('scale-update.json','!Scale.exe','SDL2.dll','Play-!Scale.cmd','updater/Scale-Updater.ps1','assets/font.gray','assets/menu.gray')) {
            if (-not $files.ContainsKey($name.ToLowerInvariant())) { Fail "Missing release component: $name" }
        }
        $reader=New-Object IO.StreamReader($files['scale-update.json'].Open())
        try { $manifest=($reader.ReadToEnd() | ConvertFrom-Json) } finally { $reader.Dispose() }
        if ($manifest.schema -ne 1 -or $manifest.world -cne 'bundled' -or $manifest.version -notmatch '^v\d+\.\d+\.\d+$') { Fail 'Invalid complete-release manifest' }
        if ($manifest.channel -and $manifest.channel -cne 'stable') { Fail 'Stable installer cannot install a preview package' }
        if ($ExpectedTag -and $manifest.version -cne $ExpectedTag) { Fail 'Release manifest does not match GitHub tag' }
        if ($files['assets/font.gray'].Length -ne 46080 -or $files['assets/menu.gray'].Length -ne 78336) { Fail 'Invalid font assets' }
        for($n=-64;$n -lt 64;$n++) {
            $name="world/row-$n.bin"
            if (-not $files.ContainsKey($name) -or $files[$name].Length -ne 8388608) { Fail "Missing terrain row $n" }
        }
        return [string]$manifest.version
    } finally { $zip.Dispose() }
}
function Invoke-NativeValidation([string]$exe,[string]$arguments,[string]$folder,[int]$timeout=60000) {
    $info=[Diagnostics.ProcessStartInfo]::new()
    $info.FileName=$exe
    $info.Arguments=$arguments
    $info.WorkingDirectory=$folder
    $info.UseShellExecute=$false
    $info.CreateNoWindow=$true
    $info.RedirectStandardOutput=$true
    $info.RedirectStandardError=$true
    $process=[Diagnostics.Process]::new()
    $process.StartInfo=$info
    try {
        if (-not $process.Start()) { throw "Could not start native validation $arguments" }
        # Force the handle to be retained before the short-lived process exits.
        $null=$process.Handle
        $stdout=$process.StandardOutput.ReadToEndAsync()
        $stderr=$process.StandardError.ReadToEndAsync()
        if (-not $process.WaitForExit($timeout)) {
            try { $process.Kill(); $null=$process.WaitForExit(5000) } catch { }
            throw "Native validation $arguments timed out after $timeout ms"
        }
        $code=$process.ExitCode
        if (-not $stdout.Wait(5000) -or -not $stderr.Wait(5000)) {
            throw "Native validation $arguments output did not close"
        }
        $out=$stdout.Result.Trim()
        $err=$stderr.Result.Trim()
        if ($code -ne 0) {
            $details=("$out $err").Trim()
            if ($details.Length -gt 1000) { $details=$details.Substring(0,1000) }
            throw "Native validation $arguments failed (exit $code): $details"
        }
        return $out
    } finally { $process.Dispose() }
}

function Check-Binary([string]$Root,[string]$Tag) {
    $exe=Join-Path $Root '!Scale.exe'
    $identity=Invoke-NativeValidation $exe '--version' $Root 75000
    if ($identity -cne "!Scale $($Tag.Substring(1))") { Fail 'Executable version differs from release tag' }
    $null=Invoke-NativeValidation $exe '--check-install' $Root 75000
}
if ($ReleaseMetadata -and -not $Archive) { Fail '-ReleaseMetadata is only valid with a local -Archive' }
$steamRoot=Resolve-SteamRoot
$common=Join-Path $steamRoot 'steamapps\common'
if (-not (Test-Path -LiteralPath $common -PathType Container)) { Fail "Steam common folder not found: $common" }
$dest=Join-Path $common '!Scale'
Check-SteamManaged $steamRoot
$remote=$null
$tempDownload=$null
if (-not $Archive) {
    $release=Invoke-RestMethod -Uri $api -Headers @{'User-Agent'='Scale-Steam-Installer/1.0';'Accept'='application/vnd.github+json'} -TimeoutSec 20
    if ($release.draft -or $release.prerelease -or $release.tag_name -notmatch '^v\d+\.\d+\.\d+$') { Fail 'GitHub did not return a stable version' }
    $file="!Scale-$($release.tag_name)-Windows-x64.zip"
    $legacy="Scale-$($release.tag_name)-Windows-x64.zip"
    $remote=@($release.assets | Where-Object { $_.name -ceq $file -or $_.name -ceq $legacy } | Select-Object -First 1)[0]
    if (-not $remote -or $remote.digest -notmatch '^sha256:[0-9a-fA-F]{64}$' -or [long]$remote.size -gt 2000000000L -or [long]$remote.size -le 0) { Fail 'No SHA-256 verified complete Windows ZIP for this stable release' }
    $expectedUrl="https://github.com/Reblebro/-Scale/releases/download/$($release.tag_name)/$($remote.name)"
    if ($remote.browser_download_url -cne $expectedUrl) { Fail 'Unexpected release asset URL' }
    Write-Host "Latest stable: $($release.tag_name)"
    if ($DryRun) { Write-Host "Would download $($remote.name) into $dest"; exit 0 }
    $tempDownload=Join-Path ([IO.Path]::GetTempPath()) ('Scale-'+[guid]::NewGuid().ToString('N')+'.zip')
    Invoke-WebRequest -UseBasicParsing -Uri $expectedUrl -OutFile $tempDownload -TimeoutSec 600
    $Archive=$tempDownload
    if ((Get-Item -LiteralPath $Archive).Length -ne [long]$remote.size -or
        (Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash.ToLowerInvariant() -cne $remote.digest.Substring(7).ToLowerInvariant()) {
        Fail 'Downloaded asset failed size or SHA-256 verification'
    }
}
$stage=$null
$backup=$null
try {
    $Archive=(Resolve-Path -LiteralPath $Archive).Path
    $tag=Inspect-Archive $Archive $(if($remote){[string]$release.tag_name}else{''})
    if (-not $remote) { Verify-LocalRelease $Archive $tag }
    if ($DryRun) { Write-Host "Validated $tag; would install at $dest"; exit 0 }
    if ((Test-Path -LiteralPath $dest) -and -not $Replace) { Fail 'Existing installation requires -Replace to preserve a backup' }
    if (@(Get-Process -Name '!Scale' -ErrorAction SilentlyContinue).Count -gt 0) { Fail 'Close the running game before installing or replacing it' }
    $stage=Join-Path $common ('.scale-install-'+[guid]::NewGuid().ToString('N'))
    [IO.Directory]::CreateDirectory($stage) | Out-Null
    # Validate every ZIP filename before any extraction. ExtractToDirectory also
    # rejects entries outside its destination root.
    [IO.Compression.ZipFile]::ExtractToDirectory($Archive,$stage)
    Check-Binary $stage $tag
    if (@(Get-Process -Name '!Scale' -ErrorAction SilentlyContinue).Count -gt 0) { Fail 'Game started during installation; existing game retained' }
    if (Test-Path -LiteralPath $dest) {
        $backupRoot=Join-Path $steamRoot 'steamapps\.scale-install-backups'
        [IO.Directory]::CreateDirectory($backupRoot) | Out-Null
        $backup=Join-Path $backupRoot ('!Scale-'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[guid]::NewGuid().ToString('N'))
        [IO.Directory]::Move($dest,$backup)
    }
    try { [IO.Directory]::Move($stage,$dest); $stage=$null }
    catch { if ($backup -and -not (Test-Path -LiteralPath $dest)) { [IO.Directory]::Move($backup,$dest) }; throw }
    Write-Host "Installed !Scale $tag in $dest"
    if ($backup) { Write-Host "Existing version backed up at $backup" }
    Write-Host 'Launch via Play-!Scale.cmd; it checks for new stable GitHub versions.'
    Write-Host 'Steam will not automatically register standalone directories as an owned game.'
} finally {
    if ($stage -and (Test-Path -LiteralPath $stage)) { Remove-Item -Recurse -Force -LiteralPath $stage }
    if ($tempDownload -and (Test-Path -LiteralPath $tempDownload)) { Remove-Item -Force -LiteralPath $tempDownload }
}
