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
CATALOG_API = f'https://api.github.com/repos/{OWNER_REPO}/releases?per_page=100'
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


def _fetch_release_json(url: str, limit: int) -> dict | list:
    request = urllib.request.Request(url, headers={
        'Accept': 'application/vnd.github+json', 'User-Agent': 'Scale-Steam-Installer/1.1'})
    with urllib.request.urlopen(request, timeout=12) as response:
        body = response.read(limit + 1)
    if len(body) > limit:
        raise InstallError('GitHub release metadata is too large')
    return json.loads(body)


def _eligible_stable_asset(release: dict, platform: str) -> dict | None:
    if not isinstance(release, dict) or release.get('draft') or release.get('prerelease'):
        return None
    tag = release.get('tag_name')
    if not isinstance(tag, str) or not TAG.fullmatch(tag):
        return None
    names = (f'!Scale-{tag}-{platform}-x64.zip', f'Scale-{tag}-{platform}-x64.zip')
    for name in names:
        for asset in release.get('assets', ()):
            if asset.get('name') != name or asset.get('state', 'uploaded') != 'uploaded':
                continue
            from urllib.parse import urlsplit
            uri = urlsplit(asset.get('browser_download_url', ''))
            prefix = f'/{OWNER_REPO}/releases/download/{tag}/'
            # Only the exclamation mark in the known filename has two spellings.
            expected_paths = {prefix + name, prefix + name.replace('!', '%21')}
            if (uri.scheme != 'https' or uri.hostname != 'github.com' or uri.port not in (None, 443)
                    or uri.username or uri.password or uri.query or uri.fragment
                    or uri.path not in expected_paths):
                raise InstallError('Unexpected release download URL')
            if (not isinstance(asset.get('size'), int) or not 0 < asset['size'] <= MAX_ARCHIVE
                    or not re.fullmatch(r'sha256:[a-fA-F0-9]{64}', str(asset.get('digest', '')))):
                raise InstallError('Stable release asset lacks valid size and SHA-256 digest')
            return asset
    return None


def fetch_release(platform: str) -> tuple[dict, dict]:
    if platform not in ('Linux', 'Windows'):
        raise InstallError('Unsupported operating system: ' + platform)
    latest = _fetch_release_json(API, 512 * 1024)
    if not isinstance(latest, dict) or latest.get('draft') or latest.get('prerelease'):
        raise InstallError('GitHub did not return a published stable release')
    direct = _eligible_stable_asset(latest, platform)
    if direct is not None:
        return latest, direct
    # A newer Linux-only release is not a Windows release. An installer
    # cannot assume /latest carries both platforms' complete game packages.
    # Enumerate older stable tags but NEVER choose preview or update-only ZIPs.
    catalog = _fetch_release_json(CATALOG_API, 2 * 1024 * 1024)
    if not isinstance(catalog, list):
        raise InstallError('GitHub release catalog is invalid')
    candidates = []
    for release in catalog:
        asset = _eligible_stable_asset(release, platform)
        if asset is not None:
            parsed = TAG.fullmatch(release['tag_name'])
            candidates.append((tuple(int(part) for part in parsed.groups()), release, asset))
    if not candidates:
        raise InstallError(f'No complete stable {platform} game ZIP is available')
    _, release, asset = max(candidates, key=lambda candidate: candidate[0])
    return release, asset

def verify_local_release(archive: Path, tag: str, platform: str,
                         metadata_path: Path | None = None) -> None:
    """Verify published channel and exact bytes, not just a ZIP's own manifest.

    Explicit metadata_path is an offline trust input (previously retrieved
    GitHub metadata). Never load release metadata from inside the archive.
    """
    if not TAG.fullmatch(tag):
        raise InstallError('Invalid local archive version')
    if metadata_path is None:
        try:
            release = _fetch_release_json(
                f'https://api.github.com/repos/{OWNER_REPO}/releases/tags/{tag}',
                512 * 1024)
        except (OSError, ValueError) as error:
            raise InstallError('Could not verify published stable tag; offline use requires trusted --release-metadata') from error
    else:
        release = json.loads(metadata_path.read_text(encoding='utf-8-sig'))
    if (not isinstance(release, dict) or release.get('draft') is not False
            or release.get('prerelease') is not False):
        raise InstallError('Stable installer cannot install a preview package or draft release')
    if release.get('tag_name') != tag:
        raise InstallError('Release metadata does not match archive version')
    asset = _eligible_stable_asset(release, platform)
    if asset is None:
        raise InstallError('No eligible complete stable game ZIP in release metadata')
    if archive.stat().st_size != asset['size'] or sha256(archive) != asset['digest'][7:].lower():
        raise InstallError('Local archive failed published stable SHA-256 or size verification')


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


# Never distribute player-generated content, even if accidentally nested
# under an otherwise legal assets/ directory. Procedural world/row-N.bin
# terrain resources are separate from saved worlds and remain permitted.
PRIVATE_NAMES = frozenset({
    'world.save', 'world.save.lock', 'worlds', 'campaigns', 'savegames',
    'saves', 'profiles', 'playerdata', 'player.json', 'inventory.json',
    'graphics.txt', 'controls', 'controls.gamepad', 'seed.txt', 'name.txt',
    'character.wardrobe', 'character.wardrobe.tmp', 'character.wardrobe.lock',
    '.scale-updates',
})

def private_payload(parts) -> bool:
    return any(component.casefold() in PRIVATE_NAMES for component in parts[1:])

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
            if private_payload(p.parts):
                raise InstallError('Player saves cannot be packaged: ' + name)
            if (not name or name.startswith('/') or '\\' in name or '\x00' in name
                    or any(part in ('.', '..') or (part == '' and pos != len(parts) - 1)
                           for pos, part in enumerate(parts))
                    or any(':' in part or part.endswith((' ', '.')) for part in p.parts)
                    or (len(p.parts) == 1 and p.parts[0].endswith((':', ' ')))):
                raise InstallError('Unsafe archive member: ' + name)
            if p.parts[0] == 'world' and len(p.parts)>1 and not info.is_dir():
                match = re.fullmatch(r'row-(-?(?:0|[1-9][0-9]*))\.bin', p.parts[-1])
                if len(p.parts)!=2 or not match or not -64 <= int(match.group(1)) < 64:
                    raise InstallError('Player saves cannot be packaged inside world/: ' + name)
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
        if manifest.get('channel','stable') != 'stable':
            raise InstallError('Public Steam installer cannot load preview-channel packages')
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
    p.add_argument('--release-metadata', type=Path, help='trusted saved GitHub release JSON for offline local ZIP verification')
    p.add_argument('--steam-library', help='Steam library root; automatically detected by default')
    p.add_argument('--replace', action='store_true', help='back up an existing !Scale installation before replacement')
    p.add_argument('--dry-run', action='store_true', help='validate archive and destination without extraction')
    args = p.parse_args()
    if args.release_metadata and not args.archive:
        p.error('--release-metadata requires --archive')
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
            verify_local_release(archive, tag, PLATFORM, args.release_metadata)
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
