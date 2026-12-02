# !Scale stable Windows launcher/updater, PowerShell 5.1+. No extra runtime.
# No in-place game overwrite. A validated version becomes active via current.txt.
# Continuum-Recovery-Protocol: 1
param(
    [string]$Root = '',
    [switch]$Launch,
    [switch]$Force,
    [switch]$SkipUpdate,
    [switch]$Delegated,
    [switch]$BackgroundCheck,
    [switch]$MenuCheck,
    [switch]$Rollback,
    [Parameter(ValueFromRemainingArguments=$true)][string[]]$GameArguments
)
$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
# Resolve after parameter binding; Windows PowerShell 5.1 can leave
# $PSScriptRoot empty during evaluation of a param default.
if ([string]::IsNullOrWhiteSpace($Root)) {
    $scriptFile = $PSCommandPath
    if ([string]::IsNullOrWhiteSpace($scriptFile)) { $scriptFile = $MyInvocation.MyCommand.Path }
    if ([string]::IsNullOrWhiteSpace($scriptFile)) { throw 'Cannot locate updater script; supply -Root' }
    $Root = [IO.Path]::GetDirectoryName([IO.Path]::GetDirectoryName($scriptFile))
    $folder = [IO.DirectoryInfo]::new($Root)
    if ($folder.Name -match '^v\d+\.\d+\.\d+
$State = Join-Path $Root '.scale-updates'
$Versions = Join-Path $State 'versions'
$Pointer = Join-Path $State 'current.txt'
$UpdaterSourcePath = [IO.Path]::GetFullPath($PSCommandPath)
$Api = 'https://api.github.com/repos/Reblebro/-Scale/releases/latest'
$PreviewApi = 'https://api.github.com/repos/Reblebro/-Scale/releases?per_page=100'

function Parse-Version([string]$s) {
    if ($s -notmatch '^v?(\d+)\.(\d+)\.(\d+)$') { throw "Invalid version: $s" }
    return [version]::new([int]$Matches[1], [int]$Matches[2], [int]$Matches[3])
}
function Game-Exe([string]$folder) { return (Join-Path $folder '!Scale.exe') }
function Current-Game {
    $existing = $Root
    # The root installation may itself be a newer stable release.
    $ver = [version]::new(0,7,0)
    $rootManifest = Join-Path $Root 'scale-update.json'
    if (Test-Path -LiteralPath $rootManifest -PathType Leaf) {
        try {
            $meta = Get-Content -LiteralPath $rootManifest -Raw | ConvertFrom-Json
            if ($meta.version -match '^v\d+\.\d+\.\d+$') { $ver = Parse-Version ([string]$meta.version) }
        } catch { try { Log-Update 'Ignored invalid root version metadata' } catch { } }
    }
    if (Test-Path -LiteralPath $Pointer -PathType Leaf) {
        try {
            $tag = ([IO.File]::ReadAllText($Pointer)).Trim()
            if ($tag -match '^v\d+\.\d+\.\d+$') {
                $candidate = Join-Path $Versions $tag
                if (Test-Path -LiteralPath (Game-Exe $candidate) -PathType Leaf) {
                    $candidateVersion = Parse-Version $tag
                    if ($candidateVersion -gt $ver) {
                        $existing = $candidate
                        $ver = $candidateVersion
                    }
                }
            }
        } catch { try { Log-Update 'Ignored invalid current-version pointer' } catch { } }
    }
    return @{ Directory=$existing; Version=$ver }
}
function Update-Channel {
    $active=Current-Game
    foreach ($folder in @($Root,$active.Directory)) {
        $manifest=Join-Path $folder 'scale-update.json'
        if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) { continue }
        try {
            $metadata=Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
            if ($metadata.schema -eq 1 -and $metadata.channel -ceq 'preview') { return 'preview' }
        } catch { }
    }
    return 'stable'
}
function Log-Update([string]$message) {
    [IO.Directory]::CreateDirectory($State) | Out-Null
    $file = Join-Path $State 'update.log'
    if ((Test-Path -LiteralPath $file) -and (Get-Item -LiteralPath $file).Length -gt 64000) {
        [IO.File]::WriteAllText($file, "[log truncated]`n")
    }
    [IO.File]::AppendAllText($file, "$(Get-Date -Format s) $message`n")
}
# Windows PowerShell 5.1 may coerce $null to an empty path in File.Replace.
# Always supply a real, unique backup path. Retain it if replacement fails;
# a successful replacement is atomic and its disposable backup is removed.
function Replace-StateFile([string]$source,[string]$destination) {
    $backup=$destination+'.atomic-'+[guid]::NewGuid().ToString('N')+'.bak'
    [IO.File]::Replace($source,$destination,$backup)
    Remove-Item -LiteralPath $backup -Force -ErrorAction SilentlyContinue
}
function Set-UpdateStatus([string]$message) {
    if ($message -cnotmatch '^[a-z0-9 .-]{1,80}$') { return }
    try {
        [IO.Directory]::CreateDirectory($State) | Out-Null
        $target = Join-Path $State 'status.txt'
        $temp = Join-Path $State ('status-' + [guid]::NewGuid().ToString('N') + '.tmp')
        [IO.File]::WriteAllText($temp,"$message`n")
        if (Test-Path -LiteralPath $target) { Replace-StateFile $temp $target }
        else { [IO.File]::Move($temp,$target) }
    } catch { }
}

# Persist exponential retry cooldown across launches. This keeps offline
# laptops and GitHub rate limits from triggering a new request every menu visit.
function Get-Retry-State {
    $file = Join-Path $State 'retry-state.json'
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { return $null }
    try { return Get-Content -LiteralPath $file -Raw | ConvertFrom-Json }
    catch { return $null }
}
function Clear-Retry-State {
    $file = Join-Path $State 'retry-state.json'
    if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file -Force -ErrorAction SilentlyContinue }
}
function Register-UpdateFailure($failure) {
    try {
        $prior = Get-Retry-State
        $count = [Math]::Min(12, 1 + $(if ($prior) { [int]$prior.count } else { 0 }))
        $delay = [Math]::Min(1800, 30 * [Math]::Pow(2, $count - 1))
        $now = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
        if ($failure -and $failure.Response -and $failure.Response.Headers) {
            $retryAfter = [string]$failure.Response.Headers['Retry-After']
            [double]$seconds = 0
            if ([double]::TryParse($retryAfter,[ref]$seconds)) {
                $delay = [Math]::Max($delay,[Math]::Min(86400,[Math]::Max(0,$seconds)))
            }
            $resetText = [string]$failure.Response.Headers['X-RateLimit-Reset']
            [double]$reset = 0
            if ([double]::TryParse($resetText,[ref]$reset)) {
                $delay = [Math]::Max($delay,[Math]::Min(86400,[Math]::Max(0,$reset - $now)))
            }
        }
        $record = @{ count=$count; until=($now + $delay) } | ConvertTo-Json -Compress
        $temp = Join-Path $State ('retry-' + [guid]::NewGuid().ToString('N') + '.tmp')
        [IO.File]::WriteAllText($temp,$record)
        if (Test-Path -LiteralPath (Join-Path $State 'retry-state.json')) {
            Replace-StateFile $temp (Join-Path $State 'retry-state.json')
        } else { [IO.File]::Move($temp,(Join-Path $State 'retry-state.json')) }
    } catch { try { Log-Update "Could not persist retry state: $($_.Exception.Message)" } catch { } }
}

function Download-UpdatePackage([uri]$link, [string]$file, [long]$expectedSize, [string]$expectedDigest) {
    # A stable .part file supports resuming after power or network interruptions.
    # Only the full SHA-256 verified package is ever extracted.
    for ($attempt=0; $attempt -lt 3; $attempt++) {
        try {
            [long]$offset = if (Test-Path -LiteralPath $file -PathType Leaf) {
                (Get-Item -LiteralPath $file).Length
            } else { 0 }
            if ($offset -gt $expectedSize) {
                Remove-Item -LiteralPath $file -Force
                $offset = 0
            }
            if ($offset -lt $expectedSize) {
                $request = [Net.HttpWebRequest]::Create($link)
                $request.Timeout = 30000
                $request.ReadWriteTimeout = 30000
                $request.UserAgent = 'Scale-Standalone-Updater/1.1'
                if ($offset -gt 0) { $request.AddRange($offset) }
                $response = $null
                $incoming = $null
                $output = $null
                try {
                    $response = [Net.HttpWebResponse]$request.GetResponse()
                    if ($response.ResponseUri.Scheme -ne 'https') { throw 'Insecure update redirect' }
                    if ($offset -gt 0 -and [int]$response.StatusCode -eq 206) {
                        $range = [string]$response.Headers['Content-Range']
                        if ($range -cnotmatch '^bytes ([0-9]+)-([0-9]+)/([0-9]+)$' -or
                            [long]$Matches[1] -ne $offset -or [long]$Matches[3] -ne $expectedSize -or
                            [long]$Matches[2] -ne ($expectedSize - 1)) { throw 'Invalid resumed download range' }
                        $mode = [IO.FileMode]::Append
                    } elseif ([int]$response.StatusCode -eq 200) {
                        $offset = 0
                        $mode = [IO.FileMode]::Create
                    } else { throw "Unexpected update status $([int]$response.StatusCode)" }
                    [long]$remaining = $expectedSize - $offset
                    if ($response.ContentLength -ge 0 -and $response.ContentLength -ne $remaining) {
                        throw 'Incorrect update response length'
                    }
                    $incoming = $response.GetResponseStream()
                    $output = [IO.File]::Open($file,$mode,[IO.FileAccess]::Write,[IO.FileShare]::None)
                    $buffer = New-Object byte[] 1048576
                    $started = [DateTimeOffset]::UtcNow
                    while ($remaining -gt 0) {
                        if (([DateTimeOffset]::UtcNow - $started).TotalSeconds -gt 600) { throw 'Update download timed out' }
                        $requested = [int][Math]::Min($buffer.Length, $remaining)
                        $count = $incoming.Read($buffer,0,$requested)
                        if ($count -le 0) { break }
                        $output.Write($buffer,0,$count)
                        $remaining -= $count
                    }
                    $output.Flush($true)
                    if ($remaining -gt 0) { throw 'Update download interrupted' }
                } finally {
                    if ($output) { $output.Dispose() }
                    if ($incoming) { $incoming.Dispose() }
                    if ($response) { $response.Dispose() }
                }
            }
            if (-not (Test-Path -LiteralPath $file -PathType Leaf) -or
                (Get-Item -LiteralPath $file).Length -ne $expectedSize) { throw 'Incomplete download' }
            $actual = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($actual -ne $expectedDigest) {
                Remove-Item -LiteralPath $file -Force
                throw 'Update SHA-256 mismatch; removed corrupt cache'
            }
            return
        } catch {
            if ($attempt -eq 2 -or $_.Exception.Message -match 'SHA-256 mismatch|Insecure update redirect|Invalid resumed download range') {
                throw
            }
            Start-Sleep -Milliseconds (250 * ($attempt + 1))
        }
    }
}

