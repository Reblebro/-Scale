# Windows PowerShell updater integration, no GitHub network or player data.
$ErrorActionPreference='Stop'
$source=Join-Path (Split-Path -Parent $PSScriptRoot) 'updater/Scale-Updater.ps1'
$root=Join-Path ([IO.Path]::GetTempPath()) ('scale-updater-test-'+[guid]::NewGuid().ToString('N'))
try {
    New-Item -ItemType Directory -Force -Path $root | Out-Null
    . $source -Root $root -SkipUpdate | Out-Null
    function Fake-Release($tag,$os,$pre) {
        $name="Scale-$tag-$os-x64-update.zip"
        [pscustomobject]@{tag_name=$tag;draft=$false;prerelease=$pre;assets=@([pscustomobject]@{
            name=$name;state='uploaded';size=144;digest=('sha256:'+('a'*64))
            browser_download_url="https://github.com/Reblebro/-Scale/releases/download/$tag/$name"
        })}
    }
    $catalog=@((Fake-Release 'v0.8.27' 'Linux' $false),
               (Fake-Release 'v0.8.26' 'Windows' $true),
               (Fake-Release 'v0.8.25' 'Windows' $false))
    $stable=Find-WindowsCompatibleRelease $catalog $false
    $preview=Find-WindowsCompatibleRelease $catalog $true
    if ($stable.Version.ToString(3) -ne '0.8.25' -or
        $preview.Version.ToString(3) -ne '0.8.26') {
        throw 'Newest eligible stable/preview Windows release selection failed'
    }
    $rootUpdater=Join-Path $root 'updater/Scale-Updater.ps1'
    $version=Join-Path $root '.scale-updates/versions/v0.8.25'
    $next=Join-Path $version 'updater/Scale-Updater.ps1'
    New-Item -ItemType Directory -Force -Path (Split-Path $rootUpdater -Parent),(Split-Path $next -Parent) | Out-Null
    Copy-Item -LiteralPath $source -Destination $rootUpdater
    [IO.File]::WriteAllText((Join-Path $root 'scale-update.json'),'{"schema":1,"version":"v0.8.24"}')
    [IO.File]::WriteAllText((Join-Path $version 'scale-update.json'),'{"schema":1,"version":"v0.8.25"}')
    [IO.File]::WriteAllText((Join-Path $version '!Scale.exe'),'stub')
    [IO.File]::WriteAllText((Join-Path $root '.scale-updates/current.txt'),'v0.8.25')
    $stub=@'
param([string]$Root,[switch]$Launch,[switch]$Force,[switch]$SkipUpdate,
      [switch]$Delegated,[switch]$BackgroundCheck,[switch]$MenuCheck,
      [Parameter(ValueFromRemainingArguments=$true)][string[]]$GameArguments)
if (-not $Launch -or -not $Delegated) { exit 61 }
[IO.File]::WriteAllText((Join-Path $Root 'delegate.txt'),'versioned updater ran')
exit 29
'@
    [IO.File]::WriteAllText($next,$stub)
    & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $rootUpdater -Root $root -Launch -SkipUpdate | Out-Null
    if ($LASTEXITCODE -ne 29 -or -not (Test-Path -LiteralPath (Join-Path $root 'delegate.txt'))) {
        throw "Root did not launch via versioned updater (exit $LASTEXITCODE)"
    }
    Copy-Item -LiteralPath $source -Destination $next -Force
    [IO.File]::WriteAllText((Join-Path $version '.scale-asset-origin.json'),
        ('{"tag":"v0.8.25","sha256":"'+('a'*64)+'"}'))
    [IO.File]::WriteAllText($rootUpdater,'# stale root bootstrap')
    . $next -Root $root -SkipUpdate | Out-Null
    Repair-RootBootstrap
    if ((Get-FileHash -LiteralPath $rootUpdater -Algorithm SHA256).Hash -ne
        (Get-FileHash -LiteralPath $next -Algorithm SHA256).Hash) {
        throw 'Atomic root updater self-repair failed'
    }
    if (-not (Test-Path -LiteralPath ($rootUpdater+'.previous'))) {
        throw 'Root updater backup was not preserved'
    }
    # A ZIP can only contain immutable procedural world rows. Reject hidden
    # personal data even when placed beneath an allowed assets/ directory.
    $malicious=Join-Path $root 'malicious.zip'
    $tempInput=Join-Path $root 'malicious-input'
    New-Item -ItemType Directory -Force -Path (Join-Path $tempInput 'assets/worlds') | Out-Null
    [IO.File]::WriteAllText((Join-Path $tempInput 'assets/worlds/world.save'),'private data')
    [IO.Compression.ZipFile]::CreateFromDirectory($tempInput,$malicious)
    $rejected=$false
    try { Extract-Checked $malicious (Join-Path $root 'extract') | Out-Null }
    catch { $rejected=([string]$_ -match 'player-generated state') }
    if (-not $rejected) { throw 'Windows updater accepted a bundled player save' }
    Write-Host 'PASS: OS-compatible release discovery, delegated launch and root self-repair'
} finally { Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue }
