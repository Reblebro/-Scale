# PowerShell 5.1 native subprocess tests; isolated fixture, no real profile.
$ErrorActionPreference='Stop'
$source=Join-Path (Split-Path -Parent $PSScriptRoot) 'updater/Scale-Updater.ps1'
$temp=Join-Path ([IO.Path]::GetTempPath()) ('Scale ! Ascension '+[guid]::NewGuid().ToString('N'))
try {
    $root=Join-Path $temp 'Downloads/!Scale Terra'
    $up=Join-Path $root 'updater'
    [IO.Directory]::CreateDirectory($up) | Out-Null
    $script=Join-Path $up 'Scale-Updater.ps1'
    Copy-Item -LiteralPath $source -Destination $script
    Push-Location $temp
    try {
        $out=& powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $script -SkipUpdate 2>&1
        if ($LASTEXITCODE -ne 0 -or ($out | Out-String) -notmatch 'skipped-by-user') {
            throw "No-Root invocation failed: $out"
        }
    } finally { Pop-Location }
    . $script -Root $root -SkipUpdate -Delegated | Out-Null
    [IO.Directory]::CreateDirectory($Versions) | Out-Null
    [IO.File]::WriteAllText((Join-Path $root 'scale-update.json'),'{"schema":1,"version":"v0.8.24"}')
    [IO.File]::WriteAllText((Join-Path $root '!Scale.exe'),'fixture')
    $active=Join-Path $Versions 'v0.8.25'
    $activeUpdater=Join-Path $active 'updater'
    [IO.Directory]::CreateDirectory($activeUpdater) | Out-Null
    [IO.File]::WriteAllText((Join-Path $active 'scale-update.json'),'{"schema":1,"version":"v0.8.25"}')
    [IO.File]::WriteAllText((Join-Path $active '!Scale.exe'),'fixture')
    [IO.File]::WriteAllText((Join-Path $active '.scale-asset-origin.json'),('{"tag":"v0.8.25","sha256":"'+('a'*64)+'"}'))
    [IO.File]::WriteAllText($Pointer,'v0.8.25')
    [IO.File]::WriteAllText((Join-Path $State 'previous.txt'),'root')
    $versionScript=Join-Path $activeUpdater 'Scale-Updater.ps1'
    Copy-Item -LiteralPath $source -Destination $versionScript
    . $versionScript -SkipUpdate -Delegated | Out-Null
    if ($Root -ne $root) { throw 'Versioned updater inferred a nested install root' }
    [IO.File]::AppendAllText($versionScript,'# healthy candidate')
    [IO.File]::WriteAllText((Join-Path $State 'startup-check.txt'),'v0.8.25')
    $before=(Get-FileHash -LiteralPath $script).Hash
    Repair-RootBootstrap
    if ((Get-FileHash -LiteralPath $script).Hash -ne $before) { throw 'Unconfirmed candidate replaced root' }
    Confirm-HealthyStartup $active
    Repair-RootBootstrap
    if ((Get-FileHash -LiteralPath $script).Hash -ne (Get-FileHash -LiteralPath $versionScript).Hash) { throw 'Confirmed candidate did not replace root' }
    Recover-From-FailedStartup $active
    if (-not (Test-Path -LiteralPath $Pointer)) { throw 'Ordinary late failure rolled back healthy game' }
    Recover-From-FailedStartup $active -Explicit
    if (Test-Path -LiteralPath $Pointer) { throw 'Explicit rollback after healthy startup failed' }
    if (-not (Test-Path -LiteralPath (Join-Path $State 'blocked.txt'))) { throw 'Rollback failed to quarantine version' }
    Write-Host 'PASS: root inference, versioned root, confirmed self-repair, late-failure policy, explicit rollback'
} finally { Remove-Item -LiteralPath $temp -Force -Recurse -ErrorAction SilentlyContinue }
