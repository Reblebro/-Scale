# Exercise the actual shipped launcher + SDL world picker on native Windows.
# Replace only release metadata transport on the isolated baseline. Exact
# candidate bytes are supplied as the normal resumable .part cache. No releases
# are published or modified. Close only the identified candidate window.
param(
    [Parameter(Mandatory=$true)][string]$OldZip,
    [Parameter(Mandatory=$true)][string]$NewZip,
    [Parameter(Mandatory=$true)][string]$NewMetadata,
    [Parameter(Mandatory=$true)][string]$OpenGlDll,
    [ValidateSet("stable","preview")][string]$BaselineChannel="stable"
)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$old=(Resolve-Path -LiteralPath $OldZip).Path
$new=(Resolve-Path -LiteralPath $NewZip).Path
$metadata=(Resolve-Path -LiteralPath $NewMetadata).Path
$gl=(Resolve-Path -LiteralPath $OpenGlDll).Path
$release=Get-Content -LiteralPath $metadata -Raw | ConvertFrom-Json
$tag=[string]$release.tag_name
if ($tag -cnotmatch '^v\d+\.\d+\.\d+$' -or $release.draft -or $release.prerelease) { throw 'Not the isolated stable candidate fixture' }
$asset=@($release.assets | Where-Object { $_.name -ceq "Scale-$tag-Windows-x64-update.zip" })
if ($asset.Count -ne 1 -or $asset[0].state -ne 'uploaded' -or
    [long]$asset[0].size -ne (Get-Item -LiteralPath $new).Length -or
    (Get-FileHash -LiteralPath $new -Algorithm SHA256).Hash.ToLowerInvariant() -cne ([string]$asset[0].digest).Substring(7)) {
    throw 'Exact candidate archive was not verified'
}
$baseline = @{
    stable = @{tag='v0.8.25'; sha='802888b982e4476db0f9000b699af15508b3300e5c8b5cd332676654bd653f3f'}
    preview = @{tag='v0.8.26'; sha='c97d5093e17dd3e2129156ee4eec3cd627151156b1a62d27779a42b4f49ba05a'}
}[$BaselineChannel]
if ((Get-FileHash -LiteralPath $old -Algorithm SHA256).Hash.ToLowerInvariant() -cne $baseline.sha) {
    throw 'Wrong published baseline bytes'
}
if ([version]$tag.Substring(1) -le [version]$baseline.tag.Substring(1)) {
    throw 'Candidate is not newer than the installed baseline'
}
$tmp=Join-Path ([IO.Path]::GetTempPath()) ('scale-picker-'+[guid]::NewGuid().ToString('N'))
$root=Join-Path $tmp 'fresh installation'
$state=Join-Path $root '.scale-updates'
$oldExe=Join-Path $root '!Scale.exe'
$newExe=Join-Path $state "versions/$tag/!Scale.exe"
$launcher=$null
$candidate=$null
$fixtureVars=@('LOCALAPPDATA','APPDATA','USERPROFILE','PATH','SDL_OPENGL_LIBRARY','SDL_VIDEODRIVER',
    'SDL_AUDIODRIVER','GALLIUM_DRIVER','LIBGL_ALWAYS_SOFTWARE','SCALE_DISABLE_UPDATE_CHECKS','SCALE_PICKER_FIXTURE',
    'SCALE_UPDATER_LAUNCHER','SCALE_UPDATE_RESTARTED','SteamAppId','SteamGameId')
