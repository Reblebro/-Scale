# !Scale installer for Windows 10/11 (PowerShell 5.1, .NET Framework 4.7+).
# Installs only a complete SHA-256 verified release, never a delta archive.
param(
    [string]$Archive = '',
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
            if ($name.StartsWith('/') -or $name.Contains('\') -or $name.Contains(':') -or
                $name.Contains([char]0) -or ($name.Split('/') | Where-Object { $_ -eq '.' -or $_ -eq '..' }).Count -gt 0) {
                Fail "Unsafe archive filename: $name"
            }
            $segments=$name.TrimEnd('/').Split('/')
            if ($segments.Length -eq 0 -or @('world','assets','updater') -cnotcontains $segments[0]) {
                if ($segments.Length -ne 1 -or -not $allowed.ContainsKey($name)) { Fail "Unexpected archive member: $name" }
            }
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
        if ($ExpectedTag -and $manifest.version -cne $ExpectedTag) { Fail 'Release manifest does not match GitHub tag' }
        if ($files['assets/font.gray'].Length -ne 46080 -or $files['assets/menu.gray'].Length -ne 78336) { Fail 'Invalid font assets' }
        for($n=-64;$n -lt 64;$n++) {
            $name="world/row-$n.bin"
            if (-not $files.ContainsKey($name) -or $files[$name].Length -ne 8388608) { Fail "Missing terrain row $n" }
        }
        return [string]$manifest.version
    } finally { $zip.Dispose() }
}
function Check-Binary([string]$Root,[string]$Tag) {
    $exe=Join-Path $Root '!Scale.exe'
    foreach($arg in @('--version','--check-install')) {
        $proc=Start-Process -FilePath $exe -ArgumentList $arg -WorkingDirectory $Root -NoNewWindow -PassThru -RedirectStandardOutput (Join-Path $Root '.scale-install-output.txt') -RedirectStandardError (Join-Path $Root '.scale-install-error.txt')
        try {
            if (-not $proc.WaitForExit(75000)) { $proc.Kill(); Fail "Windows $arg timed out" }
            if ($proc.ExitCode -ne 0) { Fail "Windows $arg failed with exit code $($proc.ExitCode)" }
            if ($arg -eq '--version') {
                $actual=(Get-Content -Raw -LiteralPath (Join-Path $Root '.scale-install-output.txt')).Trim()
                if ($actual -cne "!Scale $($Tag.Substring(1))") { Fail 'Executable version differs from release tag' }
            }
        } finally {
            Remove-Item -LiteralPath (Join-Path $Root '.scale-install-output.txt'),(Join-Path $Root '.scale-install-error.txt') -ErrorAction SilentlyContinue
        }
    }
}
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
    if ($DryRun) { Write-Host "Validated $tag; would install at $dest"; exit 0 }
    if ((Test-Path -LiteralPath $dest) -and -not $Replace) { Fail 'Existing installation requires -Replace to preserve a backup' }
    $stage=Join-Path $common ('.scale-install-'+[guid]::NewGuid().ToString('N'))
    [IO.Directory]::CreateDirectory($stage) | Out-Null
    # Validate every ZIP filename before any extraction. ExtractToDirectory also
    # rejects entries outside its destination root.
    [IO.Compression.ZipFile]::ExtractToDirectory($Archive,$stage)
    Check-Binary $stage $tag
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
