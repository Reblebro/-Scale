# Native Windows upgrade acceptance with actual published release bytes.
# Historical stable cases use the production HttpWebRequest downloader; the
# unpublished preview is injected as a complete verified .part cache, never
# represented as a published GitHub Release.
param(
    [Parameter(Mandatory=$true)][string]$OldZip,
    [Parameter(Mandatory=$true)][string]$OldMetadata,
    [Parameter(Mandatory=$true)][string]$NewZip,
    [Parameter(Mandatory=$true)][string]$NewMetadata,
    [Parameter(Mandatory=$true)][string]$OldTag,
    [Parameter(Mandatory=$true)][string]$NewTag,
    [ValidateSet('shipped','candidate','preview','recovery','shipped-candidate')][string]$Mode='candidate',
    [string]$RecoveryBundle=''
)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$repo=Split-Path -Parent $PSScriptRoot
$oldZip=[IO.Path]::GetFullPath($OldZip)
$newZip=[IO.Path]::GetFullPath($NewZip)
$oldRelease=Get-Content -LiteralPath $OldMetadata -Raw | ConvertFrom-Json
$newRelease=Get-Content -LiteralPath $NewMetadata -Raw | ConvertFrom-Json
$temp=Join-Path ([IO.Path]::GetTempPath()) ('scale-win-history-'+[guid]::NewGuid().ToString('N'))
$priorLocal=$env:LOCALAPPDATA
$priorRoaming=$env:APPDATA
$priorDisable=$env:SCALE_DISABLE_UPDATE_CHECKS
$priorSteamApp=$env:SteamAppId
$priorSteamGame=$env:SteamGameId

