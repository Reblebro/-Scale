# Actual production extraction and backup routines; isolated temporary profile.
$ErrorActionPreference='Stop'
$prior=$env:LOCALAPPDATA
$temp=Join-Path ([IO.Path]::GetTempPath()) ('Scale wardrobe '+[guid]::NewGuid().ToString('N'))
try {
    $root=Join-Path $temp 'game'
    $up=Join-Path $root 'updater'
    [IO.Directory]::CreateDirectory($up) | Out-Null
    $script=Join-Path $up 'Scale-Updater.ps1'
    Copy-Item -LiteralPath (Join-Path (Split-Path -Parent $PSScriptRoot) 'updater/Scale-Updater.ps1') -Destination $script
    $env:LOCALAPPDATA=Join-Path $temp 'profile'
    . $script -Root $root -SkipUpdate -Delegated | Out-Null
    $i=0
    foreach($name in @('assets/character.wardrobe','assets/backup/CHARACTER.WARDROBE.TMP','assets/backup/CHARACTER.WARDROBE.LOCK')){
        $zipPath=Join-Path $temp ("unsafe-"+(++$i)+".zip")
        $zip=[IO.Compression.ZipFile]::Open($zipPath,[IO.Compression.ZipArchiveMode]::Create)
        try { $zip.CreateEntry($name) | Out-Null } finally { $zip.Dispose() }
        $dest=Join-Path $temp ("extract-"+$i)
        $refused=$false
        try { Extract-Checked $zipPath $dest | Out-Null }
        catch {
            if ($_.Exception.Message -notmatch 'player-generated state') { throw }
            $refused=$true
        }
        if(-not $refused -or (Test-Path -LiteralPath $dest)){throw 'Private wardrobe was not rejected before extraction'}
    }
    $profile=Join-Path $env:LOCALAPPDATA 'scale-frontier/campaigns/0.6.0'
    [IO.Directory]::CreateDirectory($profile) | Out-Null
    $wardrobe=Join-Path $profile 'character.wardrobe'
    [IO.File]::WriteAllText($wardrobe,'wardrobe1 3 3 1 1')
    $before=(Get-FileHash -LiteralPath $wardrobe -Algorithm SHA256).Hash
    Snapshot-Saves 'v0.8.26'
    $backup=Join-Path $env:LOCALAPPDATA 'scale-frontier-update-backups/v0.8.26/campaigns/0.6.0/character.wardrobe'
    if((Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash -cne $before -or
       (Get-FileHash -LiteralPath $wardrobe -Algorithm SHA256).Hash -cne $before){throw 'Wardrobe backup mismatch'}
    Write-Host 'PASS: Windows native private wardrobe rejection and intact profile snapshot'
} finally {
    $env:LOCALAPPDATA=$prior
    Remove-Item -LiteralPath $temp -Force -Recurse -ErrorAction SilentlyContinue
}
