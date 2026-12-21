# Exercises the actual Windows updater without network, an install, or Steam.
$ErrorActionPreference='Stop'
$source=Join-Path (Split-Path -Parent $PSScriptRoot) 'updater/Scale-Updater.ps1'
$root=Join-Path ([IO.Path]::GetTempPath()) ('scale-non-steam-'+[guid]::NewGuid().ToString('N'))
$oldApp=$env:SteamAppId
$oldGame=$env:SteamGameId
$oldDepot=$env:SCALE_STEAM_DEPOT
try {
    [IO.Directory]::CreateDirectory($root) | Out-Null
    . $source -Root $root -SkipUpdate -Force -Delegated | Out-Null
    $name='!Scale-v0.8.25-Windows-x64.zip'
    $prefix='https://github.com/Reblebro/-Scale/releases/download/v0.8.25/'
    foreach($suffix in @($name, $name.Replace('!','%21'))) {
        if (-not (Test-ExactAssetPath ([uri]($prefix+$suffix)) 'v0.8.25' $name)) { throw 'Bang path rejected' }
    }
    if (Test-ExactAssetPath ([uri]($prefix+$name.Replace('!','%2521'))) 'v0.8.25' $name) {
        throw 'Double-encoded bang path accepted'
    }
    $env:SteamAppId='9999'
    $env:SteamGameId='12345678'
    $env:SCALE_STEAM_DEPOT='0'
    $script:releaseRequests=0
    function Invoke-RestMethod {
        param($Uri,$Headers,$TimeoutSec)
        $script:releaseRequests++
        return [pscustomobject]@{tag_name='v0.8.25';draft=$false;prerelease=$false;assets=@()}
    }
    $result=Check-Update
    if ($result -ceq 'steam-managed' -or $script:releaseRequests -lt 1) {
        throw "Steam shortcut did not enter the GitHub check: $result"
    }
    $before=$script:releaseRequests
    foreach($marker in @('steam_appid.txt','steam_api64.dll','libsteam_api.so')) {
        $p=Join-Path $root $marker
        [IO.File]::WriteAllText($p,'test marker')
        try {
            if ((Check-Update) -cne 'steam-managed') { throw "Depot downloaded with marker $marker" }
            if ((Promote-Pending) -cne 'steam-managed') { throw "Depot promoted with marker $marker" }
        } finally { Remove-Item -LiteralPath $p }
    }
    $env:SCALE_STEAM_DEPOT='1'
    if ((Check-Update) -cne 'steam-managed' -or (Promote-Pending) -cne 'steam-managed') {
        throw 'Explicit depot flag was ignored'
    }
    if ($script:releaseRequests -ne $before) { throw 'Steam depot attempted a GitHub request' }
    Write-Output 'PASS: A Steam shortcut checks GitHub metadata, but a depot does not download or promote.'
} finally {
    $env:SteamAppId=$oldApp
    $env:SteamGameId=$oldGame
    $env:SCALE_STEAM_DEPOT=$oldDepot
    if (Test-Path -LiteralPath $root) { Remove-Item -LiteralPath $root -Recurse -Force }
}
