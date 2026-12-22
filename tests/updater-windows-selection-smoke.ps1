# Exercise the real PowerShell release selector and Check-Update control flow.
# Only GitHub metadata and transport are replaced; no actual downloads allowed.
$ErrorActionPreference='Stop'
$source=Join-Path (Split-Path -Parent $PSScriptRoot) 'updater/Scale-Updater.ps1'
$root=Join-Path ([IO.Path]::GetTempPath()) ('scale-selection-'+[guid]::NewGuid().ToString('N'))
try {
    [IO.Directory]::CreateDirectory($root) | Out-Null
    . $source -Root $root -SkipUpdate -Force -Delegated | Out-Null
    [IO.Directory]::CreateDirectory($State) | Out-Null
    # Real Windows native child processes, not a stub of the validation API.
    # Fast-exiting console applications must retain their true exit status.
    $cmd=Join-Path $env:SystemRoot 'System32/cmd.exe'
    $output=Invoke-NativeValidation $cmd '/d /c echo native-validation-ok' $root
    if ($output -cne 'native-validation-ok') { throw "Native output capture failed: $output" }
    $rejected=$false
    try { $null=Invoke-NativeValidation $cmd '/d /c exit 7' $root }
    catch { $rejected=$_.Exception.Message -match 'exit 7' }
    if (-not $rejected) { throw 'Native nonzero exit status was lost' }

    Set-UpdateStatus 'checking'
    Set-UpdateStatus 'up-to-date'
    if (([IO.File]::ReadAllText((Join-Path $State 'status.txt'))).Trim() -cne 'up-to-date') {
        throw 'Atomic replacement of an existing status failed'
    }
    $old=Join-Path $State 'atomic-test.txt'
    $new=Join-Path $State 'atomic-test-new.txt'
    [IO.File]::WriteAllText($old,'old')
    [IO.File]::WriteAllText($new,'new')
    Replace-StateFile $new $old
    if ([IO.File]::ReadAllText($old) -cne 'new' -or (Test-Path -LiteralPath $new)) {
        throw 'Atomic state replacement failed'
    }
    function Set-Channel([string]$channel) {
        [IO.File]::WriteAllText((Join-Path $Root 'scale-update.json'),
            (@{schema=1;version='v0.8.24';world='bundled';channel=$channel} | ConvertTo-Json -Compress))
    }
    function Fake-Release([string]$tag,[string]$os,[bool]$preview,[bool]$valid=$true) {
        $name="Scale-$tag-$os-x64.zip"
        [pscustomobject]@{
            tag_name=$tag;draft=$false;prerelease=$preview
            assets=@([pscustomobject]@{
                name=$name;state='uploaded';size=144
                digest=$(if ($valid) { 'sha256:'+('a'*64) } else { 'invalid-digest' })
                browser_download_url="https://github.com/Reblebro/-Scale/releases/download/$tag/$name"
            })
        }
    }
    $script:LatestFixture=$null
    $script:CatalogFixture=@()
    $script:Requests=@()
    $script:Downloads=0
    function Invoke-RestMethod {
        param($Uri,$Headers,$TimeoutSec)
        $script:Requests+=@([string]$Uri)
        if ([string]$Uri -eq $Api) { return $script:LatestFixture }
        if ([string]$Uri -eq $PreviewApi) { return $script:CatalogFixture }
        throw "Unexpected metadata endpoint $Uri"
    }
    function Download-UpdatePackage {
        param($link,$file,$expectedSize,$expectedDigest)
        $script:Downloads++
        throw 'Selection regression must never attempt a network transfer'
    }
    function Assert-Status([string]$expected) {
        $actual=Check-Update
        if ($actual -cne $expected) { throw "Expected $expected, received $actual" }
        if ($script:Downloads -ne 0) { throw 'An ineligible or quarantined package attempted download' }
        if (Test-Path -LiteralPath (Join-Path $State 'pending.txt')) { throw 'Unsafe package staged' }
    }
    Set-Channel stable
    $block=Join-Path $State 'blocked.txt'
    [IO.File]::WriteAllText($block,'v0.8.27')
    $stable=Fake-Release 'v0.8.27' Windows $false
    $newerPreview=Fake-Release 'v0.9.0' Windows $true
    $invalidStable=Fake-Release 'v0.8.28' Windows $false $false
    $linuxOnly=Fake-Release 'v0.8.29' Linux $false
    $script:LatestFixture=$linuxOnly
    $script:CatalogFixture=@($linuxOnly,$newerPreview,$invalidStable,$stable)
    Assert-Status 'blocked-release'
    if ($script:Requests.Count -ne 2) { throw 'Expected one stable and one catalog request' }

    # A Windows-named asset with no valid checksum is not eligible.
    $script:Requests=@()
    $script:LatestFixture=$invalidStable
    Assert-Status 'blocked-release'
    if ($script:Requests.Count -ne 2) { throw 'Invalid latest did not use stable catalog' }

    # Reject a higher wrong-host asset, then apply quarantine to the valid one.
    $wrongHost=Fake-Release 'v0.8.30' Windows $false
    $wrongHost.assets[0].browser_download_url='https://example.com/Scale-v0.8.30-Windows-x64.zip'
    $script:LatestFixture=$wrongHost
    Assert-Status 'blocked-release'

    Set-Channel preview
    [IO.File]::WriteAllText($block,'v0.9.0')
    $script:Requests=@()
    $script:CatalogFixture=@((Fake-Release 'v0.9.1' Windows $true $false),$stable,$newerPreview)
    Assert-Status 'blocked-release'
    if ($script:Requests.Count -ne 1 -or $script:Requests[0] -ne $PreviewApi) {
        throw 'Preview selection must use a single compatible catalog'
    }

    # Stable never accepts a catalog containing only prereleases or other OSes.
    Set-Channel stable
    Remove-Item -LiteralPath $block -Force
    $script:LatestFixture=$linuxOnly
    $script:CatalogFixture=@($newerPreview,$linuxOnly)
    Assert-Status 'no-compatible-asset'

    # An already installed eligible stable release needs no second REST call.
    $script:Requests=@()
    $script:LatestFixture=Fake-Release 'v0.8.24' Windows $false
    Assert-Status 'up-to-date'
    if ($script:Requests.Count -ne 1) { throw 'Unnecessary full catalog request' }
    # A preview mistakenly advertised by the stable endpoint is neither
    # downloadable nor an unfinished check. Reflect that result and throttle
    # consecutive menu visits without relying on a network error backoff.
    $script:Requests=@()
    $script:LatestFixture=$newerPreview
    Remove-Item -LiteralPath (Join-Path $State 'last-check.txt') -Force -ErrorAction SilentlyContinue
    Assert-Status 'no-stable-release'
    if (([IO.File]::ReadAllText((Join-Path $State 'status.txt'))).Trim() -cne 'no-stable-release') {
        throw 'A rejected stable endpoint still displays checking'
    }
    $Force=$false
    Assert-Status 'check-cached'
    $Force=$true
    if ($script:Requests.Count -ne 1) { throw 'A rejected stable endpoint triggered an immediate repeat request' }
    Write-Host 'PASS: final-asset quarantine, invalid digest/URL fallback, stable isolation, eligible preview, bounded metadata checks'
} finally {
    Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
}
