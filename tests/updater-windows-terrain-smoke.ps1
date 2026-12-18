# Run the production selector, checked extraction and staging with isolated local bytes.
# Stub metadata, transport, and the final native validator, not the release decision.
$ErrorActionPreference='Stop'
$source=Join-Path (Split-Path -Parent $PSScriptRoot) 'updater/Scale-Updater.ps1'
$fixtureRoot=Join-Path ([IO.Path]::GetTempPath()) ('scale-terrain-fallback-'+[guid]::NewGuid().ToString('N'))
try {
    [IO.Directory]::CreateDirectory($fixtureRoot) | Out-Null
    . $source -Root $fixtureRoot -SkipUpdate -Force -Delegated | Out-Null
    $tag='v0.8.27'
    $fullName="Scale-$tag-Windows-x64.zip"
    $compactName="!Scale-$tag-Windows-x64-update.zip"
    function Make-Asset([string]$name,[string]$terrain) {
        $path=Join-Path $fixtureRoot $name
        $zip=[IO.Compression.ZipFile]::Open($path,[IO.Compression.ZipArchiveMode]::Create)
        try {
            $entries=@{'!Scale.exe'='fake-game'; 'scale-update.json'=(@{
                schema=1;version=$tag;world=$terrain;world_format='terrain-rows-v1';channel='stable'
            } | ConvertTo-Json -Compress)}
            if ($terrain -eq 'bundled') { $entries['world/row-0.bin']='replacement terrain' }
            foreach ($key in $entries.Keys) {
                $stream=$zip.CreateEntry($key).Open()
                $writer=[IO.StreamWriter]::new($stream)
                try { $writer.Write([string]$entries[$key]) } finally { $writer.Dispose() }
            }
        } finally { $zip.Dispose() }
        [pscustomobject]@{
            name=$name;state='uploaded';size=(Get-Item -LiteralPath $path).Length
            digest=('sha256:'+(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant())
            browser_download_url="https://github.com/Reblebro/-Scale/releases/download/$tag/$name"
        }
    }

    $full=Make-Asset $fullName bundled
    $compact=Make-Asset $compactName inherit
    $script:Release=[pscustomobject]@{tag_name=$tag;draft=$false;prerelease=$false;assets=@($full,$compact)}
    $script:Downloads=@()
    function Invoke-RestMethod {
        param($Uri,$Headers,$TimeoutSec)
        if ([string]$Uri -cne $Api) { throw 'Unexpected metadata request' }
        return $script:Release
    }
    function Download-UpdatePackage {
        param($link,$file,$expectedSize,$expectedDigest)
        $name=[IO.Path]::GetFileName($link.AbsolutePath)
        $path=Join-Path $fixtureRoot $name
        $script:Downloads+=@($name)
        if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() -cne $expectedDigest -or
            (Get-Item -LiteralPath $path).Length -ne $expectedSize) { throw 'Injected download digest failure' }
        if ($name -eq $fullName -and [IO.Path]::GetFileName($file) -cne "download-$tag.full.part") {
            throw 'Full fallback reused a compact partial'
        }
        Copy-Item -LiteralPath $path -Destination $file
    }
    function Invoke-NativeValidation { param($exe,$arguments,$folder,$timeout) return '!Scale 0.8.25' }
    function Validate-Game([string]$folder) {
        if (-not (Test-Path -LiteralPath (Join-Path $folder '!Scale.exe') -PathType Leaf) -or
            -not (Test-Path -LiteralPath (Join-Path $folder 'world/row-0.bin') -PathType Leaf)) {
            throw 'Fixture validation failed'
        }
    }
    function Fake-Install([string]$name) {
        $script:Root=Join-Path $fixtureRoot $name
        $script:State=Join-Path $Root '.scale-updates'
        $script:Versions=Join-Path $State 'versions'
        $script:Pointer=Join-Path $State 'current.txt'
        [IO.Directory]::CreateDirectory($State) | Out-Null
        [IO.File]::WriteAllText((Join-Path $Root '!Scale.exe'),'original')
        [IO.File]::WriteAllText((Join-Path $Root 'scale-update.json'),'{"schema":1,"version":"v0.8.25","channel":"stable"}')
        $script:Downloads=@()
    }
    function Make-Terrain {
        $world=Join-Path $Root 'world'
        [IO.Directory]::CreateDirectory($world) | Out-Null
        $file=Join-Path $world 'row--64.bin'
        if (-not (Test-Path -LiteralPath $file)) {
            $row=[IO.File]::Open($file,[IO.FileMode]::CreateNew)
            try { $row.SetLength(8388608) } finally { $row.Dispose() }
            for ($i=-63; $i -lt 64; $i++) {
                New-Item -ItemType HardLink -Path (Join-Path $world "row-$i.bin") -Target $file | Out-Null
            }
        }
    }
    function Assert-Run([string]$status,[string[]]$expectedDownloads) {
        $actual=Check-Update
        if ($actual -cne $status) { throw "Expected '$status', got '$actual'" }
        if (($script:Downloads -join ',') -cne ($expectedDownloads -join ',')) {
            throw "Unexpected candidate(s) $($script:Downloads -join ',')"
        }
        if (([IO.File]::ReadAllText((Join-Path $Root '!Scale.exe'))) -cne 'original' -or
            (Test-Path -LiteralPath $Pointer)) { throw 'Background check changed the installed executable' }
        if ((Test-Path -LiteralPath (Join-Path $State 'pending.txt')) -ne ($status -like 'staged *')) {
            throw 'Unexpected pending version state'
        }
    }
    Fake-Install 'missing-terrain'
    $oldPartial=Join-Path $State "download-$tag.part"
    [IO.File]::WriteAllText($oldPartial,'compact prefix')
    Assert-Run "staged $tag" @($fullName)
    if ([IO.File]::ReadAllText($oldPartial) -cne 'compact prefix') { throw 'Compact resume cache changed' }
    $receipt=Get-Content -LiteralPath (Join-Path $Versions "$tag/.scale-asset-origin.json") -Raw | ConvertFrom-Json
    if ($receipt.asset -cne $fullName -or $receipt.sha256 -cne $full.digest.Substring(7)) {
        throw 'Wrong fallback provenance'
    }
    Make-Terrain
    $script:Downloads=@()
    Assert-Run "staged $tag" @()
    Fake-Install 'complete-terrain'
    Make-Terrain
    Assert-Run "staged $tag" @($compactName)

    Fake-Install 'invalid-digest'
    $validDigest=$full.digest
    $full.digest='sha256:'+('a'*64)
    Assert-Run 'update-failed' @($fullName)
    $full.digest=$validDigest
    Fake-Install 'invalid-full-url'
    $full.browser_download_url="https://example.invalid/$fullName"
    Assert-Run 'update-failed' @($compactName)
    Write-Host 'PASS: damaged installation selects only verified full sibling; healthy install stays compact; no failed or unverified staging.'
} finally {
    Remove-Item -LiteralPath $fixtureRoot -Recurse -Force -ErrorAction SilentlyContinue
}
