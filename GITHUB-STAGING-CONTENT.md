# Source payload for GitHub branch files

@@@BEGIN steam_installer.py@@@
#!/usr/bin/env python3
"""Install a complete, verified !Scale GitHub release in a discovered Steam library.

Requires Python 3.9+. An installation directory does not automatically register
as an owned Steam game or add a Steam shortcut. Existing installs are preserved
unless --replace is explicitly supplied. Never writes to per-user save data.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import time
import urllib.request
import zipfile

OWNER_REPO = 'Reblebro/-Scale'
API = f'https://api.github.com/repos/{OWNER_REPO}/releases/latest'
TAG = re.compile(r'^v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$')
MAX_ARCHIVE = 2_000_000_000
MAX_UNCOMPRESSED = 4_000_000_000
MAX_FILES = 2000
ROW_SIZE = 8_388_608
FONTS = {'assets/font.gray': 46080, 'assets/menu.gray': 78336}
ROOT_FILES = {'scale-frontier', '!Scale.exe', 'SDL2.dll', 'SDL2-LICENSE.txt',
              'README.txt', 'README.md', 'scale-update.json', 'Play-!Scale.sh',
              'Play-!Scale.cmd', 'Recover-!Scale.cmd', 'Start Here.txt', 'UPDATER-README.txt'}
PLATFORM = 'Windows' if os.name == 'nt' else 'Linux'

class InstallError(RuntimeError):
    pass


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for piece in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(piece)
    return digest.hexdigest()


def existing_steam_roots() -> list[Path]:
    roots = []
    home = Path.home()
    if os.name == 'nt':
        try:
            import winreg
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r'Software\Valve\Steam') as key:
                roots.append(Path(winreg.QueryValueEx(key, 'SteamPath')[0]))
        except (ImportError, OSError):
            pass
        roots += [Path(os.environ.get('PROGRAMFILES(X86)', r'C:\Program Files (x86)')) / 'Steam',
                  Path(os.environ.get('PROGRAMFILES', r'C:\Program Files')) / 'Steam']
    else:
        roots += [home / '.steam/root', home / '.steam/steam', home / '.local/share/Steam',
                  home / '.var/app/com.valvesoftware.Steam/.local/share/Steam']
    return roots


def steam_libraries() -> list[Path]:
    results: list[Path] = []
    for root in existing_steam_roots():
        if not root.exists():
            continue
        results.append(root)
        vdf = root / 'steamapps/libraryfolders.vdf'
        if not vdf.is_file():
            continue
        try:
            raw = vdf.read_text(encoding='utf-8-sig', errors='replace')
            # Both old-style and new-style Steam libraryfolders.vdf formats.
            for value in re.findall(r'(?m)^\s*"path"\s+"((?:\\.|[^"\\])*)"', raw, flags=re.I):
                library = value.replace('\\\\', '\\').replace('\\"', '"')
                results.append(Path(library))
        except OSError:
            pass
    ordered = []
    for candidate in results:
        path = candidate.expanduser().resolve()
        if (path / 'steamapps').is_dir() and path not in ordered:
            ordered.append(path)
    return ordered


def choose_library(explicit: str | None) -> Path:
    if explicit:
        root = Path(explicit).expanduser().resolve()
        if not (root / 'steamapps').is_dir():
            raise InstallError('The selected folder does not contain steamapps/: ' + str(root))
        return root
    found = steam_libraries()
    if not found:
        raise InstallError('No Steam library was discovered. Pass --steam-library with its root folder.')
    for root in found:
        if (root / 'steamapps/common/!Scale').exists():
            return root
    return found[0]


def fetch_release(platform: str) -> tuple[dict, dict]:
    req = urllib.request.Request(API, headers={
        'Accept': 'application/vnd.github+json', 'User-Agent': 'Scale-Steam-Installer/1.0'})
    with urllib.request.urlopen(req, timeout=12) as response:
        body = response.read(512 * 1024 + 1)
    if len(body) > 512 * 1024:
        raise InstallError('GitHub release response is too large')
    release = json.loads(body)
    if not isinstance(release, dict) or release.get('draft') or release.get('prerelease'):
        raise InstallError('GitHub did not return a published stable release')
    tag = release.get('tag_name', '')
    if not isinstance(tag, str) or not TAG.fullmatch(tag):
        raise InstallError('Invalid release tag')
    # Full packages only. Delta packages depend on an existing world installation.
    names = [f'!Scale-{tag}-{platform}-x64.zip', f'Scale-{tag}-{platform}-x64.zip']
    for name in names:
        for asset in release.get('assets', []):
            if asset.get('name') == name and asset.get('state', 'uploaded') == 'uploaded':
                from urllib.parse import urlsplit
                uri = urlsplit(asset.get('browser_download_url', ''))
                if (uri.scheme != 'https' or uri.hostname != 'github.com' or uri.port not in (None, 443)
                        or uri.username or uri.password or uri.query or uri.fragment
                        or uri.path != f'/{OWNER_REPO}/releases/download/{tag}/{name}'):
                    raise InstallError('Unexpected release download URL')
                if (not isinstance(asset.get('size'), int) or not 0 < asset['size'] <= MAX_ARCHIVE
                        or not re.fullmatch(r'sha256:[a-fA-F0-9]{64}', str(asset.get('digest', '')))):
                    raise InstallError('Stable release asset lacks valid size and SHA-256 digest')
                return release, asset
    raise InstallError(f'No complete {platform} game ZIP is published for {tag}')


def download(asset: dict, out: Path) -> None:
    req = urllib.request.Request(asset['browser_download_url'], headers={'User-Agent':'Scale-Steam-Installer/1.0'})
    with urllib.request.urlopen(req, timeout=30) as response, out.open('wb') as dest:
        if response.geturl().split(':', 1)[0] != 'https':
            raise InstallError('Download redirected away from HTTPS')
        count = 0
        start = time.monotonic()
        while chunk := response.read(1024 * 1024):
            count += len(chunk)
            if count > asset['size'] or time.monotonic() - start > 600:
                raise InstallError('Download exceeded expected size or time limit')
            dest.write(chunk)
    if out.stat().st_size != asset['size'] or sha256(out) != asset['digest'].split(':', 1)[1].lower():
        raise InstallError('GitHub download failed size or SHA-256 verification')


def inspect_zip(archive: Path, platform: str, expected_tag: str | None) -> str:
    with zipfile.ZipFile(archive) as z:
        members = z.infolist()
        if len(members) > MAX_FILES or sum(i.file_size for i in members) > MAX_UNCOMPRESSED:
            raise InstallError('Archive exceeds extraction limits')
        seen: set[str] = set()
        for info in members:
            name = info.filename
            p = PurePosixPath(name)
            parts = name.split('/')
            if (not name or name.startswith('/') or '\\' in name or '\x00' in name
                    or any(part in ('', '.', '..') for part in parts[:-1])
                    or any(':' in part or part.endswith((' ', '.')) for part in p.parts)
                    or (len(p.parts) == 1 and p.parts[0].endswith((':', ' ')))):
                raise InstallError('Unsafe archive member: ' + name)
            key = name.rstrip('/').casefold()
            if (p.parts[0] not in ('assets', 'world', 'updater')
                    and (len(p.parts) != 1 or p.parts[0] not in ROOT_FILES)):
                raise InstallError('Unexpected release archive path: ' + name)
            if key in seen:
                raise InstallError('Duplicate ZIP member: ' + name)
            seen.add(key)
            mode = (info.external_attr >> 16) & 0o170000
            if mode not in (0, stat.S_IFREG, stat.S_IFDIR):
                raise InstallError('Archive links and special files are unsupported')
        required = ['scale-update.json', 'assets/font.gray','assets/menu.gray',
                    'updater/scale_update.py' if platform == 'Linux' else 'updater/Scale-Updater.ps1',
                    'Play-!Scale.sh' if platform == 'Linux' else 'Play-!Scale.cmd',
                    'scale-frontier' if platform == 'Linux' else '!Scale.exe']
        if platform == 'Windows':
            required.append('SDL2.dll')
        for name in required:
            if name.casefold() not in seen:
                raise InstallError('Complete release ZIP is missing: ' + name)
        manifest = json.loads(z.read('scale-update.json'))
        if not isinstance(manifest, dict) or manifest.get('schema') != 1 or manifest.get('world') != 'bundled':
            raise InstallError('Steam installer requires a complete bundled-world release')
        tag = manifest.get('version', '')
        if not isinstance(tag, str) or not TAG.fullmatch(tag) or (expected_tag and tag != expected_tag):
            raise InstallError('Release manifest version disagrees with GitHub')
        for name, expected in FONTS.items():
            if z.getinfo(name).file_size != expected:
                raise InstallError('Incorrect font payload: ' + name)
        for index in range(-64, 64):
            name = f'world/row-{index}.bin'
            if name.casefold() not in seen or z.getinfo(name).file_size != ROW_SIZE:
                raise InstallError('Missing or invalid terrain row: ' + name)
        if z.testzip() is not None:
            raise InstallError('Damaged ZIP member detected')
        return tag


def verify_executable(folder: Path, tag: str, platform: str) -> None:
    exe = folder / ('!Scale.exe' if platform == 'Windows' else 'scale-frontier')
    if platform == 'Linux':
        exe.chmod(exe.stat().st_mode | stat.S_IXUSR)
        launch = folder / 'Play-!Scale.sh'
        launch.chmod(launch.stat().st_mode | stat.S_IXUSR)
    for args, expected in [(('--version',), f'!Scale {tag[1:]}'), (('--check-install',), None)]:
        result = subprocess.run([str(exe), *args], cwd=folder, capture_output=True, text=True,
                                timeout=75, check=False)
        if result.returncode or (expected and result.stdout.strip() != expected):
            raise InstallError(f'Extracted {platform} binary failed {args[0]}: '
                               + (result.stderr or result.stdout)[-400:])


def ensure_not_steam_owned(root: Path, install_name: str) -> None:
    for manifest in (root / 'steamapps').glob('appmanifest_*.acf'):
        try:
            raw = manifest.read_text(encoding='utf-8-sig', errors='replace')
        except OSError:
            continue
        if re.search(r'"installdir"\s+"' + re.escape(install_name) + r'"', raw, re.I):
            raise InstallError('Steam itself manages this game directory; refusing to overwrite Steam-owned files')


def install(archive: Path, library: Path, tag: str, platform: str, replace: bool) -> Path:
    common = library / 'steamapps/common'
    if not common.is_dir() or common.is_symlink():
        raise InstallError('Steam common library is missing or is an unsafe link')
    target = common / '!Scale'
    if target.is_symlink():
        raise InstallError('Installation destination is a symbolic link')
    ensure_not_steam_owned(library, '!Scale')
    if target.exists() and not replace:
        raise InstallError('!Scale is already installed. Use --replace to back it up and install this version.')
    if target.exists() and not target.is_dir():
        raise InstallError('Existing !Scale path is not a directory')
    stage = Path(tempfile.mkdtemp(prefix='.scale-install-', dir=common))
    old = None
    try:
        with zipfile.ZipFile(archive) as z:
            for info in z.infolist():
                name = info.filename
                path = stage / name
                if info.is_dir():
                    path.mkdir(parents=True, exist_ok=True)
                    continue
                path.parent.mkdir(parents=True, exist_ok=True)
                with z.open(info) as source, path.open('wb') as dest:
                    shutil.copyfileobj(source, dest, 1024 * 1024)
        verify_executable(stage, tag, platform)
        if target.exists():
            backup_dir = library / 'steamapps/.scale-install-backups'
            backup_dir.mkdir(parents=True, exist_ok=True)
            old = backup_dir / ('!Scale-' + time.strftime('%Y%m%d-%H%M%S') + '-' + str(os.getpid()))
            target.rename(old)
        try:
            stage.rename(target)
        except Exception:
            if old is not None and not target.exists():
                old.rename(target)
            raise
        print('Installed !Scale', tag, 'to', target)
        if old:
            print('Previous installation preserved at', old)
        print('Launch via', target / ('Play-!Scale.cmd' if platform == 'Windows' else 'Play-!Scale.sh'))
        print('Steam does not automatically add standalone folders as owned games or shortcuts.')
        return target
    finally:
        if stage.exists():
            shutil.rmtree(stage)


def main() -> int:
    p = argparse.ArgumentParser(description='Install a verified !Scale stable release into a Steam library')
    source = p.add_mutually_exclusive_group(required=True)
    source.add_argument('--archive', type=Path, help='a complete Linux/Windows release ZIP')
    source.add_argument('--latest', action='store_true', help='download the latest stable release from GitHub')
    p.add_argument('--steam-library', help='Steam library root; automatically detected by default')
    p.add_argument('--replace', action='store_true', help='back up an existing !Scale installation before replacement')
    p.add_argument('--dry-run', action='store_true', help='validate archive and destination without extraction')
    args = p.parse_args()
    try:
        library = choose_library(args.steam_library)
        target = library / 'steamapps/common/!Scale'
        if args.latest:
            release, asset = fetch_release(PLATFORM)
            print('Stable GitHub release:', release['tag_name'])
            if args.dry_run:
                print('Steam destination:', target)
                print('Asset:', asset['name'], asset['size'], 'bytes')
                return 0
            with tempfile.TemporaryDirectory(prefix='scale-download-') as td:
                archive = Path(td) / asset['name']
                download(asset, archive)
                tag = inspect_zip(archive, PLATFORM, release['tag_name'])
                install(archive, library, tag, PLATFORM, args.replace)
        else:
            archive = args.archive.expanduser().resolve()
            tag = inspect_zip(archive, PLATFORM, None)
            print('Validated local archive:', archive.name, tag)
            if args.dry_run:
                print('Steam destination:', target)
                return 0
            install(archive, library, tag, PLATFORM, args.replace)
        return 0
    except (InstallError, OSError, ValueError, RuntimeError, zipfile.BadZipFile,
            subprocess.SubprocessError) as e:
        print('INSTALL BLOCKED:', e, file=sys.stderr)
        return 2

if __name__ == '__main__':
    raise SystemExit(main())

@@@END steam_installer.py@@@

@@@BEGIN Install-Scale-to-Steam.sh@@@
#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
if ! command -v python3 >/dev/null 2>&1; then
    echo '!Scale requires Python 3 for verified Steam installation.' >&2
    exit 2
fi
if [ "$#" -eq 0 ]; then set -- --latest; fi
exec python3 "$HERE/steam_installer.py" "$@"

@@@END Install-Scale-to-Steam.sh@@@

@@@BEGIN Install-Scale-to-Steam.ps1@@@
# !Scale installer for Windows 10/11 (PowerShell 5.1, .NET Framework 4.7+).
# Installs only a complete SHA-256 verified release, never a delta archive.
param(
    [string]$Archive = '',
    [string]$SteamLibrary = '',
    [switch]$Replace,
    [switch]$DryRun
)
$ErrorActionPreference='Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$api='https://api.github.com/repos/Reblebro/-Scale/releases/latest'

function Fail([string]$Message) { throw "INSTALL BLOCKED: $Message" }
function Resolve-SteamRoot {
    if ($SteamLibrary) {
        $root=[IO.Path]::GetFullPath($SteamLibrary)
        if (-not (Test-Path -LiteralPath (Join-Path $root 'steamapps') -PathType Container)) { Fail 'Steam library must contain steamapps' }
        return $root
    }
    $roots=@()
    try { $roots += (Get-ItemProperty -Path 'HKCU:\Software\Valve\Steam' -ErrorAction Stop).SteamPath } catch {}
    $roots += @( (Join-Path ${env:ProgramFiles(x86)} 'Steam'),(Join-Path $env:ProgramFiles 'Steam') )
    $libraries=New-Object 'System.Collections.Generic.List[string]'
    foreach ($root in $roots) {
        if (-not $root -or -not (Test-Path -LiteralPath $root -PathType Container)) { continue }
        $libraries.Add($root)
        $vdf=Join-Path $root 'steamapps\libraryfolders.vdf'
        if (Test-Path -LiteralPath $vdf -PathType Leaf) {
            $content=Get-Content -Raw -LiteralPath $vdf
            foreach($match in [regex]::Matches($content,'(?m)^\s*"path"\s+"([^\r\n"]+)"')) {
                $libraries.Add($match.Groups[1].Value.Replace('\\','\'))
            }
        }
    }
    $found=@($libraries | Where-Object { $_ -and (Test-Path -LiteralPath (Join-Path $_ 'steamapps') -PathType Container) } | Select-Object -Unique)
    if (-not $found.Count) { Fail 'No Steam library found; provide -SteamLibrary with its root folder' }
    foreach($root in $found) { if (Test-Path -LiteralPath (Join-Path $root 'steamapps\common\!Scale')) { return $root } }
    return $found[0]
}
function Check-SteamManaged([string]$Root) {
    foreach($file in @(Get-ChildItem -LiteralPath (Join-Path $Root 'steamapps') -Filter 'appmanifest_*.acf' -File -ErrorAction SilentlyContinue)) {
        if ((Get-Content -Raw -LiteralPath $file.FullName) -match '(?i)"installdir"\s+"!Scale"') {
            Fail 'Steam manages !Scale in this folder. Installer will not overwrite a Steam-owned game.'
        }
    }
}
function Inspect-Archive([string]$Path, [string]$ExpectedTag) {
    $zip=[IO.Compression.ZipFile]::OpenRead($Path)
    try {
        if ($zip.Entries.Count -gt 2000) { Fail 'Archive contains too many entries' }
        $total=[long]0
        $files=@{}
        $allowed=@{'scale-frontier'=1;'!Scale.exe'=1;'SDL2.dll'=1;'SDL2-LICENSE.txt'=1;'README.txt'=1;'README.md'=1;'scale-update.json'=1;'Play-!Scale.sh'=1;'Play-!Scale.cmd'=1;'Recover-!Scale.cmd'=1;'Start Here.txt'=1;'UPDATER-README.txt'=1}
        foreach($entry in $zip.Entries) {
            $name=$entry.FullName
            if ($name.StartsWith('/') -or $name.Contains('\') -or $name.Contains(':') -or
                $name.Contains([char]0) -or ($name.Split('/') | Where-Object { $_ -eq '.' -or $_ -eq '..' }).Count -gt 0) {
                Fail "Unsafe archive filename: $name"
            }
            $segments=$name.TrimEnd('/').Split('/')
            if ($segments.Length -eq 0 -or @('world','assets','updater') -cnotcontains $segments[0]) {
                if ($segments.Length -ne 1 -or -not $allowed.ContainsKey($name)) { Fail "Unexpected archive member: $name" }
            }
            $key=$name.TrimEnd('/').ToLowerInvariant()
            if ($files.ContainsKey($key)) { Fail "Duplicate filename: $name" }
            $files[$key]=$entry
            $total += [long]$entry.Length
            if ($total -gt 4000000000L) { Fail 'Archive exceeds safe extraction size' }
        }
        foreach($name in @('scale-update.json','!Scale.exe','SDL2.dll','Play-!Scale.cmd','updater/Scale-Updater.ps1','assets/font.gray','assets/menu.gray')) {
            if (-not $files.ContainsKey($name.ToLowerInvariant())) { Fail "Missing release component: $name" }
        }
        $reader=New-Object IO.StreamReader($files['scale-update.json'].Open())
        try { $manifest=($reader.ReadToEnd() | ConvertFrom-Json) } finally { $reader.Dispose() }
        if ($manifest.schema -ne 1 -or $manifest.world -cne 'bundled' -or $manifest.version -notmatch '^v\d+\.\d+\.\d+$') { Fail 'Invalid complete-release manifest' }
        if ($ExpectedTag -and $manifest.version -cne $ExpectedTag) { Fail 'Release manifest does not match GitHub tag' }
        if ($files['assets/font.gray'].Length -ne 46080 -or $files['assets/menu.gray'].Length -ne 78336) { Fail 'Invalid font assets' }
        for($n=-64;$n -lt 64;$n++) {
            $name="world/row-$n.bin"
            if (-not $files.ContainsKey($name) -or $files[$name].Length -ne 8388608) { Fail "Missing terrain row $n" }
        }
        return [string]$manifest.version
    } finally { $zip.Dispose() }
}
function Check-Binary([string]$Root,[string]$Tag) {
    $exe=Join-Path $Root '!Scale.exe'
    foreach($arg in @('--version','--check-install')) {
        $proc=Start-Process -FilePath $exe -ArgumentList $arg -WorkingDirectory $Root -NoNewWindow -PassThru -RedirectStandardOutput (Join-Path $Root '.scale-install-output.txt') -RedirectStandardError (Join-Path $Root '.scale-install-error.txt')
        try {
            if (-not $proc.WaitForExit(75000)) { $proc.Kill(); Fail "Windows $arg timed out" }
            if ($proc.ExitCode -ne 0) { Fail "Windows $arg failed with exit code $($proc.ExitCode)" }
            if ($arg -eq '--version') {
                $actual=(Get-Content -Raw -LiteralPath (Join-Path $Root '.scale-install-output.txt')).Trim()
                if ($actual -cne "!Scale $($Tag.Substring(1))") { Fail 'Executable version differs from release tag' }
            }
        } finally {
            Remove-Item -LiteralPath (Join-Path $Root '.scale-install-output.txt'),(Join-Path $Root '.scale-install-error.txt') -ErrorAction SilentlyContinue
        }
    }
}
$steamRoot=Resolve-SteamRoot
$common=Join-Path $steamRoot 'steamapps\common'
if (-not (Test-Path -LiteralPath $common -PathType Container)) { Fail "Steam common folder not found: $common" }
$dest=Join-Path $common '!Scale'
Check-SteamManaged $steamRoot
$remote=$null
$tempDownload=$null
if (-not $Archive) {
    $release=Invoke-RestMethod -Uri $api -Headers @{'User-Agent'='Scale-Steam-Installer/1.0';'Accept'='application/vnd.github+json'} -TimeoutSec 20
    if ($release.draft -or $release.prerelease -or $release.tag_name -notmatch '^v\d+\.\d+\.\d+$') { Fail 'GitHub did not return a stable version' }
    $file="!Scale-$($release.tag_name)-Windows-x64.zip"
    $legacy="Scale-$($release.tag_name)-Windows-x64.zip"
    $remote=@($release.assets | Where-Object { $_.name -ceq $file -or $_.name -ceq $legacy } | Select-Object -First 1)[0]
    if (-not $remote -or $remote.digest -notmatch '^sha256:[0-9a-fA-F]{64}$' -or [long]$remote.size -gt 2000000000L -or [long]$remote.size -le 0) { Fail 'No SHA-256 verified complete Windows ZIP for this stable release' }
    $expectedUrl="https://github.com/Reblebro/-Scale/releases/download/$($release.tag_name)/$($remote.name)"
    if ($remote.browser_download_url -cne $expectedUrl) { Fail 'Unexpected release asset URL' }
    Write-Host "Latest stable: $($release.tag_name)"
    if ($DryRun) { Write-Host "Would download $($remote.name) into $dest"; exit 0 }
    $tempDownload=Join-Path ([IO.Path]::GetTempPath()) ('Scale-'+[guid]::NewGuid().ToString('N')+'.zip')
    Invoke-WebRequest -UseBasicParsing -Uri $expectedUrl -OutFile $tempDownload -TimeoutSec 600
    $Archive=$tempDownload
    if ((Get-Item -LiteralPath $Archive).Length -ne [long]$remote.size -or
        (Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash.ToLowerInvariant() -cne $remote.digest.Substring(7).ToLowerInvariant()) {
        Fail 'Downloaded asset failed size or SHA-256 verification'
    }
}
$stage=$null
$backup=$null
try {
    $Archive=(Resolve-Path -LiteralPath $Archive).Path
    $tag=Inspect-Archive $Archive $(if($remote){[string]$release.tag_name}else{''})
    if ($DryRun) { Write-Host "Validated $tag; would install at $dest"; exit 0 }
    if ((Test-Path -LiteralPath $dest) -and -not $Replace) { Fail 'Existing installation requires -Replace to preserve a backup' }
    $stage=Join-Path $common ('.scale-install-'+[guid]::NewGuid().ToString('N'))
    [IO.Directory]::CreateDirectory($stage) | Out-Null
    # Validate every ZIP filename before any extraction. ExtractToDirectory also
    # rejects entries outside its destination root.
    [IO.Compression.ZipFile]::ExtractToDirectory($Archive,$stage)
    Check-Binary $stage $tag
    if (Test-Path -LiteralPath $dest) {
        $backupRoot=Join-Path $steamRoot 'steamapps\.scale-install-backups'
        [IO.Directory]::CreateDirectory($backupRoot) | Out-Null
        $backup=Join-Path $backupRoot ('!Scale-'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[guid]::NewGuid().ToString('N'))
        [IO.Directory]::Move($dest,$backup)
    }
    try { [IO.Directory]::Move($stage,$dest); $stage=$null }
    catch { if ($backup -and -not (Test-Path -LiteralPath $dest)) { [IO.Directory]::Move($backup,$dest) }; throw }
    Write-Host "Installed !Scale $tag in $dest"
    if ($backup) { Write-Host "Existing version backed up at $backup" }
    Write-Host 'Launch via Play-!Scale.cmd; it checks for new stable GitHub versions.'
    Write-Host 'Steam will not automatically register standalone directories as an owned game.'
} finally {
    if ($stage -and (Test-Path -LiteralPath $stage)) { Remove-Item -Recurse -Force -LiteralPath $stage }
    if ($tempDownload -and (Test-Path -LiteralPath $tempDownload)) { Remove-Item -Force -LiteralPath $tempDownload }
}

@@@END Install-Scale-to-Steam.ps1@@@

@@@BEGIN Install-Scale-to-Steam.cmd@@@
@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-Scale-to-Steam.ps1" %*
if errorlevel 1 (
    echo.
    echo Installation did not finish. The previous game remains unchanged.
    pause
)
exit /b %ERRORLEVEL%

@@@END Install-Scale-to-Steam.cmd@@@

@@@BEGIN RELEASE-v0.8.16-READINESS.md@@@
# !Scale v0.8.16: stable-release candidate and Steam installers

The user has approved stable promotion **when the release can actually update a Windows and Linux player safely**. These files are prepared, but this source snapshot is *not* itself a playable ZIP or a published GitHub Release.

## Implemented

- Windows installer: double-click `Install-Scale-to-Steam.cmd` to use native PowerShell. No Python requirement. Downloads **Latest stable** only, verifies the GitHub SHA-256, checks complete ZIP contents, detects Steam libraries and existing managed games, stages and validates the binary before switching the install, and backs up prior standalone installations when `-Replace` is used.
- Linux installer: `Install-Scale-to-Steam.sh` calls `steam_installer.py` (Python 3 standard library). No arguments selects Latest stable. Exact archive checks, Steam discovery, version/installation validation and backups are built in. `--archive <zip>` installs an already-downloaded complete release; `--steam-library <root>` overrides discovery.
- Both installers install in `steamapps/common/!Scale` in the selected Steam library. They **do not add an owned Steam game, Steam shortcut, or modify Steam app manifests**. They refuse to overwrite directories Steam itself manages. Players use `Play-!Scale.sh` or `Play-!Scale.cmd` to get automatic stable-release checks on launch.
- Both installers preserve the old standalone install as a backup on explicit replacement; they never modify per-user save files.
- `src/scale-version.hpp` and Windows build identity changed to `0.8.16`.

## Important blockers to a genuine Latest stable release

1. Create the full Linux binary archive with authentic assets and all 128 world terrain rows; pass `release_gate.py` and a real in-game play session. The source ZIP does not contain these heavy assets.
2. Compile and run **Windows x64** on a Windows host with MSVC/SDL2. Verify `--version`, `--check-install`, `--self-test`, gameplay launch, saving, loading, menu navigation, and updater activation/rollback. Source/static tests are insufficient.
3. Inspect the **actual installed v0.7.20 launchers**, not merely its Git tag, to confirm asset naming, version detection, and update eligibility. A new Latest release will affect all installed stable players, not just a guinea pig.
4. Use a GitHub action/API with Release creation and asset upload. The current connected GitHub actions expose Git commit/branch operations but do **not** expose GitHub Release creation or binary-asset upload. Committing files does not change Latest.
5. Publish *both* Windows/Linux full ZIPs under the correct `v0.8.16` tag with correct `sha256:` asset digests and `prerelease=false`. Do not publish a new Latest containing only source code or a partial set of platforms.

## Notes

- Installing a standalone game in Steam's `common` folder does not make it appear in the Steam library automatically.
- The DirectX 11/12 paths remain separate native previews; Windows gameplay still uses OpenGL. Those experimental renderers are not to be advertised as fully working in the stable release.
- Steam-managed installations should be updated through Steam, not replaced by this standalone installer.
- Existing `v0.7.20` players using the launchers receive stable versions from `/releases/latest` and should ignore prereleases, but a live cross-version test is still required.

@@@END RELEASE-v0.8.16-READINESS.md@@@