$prior=@{}
foreach ($key in $fixtureVars) { $prior[$key]=[Environment]::GetEnvironmentVariable($key,'Process') }
function Assert-FreshMenu([string]$path) {
    $want=[IO.Path]::GetFullPath($path)
    foreach ($p in @(Get-Process -Name '!Scale' -ErrorAction SilentlyContinue)) {
        try {
            if ($p.Path -and [string]::Equals($p.Path,$want,[StringComparison]::OrdinalIgnoreCase) -and
                $p.MainWindowHandle -ne 0 -and $p.MainWindowTitle -like '!Scale*') { return $p }
        } catch { } # process may exit between enumeration and inspection
    }
    return $null
}
try {
    [IO.Directory]::CreateDirectory($root) | Out-Null
    [IO.Compression.ZipFile]::ExtractToDirectory($old,$root)
    $id=Get-Content -LiteralPath (Join-Path $root 'scale-update.json') -Raw | ConvertFrom-Json
    if ($id.version -cne $baseline.tag -or $id.channel -cne $BaselineChannel) { throw 'Wrong baseline manifest' }
    [IO.Directory]::CreateDirectory($state) | Out-Null
    Copy-Item -LiteralPath $new -Destination (Join-Path $state "download-$tag.part")
    $exeHash=(Get-FileHash -LiteralPath $oldExe -Algorithm SHA256).Hash
    $script=Join-Path $root 'updater/Scale-Updater.ps1'
    $original=[IO.File]::ReadAllText($script)
    $anchor='$ErrorActionPreference = ''Stop'''
    if ([regex]::Matches($original,[regex]::Escape($anchor)).Count -ne 1) { throw 'Unexpected shipped updater layout' }
    $fixture=@'
# Inject fixture metadata only. The background worker returns without checking:
# only the actual game picker can start the update in this rehearsal.
if ($BackgroundCheck -and -not $MenuCheck) { return }
function Invoke-RestMethod {
    param($Uri,$Headers,$TimeoutSec)
    if (-not $MenuCheck -or [string]$Uri -cnotin @(
        'https://api.github.com/repos/Reblebro/-Scale/releases/latest',
        'https://api.github.com/repos/Reblebro/-Scale/releases?per_page=100')) {
        throw 'Windows picker rehearsal received an unexpected metadata request'
    }
    [IO.File]::AppendAllText((Join-Path $env:SCALE_PICKER_FIXTURE 'menu-lookup.txt'),"picker`n")
    return Get-Content -LiteralPath (Join-Path $env:SCALE_PICKER_FIXTURE 'release.json') -Raw | ConvertFrom-Json
}
'@
    [IO.File]::WriteAllText($script,$original.Replace($anchor,$anchor+"`r`n"+$fixture+"`r`n"))
    Copy-Item -LiteralPath $metadata -Destination (Join-Path $tmp 'release.json')
    $env:SCALE_PICKER_FIXTURE=$tmp
    $env:LOCALAPPDATA=Join-Path $tmp 'profile/local'
    $env:APPDATA=Join-Path $tmp 'profile/roaming'
    $env:USERPROFILE=Join-Path $tmp 'profile'
    $env:SDL_OPENGL_LIBRARY=$gl
    $env:PATH=(Split-Path -Parent $gl)+';'+$env:PATH
    $env:GALLIUM_DRIVER='llvmpipe'
    $env:LIBGL_ALWAYS_SOFTWARE='1'
    $env:SDL_AUDIODRIVER='dummy'
    foreach($key in @('SDL_VIDEODRIVER','SCALE_DISABLE_UPDATE_CHECKS','SCALE_UPDATE_RESTARTED','SCALE_UPDATER_LAUNCHER','SteamAppId','SteamGameId')){
        [Environment]::SetEnvironmentVariable($key,$null,'Process')
    }
    # Deliberately do not pass --no-save: the real world picker must open,
    # not a direct-to-world temporary session. The profile has no real data.
    $save=Join-Path $env:LOCALAPPDATA 'scale-frontier/campaigns/0.6.0/worlds/97/rehearsal.sav'
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($save)) | Out-Null
    [IO.File]::WriteAllText($save,'synthetic player data, unchanged')
    $saveHash=(Get-FileHash -LiteralPath $save -Algorithm SHA256).Hash
    $ps=(Get-Command powershell.exe).Source
    $arguments='-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "'+$script+'" -Root "'+$root+'" -Launch --windowed'
    # Retain the real process handle before it can exit. Windows PowerShell
    # Start-Process -PassThru can otherwise return a Process without an
    # observable ExitCode even when the native restart finished successfully.
    $launchInfo=[Diagnostics.ProcessStartInfo]::new()
    $launchInfo.FileName=$ps
    $launchInfo.Arguments=$arguments
    $launchInfo.WorkingDirectory=$root
    $launchInfo.UseShellExecute=$false
    $launchInfo.CreateNoWindow=$true
    $launchInfo.RedirectStandardOutput=$true
    $launchInfo.RedirectStandardError=$true
    $launcher=[Diagnostics.Process]::new()
    $launcher.StartInfo=$launchInfo
    if (-not $launcher.Start()) { throw 'Could not start the Windows launcher' }
    $null=$launcher.Handle
    $outTask=$launcher.StandardOutput.ReadToEndAsync()
    $errTask=$launcher.StandardError.ReadToEndAsync()
    $deadline=[DateTime]::UtcNow.AddSeconds(150)
    $sawOld=$false
    while ([DateTime]::UtcNow -lt $deadline -and -not $launcher.HasExited) {
        if (-not $sawOld -and (Assert-FreshMenu $oldExe)) { $sawOld=$true }
        $candidate=Assert-FreshMenu $newExe
        if ($candidate) { break }
        Start-Sleep -Milliseconds 100
    }
    if (-not $candidate) { throw 'Activated native candidate did not open the world picker' }
    if (-not $sawOld) { throw 'Original native game did not open its window' }
    $menuLookup=Join-Path $tmp 'menu-lookup.txt'
    if (-not (Test-Path -LiteralPath $menuLookup) -or
        @((Get-Content -LiteralPath $menuLookup) | Where-Object { $_ -ceq 'picker' }).Count -ne 1) {
        throw 'Expected one lookup initiated by the native picker'
    }
    $current=Join-Path $state 'current.txt'
    if (([IO.File]::ReadAllText($current)).Trim() -cne $tag) { throw 'Menu did not activate the requested version' }
    Start-Sleep -Milliseconds 1200
    if (-not $candidate.CloseMainWindow()) { throw 'Failed to send a normal close to the candidate window' }
    if (-not $launcher.WaitForExit(40000)) { throw 'Native launcher did not exit within 40 seconds' }
    if ($launcher.ExitCode -ne 0) { throw "Native launcher exited with code $($launcher.ExitCode)" }
    $trace=[IO.File]::ReadAllText((Join-Path $state 'update.log'))
    $expectedStartup=[regex]::Escape("Confirmed startup of $tag; rollback disarmed")
    if ([regex]::Matches($trace,'Safe main-menu update restart').Count -ne 1 -or
        $trace -notmatch $expectedStartup -or
        (Test-Path -LiteralPath (Join-Path $state 'startup-check.txt'))) {
        throw 'Missing one-time restart and startup confirmation'
    }
    $backup=Join-Path $env:LOCALAPPDATA "scale-frontier-update-backups/$tag/campaigns/0.6.0/worlds/97/rehearsal.sav"
    if ((Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash -cne $saveHash -or
        (Get-FileHash -LiteralPath $save -Algorithm SHA256).Hash -cne $saveHash -or
        (Get-FileHash -LiteralPath $oldExe -Algorithm SHA256).Hash -cne $exeHash) {
        throw 'Original player bytes, backup, or original executable changed'
    }
    Write-Host "PASS: installed Windows $BaselineChannel world picker discovered $tag; switched once, opened the new picker, confirmed startup and preserved save bytes"
} finally {
    if ($launcher) {
        foreach ($p in @(Get-Process -Name '!Scale' -ErrorAction SilentlyContinue)) {
            try { if ($p.Path -and $p.Path.StartsWith($root+'\',[StringComparison]::OrdinalIgnoreCase)) { $p.Kill(); $null=$p.WaitForExit(3000) } } catch {}
        }
        if (-not $launcher.HasExited) { try { $launcher.Kill(); $null=$launcher.WaitForExit(3000) } catch {} }
    }
    if ($outTask -and $outTask.Wait(2000)) { $outTask.Result -split "`r?`n" | Select-Object -Last 24 }
    if ($errTask -and $errTask.Wait(2000)) { $errTask.Result -split "`r?`n" | Select-Object -Last 24 }
    if (Test-Path -LiteralPath (Join-Path $state 'update.log')) { Get-Content -LiteralPath (Join-Path $state 'update.log') -Tail 24 }
    foreach ($key in $fixtureVars) { [Environment]::SetEnvironmentVariable($key,$prior[$key],'Process') }
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