function Verify-Archive([string]$zipPath,$metadata,[string]$tag,[bool]$preview) {
    if ($metadata.tag_name -cne $tag -or $metadata.draft -or [bool]$metadata.prerelease -ne $preview) {
        throw "Release metadata/channel mismatch for $tag"
    }
    $assetName="Scale-$tag-Windows-x64.zip"
    if ($Mode -eq 'shipped-candidate' -and $tag -ceq $NewTag -and
        [IO.Path]::GetFileName($zipPath) -ceq "Scale-$tag-Windows-x64-update.zip") {
        $assetName="Scale-$tag-Windows-x64-update.zip"
    }
    $asset=@($metadata.assets | Where-Object { $_.name -ceq $assetName })
    if ($asset.Count -ne 1 -or $asset[0].state -ne 'uploaded') { throw "Missing Windows package for $tag" }
    if ((Get-Item -LiteralPath $zipPath).Length -ne [long]$asset[0].size -or
        ('sha256:'+(Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()) -cne $asset[0].digest) {
        throw "Archive size/SHA256 mismatch for $tag"
    }
    $archive=[IO.Compression.ZipFile]::OpenRead($zipPath)
    try {
        $private=@('world.save','world.save.lock','worlds','campaigns','savegames','saves',
            'profiles','playerdata','player.json','inventory.json','graphics.txt','controls',
            'controls.gamepad','seed.txt','name.txt','.scale-updates')
        foreach ($entry in $archive.Entries) {
            $parts=$entry.FullName.TrimEnd('/').Split('/')
            if ($entry.FullName.StartsWith('/') -or $entry.FullName.Contains('\') -or
                $entry.FullName.Contains(':') -or ($parts | Where-Object { $_ -in @('','.','..') })) {
                throw "Unsafe historical archive path $($entry.FullName)"
            }
            if ($parts | Where-Object { $_ -in $private }) {
                throw "Published/fixture package contains a player world or settings: $($entry.FullName)"
            }
        }
    } finally { $archive.Dispose() }
    return $asset[0]
}
function Assert-Identity([string]$folder,[string]$tag) {
    $exe=Join-Path $folder '!Scale.exe'
    Push-Location $folder
    try {
        $out=& $exe --version 2>&1
        if ($LASTEXITCODE -ne 0 -or (($out | Out-String).Trim()) -cne ('!Scale '+$tag.Substring(1))) {
            throw "Real executable does not report $tag : $out"
        }
        & $exe --check-install
        if ($LASTEXITCODE -ne 0) { throw "Real executable installation check failed for $tag" }
    } finally { Pop-Location }
}
function Assert-Data([string]$directory) {
    foreach ($name in $hashes.Keys) {
        $file=Join-Path $directory $name
        if (-not (Test-Path -LiteralPath $file -PathType Leaf) -or
            (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -cne $hashes[$name]) {
            throw "Missing/modified player data $name in $directory"
        }
    }
}
function Assert-Outcome([string]$actual,[string]$expected) {
    if ($actual -cne $expected) { throw "Expected $expected; actual $actual" }
}
try {
    $oldAsset=Verify-Archive $oldZip $oldRelease $OldTag ($Mode -eq 'preview')
    $newAsset=Verify-Archive $newZip $newRelease $NewTag ($Mode -eq 'preview')
    # A path with spaces and Steam's ordinary directory hierarchy, but no
    # Steam-managed environment: this is the standalone updater's path.
    $root=Join-Path $temp ('steamapps/common/!Scale test '+$(if ($Mode -eq 'recovery') { [string][char]0x00E9 } else { 'ascii' }))
    [IO.Directory]::CreateDirectory($root) | Out-Null
    $env:LOCALAPPDATA=Join-Path $temp 'profile/local'
    $env:APPDATA=Join-Path $temp 'profile/roaming'
    [IO.Directory]::CreateDirectory($env:LOCALAPPDATA) | Out-Null
    [IO.Directory]::CreateDirectory($env:APPDATA) | Out-Null
    $env:SCALE_DISABLE_UPDATE_CHECKS='1'
    Remove-Item Env:SteamAppId,Env:SteamGameId -ErrorAction SilentlyContinue

    [IO.Compression.ZipFile]::ExtractToDirectory($oldZip,$root)
    Assert-Identity $root $OldTag
    $profile=Join-Path $env:LOCALAPPDATA 'scale-frontier'
    if (Test-Path -LiteralPath $profile) { throw 'Installation identity check populated an empty profile' }
    Write-Host "PASS: actual $OldTag package bytes, no bundled saves, real executable installation"
    # The real game world library lives under campaigns/0.6.0/worlds.
    # Sentinels deliberately contain test data, not genuine playable saves;
    # these checks establish byte preservation, not gameplay migration.
    $hashes=[ordered]@{}
    foreach ($name in @('campaigns/0.6.0/worlds/1/world.save',
                       'campaigns/0.6.0/worlds/1/name.txt',
                       'campaigns/0.6.0/worlds/1/seed.txt',
                       'campaigns/0.6.0/worlds/2/world.save',
                       'campaigns/0.6.0/world.save','world.save',
                       'graphics.txt','controls','controls.gamepad')) {
        $file=Join-Path $profile $name
        [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file)) | Out-Null
        [IO.File]::WriteAllBytes($file,[Text.Encoding]::UTF8.GetBytes("Synthetic preservation marker: $name"))
        $hashes[$name]=(Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
    }
    $shipped=Join-Path $root 'updater/Scale-Updater.ps1'
    $updaterPath=Join-Path $repo 'updater/Scale-Updater.ps1'
    if ($Mode -eq 'recovery') {
        $recovery=Join-Path $temp 'owner-recovery'
        [IO.Compression.ZipFile]::ExtractToDirectory([IO.Path]::GetFullPath($RecoveryBundle),$recovery)
        $repair=Join-Path $recovery 'Recover-Continuum.ps1'
        $oldHash=(Get-FileHash -LiteralPath $shipped -Algorithm SHA256).Hash
        $oldExeHash=(Get-FileHash -LiteralPath (Join-Path $root '!Scale.exe') -Algorithm SHA256).Hash
        $payload=Join-Path $recovery 'payload/Scale-Updater.ps1'
        $bytes=[IO.File]::ReadAllBytes($payload)
        [IO.File]::AppendAllText($payload,'# corrupt')
        $refused=$false
        try { & $repair -InstallRoot $root | Out-Null } catch { $refused=$_.Exception.Message -match 'SHA-256 mismatch' }
        if (-not $refused -or (Get-FileHash -LiteralPath $shipped -Algorithm SHA256).Hash -cne $oldHash) {
            throw 'Wrong recovery hash did not safely refuse'
        }
        [IO.File]::WriteAllBytes($payload,$bytes)
        $stateDir=Join-Path $root '.scale-updates'
        [IO.Directory]::CreateDirectory($stateDir) | Out-Null
        $held=[IO.File]::Open((Join-Path $stateDir 'update.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None)
        try {
            $refused=$false
            try { & $repair -InstallRoot $root | Out-Null } catch { $refused=$true }
            if (-not $refused -or (Get-FileHash -LiteralPath $shipped -Algorithm SHA256).Hash -cne $oldHash) {
                throw 'Competing recovery transaction changed root updater'
            }
        } finally { $held.Dispose() }
        & $repair -InstallRoot $root
        Remove-Item -LiteralPath (Join-Path $root 'Play-!Scale.cmd') -Force
        & $repair -InstallRoot $root
        if (-not (Test-Path -LiteralPath (Join-Path $root 'Play-!Scale.cmd') -PathType Leaf)) {
            throw 'Missing launcher was not recovered'
        }
        if ((Get-FileHash -LiteralPath ($shipped+'.continuum-original') -Algorithm SHA256).Hash -cne $oldHash -or
            (Get-FileHash -LiteralPath (Join-Path $root '!Scale.exe') -Algorithm SHA256).Hash -cne $oldExeHash) {
            throw 'Recovery failed to preserve original updater or original game'
        }
        Assert-Data $profile
        $updaterPath=$shipped
        Write-Host 'PASS: owner-invoked recovery, corrupt payload refusal, exclusive lock, idempotence, original executable and saves preserved'
    } elseif ($Mode -in @('shipped','shipped-candidate')) {
        if (-not (Test-Path -LiteralPath $shipped -PathType Leaf)) {
            throw "Published $OldTag lacks its original Windows updater"
        }
        $updaterPath=$shipped
        Write-Host "Testing the original shipped $OldTag updater"
    } else {
        Write-Host "Testing corrected candidate updater against installed $OldTag (shipped updater present: $(Test-Path -LiteralPath $shipped -PathType Leaf))"
    }
    . $updaterPath -Root $root -SkipUpdate -Force -Delegated | Out-Null
    [IO.Directory]::CreateDirectory($State) | Out-Null

    # Deterministic metadata; stable package transfer is real HTTPS. We pin
    # the historical release, so a newer public release cannot change the test.
    $script:MetadataFixture=$newRelease
    function Invoke-RestMethod {
        param($Uri,$Headers,$TimeoutSec)
        if ([string]$Uri -notin @($Api,'https://api.github.com/repos/Reblebro/-Scale/releases?per_page=100')) {
            throw "Unexpected GitHub API $Uri"
        }
        return $script:MetadataFixture
    }
    $lockStream=[IO.File]::Open((Join-Path $State 'update.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None)
    try { Assert-Outcome (Check-Update) 'already-checking' }
    finally { $lockStream.Dispose() }
    $part=Join-Path $State "download-$NewTag.part"
    if ($Mode -eq 'preview') {
        $manifest=Join-Path $root 'scale-update.json'
        $oldInfo=Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
        $oldInfo | Add-Member -NotePropertyName channel -NotePropertyValue stable -Force
        [IO.File]::WriteAllText($manifest,($oldInfo | ConvertTo-Json -Compress))
        Assert-Outcome (Check-Update) 'no-stable-release'
        if (Test-Path -LiteralPath (Join-Path $State 'pending.txt')) { throw 'Stable staged preview fixture' }
        $oldInfo.channel='preview'
        [IO.File]::WriteAllText($manifest,($oldInfo | ConvertTo-Json -Compress))
        # A full-length but corrupted .part must fail before extraction.
        Copy-Item -LiteralPath $newZip -Destination $part
        $stream=[IO.File]::Open($part,[IO.FileMode]::Open,[IO.FileAccess]::ReadWrite)
        try {
            $first=$stream.ReadByte()
            $stream.Position=0
            $stream.WriteByte([byte]($first -bxor 255))
        } finally { $stream.Dispose() }
        Assert-Outcome (Check-Update) 'update-failed'
        if ((Test-Path -LiteralPath $part) -or (Test-Path -LiteralPath (Join-Path $State 'pending.txt'))) {
            throw 'Bad digest was not discarded before staging'
        }
        Assert-Data $profile
        Copy-Item -LiteralPath $newZip -Destination $part
        Write-Host 'PASS: stable refuses preview fixture and corrupted cached SHA256 is discarded'
    } elseif ($Mode -eq 'shipped-candidate') {
        # Exact unpublished stable candidate bytes; do not contact its nonexistent release URL.
        Copy-Item -LiteralPath $newZip -Destination $part
        Write-Host 'Using verified full candidate cache; live HTTPS transfer not tested in this mode'
    } else {
        # Start with a real prefix of the published ZIP, then allow the
        # production downloader to resume it (or handle a server returning 200).
        $stream=[IO.File]::OpenRead($newZip)
        $prefix=New-Object byte[] 1048576
        try {
            $count=$stream.Read($prefix,0,$prefix.Length)
            if ($count -ne $prefix.Length) { throw 'Historical ZIP unexpectedly small' }
        } finally { $stream.Dispose() }
        [IO.File]::WriteAllBytes($part,$prefix)
    }
    Assert-Outcome (Check-Update) "staged $NewTag"
    Assert-Data $profile
    if ((Current-Game).Directory -ne $root) { throw 'Staging changed active game' }
    $staged=Join-Path $Versions $NewTag
    $origin=Get-Content -LiteralPath (Join-Path $staged '.scale-asset-origin.json') -Raw | ConvertFrom-Json
    if ($origin.tag -cne $NewTag -or $origin.sha256 -cne ([string]$newAsset.digest).Substring(7)) {
        throw 'Staged version lost exact verified asset provenance'
    }
    $lockStream=[IO.File]::Open((Join-Path $State 'update.lock'),[IO.FileMode]::Open,[IO.FileAccess]::Write,[IO.FileShare]::None)
    try { Assert-Outcome (Promote-Pending) 'update-in-progress' }
    finally { $lockStream.Dispose() }
    Assert-Outcome (Promote-Pending) "activated $NewTag"
    $active=Current-Game
    if ($active.Version.ToString(3) -cne $NewTag.Substring(1)) { throw 'Wrong version activated' }
    Assert-Identity $active.Directory $NewTag
    Assert-Data $profile
    Assert-Data (Join-Path $env:LOCALAPPDATA "scale-frontier-update-backups/$NewTag")
    # Simulate a failed fresh startup by calling the real rollback handler;
    # the genuine staged executable itself is not damaged.
    Recover-From-FailedStartup $active.Directory
    if ((Current-Game).Directory -ne $root) { throw 'Rollback did not restore old root' }
    Assert-Identity $root $OldTag
    Assert-Data $profile
    Assert-Outcome (Check-Update) 'blocked-release'
    Write-Host 'PASS: real executable activation, all sentinel saves/settings, snapshot and rollback quarantine'
    # Clear ONLY the isolated test quarantine to exercise a second healthy
    # activation. Production never clears a failed user's tag automatically.
    Remove-Item -LiteralPath (Join-Path $State 'blocked.txt') -Force
    Assert-Outcome (Check-Update) "staged $NewTag"
    if ($Mode -eq 'preview') {
        # The actual historical Windows executable starts PowerShell and
        # waits as a bootstrap process. Use a test-only wrapper to ask its
        # production launcher for --version instead of opening a GUI.
        # The real update functions, process ancestry and mutex are unchanged.
        $wrapper=Join-Path $root 'updater/Scale-Updater.ps1'
        $real=Join-Path $root 'updater/Scale-Acceptance-Real.ps1'
        Copy-Item -LiteralPath $updaterPath -Destination $real -Force
        $wrapperCode=@'
param([string]$Root,[switch]$Launch)
$ErrorActionPreference='Stop'
if (-not $Launch) { exit 92 }
[IO.File]::WriteAllText((Join-Path $Root 'qa-bootstrap-ready.txt'),'ready')
$deadline=[DateTime]::UtcNow.AddSeconds(25)
while (-not (Test-Path -LiteralPath (Join-Path $Root 'qa-bootstrap-go.txt'))) {
    if ([DateTime]::UtcNow -gt $deadline) { exit 93 }
    Start-Sleep -Milliseconds 50
}
# Disable discovery only; staging is complete, and promotion must run.
$env:SCALE_DISABLE_UPDATE_CHECKS='1'
$actual=Join-Path $PSScriptRoot 'Scale-Acceptance-Real.ps1'
$result=& $actual -Root $Root -Launch -Delegated -GameArguments '--version' 2>&1
$code=$LASTEXITCODE
[IO.File]::WriteAllText((Join-Path $Root 'qa-bootstrap-result.txt'),($result | Out-String))
exit $code
'@
        [IO.File]::WriteAllText($wrapper,$wrapperCode)
        $direct=[Diagnostics.Process]::new()
        $direct.StartInfo.FileName=Join-Path $root '!Scale.exe'
        $direct.StartInfo.WorkingDirectory=$root
        $direct.StartInfo.UseShellExecute=$false
        $direct.StartInfo.CreateNoWindow=$true
        $previousDisable=$env:SCALE_DISABLE_UPDATE_CHECKS
        try {
            Remove-Item Env:SCALE_DISABLE_UPDATE_CHECKS -ErrorAction SilentlyContinue
            if (-not $direct.Start()) { throw 'Could not start actual historical executable directly' }
            $null=$direct.Handle
        } finally { $env:SCALE_DISABLE_UPDATE_CHECKS=$previousDisable }
        try {
            $deadline=[DateTime]::UtcNow.AddSeconds(15)
            $ready=Join-Path $root 'qa-bootstrap-ready.txt'
            while (-not (Test-Path -LiteralPath $ready -PathType Leaf)) {
                if ($direct.HasExited -or [DateTime]::UtcNow -gt $deadline) { throw 'Direct executable did not delegate to launcher' }
                Start-Sleep -Milliseconds 50
            }
            # From an unrelated process the same executable is not exempt.
            Assert-Outcome (Promote-Pending) 'game-running'
            Assert-Data $profile
            [IO.File]::WriteAllText((Join-Path $root 'qa-bootstrap-go.txt'),'go')
            if (-not $direct.WaitForExit(60000)) { throw 'Direct-launch update did not complete' }
            if ($direct.ExitCode -ne 0) { throw "Direct executable launcher failed: $($direct.ExitCode)" }
            $identity=Get-Content -LiteralPath (Join-Path $root 'qa-bootstrap-result.txt') -Raw
            if (-not (@($identity -split "\r?\n" | ForEach-Object { $_.Trim() }) -ccontains ('!Scale '+$NewTag.Substring(1)))) {
                throw "Direct launch did not run activated version: $identity"
            }
            if ((Current-Game).Version.ToString(3) -cne $NewTag.Substring(1)) { throw 'Direct-launch bootstrap failed to promote' }
            if (Test-Path -LiteralPath (Join-Path $State 'startup-check.txt')) { throw 'Direct launch did not confirm startup' }
            Write-Host 'PASS: actual Windows double-click bootstrap promotes; unrelated game process blocks promotion'
        } finally {
            if (-not $direct.HasExited) { try { $direct.Kill(); $null=$direct.WaitForExit(5000) } catch {} }
            $direct.Dispose()
        }
    } else {
        Assert-Outcome (Promote-Pending) "activated $NewTag"
    }
    $out=& powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $updaterPath -Root $root -Launch -SkipUpdate -GameArguments '--version' 2>&1
    $exit=$LASTEXITCODE
    $out | ForEach-Object { Write-Host $_ }
    if ($exit -ne 0 -or -not (@($out | ForEach-Object { ([string]$_).Trim() }) -ccontains ('!Scale '+$NewTag.Substring(1)))) {
        throw "Real launcher failed to execute the active version (exit $exit)"
    }
    if (Test-Path -LiteralPath (Join-Path $State 'startup-check.txt')) { throw 'Healthy launch did not disarm rollback' }
    Assert-Data $profile
    if ($Mode -eq 'recovery') {
        $fixed=Join-Path (Current-Game).Directory 'updater/Scale-Updater.ps1'
        $legacy=$fixed+'.continuum-original'
        if (-not (Test-Path -LiteralPath $legacy) -or
            -not ([IO.File]::ReadAllText($fixed)).Contains('# Continuum-Recovery-Protocol: 1')) {
            throw 'Stable upgrade reintroduced historical updater defect'
        }
        Assert-Outcome (Check-Update) 'up-to-date'
        & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $shipped -Root $root -Force -MenuCheck
        if ($LASTEXITCODE -ne 0) { throw 'Subsequent normal check failed' }
        $status=([IO.File]::ReadAllText((Join-Path $State 'status.txt'))).Trim()
        if ($status -cne 'up-to-date') { throw "Unexpected live stable check status $status" }
        Assert-Data $profile
        Write-Host 'PASS: repaired root and installed stable retain corrected updater; subsequent real GitHub menu check up-to-date'
    }
    if ($Mode -eq 'shipped-candidate') {
        # The old updater proved that installed players can reach this
        # candidate. Now exercise the updater that is actually inside it.
        $candidateDirectory=(Current-Game).Directory
        $candidateUpdater=Join-Path $candidateDirectory 'updater/Scale-Updater.ps1'
        . $candidateUpdater -Root $root -SkipUpdate -Delegated | Out-Null
        $baseManifest=Join-Path $root 'scale-update.json'
        $activeManifest=Join-Path $candidateDirectory 'scale-update.json'
        $baseBytes=[IO.File]::ReadAllBytes($baseManifest)
        $activeBytes=[IO.File]::ReadAllBytes($activeManifest)
        try {
            [IO.File]::WriteAllText($baseManifest,('{"schema":1,"version":"'+$OldTag+'","channel":"stable"}'))
            [IO.File]::WriteAllText($activeManifest,('{"schema":1,"version":"'+$NewTag+'","channel":"preview"}'))
            Assert-Outcome (Update-Channel) 'stable'
            $priorFixture=$script:MetadataFixture
            $priorForce=$Force
            try {
                $script:MetadataFixture=[pscustomobject]@{draft=$false;prerelease=$true;tag_name='v9.9.9-preview';assets=@()}
                Remove-Item -LiteralPath (Join-Path $State 'last-check.txt') -Force -ErrorAction SilentlyContinue
                $Force=$true
                Assert-Outcome (Check-Update) 'no-stable-release'
                Assert-Outcome ([IO.File]::ReadAllText((Join-Path $State 'status.txt')).Trim()) 'no-stable-release'
                if (Test-Path -LiteralPath (Join-Path $State 'pending.txt')) { throw 'Rejected preview was staged' }
                $Force=$false
                Assert-Outcome (Check-Update) 'check-cached'
                Write-Host 'PASS: Windows stable preview rejection is visible and briefly cached'
            } finally {
                $script:MetadataFixture=$priorFixture
                $Force=$priorForce
            }
            [IO.File]::WriteAllText($baseManifest,('{"schema":1,"version":"'+$OldTag+'"}'))
            Assert-Outcome (Update-Channel) 'preview'
        } finally {
            [IO.File]::WriteAllBytes($baseManifest,$baseBytes)
            [IO.File]::WriteAllBytes($activeManifest,$activeBytes)
        }
        # Run the shipped candidate launcher without skipping updates.
        # If it starts a checker before the first launch is confirmed, model
        # that checker holding the real update lock until the game exits.
        $receiptFile=Join-Path $State 'startup-check.txt'
        [IO.File]::WriteAllText($receiptFile,"$NewTag`n")
        $priorCheck=$env:SCALE_DISABLE_UPDATE_CHECKS
        $startupRace=[pscustomobject]@{ Lock=$null; Started=$false }
        try {
            Remove-Item Env:SCALE_DISABLE_UPDATE_CHECKS -ErrorAction SilentlyContinue
            $code=& {
                function Start-Process {
                    param($FilePath,$ArgumentList,$WindowStyle)
                    if ($FilePath -cne 'powershell.exe' -or '-BackgroundCheck' -cnotin $ArgumentList) {
                        throw "Unexpected test subprocess: $FilePath"
                    }
                    $startupRace.Started=$true
                    $startupRace.Lock=[IO.File]::Open((Join-Path $State 'update.lock'),
                        [IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None)
                }
                # An unknown argument makes the real game fail before opening
                # a window or save. Keep its diagnostic separate from the code.
                & $candidateUpdater -Root $root -Launch -Delegated -GameArguments '--qa-invalid-first-start' 2>&1 |
                    ForEach-Object { Write-Host $_ }
                $LASTEXITCODE
            }
        } finally {
            $env:SCALE_DISABLE_UPDATE_CHECKS=$priorCheck
            if ($startupRace.Lock) { $startupRace.Lock.Dispose() }
        }
        if ($code -eq 0 -or $startupRace.Started) { throw 'First Windows launch raced its own background updater' }
        if (Test-Path -LiteralPath $receiptFile) { throw 'Failed startup receipt was not cleared after rollback' }
        Assert-Outcome (Current-Game).Directory $root
        Assert-Outcome ([IO.File]::ReadAllText((Join-Path $State 'blocked.txt')).Trim()) $NewTag
        Write-Host 'PASS: Windows first launch rolls back without racing its own background fetch'
        $staleMarker=Join-Path $State 'pending.txt'
        [IO.File]::WriteAllText($staleMarker,"$NewTag`n")
        $answer=& powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $candidateUpdater -Root $root -Launch -Delegated -GameArguments '--version' 2>&1
        $code=$LASTEXITCODE
        if ($code -ne 0 -or -not (@($answer | ForEach-Object { ([string]$_).Trim() }) -ccontains ('!Scale '+$OldTag.Substring(1)))) {
            throw "Candidate launcher selected a quarantined build after rollback: $answer"
        }
        if (Test-Path -LiteralPath $staleMarker) { throw 'Blocked pending marker was not cleared on launch' }
        Assert-Outcome ([IO.File]::ReadAllText((Join-Path $State 'status.txt')).Trim()) 'blocked-release'
        Assert-Data $profile
        Assert-Data (Join-Path $env:LOCALAPPDATA "scale-frontier-update-backups/$NewTag")
        Write-Host 'PASS: selected Windows channel stays explicit; a rolled-back build cannot reactivate on the real launcher'
    }
    Write-Host "PASS: $Mode $OldTag -> $NewTag, production staging, actual launcher identity and healthy startup receipt"
 } catch {
    # The updater intentionally returns a short status to the player. Retain
    # its precise diagnostic before deleting the isolated test installation.
    $diagnostic=Join-Path $root '.scale-updates/update.log'
    if (Test-Path -LiteralPath $diagnostic -PathType Leaf) {
        Write-Host '--- updater transaction log ---'
        Get-Content -LiteralPath $diagnostic -Tail 80 | ForEach-Object { Write-Host $_ }
    }
    Write-Host ('--- acceptance exception --- '+$_.Exception.ToString())
    throw
} finally {
    $env:LOCALAPPDATA=$priorLocal
    $env:APPDATA=$priorRoaming
    $env:SCALE_DISABLE_UPDATE_CHECKS=$priorDisable
    $env:SteamAppId=$priorSteamApp
    $env:SteamGameId=$priorSteamGame
    Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue
}
