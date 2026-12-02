# Run only with isolated test profiles and actual GitHub stable archives.
param(
    [Parameter(Mandatory=$true)][string]$CandidateZip,
    [Parameter(Mandatory=$true)][string]$CandidateMetadata,
    [Parameter(Mandatory=$true)][string]$RecoveryBundle
)
$ErrorActionPreference='Stop'
$repo='Reblebro/-Scale'
$history=Join-Path ([IO.Path]::GetTempPath()) ('foundry-history-'+[guid]::NewGuid().ToString('N'))
$test=Join-Path $PSScriptRoot 'stable_immersion_acceptance_windows.ps1'
New-Item -ItemType Directory -Path $history | Out-Null
try {
    foreach ($tag in @('v0.8.25','v0.8.18','v0.8.20','v0.8.21','v0.8.24')) {
        $name="Scale-$tag-Windows-x64.zip"
        $archive=Join-Path $history $name
        $metadata=Join-Path $history "$tag.json"
        gh release download $tag --repo $repo --pattern $name --dir $history
        if ($LASTEXITCODE -ne 0) { throw "Missing published archive $tag" }
        gh api "repos/$repo/releases/tags/$tag" > $metadata
        if ($LASTEXITCODE -ne 0) { throw "Missing published metadata $tag" }
        $mode=if ($tag -ceq 'v0.8.25') { 'recovery-refusal' } else { 'recovery' }
        powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $test -OldTag $tag -NewTag v0.8.26 -Mode $mode -OldZip $archive -OldMetadata $metadata -NewZip $CandidateZip -NewMetadata $CandidateMetadata -RecoveryBundle $RecoveryBundle
        if ($LASTEXITCODE -ne 0) { throw "Historical recovery matrix failed: $tag ($mode)" }
        Remove-Item -LiteralPath $archive -Force
    }
    Write-Host 'PASS: all four affected published stable recovery routes and unaffected Ascension refusal'
} finally {
    Remove-Item -LiteralPath $history -Recurse -Force -ErrorAction SilentlyContinue
}
