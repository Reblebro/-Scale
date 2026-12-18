# Run with Windows PowerShell 5.1+ or pwsh. No network or actual game files.
$ErrorActionPreference = 'Stop'
$fixture = Join-Path ([IO.Path]::GetTempPath()) ("scale-log-review-" + [guid]::NewGuid().ToString('N'))
$updater = Join-Path $PSScriptRoot '../updater/Scale-Updater.ps1'
$oldLocalAppData = $env:LOCALAPPDATA
$oldSteamAppId = $env:SteamAppId
$oldSteamGameId = $env:SteamGameId
function Require($actual, $expected) {
    if ($actual -cne $expected) { throw "Expected '$expected' but got '$actual'." }
}
try {
    [IO.Directory]::CreateDirectory($fixture) | Out-Null
    $env:LOCALAPPDATA = Join-Path $fixture 'synthetic-local-app-data'
    $env:SteamAppId = $null
    $env:SteamGameId = $null

    # Install helper functions without a network check or launch.
    . $updater -Root $fixture -SkipUpdate -BackgroundCheck -Delegated
    $obstruction = Join-Path $State 'update.log'
    [IO.Directory]::CreateDirectory($obstruction) | Out-Null
    function Invoke-RestMethod { throw [IO.IOException]::new('Synthetic offline check') }
    Require (Check-Update) 'offline'
    Require ([IO.File]::ReadAllText((Join-Path $State 'status.txt')).Trim()) 'offline'
    'PASS: offline status despite unwritable log'

    # These are tests of updater state transitions, not binary validation.
    function Validate-Game([string]$folder) {
        Require (Test-Path -LiteralPath (Game-Exe $folder) -PathType Leaf) $true
    }
    $tag = 'v0.8.26'
    $candidate = Join-Path $Versions $tag
    [IO.Directory]::CreateDirectory($candidate) | Out-Null
    [IO.File]::WriteAllText((Game-Exe $fixture), 'base fixture')
    [IO.File]::WriteAllText((Game-Exe $candidate), 'candidate fixture')
    [IO.File]::WriteAllText((Join-Path $candidate 'scale-update.json'), '{"schema":1,"version":"v0.8.26"}')
    [IO.File]::WriteAllText((Join-Path $State 'pending.txt'), $tag)
    Require (Promote-Pending) "activated $tag"
    Require ([IO.File]::ReadAllText($Pointer).Trim()) $tag
    Require ([IO.File]::ReadAllText((Join-Path $State 'status.txt')).Trim()) "activated $tag"
    'PASS: staged version activates despite unwritable log'

    Confirm-HealthyStartup $candidate
    $receipt = Join-Path $State 'startup-check.txt'
    Require (Test-Path -LiteralPath $receipt) $false
    Require ([IO.File]::ReadAllText((Join-Path $State 'status.txt')).Trim()) "installed $tag"
    'PASS: healthy launch confirmation despite unwritable log'

    # Arm the synthetic candidate again to exercise failed launch recovery.
    [IO.File]::WriteAllText($receipt, $tag)
    Recover-From-FailedStartup $candidate
    Require (Test-Path -LiteralPath $Pointer) $false
    Require (Test-Path -LiteralPath $receipt) $false
    Require ([IO.File]::ReadAllText((Join-Path $State 'blocked.txt')).Trim()) $tag
    Require ([IO.File]::ReadAllText((Join-Path $State 'status.txt')).Trim()) "rolled-back $tag"
    Require (Test-Path -LiteralPath $obstruction -PathType Container) $true
    Require ([IO.File]::ReadAllText((Game-Exe $fixture))) 'base fixture'
    'PASS: rollback preserves the base game despite unwritable log'

    # A second update must replace an existing pointer, then restore the
    # older installed version when the second candidate fails to start.
    [IO.File]::WriteAllText($Pointer, $tag)
    $secondTag = 'v0.8.27'
    $second = Join-Path $Versions $secondTag
    [IO.Directory]::CreateDirectory($second) | Out-Null
    [IO.File]::WriteAllText((Game-Exe $second), 'second candidate fixture')
    [IO.File]::WriteAllText((Join-Path $second 'scale-update.json'), '{"schema":1,"version":"v0.8.27"}')
    [IO.File]::WriteAllText((Join-Path $State 'pending.txt'), $secondTag)
    Require (Promote-Pending) "activated $secondTag"
    Require ([IO.File]::ReadAllText($Pointer).Trim()) $secondTag
    Recover-From-FailedStartup $second
    Require ([IO.File]::ReadAllText($Pointer).Trim()) $tag
    Require ([IO.File]::ReadAllText((Join-Path $State 'status.txt')).Trim()) "rolled-back $secondTag"
    'PASS: replaced pointer returns to the prior installed version'
} finally {
    $env:LOCALAPPDATA = $oldLocalAppData
    $env:SteamAppId = $oldSteamAppId
    $env:SteamGameId = $oldSteamGameId
    if (Test-Path -LiteralPath $fixture) {
        Remove-Item -LiteralPath $fixture -Recurse -Force
    }
}