function Extract-Checked([string]$zipPath, [string]$target) {
    $zip = [IO.Compression.ZipFile]::OpenRead($zipPath)
    try {
        if ($zip.Entries.Count -gt 2000) { throw 'Too many files in update ZIP' }
        [long]$total = 0
        $seen = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
        foreach ($e in $zip.Entries) {
            $name = $e.FullName
            $segments = $name.TrimEnd('/').Split('/')
            if ($name.StartsWith('/') -or $name.Contains('\') -or $name.Contains(':') -or
                ($segments | Where-Object { $_ -eq '..' -or $_ -eq '.' -or $_ -eq '' -or $_.EndsWith('.') -or $_.EndsWith(' ') })) {
                throw "Unsafe archive path: $name"
            }
            # No personal worlds, inventory, settings, or controller profiles
            # may be smuggled into an otherwise legal assets/ subdirectory.
            $privateNames=@('world.save','world.save.lock','worlds','campaigns',
                'savegames','saves','profiles','playerdata','player.json',
                'inventory.json','graphics.txt','controls','controls.gamepad',
                'seed.txt','name.txt','.scale-updates')
            if ($segments.Count -gt 1) {
                foreach ($part in $segments[1..($segments.Count-1)]) {
                    if ($part -in $privateNames) {
                        throw "Release contains player-generated state: $name"
                    }
                }
            }
            $first = $segments[0]
            if ($first -eq 'world' -and $segments.Count -gt 1) {
                if ($segments.Count -ne 2 -or $segments[1] -notmatch '^row-(-?[0-9]+)[.]bin') {
                    throw "Release world/ may only contain procedural terrain rows: $name"
                }
                $rowIndex=[int]$Matches[1]
                if ($rowIndex -lt -64 -or $rowIndex -ge 64 -or
                    $segments[1] -cne ('row-' + $rowIndex + '.bin')) {
                    throw "Invalid procedural terrain row in release: $name"
                }
            }
            $allowRoot = @('!Scale.exe','scale-frontier','SDL2.dll','SDL2-LICENSE.txt','README.txt','README.md','scale-update.json','Play-!Scale.sh','Play-!Scale.cmd','UPDATER-README.txt','Start Here.txt','Recover-!Scale.cmd')
            if (($first -notin @('world','assets','updater')) -and ($segments.Count -ne 1 -or $first -notin $allowRoot)) {
                throw "Unexpected archive file: $name"
            }
            if (-not $seen.Add($name.TrimEnd('/'))) { throw "Duplicate archive path: $name" }
            $type = ($e.ExternalAttributes -shr 16) -band 0xF000
            if ($type -notin @(0,0x8000,0x4000)) { throw "Unsupported ZIP entry: $name" }
            $total += $e.Length
            if ($total -gt 4000000000L) { throw 'Extracted update too large' }
        }
        foreach ($e in $zip.Entries) {
            $name = $e.FullName
            $path = Join-Path $target ($name.Replace('/', [IO.Path]::DirectorySeparatorChar))
            if ($name.EndsWith('/')) {
                [IO.Directory]::CreateDirectory($path) | Out-Null
            } else {
                [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path)) | Out-Null
                $source = $e.Open()
                $dest = [IO.File]::Open($path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
                try { $source.CopyTo($dest) }
                finally { $dest.Dispose(); $source.Dispose() }
            }
        }
    } finally { $zip.Dispose() }
    $manifest = Join-Path $target 'scale-update.json'
    if (Test-Path -LiteralPath $manifest) {
        $info = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
        if ($info.schema -ne 1 -or $info.world -notin @('inherit','bundled')) { throw 'Bad update manifest' }
        return $info
    }
    return [pscustomobject]@{ schema=1; world='bundled' }
}
function Inherit-World([string]$old, [string]$new) {
    $source = Join-Path $old 'world'
    $target = Join-Path $new 'world'
    if ((Test-Path -LiteralPath $target) -or -not (Test-Path -LiteralPath $source -PathType Container)) {
        throw 'Cannot inherit world data'
    }
    [IO.Directory]::CreateDirectory($target) | Out-Null
    for ($i=-64; $i -lt 64; $i++) {
        $oldFile = Join-Path $source "row-$i.bin"
        $newFile = Join-Path $target "row-$i.bin"
        if (-not (Test-Path -LiteralPath $oldFile -PathType Leaf) -or (Get-Item -LiteralPath $oldFile).Length -ne 8388608) {
            throw "Missing previous terrain row $i"
        }
        try { New-Item -ItemType HardLink -Path $newFile -Target $oldFile -ErrorAction Stop | Out-Null }
        catch { Copy-Item -LiteralPath $oldFile -Destination $newFile }
    }
}
function Snapshot-Saves([string]$tag) {
    if (-not $env:LOCALAPPDATA) { return }
    $source = Join-Path $env:LOCALAPPDATA 'scale-frontier'
    if (-not (Test-Path -LiteralPath $source -PathType Container)) { return }
    $parent = Join-Path $env:LOCALAPPDATA 'scale-frontier-update-backups'
    $destination = Join-Path $parent $tag
    if (Test-Path -LiteralPath $destination) { return }
    [IO.Directory]::CreateDirectory($parent) | Out-Null
    $temporary = Join-Path $parent ('snapshot-' + [guid]::NewGuid().ToString('N'))
    [IO.Directory]::CreateDirectory($temporary) | Out-Null
    try {
        [long]$total = 0
        [int]$count = 0
        # -Recurse does not intentionally follow junctions; explicitly skip them.
        $files = @(Get-ChildItem -LiteralPath $source -File -Recurse -Force -ErrorAction Stop)
        foreach ($file in $files) {
            if (($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0 -or
                $file.Name -match '\.(lock|tmp|part)$') { continue }
            $count += 1
            $total += $file.Length
            if ($count -gt 10000 -or $total -gt 4000000000L) { throw 'Save backup exceeds safety limits' }
            $relative = $file.FullName.Substring($source.TrimEnd('\').Length).TrimStart('\')
            $newfile = Join-Path $temporary $relative
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($newfile)) | Out-Null
            [IO.File]::Copy($file.FullName, $newfile)
        }
        if ($count) { [IO.Directory]::Move($temporary, $destination) }
    } finally {
        if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
    }
}

# Explicit .NET process ownership; no Start-Process wrapper, no reliance on
# $LASTEXITCODE from a different invocation, and no inherited output pipe.
function Invoke-NativeValidation([string]$exe,[string]$arguments,[string]$folder,[int]$timeout=60000) {
    $info=[Diagnostics.ProcessStartInfo]::new()
    $info.FileName=$exe
    $info.Arguments=$arguments
    $info.WorkingDirectory=$folder
    $info.UseShellExecute=$false
    $info.CreateNoWindow=$true
    $info.RedirectStandardOutput=$true
    $info.RedirectStandardError=$true
    $process=[Diagnostics.Process]::new()
    $process.StartInfo=$info
    try {
        if (-not $process.Start()) { throw "Could not start native validation $arguments" }
        # Force the handle to be retained before the short-lived process exits.
        $null=$process.Handle
        $stdout=$process.StandardOutput.ReadToEndAsync()
        $stderr=$process.StandardError.ReadToEndAsync()
        if (-not $process.WaitForExit($timeout)) {
            try { $process.Kill(); $null=$process.WaitForExit(5000) } catch { }
            throw "Native validation $arguments timed out after $timeout ms"
        }
        $code=$process.ExitCode
        if (-not $stdout.Wait(5000) -or -not $stderr.Wait(5000)) {
            throw "Native validation $arguments output did not close"
        }
        $out=$stdout.Result.Trim()
        $err=$stderr.Result.Trim()
        if ($code -ne 0) {
            $details=("$out $err").Trim()
            if ($details.Length -gt 1000) { $details=$details.Substring(0,1000) }
            throw "Native validation $arguments failed (exit $code): $details"
        }
        return $out
    } finally { $process.Dispose() }
}

function Validate-Game([string]$folder) {
    $exe = Game-Exe $folder
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'ZIP has no Windows executable' }
    if ((Get-Item -LiteralPath (Join-Path $folder 'assets/font.gray')).Length -ne 46080) { throw 'Missing font' }
    if ((Get-Item -LiteralPath (Join-Path $folder 'assets/menu.gray')).Length -ne 78336) { throw 'Missing menu font' }
    for ($i=-64; $i -lt 64; $i++) {
        $file = Join-Path $folder "world/row-$i.bin"
        if (-not (Test-Path -LiteralPath $file -PathType Leaf) -or (Get-Item -LiteralPath $file).Length -ne 8388608) {
            throw "Missing terrain row $i"
        }
    }
    # Own the native process handle from Start through ExitCode. The previous
    # Start-Process -PassThru / WaitForExit path rejected real successful
    # Windows builds in all three historical upgrade scenarios.
    $null=Invoke-NativeValidation $exe '--check-install' $folder
    $metadata = Join-Path $folder 'scale-update.json'
    if (Test-Path -LiteralPath $metadata) {
        $info = Get-Content -LiteralPath $metadata -Raw | ConvertFrom-Json
        if ($info.version -match '^v\d+\.\d+\.\d+$') {
            $reported=Invoke-NativeValidation $exe '--version' $folder
            if ($reported.Trim() -cne ('!Scale ' + ([string]$info.version).Substring(1))) {
                throw 'Executable version does not match the published release metadata'
            }
        }
    }
}
# Choose only genuine Windows release assets with SHA-256 provenance.
# The GitHub "latest" release is shared by Linux and Windows.
function Find-WindowsCompatibleRelease($catalog, [bool]$allowPreview) {
    $best=$null
    foreach ($entry in @($catalog)) {
        if (-not $entry -or $entry.draft -or ($entry.prerelease -and -not $allowPreview)) { continue }
        try { $ver=Parse-Version ([string]$entry.tag_name) } catch { continue }
        $tag='v'+$ver.ToString(3)
        $names=@("Scale-$tag-Windows-x64-update.zip","Scale-$tag-Windows-x64.zip",
                 "!Scale-$tag-Windows-x64-update.zip","!Scale-$tag-Windows-x64.zip")
        foreach ($wanted in $names) {
            $matching=@($entry.assets | Where-Object {
                $_.name -ceq $wanted -and $_.state -eq 'uploaded' -and
                $_.size -gt 0 -and $_.size -le 2000000000 -and
                $_.digest -match '^sha256:[a-fA-F0-9]{64}$'
            } | Select-Object -First 1)
            if ($matching.Count -ne 1) { continue }
            try {
                $uri=[uri]$matching[0].browser_download_url
                if ($uri.Scheme -ne 'https' -or $uri.Host -cne 'github.com' -or
                    $uri.AbsolutePath -cne ("/Reblebro/-Scale/releases/download/$tag/" + $wanted) -or
                    $uri.Query -or $uri.Fragment -or $uri.UserInfo -or $uri.Port -notin @(443,-1)) { continue }
            } catch { continue }
            if (-not $best -or $ver -gt $best.Version) {
                $best=@{ Release=$entry; Version=$ver; Asset=$matching[0] }
            }
            break
        }
    }
    return $best
}

# Known immutable published stable scripts have the demonstrated defect.
# Preserve their original bytes and record the local script-only repair.
function Repair-KnownLegacyUpdater([string]$folder,[string]$tag) {
    if ($tag -notin @('v0.8.20','v0.8.21')) { return }
    $destination=Join-Path $folder 'updater/Scale-Updater.ps1'
    if (-not (Test-Path -LiteralPath $destination -PathType Leaf)) { throw 'Historical package has no updater' }
    $old=[IO.File]::ReadAllText($destination)
    if ($old.Contains('# Continuum-Recovery-Protocol: 1')) { return }
    if (-not $old.Contains('New build failed --check-install') -or
        -not $old.Contains('Start-Process -FilePath $exe')) { throw 'Unrecognized historical updater; refusing replacement' }
    $backup=$destination+'.continuum-original'
    if (Test-Path -LiteralPath $backup) { throw 'Uncertain legacy repair state; original backup already exists' }
    $before=(Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant()
    $after=(Get-FileHash -LiteralPath $UpdaterSourcePath -Algorithm SHA256).Hash.ToLowerInvariant()
    $temp=$destination+'.continuum-'+[guid]::NewGuid().ToString('N')+'.tmp'
    try {
        [IO.File]::WriteAllBytes($temp,[IO.File]::ReadAllBytes($UpdaterSourcePath))
        [IO.File]::Replace($temp,$destination,$backup)
        $receipt=@{schema=1;tag=$tag;original_sha256=$before;replacement_sha256=$after;reason='historical-native-validation'} | ConvertTo-Json -Compress
        [IO.File]::WriteAllText((Join-Path $folder '.continuum-updater-repair.json'),$receipt)
        Log-Update "Preserved original $tag updater and installed compatible Continuum bootstrap"
    } finally { if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Force } }
}

function Check-Update {
    if ($env:SteamAppId -or $env:SteamGameId) { return 'steam-managed' }
    [IO.Directory]::CreateDirectory($State) | Out-Null
    # Keep an exclusive OS file handle for the whole transaction.
    # Windows releases the lock automatically if the updater is terminated.
    $lock = Join-Path $State 'update.lock'
    try { $lockStream = [IO.File]::Open($lock,[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None) }
    catch { return 'already-checking' }
    try {
        # Remove abandoned staging files left by terminated updater processes.
        Get-ChildItem -LiteralPath $State -Force -ErrorAction SilentlyContinue |
            Where-Object { (($_.Name -match '^(stage-[0-9a-f]+|download-[0-9a-f]+\.zip)$' -and $_.LastWriteTimeUtc -lt (Get-Date).ToUniversalTime().AddHours(-1)) -or ($_.Name -match '^download-v[0-9]+\.[0-9]+\.[0-9]+\.part$' -and $_.LastWriteTimeUtc -lt (Get-Date).ToUniversalTime().AddDays(-30))) } |
            ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force -Recurse -ErrorAction SilentlyContinue }
        $last = Join-Path $State 'last-check.txt'
        if (-not $Force -and (Test-Path -LiteralPath $last)) {
            [double]$ts = 0
            if ([double]::TryParse(([IO.File]::ReadAllText($last)), [ref]$ts)) {
                $age = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() - $ts
                $ttl = if ((Update-Channel) -eq 'preview') {
                    if ($MenuCheck) { 15 } else { 25 }
                } else {
                    if ($MenuCheck) { 90 } else { 45 }
                }
                if ($age -ge 0 -and $age -lt $ttl) { return 'check-cached' }
            }
        }
        $retry = Get-Retry-State
        if (-not $Force -and $retry -and [double]$retry.until -gt [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()) {
            return 'retry-backoff'
        }
        Set-UpdateStatus 'checking'
        $channel=Update-Channel
        try {
            $endpoint=if ($channel -eq 'preview') { $PreviewApi } else { $Api }
            $release = Invoke-RestMethod -Uri $endpoint -Headers @{'User-Agent'='Scale-Standalone-Updater/1.1';'Accept'='application/vnd.github+json'} -TimeoutSec 8
        } catch {
            Register-UpdateFailure $_.Exception
            Log-Update "GitHub unavailable: $($_.Exception.Message)"
            Set-UpdateStatus 'offline'
            return 'offline'
        }
        # Select the final platform-compatible, checksum-bearing asset before
        # comparing versions or applying quarantine. A fallback must not
        # bypass the blocked-release check, and a broken newest preview
        # must not conceal an older, valid Windows package.
        if ($channel -ne 'preview' -and ($release.draft -or $release.prerelease)) {
            Clear-Retry-State
            return 'no-stable-release'
        }
        $compatible=Find-WindowsCompatibleRelease $release ($channel -eq 'preview')
        if (-not $compatible -and $channel -ne 'preview') {
            try {
                $catalog=Invoke-RestMethod -Uri $PreviewApi -Headers @{
                    'User-Agent'='Scale-Standalone-Updater/1.1'
                    'Accept'='application/vnd.github+json'
                } -TimeoutSec 8
                $compatible=Find-WindowsCompatibleRelease $catalog $false
            } catch {
                Register-UpdateFailure $_.Exception
                Log-Update "Compatible stable catalog check failed: $($_.Exception.Message)"
                Set-UpdateStatus 'offline'
                return 'offline'
            }
        }
        if (-not $compatible) {
            [IO.File]::WriteAllText($last,[string]([DateTimeOffset]::UtcNow.ToUnixTimeSeconds()))
            Clear-Retry-State
            Set-UpdateStatus 'no-compatible-asset'
            return 'no-compatible-asset'
        }
        $release=$compatible.Release
        $latest=$compatible.Version
        $asset=$compatible.Asset
        $current = Current-Game
        # Protect local v0.8.xx source builds even without a manifest or an
        # -alpha suffix. Both launcher checks and menu checks use this guard.
        try {
            $actualBuild = Invoke-NativeValidation (Game-Exe $current.Directory) '--version' $current.Directory 15000
            if ($actualBuild -match '^!Scale (\d+\.\d+\.\d+)(?:-[a-zA-Z0-9.-]+)?$') {
                $actualVersion = Parse-Version $Matches[1]
                if ($actualVersion -gt $current.Version -and $latest -le $actualVersion) {
                    Clear-Retry-State
                    Set-UpdateStatus 'development-build-newer'
                    return 'development-build-newer'
                }
            }
        } catch { }
        $now = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
        if ($latest -le $current.Version) {
            [IO.File]::WriteAllText($last, [string]$now)
            Clear-Retry-State
            $resultStatus=if ($channel -eq 'preview') { 'up-to-date-preview' } else { 'up-to-date' }
            Set-UpdateStatus $resultStatus
            return $resultStatus
        }
        $tag = "v$($latest.Major).$($latest.Minor).$($latest.Build)"
        $blocked = Join-Path $State 'blocked.txt'
        if ((Test-Path -LiteralPath $blocked -PathType Leaf) -and
            ([IO.File]::ReadAllText($blocked)).Trim() -ceq $tag) { Set-UpdateStatus 'blocked-release'; return 'blocked-release' }
        $link = [uri]$asset.browser_download_url
        if ($link.Scheme -ne 'https' -or $link.Host -ne 'github.com' -or
            $link.AbsolutePath -cne ("/Reblebro/-Scale/releases/download/$tag/" + [string]$asset.name) -or
            $link.Query -or $link.Fragment -or $link.UserInfo -or $link.Port -notin @(443,-1)) {
            throw 'Unexpected GitHub asset URL'
        }
        if ($asset.size -le 0 -or $asset.size -gt 2000000000 -or $asset.digest -notmatch '^sha256:[A-Fa-f0-9]{64}$') {
            throw 'Release asset needs a valid size and SHA-256 digest'
        }
        [IO.Directory]::CreateDirectory($Versions) | Out-Null
        $target = Join-Path $Versions $tag
        if (-not (Test-Path -LiteralPath $target)) {
            $stage = Join-Path $State ("stage-" + [guid]::NewGuid().ToString('N'))
            $package = Join-Path $State ("download-$tag.part")
            [IO.Directory]::CreateDirectory($stage) | Out-Null
            $downloadComplete = $false
            try {
                Write-Host "!Scale: downloading $tag from GitHub Releases..."
                Set-UpdateStatus "downloading $tag"
                $expectedDigest = ([string]$asset.digest).Substring(7).ToLowerInvariant()
                Download-UpdatePackage $link $package ([long]$asset.size) $expectedDigest
                Set-UpdateStatus "verifying $tag"
                $downloadComplete = $true
                $manifest = Extract-Checked $package $stage
                if ([string]$manifest.version -cne $tag) { throw "Release archive version does not match $tag" }
                if ($manifest.world -eq 'inherit') {
                    if ($manifest.world_format -ne 'terrain-rows-v1') { throw 'Unknown world data format' }
                    Inherit-World $current.Directory $stage
                }
                Validate-Game $stage
                if (-not $release.prerelease) { Repair-KnownLegacyUpdater $stage $tag }
                # Cache provenance ties the extracted version to the asset
                # bytes whose digest was verified. Detect tag reuse.
                $receipt = @{ schema=1; tag=$tag; channel=$(if ($release.prerelease) {'preview'} else {'stable'}); repository='Reblebro/-Scale'; architecture='x64'; platform='windows'; size=[long]$asset.size; sha256=$expectedDigest; asset=[string]$asset.name } | ConvertTo-Json -Compress
                [IO.File]::WriteAllText((Join-Path $stage '.scale-asset-origin.json'), $receipt)
                [IO.Directory]::Move($stage,$target)
            } finally {
                if ($downloadComplete -and (Test-Path -LiteralPath $package)) { Remove-Item -LiteralPath $package -Force }
                if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Force -Recurse }
            }
        } else {
            $onDisk = Join-Path $target 'scale-update.json'
            if (-not (Test-Path -LiteralPath $onDisk)) { throw 'Versioned game lacks metadata' }
            $onDiskMeta = Get-Content -LiteralPath $onDisk -Raw | ConvertFrom-Json
            if ([string]$onDiskMeta.version -cne $tag) { throw 'Versioned game identity mismatch' }
            $origin = Join-Path $target '.scale-asset-origin.json'
            if (Test-Path -LiteralPath $origin -PathType Leaf) {
                $saved = Get-Content -LiteralPath $origin -Raw | ConvertFrom-Json
                $wantedDigest = ([string]$asset.digest).Substring(7).ToLowerInvariant()
                if ([string]$saved.tag -cne $tag -or [long]$saved.size -ne [long]$asset.size -or
                    [string]$saved.sha256 -cne $wantedDigest -or [string]$saved.asset -cne [string]$asset.name) {
                    throw 'Published GitHub asset changed under the same release tag; refusing stale cached files'
                }
            }
            Validate-Game $target
            if (-not $release.prerelease -and (Test-Path -LiteralPath $origin -PathType Leaf)) { Repair-KnownLegacyUpdater $target $tag }
        }
        # Background work is stage-only. Never touch player saves while an
        # active game process could be writing them. The next launch promotes.
        $pending = Join-Path $State 'pending.txt'
        $temporary = Join-Path $State ("pending-" + [guid]::NewGuid().ToString('N'))
        [IO.File]::WriteAllText($temporary,"$tag`n")
        if (Test-Path -LiteralPath $pending) { Replace-StateFile $temporary $pending }
        else { [IO.File]::Move($temporary,$pending) }
        [IO.File]::WriteAllText($last,[string]$now)
        Clear-Retry-State
        Set-UpdateStatus "staged $tag"
        Log-Update "Staged $tag for next launch"
        return "staged $tag"
    } catch {
        Register-UpdateFailure $_.Exception
        Set-UpdateStatus 'update-failed'
        Log-Update "Update failed; current game untouched: $($_.Exception.Message)"
        return 'update-failed'
    } finally { $lockStream.Dispose() }
}


# The direct Windows executable is a synchronous bootstrap: before loading
# a game or save it starts this PowerShell launcher and waits for its exit.
# Exclude ONLY that verified immediate parent, and only for a launch.
# If process inspection is unavailable, conservatively defer promotion.
function Get-DirectBootstrapProcessId {
    if (-not $Launch) { return 0 }
    try {
        $self=Get-CimInstance -ClassName Win32_Process -Filter "ProcessId = $PID" -ErrorAction Stop
        if (-not $self -or -not $self.ParentProcessId) { return 0 }
        $parent=Get-CimInstance -ClassName Win32_Process -Filter "ProcessId = $($self.ParentProcessId)" -ErrorAction Stop
        if (-not $parent -or $parent.Name -ine '!Scale.exe' -or -not $parent.ExecutablePath) { return 0 }
        # Only a no-argument executable launch delegates to the updater.
        if ([string]$parent.CommandLine -notmatch '^\s*(?:"[^"]+"|[^\s"]+)\s*$') { return 0 }
        $file=[IO.Path]::GetFullPath([string]$parent.ExecutablePath)
        $directory=Split-Path -Parent $file
        $canonical=[IO.Path]::GetFullPath((Game-Exe $Root))
        if (-not [string]::Equals($file,$canonical,[StringComparison]::OrdinalIgnoreCase)) {
            $tag=Split-Path -Leaf $directory
            if ($tag -cnotmatch '^v\d+\.\d+\.\d+$') { return 0 }
            $expected=[IO.Path]::GetFullPath((Game-Exe (Join-Path $Versions $tag)))
            if (-not [string]::Equals($file,$expected,[StringComparison]::OrdinalIgnoreCase)) { return 0 }
        }
        if ($parent.CreationDate -gt $self.CreationDate) { return 0 }
        return [int]$parent.ProcessId
    } catch { return 0 }
}

function Promote-Pending {
    # Called synchronously before launching any world, never by the updater worker.
    $pending = Join-Path $State 'pending.txt'
    if (-not (Test-Path -LiteralPath $pending -PathType Leaf)) { return 'no-pending' }
    # A verified direct-launch bootstrap owns no save; all other game
    # processes still block promotion, including explicit diagnostic launches.
    $games=@(Get-Process -Name '!Scale' -ErrorAction SilentlyContinue)
    if ($games.Count -gt 0) {
        $bootstrap=Get-DirectBootstrapProcessId
        if (@($games | Where-Object { $_.Id -ne $bootstrap }).Count -gt 0) { return 'game-running' }
    }
    [IO.Directory]::CreateDirectory($State) | Out-Null
    try { $lockStream = [IO.File]::Open((Join-Path $State 'update.lock'),
        [IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None) }
    catch { return 'update-in-progress' }
    try {
        try {
            $tag = ([IO.File]::ReadAllText($pending)).Trim()
            if ($tag -cnotmatch '^v\d+\.\d+\.\d+$') { throw 'Unsafe staged version tag' }
            $newVersion = Parse-Version $tag
            $current = Current-Game
            if ($newVersion -le $current.Version) {
                Remove-Item -LiteralPath $pending -Force
                return 'already-current'
            }
            $folder = Join-Path $Versions $tag
            $manifest = Join-Path $folder 'scale-update.json'
            if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) { throw 'Missing staged release manifest' }
            $meta = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
            if ($meta.schema -ne 1 -or ([string]$meta.version) -cne $tag) { throw 'Staged release identity mismatch' }
            $origin=Join-Path $folder '.scale-asset-origin.json'
            if (Test-Path -LiteralPath $origin -PathType Leaf) {
                $receipt=Get-Content -LiteralPath $origin -Raw | ConvertFrom-Json
                if ($receipt.channel -eq 'preview' -and (Update-Channel) -ne 'preview') {
                    throw 'Stable activation refused a staged preview release'
                }
            }
            if ($meta.channel -eq 'preview' -and (Update-Channel) -ne 'preview') {
                throw 'Stable activation refused a preview manifest'
            }
            Validate-Game $folder
            Snapshot-Saves $tag
            $previous = if ($current.Directory -eq $Root) { 'root' } else { 'v' + $current.Version.ToString(3) }
            $previousFile = Join-Path $State 'previous.txt'
            $previousTmp = Join-Path $State ('previous-' + [guid]::NewGuid().ToString('N') + '.tmp')
            [IO.File]::WriteAllText($previousTmp,"$previous`n")
            if (Test-Path -LiteralPath $previousFile) { Replace-StateFile $previousTmp $previousFile }
            else { [IO.File]::Move($previousTmp,$previousFile) }
            # Arm rollback for *one* fresh activation only. A later unrelated
            # process failure must not undo a previously healthy installation.
            $receiptPath = Join-Path $State 'startup-check.txt'
            $receiptTmp = Join-Path $State ('startup-' + [guid]::NewGuid().ToString('N') + '.tmp')
            [IO.File]::WriteAllText($receiptTmp,"$tag`n")
            if (Test-Path -LiteralPath $receiptPath) { Replace-StateFile $receiptTmp $receiptPath }
            else { [IO.File]::Move($receiptTmp,$receiptPath) }
            $temp = Join-Path $State ("pointer-" + [guid]::NewGuid().ToString('N'))
            [IO.File]::WriteAllText($temp,"$tag`n")
            if (Test-Path -LiteralPath $Pointer) { Replace-StateFile $temp $Pointer }
            else { [IO.File]::Move($temp,$Pointer) }
             # current.txt is the commit point. Cleanup/logging after it may not
            # report activation failure or quarantine the now-active version.
            Remove-Item -LiteralPath $pending -Force -ErrorAction SilentlyContinue
            Set-UpdateStatus "activated $tag"
            try { Log-Update "Activated $tag on natural launch" } catch { }
            return "activated $tag"
        } catch {
            Log-Update "Activation refused; old game retained: $($_.Exception.Message)"
            # Quarantine just the failed version, not all future stable releases.
            try {
                $bad = ([IO.File]::ReadAllText($pending)).Trim()
                if ($bad -match '^v\d+\.\d+\.\d+$') {
                    [IO.File]::WriteAllText((Join-Path $State 'blocked.txt'),"$bad`n")
                }
                Remove-Item -LiteralPath $pending -Force
            } catch { }
            Set-UpdateStatus 'activation-failed'
            return 'activation-failed'
        }
    } finally { $lockStream.Dispose() }
}

function Recover-From-FailedStartup([string]$gameDirectory,[switch]$Explicit) {
    # Automatic rollback after a quick launch failure, never mid-session.
    if ($gameDirectory -eq $Root) { return }
    $badTag=Split-Path -Leaf $gameDirectory
    if ($badTag -cnotmatch '^v\d+\.\d+\.\d+$') { return }
    $previousPath=Join-Path $State 'previous.txt'
    if (-not (Test-Path -LiteralPath $previousPath -PathType Leaf)) { return }
    try { $lockStream=[IO.File]::Open((Join-Path $State 'update.lock'),
            [IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None) }
    catch { return }
    try {
        $currentTag=if (Test-Path -LiteralPath $Pointer -PathType Leaf) { ([IO.File]::ReadAllText($Pointer)).Trim() } else { '' }
        if ($currentTag -cne $badTag) { return } # Another update may have completed meanwhile.
        $receiptPath=Join-Path $State 'startup-check.txt'
        if (-not $Explicit -and (-not (Test-Path -LiteralPath $receiptPath -PathType Leaf) -or
            ([IO.File]::ReadAllText($receiptPath)).Trim() -cne $badTag)) { return }
        if ($Explicit -and @(Get-Process -Name '!Scale' -ErrorAction SilentlyContinue).Count -gt 0) { return }
        $oldTag=([IO.File]::ReadAllText($previousPath)).Trim()
        if ($oldTag -eq 'root') {
            if (-not (Test-Path -LiteralPath (Game-Exe $Root) -PathType Leaf)) { return }
            Remove-Item -LiteralPath $Pointer -Force
        } elseif ($oldTag -match '^v\d+\.\d+\.\d+$') {
            $oldFolder=Join-Path $Versions $oldTag
            if (-not (Test-Path -LiteralPath (Game-Exe $oldFolder) -PathType Leaf)) { return }
            $temp=Join-Path $State ("pointer-"+[guid]::NewGuid().ToString('N'))
            [IO.File]::WriteAllText($temp,"$oldTag`n")
            Replace-StateFile $temp $Pointer
        } else { return }
        Remove-Item -LiteralPath $receiptPath -Force -ErrorAction SilentlyContinue
        [IO.File]::WriteAllText((Join-Path $State 'blocked.txt'),"$badTag`n")
        Set-UpdateStatus "rolled-back $badTag"
        Log-Update "Startup failure; rolled back $badTag to $oldTag. No automatic restart."
    } catch { try { Log-Update "Could not roll back failed startup: $($_.Exception.Message)" } catch { } }
    finally { $lockStream.Dispose() }
}

function Confirm-HealthyStartup([string]$gameDirectory) {
    if ($gameDirectory -eq $Root) { return }
    $tag=Split-Path -Leaf $gameDirectory
    if ($tag -cnotmatch '^v\d+\.\d+\.\d+$') { return }
    try { $lockStream=[IO.File]::Open((Join-Path $State 'update.lock'),
            [IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None) }
    catch { return }
    try {
        $receipt=Join-Path $State 'startup-check.txt'
        if (-not (Test-Path -LiteralPath $receipt -PathType Leaf)) { return }
        $currentTag=if (Test-Path -LiteralPath $Pointer -PathType Leaf) { ([IO.File]::ReadAllText($Pointer)).Trim() } else { '' }
        if ($currentTag -cne $tag -or ([IO.File]::ReadAllText($receipt)).Trim() -cne $tag) { return }
        Remove-Item -LiteralPath $receipt -Force
        Set-UpdateStatus "installed $tag"
        Log-Update "Confirmed startup of $tag; rollback disarmed"
    } finally { $lockStream.Dispose() }
}

# Root bootstrap self-repair: copy only the updater script from a previously
# checksum-validated activated release; never touch the game or player saves.
function Repair-RootBootstrap {
    try {
        $active=Current-Game
        if ($active.Directory -eq $Root) { return }
        $source=Join-Path $active.Directory 'updater/Scale-Updater.ps1'
        $destination=Join-Path $Root 'updater/Scale-Updater.ps1'
        if (-not (Test-Path -LiteralPath $source -PathType Leaf) -or
            -not (Test-Path -LiteralPath $destination -PathType Leaf) -or
            -not [string]::Equals([IO.Path]::GetFullPath($source),$UpdaterSourcePath,
                                  [StringComparison]::OrdinalIgnoreCase)) { return }
        $tag='v'+$active.Version.ToString(3)
        # Do not promote an unconfirmed candidate into the permanent bootstrap.
        if (Test-Path -LiteralPath (Join-Path $State 'startup-check.txt')) { return }
        $metadata=Get-Content -LiteralPath (Join-Path $active.Directory 'scale-update.json') -Raw | ConvertFrom-Json
        $receipt=Get-Content -LiteralPath (Join-Path $active.Directory '.scale-asset-origin.json') -Raw | ConvertFrom-Json
        if ($metadata.schema -ne 1 -or [string]$metadata.version -cne $tag -or
            [string]$receipt.tag -cne $tag -or
            [string]$receipt.sha256 -notmatch '^[0-9a-fA-F]{64}$') { return }
        if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -eq
            (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash) { return }
        $temporary=Join-Path (Split-Path -Parent $destination) ('bootstrap-'+[guid]::NewGuid().ToString('N')+'.tmp')
        try {
            [IO.File]::WriteAllBytes($temporary,[IO.File]::ReadAllBytes($source))
            [IO.File]::Replace($temporary,$destination,($destination+'.previous'))
            Log-Update "Updated permanent launcher bootstrap from $tag; previous version backed up"
        } finally {
            if (Test-Path -LiteralPath $temporary) {
                Remove-Item -LiteralPath $temporary -Force -ErrorAction SilentlyContinue
            }
        }
    } catch {
        # Read-only roots and currently open scripts are recoverable.
        try { Log-Update "Root bootstrap refresh postponed: $($_.Exception.Message)" } catch { }
    }
}

# Optional explicit recovery for a late runtime failure, no restart required.
if ($Rollback) {
    $selected=Current-Game
    if ($selected.Directory -eq $Root) { Write-Host 'Already using the base game.'; return }
    Recover-From-FailedStartup $selected.Directory -Explicit
    if ((Current-Game).Directory -eq $selected.Directory) { throw 'Rollback did not activate a previous version; close the game and check update.log' }
    Write-Host 'Rollback completed; saved worlds and version folders preserved.'
    return
}

# Stable-only updates are checked once per launch and at most once hourly.
# Never block the game startup on network, ZIP extraction, or a failure.
if ($GameArguments.Count -gt 0 -and $GameArguments[0] -eq '--skip-update') {
    $SkipUpdate = $true
    $GameArguments = @($GameArguments | Select-Object -Skip 1)
} elseif ($GameArguments.Count -gt 0 -and $GameArguments[0] -eq '--force-update') {
    $Force = $true
    $GameArguments = @($GameArguments | Select-Object -Skip 1)
}
# Handoff MUST occur before the root launcher acquires its session mutex.
# Previously the root script delegated only background checks and ran its old
# launch code forever, ignoring updater fixes bundled with the current game.
if (-not $Delegated) {
    $active=Current-Game
    $next=Join-Path $active.Directory 'updater/Scale-Updater.ps1'
    if ($active.Directory -ne $Root -and (Test-Path -LiteralPath $next -PathType Leaf) -and
        -not [string]::Equals([IO.Path]::GetFullPath($next),$UpdaterSourcePath,
                             [StringComparison]::OrdinalIgnoreCase)) {
        try {
            $meta=Get-Content -LiteralPath (Join-Path $active.Directory 'scale-update.json') -Raw | ConvertFrom-Json
            if ($meta.schema -eq 1 -and [string]$meta.version -ceq ('v'+$active.Version.ToString(3))) {
                & $next -Root $Root -Force:$Force -SkipUpdate:$SkipUpdate -Launch:$Launch -Delegated -BackgroundCheck:$BackgroundCheck -MenuCheck:$MenuCheck @GameArguments
                if ($Launch) { exit $LASTEXITCODE }
                return
            }
        } catch {
            # No update may prevent an existing installation from launching.
            try { Log-Update "Versioned updater handoff failed: $($_.Exception.Message)" } catch { }
        }
    }
}
if ($Launch) {
    # Process enumeration alone has a check-to-start race: two launchers can
    # both see 'no game running', then activate/update against the same saves.
    # A named kernel mutex is tied to the canonical install path and held
    # from BEFORE activation until AFTER game exit and startup confirmation.
    $rootKey = [IO.Path]::GetFullPath($Root).TrimEnd([char[]]@('\','/')).ToUpperInvariant()
    $hash = [Security.Cryptography.SHA256]::Create()
    try { $keyBytes = $hash.ComputeHash([Text.Encoding]::UTF8.GetBytes($rootKey)) }
    finally { $hash.Dispose() }
    $sessionName = 'Local\ScaleSession-' + [BitConverter]::ToString($keyBytes).Replace('-','')
    $session = [System.Threading.Mutex]::new($false, $sessionName)
    $sessionOwned = $false
    try {
        try { $sessionOwned = $session.WaitOne(0) }
        catch [Threading.AbandonedMutexException] { $sessionOwned = $true }
        if (-not $sessionOwned) {
            [Console]::Error.WriteLine('!Scale: a game session is already running from this installation.')
            exit 2
        }
    # Keep the session mutex across one safe menu-triggered restart.
    for ($launchAttempt=0; $launchAttempt -lt 2; $launchAttempt++) {
    # Freeze the selected executable *before* starting the background worker.
    # The worker may promote current.txt while the current game is already playing.
    # No open save or running process is ever replaced or restarted.
    if (-not $SkipUpdate) { $activation=Promote-Pending }
    $selected = Current-Game
    $game = Game-Exe $selected.Directory
    if (-not (Test-Path -LiteralPath $game -PathType Leaf)) { throw 'No runnable game found' }
    if (-not $SkipUpdate -and -not $env:SCALE_DISABLE_UPDATE_CHECKS -and $launchAttempt -eq 0) {
        try {
            # File paths on Windows cannot contain literal double quotes.
            $workerArgs = @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass',
                '-File', ('"' + $PSCommandPath + '"'), '-Root', ('"' + $Root + '"'), '-BackgroundCheck')
            if ($Force) { $workerArgs += '-Force' }
            Start-Process -FilePath 'powershell.exe' -ArgumentList $workerArgs -WindowStyle Hidden | Out-Null
        } catch {
            # Even a failed updater bootstrap must never prevent the player from playing.
            try { Log-Update "Background updater could not start: $($_.Exception.Message)" } catch { }
        }
    }
    Push-Location $Root
    $priorLauncherMarker=$env:SCALE_UPDATER_LAUNCHER
    $priorDisabledMarker=$env:SCALE_DISABLE_UPDATE_CHECKS
    $env:SCALE_UPDATER_LAUNCHER='1'
    # --skip-update must suppress the in-game main-menu check as well.
    if ($SkipUpdate) { $env:SCALE_DISABLE_UPDATE_CHECKS='1' }
    $start=Get-Date
    $result=1
    try {
        & $game @GameArguments
        $result=$LASTEXITCODE
    } catch {
        try { Log-Update "Game process failed: $($_.Exception.Message)" } catch { }
    } finally {
        if ($null -eq $priorLauncherMarker) { Remove-Item Env:SCALE_UPDATER_LAUNCHER -ErrorAction SilentlyContinue }
        else { $env:SCALE_UPDATER_LAUNCHER=$priorLauncherMarker }
        if ($null -eq $priorDisabledMarker) { Remove-Item Env:SCALE_DISABLE_UPDATE_CHECKS -ErrorAction SilentlyContinue }
        else { $env:SCALE_DISABLE_UPDATE_CHECKS=$priorDisabledMarker }
        Pop-Location
    }
    if ($result -eq 42 -and -not $SkipUpdate -and $launchAttempt -eq 0 -and
        (Test-Path -LiteralPath (Join-Path $State 'pending.txt') -PathType Leaf)) {
        Confirm-HealthyStartup $selected.Directory
        $env:SCALE_UPDATE_RESTARTED='1'
        Log-Update 'Safe main-menu update restart'
        continue
    }
    if ($result -ne 0 -and $result -ne 42 -and ((Get-Date)-$start).TotalSeconds -lt 30) {
        Recover-From-FailedStartup $selected.Directory
    } else {
        Confirm-HealthyStartup $selected.Directory
    }
    if ($result -eq 42) { $result=0 }
    break
    }
    } finally {
        if ($sessionOwned) { $session.ReleaseMutex() }
        $session.Dispose()
    }
    exit $result
}
$status = if ($SkipUpdate) { 'skipped-by-user' } else { Check-Update }
if (-not $SkipUpdate -and -not $Launch) { Repair-RootBootstrap }
if (-not $BackgroundCheck) { Write-Host "!Scale updater: $status" }
 -and $folder.Parent -and
        $folder.Parent.Name -eq 'versions' -and $folder.Parent.Parent -and
        $folder.Parent.Parent.Name -eq '.scale-updates') {
        $Root = $folder.Parent.Parent.Parent.FullName
    }
}
$Root = [IO.Path]::GetFullPath($Root)
$State = Join-Path $Root '.scale-updates'
$Versions = Join-Path $State 'versions'
$Pointer = Join-Path $State 'current.txt'
$UpdaterSourcePath = [IO.Path]::GetFullPath($PSCommandPath)
$Api = 'https://api.github.com/repos/Reblebro/-Scale/releases/latest'
$PreviewApi = 'https://api.github.com/repos/Reblebro/-Scale/releases?per_page=100'

function Parse-Version([string]$s) {
    if ($s -notmatch '^v?(\d+)\.(\d+)\.(\d+)$') { throw "Invalid version: $s" }
    return [version]::new([int]$Matches[1], [int]$Matches[2], [int]$Matches[3])
}
function Game-Exe([string]$folder) { return (Join-Path $folder '!Scale.exe') }
function Current-Game {
    $existing = $Root
    # The root installation may itself be a newer stable release.
    $ver = [version]::new(0,7,0)
    $rootManifest = Join-Path $Root 'scale-update.json'
    if (Test-Path -LiteralPath $rootManifest -PathType Leaf) {
        try {
            $meta = Get-Content -LiteralPath $rootManifest -Raw | ConvertFrom-Json
            if ($meta.version -match '^v\d+\.\d+\.\d+$') { $ver = Parse-Version ([string]$meta.version) }
        } catch { try { Log-Update 'Ignored invalid root version metadata' } catch { } }
    }
    if (Test-Path -LiteralPath $Pointer -PathType Leaf) {
        try {
            $tag = ([IO.File]::ReadAllText($Pointer)).Trim()
            if ($tag -match '^v\d+\.\d+\.\d+$') {
                $candidate = Join-Path $Versions $tag
                if (Test-Path -LiteralPath (Game-Exe $candidate) -PathType Leaf) {
                    $candidateVersion = Parse-Version $tag
                    if ($candidateVersion -gt $ver) {
                        $existing = $candidate
                        $ver = $candidateVersion
                    }
                }
            }
        } catch { try { Log-Update 'Ignored invalid current-version pointer' } catch { } }
    }
    return @{ Directory=$existing; Version=$ver }
}
function Update-Channel {
    $active=Current-Game
    foreach ($folder in @($Root,$active.Directory)) {
        $manifest=Join-Path $folder 'scale-update.json'
        if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) { continue }
        try {
            $metadata=Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
            if ($metadata.schema -eq 1 -and $metadata.channel -ceq 'preview') { return 'preview' }
        } catch { }
    }
    return 'stable'
}
function Log-Update([string]$message) {
    [IO.Directory]::CreateDirectory($State) | Out-Null
    $file = Join-Path $State 'update.log'
    if ((Test-Path -LiteralPath $file) -and (Get-Item -LiteralPath $file).Length -gt 64000) {
        [IO.File]::WriteAllText($file, "[log truncated]`n")
    }
    [IO.File]::AppendAllText($file, "$(Get-Date -Format s) $message`n")
}
# Windows PowerShell 5.1 may coerce $null to an empty path in File.Replace.
# Always supply a real, unique backup path. Retain it if replacement fails;
# a successful replacement is atomic and its disposable backup is removed.
function Replace-StateFile([string]$source,[string]$destination) {
    $backup=$destination+'.atomic-'+[guid]::NewGuid().ToString('N')+'.bak'
    [IO.File]::Replace($source,$destination,$backup)
    Remove-Item -LiteralPath $backup -Force -ErrorAction SilentlyContinue
}
function Set-UpdateStatus([string]$message) {
    if ($message -cnotmatch '^[a-z0-9 .-]{1,80}$') { return }
    try {
        [IO.Directory]::CreateDirectory($State) | Out-Null
        $target = Join-Path $State 'status.txt'
        $temp = Join-Path $State ('status-' + [guid]::NewGuid().ToString('N') + '.tmp')
        [IO.File]::WriteAllText($temp,"$message`n")
        if (Test-Path -LiteralPath $target) { Replace-StateFile $temp $target }
        else { [IO.File]::Move($temp,$target) }
    } catch { }
}

# Persist exponential retry cooldown across launches. This keeps offline
# laptops and GitHub rate limits from triggering a new request every menu visit.
function Get-Retry-State {
    $file = Join-Path $State 'retry-state.json'
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { return $null }
    try { return Get-Content -LiteralPath $file -Raw | ConvertFrom-Json }
    catch { return $null }
}
function Clear-Retry-State {
    $file = Join-Path $State 'retry-state.json'
    if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file -Force -ErrorAction SilentlyContinue }
}
function Register-UpdateFailure($failure) {
    try {
        $prior = Get-Retry-State
        $count = [Math]::Min(12, 1 + $(if ($prior) { [int]$prior.count } else { 0 }))
        $delay = [Math]::Min(1800, 30 * [Math]::Pow(2, $count - 1))
        $now = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
        if ($failure -and $failure.Response -and $failure.Response.Headers) {
            $retryAfter = [string]$failure.Response.Headers['Retry-After']
            [double]$seconds = 0
            if ([double]::TryParse($retryAfter,[ref]$seconds)) {
                $delay = [Math]::Max($delay,[Math]::Min(86400,[Math]::Max(0,$seconds)))
            }
            $resetText = [string]$failure.Response.Headers['X-RateLimit-Reset']
            [double]$reset = 0
            if ([double]::TryParse($resetText,[ref]$reset)) {
                $delay = [Math]::Max($delay,[Math]::Min(86400,[Math]::Max(0,$reset - $now)))
            }
        }
        $record = @{ count=$count; until=($now + $delay) } | ConvertTo-Json -Compress
        $temp = Join-Path $State ('retry-' + [guid]::NewGuid().ToString('N') + '.tmp')
        [IO.File]::WriteAllText($temp,$record)
        if (Test-Path -LiteralPath (Join-Path $State 'retry-state.json')) {
            Replace-StateFile $temp (Join-Path $State 'retry-state.json')
        } else { [IO.File]::Move($temp,(Join-Path $State 'retry-state.json')) }
    } catch { try { Log-Update "Could not persist retry state: $($_.Exception.Message)" } catch { } }
}

function Download-UpdatePackage([uri]$link, [string]$file, [long]$expectedSize, [string]$expectedDigest) {
    # A stable .part file supports resuming after power or network interruptions.
    # Only the full SHA-256 verified package is ever extracted.
    for ($attempt=0; $attempt -lt 3; $attempt++) {
        try {
            [long]$offset = if (Test-Path -LiteralPath $file -PathType Leaf) {
                (Get-Item -LiteralPath $file).Length
            } else { 0 }
            if ($offset -gt $expectedSize) {
                Remove-Item -LiteralPath $file -Force
                $offset = 0
            }
            if ($offset -lt $expectedSize) {
                $request = [Net.HttpWebRequest]::Create($link)
                $request.Timeout = 30000
                $request.ReadWriteTimeout = 30000
                $request.UserAgent = 'Scale-Standalone-Updater/1.1'
                if ($offset -gt 0) { $request.AddRange($offset) }
                $response = $null
                $incoming = $null
                $output = $null
                try {
                    $response = [Net.HttpWebResponse]$request.GetResponse()
                    if ($response.ResponseUri.Scheme -ne 'https') { throw 'Insecure update redirect' }
                    if ($offset -gt 0 -and [int]$response.StatusCode -eq 206) {
                        $range = [string]$response.Headers['Content-Range']
                        if ($range -cnotmatch '^bytes ([0-9]+)-([0-9]+)/([0-9]+)$' -or
                            [long]$Matches[1] -ne $offset -or [long]$Matches[3] -ne $expectedSize -or
                            [long]$Matches[2] -lt $offset) { throw 'Invalid resumed download range' }
                        $mode = [IO.FileMode]::Append
                    } elseif ([int]$response.StatusCode -eq 200) {
                        $offset = 0
                        $mode = [IO.FileMode]::Create
                    } else { throw "Unexpected update status $([int]$response.StatusCode)" }
                    [long]$remaining = $expectedSize - $offset
                    if ($response.ContentLength -ge 0 -and $response.ContentLength -ne $remaining) {
                        throw 'Incorrect update response length'
                    }
                    $incoming = $response.GetResponseStream()
                    $output = [IO.File]::Open($file,$mode,[IO.FileAccess]::Write,[IO.FileShare]::None)
                    $buffer = New-Object byte[] 1048576
                    $started = [DateTimeOffset]::UtcNow
                    while ($remaining -gt 0) {
                        if (([DateTimeOffset]::UtcNow - $started).TotalSeconds -gt 600) { throw 'Update download timed out' }
                        $requested = [int][Math]::Min($buffer.Length, $remaining)
                        $count = $incoming.Read($buffer,0,$requested)
                        if ($count -le 0) { break }
                        $output.Write($buffer,0,$count)
                        $remaining -= $count
                    }
                    $output.Flush($true)
                    if ($remaining -gt 0) { throw 'Update download interrupted' }
                } finally {
                    if ($output) { $output.Dispose() }
                    if ($incoming) { $incoming.Dispose() }
                    if ($response) { $response.Dispose() }
                }
            }
            if (-not (Test-Path -LiteralPath $file -PathType Leaf) -or
                (Get-Item -LiteralPath $file).Length -ne $expectedSize) { throw 'Incomplete download' }
            $actual = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($actual -ne $expectedDigest) {
                Remove-Item -LiteralPath $file -Force
                throw 'Update SHA-256 mismatch; removed corrupt cache'
            }
            return
        } catch {
            if ($attempt -eq 2 -or $_.Exception.Message -match 'SHA-256 mismatch|Insecure update redirect|Invalid resumed download range') {
                throw
            }
            Start-Sleep -Milliseconds (250 * ($attempt + 1))
        }
    }
}

function Extract-Checked([string]$zipPath, [string]$target) {
    $zip = [IO.Compression.ZipFile]::OpenRead($zipPath)
    try {
        if ($zip.Entries.Count -gt 2000) { throw 'Too many files in update ZIP' }
        [long]$total = 0
        $seen = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
        foreach ($e in $zip.Entries) {
            $name = $e.FullName
            $segments = $name.TrimEnd('/').Split('/')
            if ($name.StartsWith('/') -or $name.Contains('\') -or $name.Contains(':') -or
                ($segments | Where-Object { $_ -eq '..' -or $_ -eq '.' -or $_ -eq '' -or $_.EndsWith('.') -or $_.EndsWith(' ') })) {
                throw "Unsafe archive path: $name"
            }
            # No personal worlds, inventory, settings, or controller profiles
            # may be smuggled into an otherwise legal assets/ subdirectory.
            $privateNames=@('world.save','world.save.lock','worlds','campaigns',
                'savegames','saves','profiles','playerdata','player.json',
                'inventory.json','graphics.txt','controls','controls.gamepad',
                'seed.txt','name.txt','.scale-updates')
            if ($segments.Count -gt 1) {
                foreach ($part in $segments[1..($segments.Count-1)]) {
                    if ($part -in $privateNames) {
                        throw "Release contains player-generated state: $name"
                    }
                }
            }
            $first = $segments[0]
            if ($first -eq 'world' -and $segments.Count -gt 1) {
                if ($segments.Count -ne 2 -or $segments[1] -notmatch '^row-(-?[0-9]+)[.]bin') {
                    throw "Release world/ may only contain procedural terrain rows: $name"
                }
                $rowIndex=[int]$Matches[1]
                if ($rowIndex -lt -64 -or $rowIndex -ge 64 -or
                    $segments[1] -cne ('row-' + $rowIndex + '.bin')) {
                    throw "Invalid procedural terrain row in release: $name"
                }
            }
            $allowRoot = @('!Scale.exe','scale-frontier','SDL2.dll','SDL2-LICENSE.txt','README.txt','README.md','scale-update.json','Play-!Scale.sh','Play-!Scale.cmd','UPDATER-README.txt','Start Here.txt','Recover-!Scale.cmd')
            if (($first -notin @('world','assets','updater')) -and ($segments.Count -ne 1 -or $first -notin $allowRoot)) {
                throw "Unexpected archive file: $name"
            }
            if (-not $seen.Add($name.TrimEnd('/'))) { throw "Duplicate archive path: $name" }
            $type = ($e.ExternalAttributes -shr 16) -band 0xF000
            if ($type -notin @(0,0x8000,0x4000)) { throw "Unsupported ZIP entry: $name" }
            $total += $e.Length
            if ($total -gt 4000000000L) { throw 'Extracted update too large' }
        }
        foreach ($e in $zip.Entries) {
            $name = $e.FullName
            $path = Join-Path $target ($name.Replace('/', [IO.Path]::DirectorySeparatorChar))
            if ($name.EndsWith('/')) {
                [IO.Directory]::CreateDirectory($path) | Out-Null
            } else {
                [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path)) | Out-Null
                $source = $e.Open()
                $dest = [IO.File]::Open($path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
                try { $source.CopyTo($dest) }
                finally { $dest.Dispose(); $source.Dispose() }
            }
        }
    } finally { $zip.Dispose() }
    $manifest = Join-Path $target 'scale-update.json'
    if (Test-Path -LiteralPath $manifest) {
        $info = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
        if ($info.schema -ne 1 -or $info.world -notin @('inherit','bundled')) { throw 'Bad update manifest' }
        return $info
    }
    return [pscustomobject]@{ schema=1; world='bundled' }
}
function Inherit-World([string]$old, [string]$new) {
    $source = Join-Path $old 'world'
    $target = Join-Path $new 'world'
    if ((Test-Path -LiteralPath $target) -or -not (Test-Path -LiteralPath $source -PathType Container)) {
        throw 'Cannot inherit world data'
    }
    [IO.Directory]::CreateDirectory($target) | Out-Null
    for ($i=-64; $i -lt 64; $i++) {
        $oldFile = Join-Path $source "row-$i.bin"
        $newFile = Join-Path $target "row-$i.bin"
        if (-not (Test-Path -LiteralPath $oldFile -PathType Leaf) -or (Get-Item -LiteralPath $oldFile).Length -ne 8388608) {
            throw "Missing previous terrain row $i"
        }
        try { New-Item -ItemType HardLink -Path $newFile -Target $oldFile -ErrorAction Stop | Out-Null }
        catch { Copy-Item -LiteralPath $oldFile -Destination $newFile }
    }
}
function Snapshot-Saves([string]$tag) {
    if (-not $env:LOCALAPPDATA) { return }
    $source = Join-Path $env:LOCALAPPDATA 'scale-frontier'
    if (-not (Test-Path -LiteralPath $source -PathType Container)) { return }
    $parent = Join-Path $env:LOCALAPPDATA 'scale-frontier-update-backups'
    $destination = Join-Path $parent $tag
    if (Test-Path -LiteralPath $destination) { return }
    [IO.Directory]::CreateDirectory($parent) | Out-Null
    $temporary = Join-Path $parent ('snapshot-' + [guid]::NewGuid().ToString('N'))
    [IO.Directory]::CreateDirectory($temporary) | Out-Null
    try {
        [long]$total = 0
        [int]$count = 0
        # -Recurse does not intentionally follow junctions; explicitly skip them.
        $files = @(Get-ChildItem -LiteralPath $source -File -Recurse -Force -ErrorAction Stop)
        foreach ($file in $files) {
            if (($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0 -or
                $file.Name -match '\.(lock|tmp|part)$') { continue }
            $count += 1
            $total += $file.Length
            if ($count -gt 10000 -or $total -gt 4000000000L) { throw 'Save backup exceeds safety limits' }
            $relative = $file.FullName.Substring($source.TrimEnd('\').Length).TrimStart('\')
            $newfile = Join-Path $temporary $relative
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($newfile)) | Out-Null
            [IO.File]::Copy($file.FullName, $newfile)
        }
        if ($count) { [IO.Directory]::Move($temporary, $destination) }
    } finally {
        if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
    }
}

# Explicit .NET process ownership; no Start-Process wrapper, no reliance on
# $LASTEXITCODE from a different invocation, and no inherited output pipe.
function Invoke-NativeValidation([string]$exe,[string]$arguments,[string]$folder,[int]$timeout=60000) {
    $info=[Diagnostics.ProcessStartInfo]::new()
    $info.FileName=$exe
    $info.Arguments=$arguments
    $info.WorkingDirectory=$folder
    $info.UseShellExecute=$false
    $info.CreateNoWindow=$true
    $info.RedirectStandardOutput=$true
    $info.RedirectStandardError=$true
    $process=[Diagnostics.Process]::new()
    $process.StartInfo=$info
    try {
        if (-not $process.Start()) { throw "Could not start native validation $arguments" }
        # Force the handle to be retained before the short-lived process exits.
        $null=$process.Handle
        $stdout=$process.StandardOutput.ReadToEndAsync()
        $stderr=$process.StandardError.ReadToEndAsync()
        if (-not $process.WaitForExit($timeout)) {
            try { $process.Kill(); $null=$process.WaitForExit(5000) } catch { }
            throw "Native validation $arguments timed out after $timeout ms"
        }
        $code=$process.ExitCode
        if (-not $stdout.Wait(5000) -or -not $stderr.Wait(5000)) {
            throw "Native validation $arguments output did not close"
        }
        $out=$stdout.Result.Trim()
        $err=$stderr.Result.Trim()
        if ($code -ne 0) {
            $details=("$out $err").Trim()
            if ($details.Length -gt 1000) { $details=$details.Substring(0,1000) }
            throw "Native validation $arguments failed (exit $code): $details"
        }
        return $out
    } finally { $process.Dispose() }
}

function Validate-Game([string]$folder) {
    $exe = Game-Exe $folder
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'ZIP has no Windows executable' }
    if ((Get-Item -LiteralPath (Join-Path $folder 'assets/font.gray')).Length -ne 46080) { throw 'Missing font' }
    if ((Get-Item -LiteralPath (Join-Path $folder 'assets/menu.gray')).Length -ne 78336) { throw 'Missing menu font' }
    for ($i=-64; $i -lt 64; $i++) {
        $file = Join-Path $folder "world/row-$i.bin"
        if (-not (Test-Path -LiteralPath $file -PathType Leaf) -or (Get-Item -LiteralPath $file).Length -ne 8388608) {
            throw "Missing terrain row $i"
        }
    }
    # Own the native process handle from Start through ExitCode. The previous
    # Start-Process -PassThru / WaitForExit path rejected real successful
    # Windows builds in all three historical upgrade scenarios.
    $null=Invoke-NativeValidation $exe '--check-install' $folder
    $metadata = Join-Path $folder 'scale-update.json'
    if (Test-Path -LiteralPath $metadata) {
        $info = Get-Content -LiteralPath $metadata -Raw | ConvertFrom-Json
        if ($info.version -match '^v\d+\.\d+\.\d+$') {
            $reported=Invoke-NativeValidation $exe '--version' $folder
            if ($reported.Trim() -cne ('!Scale ' + ([string]$info.version).Substring(1))) {
                throw 'Executable version does not match the published release metadata'
            }
        }
    }
}
# Choose only genuine Windows release assets with SHA-256 provenance.
# The GitHub "latest" release is shared by Linux and Windows.
function Find-WindowsCompatibleRelease($catalog, [bool]$allowPreview) {
    $best=$null
    foreach ($entry in @($catalog)) {
        if (-not $entry -or $entry.draft -or ($entry.prerelease -and -not $allowPreview)) { continue }
        try { $ver=Parse-Version ([string]$entry.tag_name) } catch { continue }
        $tag='v'+$ver.ToString(3)
        $names=@("Scale-$tag-Windows-x64-update.zip","Scale-$tag-Windows-x64.zip",
                 "!Scale-$tag-Windows-x64-update.zip","!Scale-$tag-Windows-x64.zip")
        foreach ($wanted in $names) {
            $matching=@($entry.assets | Where-Object {
                $_.name -ceq $wanted -and $_.state -eq 'uploaded' -and
                $_.size -gt 0 -and $_.size -le 2000000000 -and
                $_.digest -match '^sha256:[a-fA-F0-9]{64}$'
            } | Select-Object -First 1)
            if ($matching.Count -ne 1) { continue }
            try {
                $uri=[uri]$matching[0].browser_download_url
                if ($uri.Scheme -ne 'https' -or $uri.Host -cne 'github.com' -or
                    $uri.AbsolutePath -cne ("/Reblebro/-Scale/releases/download/$tag/" + $wanted) -or
                    $uri.Query -or $uri.Fragment -or $uri.UserInfo -or $uri.Port -notin @(443,-1)) { continue }
            } catch { continue }
            if (-not $best -or $ver -gt $best.Version) {
                $best=@{ Release=$entry; Version=$ver; Asset=$matching[0] }
            }
            break
        }
    }
    return $best
}

# Known immutable published stable scripts have the demonstrated defect.
# Preserve their original bytes and record the local script-only repair.
function Repair-KnownLegacyUpdater([string]$folder,[string]$tag) {
    if ($tag -notin @('v0.8.20','v0.8.21')) { return }
    $destination=Join-Path $folder 'updater/Scale-Updater.ps1'
    if (-not (Test-Path -LiteralPath $destination -PathType Leaf)) { throw 'Historical package has no updater' }
    $old=[IO.File]::ReadAllText($destination)
    if ($old.Contains('# Continuum-Recovery-Protocol: 1')) { return }
    if (-not $old.Contains('New build failed --check-install') -or
        -not $old.Contains('Start-Process -FilePath $exe')) { throw 'Unrecognized historical updater; refusing replacement' }
    $backup=$destination+'.continuum-original'
    if (Test-Path -LiteralPath $backup) { throw 'Uncertain legacy repair state; original backup already exists' }
    $before=(Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant()
    $after=(Get-FileHash -LiteralPath $UpdaterSourcePath -Algorithm SHA256).Hash.ToLowerInvariant()
    $temp=$destination+'.continuum-'+[guid]::NewGuid().ToString('N')+'.tmp'
    try {
        [IO.File]::WriteAllBytes($temp,[IO.File]::ReadAllBytes($UpdaterSourcePath))
        [IO.File]::Replace($temp,$destination,$backup)
        $receipt=@{schema=1;tag=$tag;original_sha256=$before;replacement_sha256=$after;reason='historical-native-validation'} | ConvertTo-Json -Compress
        [IO.File]::WriteAllText((Join-Path $folder '.continuum-updater-repair.json'),$receipt)
        Log-Update "Preserved original $tag updater and installed compatible Continuum bootstrap"
    } finally { if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Force } }
}

function Check-Update {
    if ($env:SteamAppId -or $env:SteamGameId) { return 'steam-managed' }
    [IO.Directory]::CreateDirectory($State) | Out-Null
    # Keep an exclusive OS file handle for the whole transaction.
    # Windows releases the lock automatically if the updater is terminated.
    $lock = Join-Path $State 'update.lock'
    try { $lockStream = [IO.File]::Open($lock,[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None) }
    catch { return 'already-checking' }
    try {
        # Remove abandoned staging files left by terminated updater processes.
        Get-ChildItem -LiteralPath $State -Force -ErrorAction SilentlyContinue |
            Where-Object { (($_.Name -match '^(stage-[0-9a-f]+|download-[0-9a-f]+\.zip)$' -and $_.LastWriteTimeUtc -lt (Get-Date).ToUniversalTime().AddHours(-1)) -or ($_.Name -match '^download-v[0-9]+\.[0-9]+\.[0-9]+\.part$' -and $_.LastWriteTimeUtc -lt (Get-Date).ToUniversalTime().AddDays(-30))) } |
            ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force -Recurse -ErrorAction SilentlyContinue }
        $last = Join-Path $State 'last-check.txt'
        if (-not $Force -and (Test-Path -LiteralPath $last)) {
            [double]$ts = 0
            if ([double]::TryParse(([IO.File]::ReadAllText($last)), [ref]$ts)) {
                $age = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() - $ts
                $ttl = if ((Update-Channel) -eq 'preview') {
                    if ($MenuCheck) { 15 } else { 25 }
                } else {
                    if ($MenuCheck) { 90 } else { 45 }
                }
                if ($age -ge 0 -and $age -lt $ttl) { return 'check-cached' }
            }
        }
        $retry = Get-Retry-State
        if (-not $Force -and $retry -and [double]$retry.until -gt [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()) {
            return 'retry-backoff'
        }
        Set-UpdateStatus 'checking'
        $channel=Update-Channel
        try {
            $endpoint=if ($channel -eq 'preview') { $PreviewApi } else { $Api }
            $release = Invoke-RestMethod -Uri $endpoint -Headers @{'User-Agent'='Scale-Standalone-Updater/1.1';'Accept'='application/vnd.github+json'} -TimeoutSec 8
        } catch {
            Register-UpdateFailure $_.Exception
            Log-Update "GitHub unavailable: $($_.Exception.Message)"
            Set-UpdateStatus 'offline'
            return 'offline'
        }
        # Select the final platform-compatible, checksum-bearing asset before
        # comparing versions or applying quarantine. A fallback must not
        # bypass the blocked-release check, and a broken newest preview
        # must not conceal an older, valid Windows package.
        if ($channel -ne 'preview' -and ($release.draft -or $release.prerelease)) {
            Clear-Retry-State
            return 'no-stable-release'
        }
        $compatible=Find-WindowsCompatibleRelease $release ($channel -eq 'preview')
        if (-not $compatible -and $channel -ne 'preview') {
            try {
                $catalog=Invoke-RestMethod -Uri $PreviewApi -Headers @{
                    'User-Agent'='Scale-Standalone-Updater/1.1'
                    'Accept'='application/vnd.github+json'
                } -TimeoutSec 8
                $compatible=Find-WindowsCompatibleRelease $catalog $false
            } catch {
                Register-UpdateFailure $_.Exception
                Log-Update "Compatible stable catalog check failed: $($_.Exception.Message)"
                Set-UpdateStatus 'offline'
                return 'offline'
            }
        }
        if (-not $compatible) {
            [IO.File]::WriteAllText($last,[string]([DateTimeOffset]::UtcNow.ToUnixTimeSeconds()))
            Clear-Retry-State
            Set-UpdateStatus 'no-compatible-asset'
            return 'no-compatible-asset'
        }
        $release=$compatible.Release
        $latest=$compatible.Version
        $asset=$compatible.Asset
        $current = Current-Game
        # Protect local v0.8.xx source builds even without a manifest or an
        # -alpha suffix. Both launcher checks and menu checks use this guard.
        try {
            $actualBuild = & (Game-Exe $current.Directory) --version 2>$null
            if ($LASTEXITCODE -eq 0 -and $actualBuild -match '^!Scale (\d+\.\d+\.\d+)(?:-[a-zA-Z0-9.-]+)?$') {
                $actualVersion = Parse-Version $Matches[1]
                if ($actualVersion -gt $current.Version -and $latest -le $actualVersion) {
                    Clear-Retry-State
                    Set-UpdateStatus 'development-build-newer'
                    return 'development-build-newer'
                }
            }
        } catch { }
        $now = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
        if ($latest -le $current.Version) {
            [IO.File]::WriteAllText($last, [string]$now)
            Clear-Retry-State
            $resultStatus=if ($channel -eq 'preview') { 'up-to-date-preview' } else { 'up-to-date' }
            Set-UpdateStatus $resultStatus
            return $resultStatus
        }
        $tag = "v$($latest.Major).$($latest.Minor).$($latest.Build)"
        $blocked = Join-Path $State 'blocked.txt'
        if ((Test-Path -LiteralPath $blocked -PathType Leaf) -and
            ([IO.File]::ReadAllText($blocked)).Trim() -ceq $tag) { Set-UpdateStatus 'blocked-release'; return 'blocked-release' }
        $link = [uri]$asset.browser_download_url
        if ($link.Scheme -ne 'https' -or $link.Host -ne 'github.com' -or
            $link.AbsolutePath -cne ("/Reblebro/-Scale/releases/download/$tag/" + [string]$asset.name) -or
            $link.Query -or $link.Fragment -or $link.UserInfo -or $link.Port -notin @(443,-1)) {
            throw 'Unexpected GitHub asset URL'
        }
        if ($asset.size -le 0 -or $asset.size -gt 2000000000 -or $asset.digest -notmatch '^sha256:[A-Fa-f0-9]{64}$') {
            throw 'Release asset needs a valid size and SHA-256 digest'
        }
        [IO.Directory]::CreateDirectory($Versions) | Out-Null
        $target = Join-Path $Versions $tag
        if (-not (Test-Path -LiteralPath $target)) {
            $stage = Join-Path $State ("stage-" + [guid]::NewGuid().ToString('N'))
            $package = Join-Path $State ("download-$tag.part")
            [IO.Directory]::CreateDirectory($stage) | Out-Null
            $downloadComplete = $false
            try {
                Write-Host "!Scale: downloading $tag from GitHub Releases..."
                Set-UpdateStatus "downloading $tag"
                $expectedDigest = ([string]$asset.digest).Substring(7).ToLowerInvariant()
                Download-UpdatePackage $link $package ([long]$asset.size) $expectedDigest
                Set-UpdateStatus "verifying $tag"
                $downloadComplete = $true
                $manifest = Extract-Checked $package $stage
                if ([string]$manifest.version -cne $tag) { throw "Release archive version does not match $tag" }
                if ($manifest.world -eq 'inherit') {
                    if ($manifest.world_format -ne 'terrain-rows-v1') { throw 'Unknown world data format' }
                    Inherit-World $current.Directory $stage
                }
                Validate-Game $stage
                if (-not $release.prerelease) { Repair-KnownLegacyUpdater $stage $tag }
                # Cache provenance ties the extracted version to the asset
                # bytes whose digest was verified. Detect tag reuse.
                $receipt = @{ schema=1; tag=$tag; channel=$(if ($release.prerelease) {'preview'} else {'stable'}); repository='Reblebro/-Scale'; architecture='x64'; platform='windows'; size=[long]$asset.size; sha256=$expectedDigest; asset=[string]$asset.name } | ConvertTo-Json -Compress
                [IO.File]::WriteAllText((Join-Path $stage '.scale-asset-origin.json'), $receipt)
                [IO.Directory]::Move($stage,$target)
            } finally {
                if ($downloadComplete -and (Test-Path -LiteralPath $package)) { Remove-Item -LiteralPath $package -Force }
                if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Force -Recurse }
            }
        } else {
            $onDisk = Join-Path $target 'scale-update.json'
            if (-not (Test-Path -LiteralPath $onDisk)) { throw 'Versioned game lacks metadata' }
            $onDiskMeta = Get-Content -LiteralPath $onDisk -Raw | ConvertFrom-Json
            if ([string]$onDiskMeta.version -cne $tag) { throw 'Versioned game identity mismatch' }
            $origin = Join-Path $target '.scale-asset-origin.json'
            if (Test-Path -LiteralPath $origin -PathType Leaf) {
                $saved = Get-Content -LiteralPath $origin -Raw | ConvertFrom-Json
                $wantedDigest = ([string]$asset.digest).Substring(7).ToLowerInvariant()
                if ([string]$saved.tag -cne $tag -or [long]$saved.size -ne [long]$asset.size -or
                    [string]$saved.sha256 -cne $wantedDigest -or [string]$saved.asset -cne [string]$asset.name) {
                    throw 'Published GitHub asset changed under the same release tag; refusing stale cached files'
                }
            }
            Validate-Game $target
            if (-not $release.prerelease -and (Test-Path -LiteralPath $origin -PathType Leaf)) { Repair-KnownLegacyUpdater $target $tag }
        }
        # Background work is stage-only. Never touch player saves while an
        # active game process could be writing them. The next launch promotes.
        $pending = Join-Path $State 'pending.txt'
        $temporary = Join-Path $State ("pending-" + [guid]::NewGuid().ToString('N'))
        [IO.File]::WriteAllText($temporary,"$tag`n")
        if (Test-Path -LiteralPath $pending) { Replace-StateFile $temporary $pending }
        else { [IO.File]::Move($temporary,$pending) }
        [IO.File]::WriteAllText($last,[string]$now)
        Clear-Retry-State
        Set-UpdateStatus "staged $tag"
        Log-Update "Staged $tag for next launch"
        return "staged $tag"
    } catch {
        Register-UpdateFailure $_.Exception
        Set-UpdateStatus 'update-failed'
        Log-Update "Update failed; current game untouched: $($_.Exception.Message)"
        return 'update-failed'
    } finally { $lockStream.Dispose() }
}


# The direct Windows executable is a synchronous bootstrap: before loading
# a game or save it starts this PowerShell launcher and waits for its exit.
# Exclude ONLY that verified immediate parent, and only for a launch.
# If process inspection is unavailable, conservatively defer promotion.
function Get-DirectBootstrapProcessId {
    if (-not $Launch) { return 0 }
    try {
        $self=Get-CimInstance -ClassName Win32_Process -Filter "ProcessId = $PID" -ErrorAction Stop
        if (-not $self -or -not $self.ParentProcessId) { return 0 }
        $parent=Get-CimInstance -ClassName Win32_Process -Filter "ProcessId = $($self.ParentProcessId)" -ErrorAction Stop
        if (-not $parent -or $parent.Name -ine '!Scale.exe' -or -not $parent.ExecutablePath) { return 0 }
        # Only a no-argument executable launch delegates to the updater.
        if ([string]$parent.CommandLine -notmatch '^\s*(?:"[^"]+"|[^\s"]+)\s*$') { return 0 }
        $file=[IO.Path]::GetFullPath([string]$parent.ExecutablePath)
        $directory=Split-Path -Parent $file
        $canonical=[IO.Path]::GetFullPath((Game-Exe $Root))
        if (-not [string]::Equals($file,$canonical,[StringComparison]::OrdinalIgnoreCase)) {
            $tag=Split-Path -Leaf $directory
            if ($tag -cnotmatch '^v\d+\.\d+\.\d+$') { return 0 }
            $expected=[IO.Path]::GetFullPath((Game-Exe (Join-Path $Versions $tag)))
            if (-not [string]::Equals($file,$expected,[StringComparison]::OrdinalIgnoreCase)) { return 0 }
        }
        if ($parent.CreationDate -gt $self.CreationDate) { return 0 }
        return [int]$parent.ProcessId
    } catch { return 0 }
}

function Promote-Pending {
    # Called synchronously before launching any world, never by the updater worker.
    $pending = Join-Path $State 'pending.txt'
    if (-not (Test-Path -LiteralPath $pending -PathType Leaf)) { return 'no-pending' }
    # A verified direct-launch bootstrap owns no save; all other game
    # processes still block promotion, including explicit diagnostic launches.
    $games=@(Get-Process -Name '!Scale' -ErrorAction SilentlyContinue)
    if ($games.Count -gt 0) {
        $bootstrap=Get-DirectBootstrapProcessId
        if (@($games | Where-Object { $_.Id -ne $bootstrap }).Count -gt 0) { return 'game-running' }
    }
    [IO.Directory]::CreateDirectory($State) | Out-Null
    try { $lockStream = [IO.File]::Open((Join-Path $State 'update.lock'),
        [IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None) }
    catch { return 'update-in-progress' }
    try {
        try {
            $tag = ([IO.File]::ReadAllText($pending)).Trim()
            if ($tag -cnotmatch '^v\d+\.\d+\.\d+$') { throw 'Unsafe staged version tag' }
            $newVersion = Parse-Version $tag
            $current = Current-Game
            if ($newVersion -le $current.Version) {
                Remove-Item -LiteralPath $pending -Force
                return 'already-current'
            }
            $folder = Join-Path $Versions $tag
            $manifest = Join-Path $folder 'scale-update.json'
            if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) { throw 'Missing staged release manifest' }
            $meta = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
            if ($meta.schema -ne 1 -or ([string]$meta.version) -cne $tag) { throw 'Staged release identity mismatch' }
            $origin=Join-Path $folder '.scale-asset-origin.json'
            if (Test-Path -LiteralPath $origin -PathType Leaf) {
                $receipt=Get-Content -LiteralPath $origin -Raw | ConvertFrom-Json
                if ($receipt.channel -eq 'preview' -and (Update-Channel) -ne 'preview') {
                    throw 'Stable activation refused a staged preview release'
                }
            }
            if ($meta.channel -eq 'preview' -and (Update-Channel) -ne 'preview') {
                throw 'Stable activation refused a preview manifest'
            }
            Validate-Game $folder
            Snapshot-Saves $tag
            $previous = if ($current.Directory -eq $Root) { 'root' } else { 'v' + $current.Version.ToString(3) }
            [IO.File]::WriteAllText((Join-Path $State 'previous.txt'),"$previous`n")
            # Arm rollback for *one* fresh activation only. A later unrelated
            # process failure must not undo a previously healthy installation.
            $receiptPath = Join-Path $State 'startup-check.txt'
            $receiptTmp = Join-Path $State ('startup-' + [guid]::NewGuid().ToString('N') + '.tmp')
            [IO.File]::WriteAllText($receiptTmp,"$tag`n")
            if (Test-Path -LiteralPath $receiptPath) { Replace-StateFile $receiptTmp $receiptPath }
            else { [IO.File]::Move($receiptTmp,$receiptPath) }
            $temp = Join-Path $State ("pointer-" + [guid]::NewGuid().ToString('N'))
            [IO.File]::WriteAllText($temp,"$tag`n")
            if (Test-Path -LiteralPath $Pointer) { Replace-StateFile $temp $Pointer }
            else { [IO.File]::Move($temp,$Pointer) }
            Remove-Item -LiteralPath $pending -Force
            Set-UpdateStatus "activated $tag"
            Log-Update "Activated $tag on natural launch"
            return "activated $tag"
        } catch {
            Log-Update "Activation refused; old game retained: $($_.Exception.Message)"
            # Quarantine just the failed version, not all future stable releases.
            try {
                $bad = ([IO.File]::ReadAllText($pending)).Trim()
                if ($bad -match '^v\d+\.\d+\.\d+$') {
                    [IO.File]::WriteAllText((Join-Path $State 'blocked.txt'),"$bad`n")
                }
                Remove-Item -LiteralPath $pending -Force
            } catch { }
            Set-UpdateStatus 'activation-failed'
            return 'activation-failed'
        }
    } finally { $lockStream.Dispose() }
}

function Recover-From-FailedStartup([string]$gameDirectory) {
    # Automatic rollback after a quick launch failure, never mid-session.
    if ($gameDirectory -eq $Root) { return }
    $badTag=Split-Path -Leaf $gameDirectory
    if ($badTag -cnotmatch '^v\d+\.\d+\.\d+$') { return }
    $previousPath=Join-Path $State 'previous.txt'
    if (-not (Test-Path -LiteralPath $previousPath -PathType Leaf)) { return }
    try { $lockStream=[IO.File]::Open((Join-Path $State 'update.lock'),
            [IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None) }
    catch { return }
    try {
        $currentTag=if (Test-Path -LiteralPath $Pointer -PathType Leaf) { ([IO.File]::ReadAllText($Pointer)).Trim() } else { '' }
        if ($currentTag -cne $badTag) { return } # Another update may have completed meanwhile.
        $receiptPath=Join-Path $State 'startup-check.txt'
        if (-not (Test-Path -LiteralPath $receiptPath -PathType Leaf) -or
            ([IO.File]::ReadAllText($receiptPath)).Trim() -cne $badTag) { return }
        $oldTag=([IO.File]::ReadAllText($previousPath)).Trim()
        if ($oldTag -eq 'root') {
            if (-not (Test-Path -LiteralPath (Game-Exe $Root) -PathType Leaf)) { return }
            Remove-Item -LiteralPath $Pointer -Force
        } elseif ($oldTag -match '^v\d+\.\d+\.\d+$') {
            $oldFolder=Join-Path $Versions $oldTag
            if (-not (Test-Path -LiteralPath (Game-Exe $oldFolder) -PathType Leaf)) { return }
            $temp=Join-Path $State ("pointer-"+[guid]::NewGuid().ToString('N'))
            [IO.File]::WriteAllText($temp,"$oldTag`n")
            Replace-StateFile $temp $Pointer
        } else { return }
        Remove-Item -LiteralPath $receiptPath -Force
        [IO.File]::WriteAllText((Join-Path $State 'blocked.txt'),"$badTag`n")
        Set-UpdateStatus "rolled-back $badTag"
        Log-Update "Startup failure; rolled back $badTag to $oldTag. No automatic restart."
    } catch { try { Log-Update "Could not roll back failed startup: $($_.Exception.Message)" } catch { } }
    finally { $lockStream.Dispose() }
}

function Confirm-HealthyStartup([string]$gameDirectory) {
    if ($gameDirectory -eq $Root) { return }
    $tag=Split-Path -Leaf $gameDirectory
    if ($tag -cnotmatch '^v\d+\.\d+\.\d+$') { return }
    try { $lockStream=[IO.File]::Open((Join-Path $State 'update.lock'),
            [IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None) }
    catch { return }
    try {
        $receipt=Join-Path $State 'startup-check.txt'
        if (-not (Test-Path -LiteralPath $receipt -PathType Leaf)) { return }
        $currentTag=if (Test-Path -LiteralPath $Pointer -PathType Leaf) { ([IO.File]::ReadAllText($Pointer)).Trim() } else { '' }
        if ($currentTag -cne $tag -or ([IO.File]::ReadAllText($receipt)).Trim() -cne $tag) { return }
        Remove-Item -LiteralPath $receipt -Force
        Set-UpdateStatus "installed $tag"
        Log-Update "Confirmed startup of $tag; rollback disarmed"
    } finally { $lockStream.Dispose() }
}

# Root bootstrap self-repair: copy only the updater script from a previously
# checksum-validated activated release; never touch the game or player saves.
function Repair-RootBootstrap {
    try {
        $active=Current-Game
        if ($active.Directory -eq $Root) { return }
        $source=Join-Path $active.Directory 'updater/Scale-Updater.ps1'
        $destination=Join-Path $Root 'updater/Scale-Updater.ps1'
        if (-not (Test-Path -LiteralPath $source -PathType Leaf) -or
            -not (Test-Path -LiteralPath $destination -PathType Leaf) -or
            -not [string]::Equals([IO.Path]::GetFullPath($source),$UpdaterSourcePath,
                                  [StringComparison]::OrdinalIgnoreCase)) { return }
        $tag='v'+$active.Version.ToString(3)
        $metadata=Get-Content -LiteralPath (Join-Path $active.Directory 'scale-update.json') -Raw | ConvertFrom-Json
        $receipt=Get-Content -LiteralPath (Join-Path $active.Directory '.scale-asset-origin.json') -Raw | ConvertFrom-Json
        if ($metadata.schema -ne 1 -or [string]$metadata.version -cne $tag -or
            [string]$receipt.tag -cne $tag -or
            [string]$receipt.sha256 -notmatch '^[0-9a-fA-F]{64}$') { return }
        if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -eq
            (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash) { return }
        $temporary=Join-Path (Split-Path -Parent $destination) ('bootstrap-'+[guid]::NewGuid().ToString('N')+'.tmp')
        try {
            [IO.File]::WriteAllBytes($temporary,[IO.File]::ReadAllBytes($source))
            [IO.File]::Replace($temporary,$destination,($destination+'.previous'))
            Log-Update "Updated permanent launcher bootstrap from $tag; previous version backed up"
        } finally {
            if (Test-Path -LiteralPath $temporary) {
                Remove-Item -LiteralPath $temporary -Force -ErrorAction SilentlyContinue
            }
        }
    } catch {
        # Read-only roots and currently open scripts are recoverable.
        try { Log-Update "Root bootstrap refresh postponed: $($_.Exception.Message)" } catch { }
    }
}

# Optional explicit recovery for a late runtime failure, no restart required.
if ($Rollback) {
    $selected=Current-Game
    if ($selected.Directory -eq $Root) { Write-Host 'Already using the base game.'; return }
    Recover-From-FailedStartup $selected.Directory
    Write-Host 'Rollback requested; saved worlds and version folders preserved.'
    return
}

# Stable-only updates are checked once per launch and at most once hourly.
# Never block the game startup on network, ZIP extraction, or a failure.
if ($GameArguments.Count -gt 0 -and $GameArguments[0] -eq '--skip-update') {
    $SkipUpdate = $true
    $GameArguments = @($GameArguments | Select-Object -Skip 1)
} elseif ($GameArguments.Count -gt 0 -and $GameArguments[0] -eq '--force-update') {
    $Force = $true
    $GameArguments = @($GameArguments | Select-Object -Skip 1)
}
# Handoff MUST occur before the root launcher acquires its session mutex.
# Previously the root script delegated only background checks and ran its old
# launch code forever, ignoring updater fixes bundled with the current game.
if (-not $Delegated) {
    $active=Current-Game
    $next=Join-Path $active.Directory 'updater/Scale-Updater.ps1'
    if ($active.Directory -ne $Root -and (Test-Path -LiteralPath $next -PathType Leaf) -and
        -not [string]::Equals([IO.Path]::GetFullPath($next),$UpdaterSourcePath,
                             [StringComparison]::OrdinalIgnoreCase)) {
        try {
            $meta=Get-Content -LiteralPath (Join-Path $active.Directory 'scale-update.json') -Raw | ConvertFrom-Json
            if ($meta.schema -eq 1 -and [string]$meta.version -ceq ('v'+$active.Version.ToString(3))) {
                & $next -Root $Root -Force:$Force -SkipUpdate:$SkipUpdate -Launch:$Launch -Delegated -BackgroundCheck:$BackgroundCheck -MenuCheck:$MenuCheck @GameArguments
                if ($Launch) { exit $LASTEXITCODE }
                return
            }
        } catch {
            # No update may prevent an existing installation from launching.
            try { Log-Update "Versioned updater handoff failed: $($_.Exception.Message)" } catch { }
        }
    }
}
if ($Launch) {
    # Process enumeration alone has a check-to-start race: two launchers can
    # both see 'no game running', then activate/update against the same saves.
    # A named kernel mutex is tied to the canonical install path and held
    # from BEFORE activation until AFTER game exit and startup confirmation.
    $rootKey = [IO.Path]::GetFullPath($Root).TrimEnd([char[]]@('\','/')).ToUpperInvariant()
    $hash = [Security.Cryptography.SHA256]::Create()
    try { $keyBytes = $hash.ComputeHash([Text.Encoding]::UTF8.GetBytes($rootKey)) }
    finally { $hash.Dispose() }
    $sessionName = 'Local\ScaleSession-' + [BitConverter]::ToString($keyBytes).Replace('-','')
    $session = [System.Threading.Mutex]::new($false, $sessionName)
    $sessionOwned = $false
    try {
        try { $sessionOwned = $session.WaitOne(0) }
        catch [Threading.AbandonedMutexException] { $sessionOwned = $true }
        if (-not $sessionOwned) {
            [Console]::Error.WriteLine('!Scale: a game session is already running from this installation.')
            exit 2
        }
    # Keep the session mutex across one safe menu-triggered restart.
    for ($launchAttempt=0; $launchAttempt -lt 2; $launchAttempt++) {
    # Freeze the selected executable *before* starting the background worker.
    # The worker may promote current.txt while the current game is already playing.
    # No open save or running process is ever replaced or restarted.
    if (-not $SkipUpdate) { $activation=Promote-Pending }
    $selected = Current-Game
    $game = Game-Exe $selected.Directory
    if (-not (Test-Path -LiteralPath $game -PathType Leaf)) { throw 'No runnable game found' }
    if (-not $SkipUpdate -and -not $env:SCALE_DISABLE_UPDATE_CHECKS -and $launchAttempt -eq 0) {
        try {
            # File paths on Windows cannot contain literal double quotes.
            $workerArgs = @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass',
                '-File', ('"' + $PSCommandPath + '"'), '-Root', ('"' + $Root + '"'), '-BackgroundCheck')
            if ($Force) { $workerArgs += '-Force' }
            Start-Process -FilePath 'powershell.exe' -ArgumentList $workerArgs -WindowStyle Hidden | Out-Null
        } catch {
            # Even a failed updater bootstrap must never prevent the player from playing.
            try { Log-Update "Background updater could not start: $($_.Exception.Message)" } catch { }
        }
    }
    Push-Location $Root
    $priorLauncherMarker=$env:SCALE_UPDATER_LAUNCHER
    $priorDisabledMarker=$env:SCALE_DISABLE_UPDATE_CHECKS
    $env:SCALE_UPDATER_LAUNCHER='1'
    # --skip-update must suppress the in-game main-menu check as well.
    if ($SkipUpdate) { $env:SCALE_DISABLE_UPDATE_CHECKS='1' }
    $start=Get-Date
    $result=1
    try {
        & $game @GameArguments
        $result=$LASTEXITCODE
    } catch {
        try { Log-Update "Game process failed: $($_.Exception.Message)" } catch { }
    } finally {
        if ($null -eq $priorLauncherMarker) { Remove-Item Env:SCALE_UPDATER_LAUNCHER -ErrorAction SilentlyContinue }
        else { $env:SCALE_UPDATER_LAUNCHER=$priorLauncherMarker }
        if ($null -eq $priorDisabledMarker) { Remove-Item Env:SCALE_DISABLE_UPDATE_CHECKS -ErrorAction SilentlyContinue }
        else { $env:SCALE_DISABLE_UPDATE_CHECKS=$priorDisabledMarker }
        Pop-Location
    }
    if ($result -eq 42 -and -not $SkipUpdate -and $launchAttempt -eq 0 -and
        (Test-Path -LiteralPath (Join-Path $State 'pending.txt') -PathType Leaf)) {
        Confirm-HealthyStartup $selected.Directory
        $env:SCALE_UPDATE_RESTARTED='1'
        Log-Update 'Safe main-menu update restart'
        continue
    }
    if ($result -ne 0 -and $result -ne 42 -and ((Get-Date)-$start).TotalSeconds -lt 30) {
        Recover-From-FailedStartup $selected.Directory
    } else {
        Confirm-HealthyStartup $selected.Directory
    }
    if ($result -eq 42) { $result=0 }
    break
    }
    } finally {
        if ($sessionOwned) { $session.ReleaseMutex() }
        $session.Dispose()
    }
    exit $result
}
$status = if ($SkipUpdate) { 'skipped-by-user' } else { Check-Update }
if (-not $SkipUpdate -and -not $Launch) { Repair-RootBootstrap }
if (-not $BackgroundCheck) { Write-Host "!Scale updater: $status" }
