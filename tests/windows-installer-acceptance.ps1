# Actual Windows standalone Steam-library installer acceptance.
param([Parameter(Mandatory=$true)][string]$OldZip,
      [Parameter(Mandatory=$true)][string]$NewZip,
      [Parameter(Mandatory=$true)][string]$PreviewZip)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$installer=Join-Path (Split-Path -Parent $PSScriptRoot) 'Install-Scale-to-Steam.ps1'
$temp=Join-Path ([IO.Path]::GetTempPath()) ('scale-install-acceptance-'+[guid]::NewGuid().ToString('N'))
$library=Join-Path $temp 'Steam library'
$common=Join-Path $library 'steamapps/common'
$dest=Join-Path $common '!Scale'
$priorLocal=$env:LOCALAPPDATA
$priorRoaming=$env:APPDATA
$priorDisable=$env:SCALE_DISABLE_UPDATE_CHECKS

function Invoke-Installer([string]$zip,[bool]$replace=$false,[bool]$dry=$false) {
    $arguments=@('-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass',
        '-File',$installer,'-SteamLibrary',$library,'-Archive',[IO.Path]::GetFullPath($zip))
    # Pinned, official release metadata downloaded separately by CI allows
    # offline reproducible validation; unsafe synthetic ZIPs fail preflight.
    $metadata=[IO.Path]::ChangeExtension([IO.Path]::GetFullPath($zip),'.json')
    if (Test-Path -LiteralPath $metadata -PathType Leaf) { $arguments+=@('-ReleaseMetadata',$metadata) }
    if ($replace) { $arguments+=@('-Replace') }
    if ($dry) { $arguments+=@('-DryRun') }
    # Windows PowerShell native stderr is expected for negative tests.
    # Use a separate process and capture both streams without promoting
    # NativeCommandError to a terminating exception in this harness.
    $info=[Diagnostics.ProcessStartInfo]::new()
    $info.FileName='powershell.exe'
    $info.Arguments=($arguments | ForEach-Object { '"'+$_+'"' }) -join ' '
    $info.UseShellExecute=$false
    $info.CreateNoWindow=$true
    $info.RedirectStandardOutput=$true
    $info.RedirectStandardError=$true
    $proc=[Diagnostics.Process]::new()
    $proc.StartInfo=$info
    try {
        if (-not $proc.Start()) { throw 'Could not start real installer' }
        $null=$proc.Handle
        $stdout=$proc.StandardOutput.ReadToEndAsync()
        $stderr=$proc.StandardError.ReadToEndAsync()
        if (-not $proc.WaitForExit(180000)) {
            try { $proc.Kill(); $null=$proc.WaitForExit(5000) } catch {}
            throw 'Real installer timed out'
        }
        $out=$stdout.GetAwaiter().GetResult()+$stderr.GetAwaiter().GetResult()
        Write-Host $out
        return @{Code=$proc.ExitCode;Output=$out}
    } finally { $proc.Dispose() }
}
function Require-Installed([string]$version) {
    $actual=& (Join-Path $dest '!Scale.exe') --version
    if ($LASTEXITCODE -ne 0 -or ([string]$actual).Trim() -cne "!Scale $version") {
        throw "Installer produced wrong executable: $actual"
    }
}
function Reject([string]$zip,[string]$reason) {
    $result=Invoke-Installer $zip $true $true
    if ($result.Code -eq 0 -or $result.Output -notmatch $reason) {
        throw "Installer failed to reject $zip for the required reason $reason"
    }
}
function Make-Unsafe([string]$member) {
    $zip=Join-Path $temp ('bad-'+[guid]::NewGuid().ToString('N')+'.zip')
    $archive=[IO.Compression.ZipFile]::Open($zip,[IO.Compression.ZipArchiveMode]::Create)
    try {
        $entry=$archive.CreateEntry($member)
        $writer=[IO.StreamWriter]::new($entry.Open())
        try { $writer.Write('forbidden player state') } finally { $writer.Dispose() }
    } finally { $archive.Dispose() }
    return $zip
}
try {
    [IO.Directory]::CreateDirectory($common) | Out-Null
    $env:LOCALAPPDATA=Join-Path $temp 'profile/local'
    $env:APPDATA=Join-Path $temp 'profile/roaming'
    [IO.Directory]::CreateDirectory($env:LOCALAPPDATA) | Out-Null
    [IO.Directory]::CreateDirectory($env:APPDATA) | Out-Null
    $env:SCALE_DISABLE_UPDATE_CHECKS='1'
    foreach ($member in @('assets/worlds/1/world.save','assets/Campaigns/0.6.0/world.save',
        'assets/settings/controls.gamepad','world/row-64.bin','world/deep/row-0.bin')) {
        $zip=Make-Unsafe $member
        Reject $zip 'player-generated state|procedural terrain row'
    }
    Reject $PreviewZip 'Stable installer cannot install a preview package'
    if (Test-Path -LiteralPath $dest) { throw 'Rejected archives changed the library' }
    $result=Invoke-Installer $OldZip
    if ($result.Code -ne 0) { throw 'Clean actual historical install failed' }
    Require-Installed '0.8.20'
    $profile=Join-Path $env:LOCALAPPDATA 'scale-frontier'
    if (Test-Path -LiteralPath $profile) { throw 'Fresh native installation populated the isolated player profile' }
    Write-Host 'PASS: actual fresh Windows installation, isolated profile empty, preview and nested saves rejected'
    $save=Join-Path $profile 'campaigns/0.6.0/worlds/1/world.save'
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($save)) | Out-Null
    [IO.File]::WriteAllText($save,'existing player bytes')
    $hash=(Get-FileHash -LiteralPath $save -Algorithm SHA256).Hash
    [IO.File]::WriteAllText((Join-Path $dest 'installation-marker.txt'),'prior installation')
    $refusal=Invoke-Installer $NewZip
    if ($refusal.Code -eq 0 -or $refusal.Output -notmatch 'requires -Replace') { throw 'Unapproved replacement was not refused' }
    Require-Installed '0.8.20'
    $result=Invoke-Installer $NewZip $true
    if ($result.Code -ne 0) { throw 'Actual replacement install failed' }
    Require-Installed '0.8.21'
    if ((Get-FileHash -LiteralPath $save -Algorithm SHA256).Hash -cne $hash) { throw 'Replacement changed player save bytes' }
    $backups=@(Get-ChildItem -LiteralPath (Join-Path $library 'steamapps/.scale-install-backups') -Directory)
    if ($backups.Count -ne 1 -or -not (Test-Path -LiteralPath (Join-Path $backups[0].FullName 'installation-marker.txt'))) {
        throw 'Previous installation was not preserved'
    }
    Write-Host 'PASS: actual Windows replacement, old installation backup and unchanged player data'
} finally {
    $env:LOCALAPPDATA=$priorLocal
    $env:APPDATA=$priorRoaming
    $env:SCALE_DISABLE_UPDATE_CHECKS=$priorDisable
    Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue
}
