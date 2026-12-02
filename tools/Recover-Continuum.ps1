# Owner-invoked recovery, limited to affected historical stable roots.
# Obtain the bundle from an approved exact GitHub Actions run. The adjacent
# manifest checks integrity, not authenticity.
param([Parameter(Mandatory=$true)][string]$InstallRoot)
$ErrorActionPreference='Stop'
$bundle=$PSScriptRoot
$rootPath=[IO.Path]::GetFullPath($InstallRoot)
$payload=Join-Path $bundle 'payload/Scale-Updater.ps1'
$bundleInfo=Get-Content -LiteralPath (Join-Path $bundle 'recovery.json') -Raw | ConvertFrom-Json
if ($bundleInfo.schema -ne 1 -or $bundleInfo.repository -cne 'Reblebro/-Scale' -or
    $bundleInfo.source -notmatch '^[0-9a-f]{40}$' -or $bundleInfo.sha256 -notmatch '^[0-9a-f]{64}$') {
    throw 'Invalid recovery bundle identity'
}
if ((Get-FileHash -LiteralPath $payload -Algorithm SHA256).Hash.ToLowerInvariant() -cne $bundleInfo.sha256) {
    throw 'Recovery payload SHA-256 mismatch'
}
function Assert-PlainPath([string]$path) {
    $item=Get-Item -LiteralPath $path -Force -ErrorAction Stop
    if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw "Recovery refuses linked path: $path" }
}
Assert-PlainPath $rootPath
$manifestPath=Join-Path $rootPath 'scale-update.json'
Assert-PlainPath $manifestPath
$rootInfo=Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if ($rootInfo.schema -ne 1 -or $rootInfo.version -notin @('v0.8.18','v0.8.20','v0.8.21','v0.8.24') -or
    ($rootInfo.channel -and $rootInfo.channel -cne 'stable')) { throw 'Recovery supports only affected stable v0.8.18/v0.8.20/v0.8.21/v0.8.24 roots' }
if (Test-Path -LiteralPath (Join-Path $rootPath '.scale-updates/current.txt')) {
    throw 'An active version pointer already exists; root-only recovery refused'
}
$directory=Join-Path $rootPath 'updater'
$destination=Join-Path $directory 'Scale-Updater.ps1'
Assert-PlainPath $directory
Assert-PlainPath $destination
Assert-PlainPath (Join-Path $rootPath '!Scale.exe')
if (@(Get-Process -Name '!Scale' -ErrorAction SilentlyContinue).Count -gt 0) { throw 'Close !Scale before recovery' }
# Load the verified bundle implementation, never the broken old script.
. $payload -Root $rootPath -SkipUpdate -Delegated | Out-Null
Validate-Game $rootPath
$rootKey=$rootPath.TrimEnd([char[]]@('\','/')).ToUpperInvariant()
$hasher=[Security.Cryptography.SHA256]::Create()
try { $bytes=$hasher.ComputeHash([Text.Encoding]::UTF8.GetBytes($rootKey)) } finally { $hasher.Dispose() }
$mutex=[Threading.Mutex]::new($false,('Local\ScaleSession-'+[BitConverter]::ToString($bytes).Replace('-','')))
$owned=$false
$lock=$null
try {
    try { $owned=$mutex.WaitOne(0) } catch [Threading.AbandonedMutexException] { $owned=$true }
    if (-not $owned) { throw 'Game session already owns recovery lock' }
    if (Test-Path -LiteralPath $State) { Assert-PlainPath $State }
    [IO.Directory]::CreateDirectory($State) | Out-Null
    $lockPath=Join-Path $State 'update.lock'
    if (Test-Path -LiteralPath $lockPath) { Assert-PlainPath $lockPath }
    $lock=[IO.File]::Open($lockPath,[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None)
    if (@(Get-Process -Name '!Scale' -ErrorAction SilentlyContinue).Count -gt 0 -or
        (Test-Path -LiteralPath $Pointer)) { throw 'Installation changed while recovery acquired locks' }
    $existing=(Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($existing -cne $bundleInfo.sha256) {
        $original=[IO.File]::ReadAllText($destination)
        $knownLegacy=$original.Contains('New build failed --check-install') -and $original.Contains('Start-Process -FilePath $exe')
        $knownTerra=$rootInfo.version -ceq 'v0.8.24' -and $original.Contains('[string]$Root = (Split-Path -Parent $PSScriptRoot)') -and $original.Contains('# Continuum-Recovery-Protocol: 1') -and $original.Contains('function Repair-RootBootstrap')
        if (-not ($knownLegacy -or $knownTerra)) {
            throw 'Unrecognized updater; recovery will not overwrite it'
        }
        $backup=$destination+'.continuum-original'
        if (Test-Path -LiteralPath $backup) { throw 'Original backup exists with a different updater; refusing uncertain state' }
        $temporary=$destination+'.continuum-'+[guid]::NewGuid().ToString('N')+'.tmp'
        try {
            [IO.File]::WriteAllBytes($temporary,[IO.File]::ReadAllBytes($payload))
            if ((Get-FileHash -LiteralPath $temporary -Algorithm SHA256).Hash.ToLowerInvariant() -cne $bundleInfo.sha256) { throw 'Recovery staging hash mismatch' }
            [IO.File]::Replace($temporary,$destination,$backup)
        } finally { if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Force } }
    }
    $launcher=Join-Path $rootPath 'Play-!Scale.cmd'
    if (-not (Test-Path -LiteralPath $launcher)) {
        $launcherText=@'
@echo off
setlocal DisableDelayedExpansion
powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%~dp0updater\Scale-Updater.ps1" -Root "%~dp0." -Launch %*
exit /b %ERRORLEVEL%
'@
        $tmp=$launcher+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
        try { [IO.File]::WriteAllText($tmp,$launcherText); [IO.File]::Move($tmp,$launcher) }
        finally { if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Force } }
    } else { Assert-PlainPath $launcher }
    $record=@{schema=1;source=$bundleInfo.source;tag=$rootInfo.version;updater_sha256=$bundleInfo.sha256;status='repaired'} | ConvertTo-Json -Compress
    $receipt=Join-Path $State 'continuum-recovery.json'
    $tmp=$receipt+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    [IO.File]::WriteAllText($tmp,$record)
    if (Test-Path -LiteralPath $receipt) { Replace-StateFile $tmp $receipt } else { [IO.File]::Move($tmp,$receipt) }
    Write-Host 'Recovery complete. Original updater retained; game files and saves were not replaced. Next normal launch checks stable releases.'
} finally {
    if ($lock) { $lock.Dispose() }
    if ($owned) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
}
