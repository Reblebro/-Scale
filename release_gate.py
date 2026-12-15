#!/usr/bin/env python3
"""Fail-closed prerelease asset gate for !Scale.

This does not publish anything. It validates the exact ZIP bytes that would be
uploaded to GitHub, and on Linux executes the archived game to verify identity.
A Windows archive also requires a separate Windows build/launch report.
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
import zipfile

# Keep this release-side validation portable: the runtime Linux updater uses
# fcntl and cannot be imported by Python on the Windows build runner.
MAX_UNCOMPRESSED = 4_000_000_000
MAX_ENTRIES = 2000
ROOT_FILES = {"scale-frontier", "!Scale.exe", "SDL2.dll", "SDL2-LICENSE.txt", "README.txt",
              "README.md", "scale-update.json", "Play-!Scale.sh", "Play-!Scale.cmd",
              "UPDATER-README.txt", "Start Here.txt", "Recover-!Scale.cmd",
              "Play-Leviathan-Lab.sh", "Play-Leviathan-Lab.cmd", "Leviathan-Lab.txt"}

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

def valid_parts(name: str) -> tuple[str, ...]:
    if "\\" in name or "\x00" in name or name.startswith("/") or re.match(r"^[a-zA-Z]:", name):
        raise ReleaseGateError("Unsafe archive path")
    parts = PurePosixPath(name).parts
    if not parts or any(p in (".", "..") for p in name.split("/")):
        raise ReleaseGateError("Unsafe archive path")
    if private_payload(parts):
        raise ReleaseGateError("Release contains player-generated state: " + name)
    if parts[0] not in ("world", "assets", "updater") and (len(parts) != 1 or parts[0] not in ROOT_FILES):
        raise ReleaseGateError("Unexpected file in release archive: " + name)
    if any(p in ("", ".", "..") or p.endswith(" ") or p.endswith(".") or ":" in p for p in parts):
        raise ReleaseGateError("Unsafe filename")
    return parts

TAG = re.compile(r"v(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\Z")
EXPECTED_FONT_SIZES = {'assets/font.gray': 46080, 'assets/menu.gray': 78336}
ROW_BYTES = 8_388_608

class ReleaseGateError(ValueError):
    pass


def sha256_file(path: Path) -> str:
    sha = hashlib.sha256()
    with path.open('rb') as file:
        for chunk in iter(lambda: file.read(1024 * 1024), b''):
            sha.update(chunk)
    return sha.hexdigest()


def inspect(path: Path, tag: str, platform: str, *, verify_linux_binary=True,
            verify_crc=True) -> dict:
    """Inspect an update or full package; rejects misleading/incomplete builds.

    If running on Linux, `--version` and `--check-install` are invoked against
    a temporary installation consisting of the genuine archived executable,
    archived fonts, and sparse *shape-only* world-row placeholders. This is
    NOT a gameplay/world-data verification. Zip CRC checks actual archive data.
    """
    if not TAG.fullmatch(tag):
        raise ReleaseGateError('Expected canonical tag vMAJOR.MINOR.PATCH')
    if platform not in ('linux', 'windows'):
        raise ReleaseGateError('Platform must be linux or windows')
    try:
        with zipfile.ZipFile(path) as z:
            records = {}
            infos = z.infolist()
            if len(infos) > MAX_ENTRIES:
                raise ReleaseGateError('Too many archive entries')
            if sum(e.file_size for e in infos) > MAX_UNCOMPRESSED:
                raise ReleaseGateError('Uncompressed ZIP exceeds updater safety cap')
            seen = set()
            for info in infos:
                name = info.filename
                try:
                    parts = valid_parts(name)
                except ReleaseGateError as exc:
                    raise ReleaseGateError(str(exc)) from exc
                folded = '/'.join(parts).casefold()
                if folded in seen:
                    raise ReleaseGateError('Duplicate or case-colliding ZIP path: ' + name)
                seen.add(folded)
                mode = (info.external_attr >> 16) & 0xffff
                if stat.S_IFMT(mode) not in (0, stat.S_IFREG, stat.S_IFDIR):
                    raise ReleaseGateError('Non-regular archive entry: ' + name)
                records[name] = info
            def require(name):
                info = records.get(name)
                if info is None or info.is_dir() or not info.file_size:
                    raise ReleaseGateError('Missing required release asset member: ' + name)
                return info
            exe_name = 'scale-frontier' if platform == 'linux' else '!Scale.exe'
            updater_name = 'updater/scale_update.py' if platform == 'linux' else 'updater/Scale-Updater.ps1'
            require(exe_name)
            require(updater_name)
            if platform == 'windows':
                require('SDL2.dll')
            for font, n in EXPECTED_FONT_SIZES.items():
                if require(font).file_size != n:
                    raise ReleaseGateError('Incorrect font size: ' + font)
            manifest = json.loads(z.read('scale-update.json'))
            if not isinstance(manifest, dict) or manifest.get('schema') != 1 or manifest.get('version') != tag:
                raise ReleaseGateError('ZIP manifest does not match the requested tag')
            if manifest.get('world') not in ('bundled', 'inherit'):
                raise ReleaseGateError('Unsupported world data mode')
            if manifest.get('channel','stable') not in ('stable','preview'):
                raise ReleaseGateError('Unknown release channel')
            rows = [name for name in records if name.startswith('world/') and not records[name].is_dir()]
            if manifest['world'] == 'inherit':
                if rows or manifest.get('world_format') != 'terrain-rows-v1':
                    raise ReleaseGateError('Inherit update has world entries or missing format')
            else:
                expected = {f'world/row-{n}.bin' for n in range(-64,64)}
                if set(rows) != expected:
                    raise ReleaseGateError('Bundled release lacks exactly 128 terrain rows')
                if any(records[name].file_size != ROW_BYTES for name in expected):
                    raise ReleaseGateError('Terrain row size mismatch')
            is_bootstrap = 'Play-!Scale.sh' in records or 'Play-!Scale.cmd' in records
            if is_bootstrap:
                require('Play-!Scale.sh' if platform == 'linux' else 'Play-!Scale.cmd')
            if verify_crc:
                broken = z.testzip()
                if broken is not None:
                    raise ReleaseGateError('ZIP CRC verification failed: ' + broken)
            if platform == 'linux' and verify_linux_binary:
                if not sys.platform.startswith('linux'):
                    raise ReleaseGateError('Linux native validation requires a Linux host')
                with tempfile.TemporaryDirectory(prefix='scale-release-gate-') as temp:
                    stage = Path(temp)
                    exe = stage / exe_name
                    with z.open(exe_name) as src, exe.open('wb') as out:
                        shutil.copyfileobj(src, out, 1024 * 1024)
                    exe.chmod(exe.stat().st_mode | stat.S_IXUSR)
                    identity = subprocess.run([str(exe), '--version'], cwd=stage,
                                              capture_output=True, timeout=12, check=False)
                    if identity.returncode or identity.stdout.strip() != ('!Scale ' + tag[1:]).encode('ascii'):
                        raise ReleaseGateError('Native executable does not report release tag')
                    # Shape-only rehearsal of --check-install. Original terrain
                    # row CONTENT is checked by Zip CRC but not by this test.
                    assets = stage / 'assets'
                    assets.mkdir()
                    for name in EXPECTED_FONT_SIZES:
                        with z.open(name) as src, (stage / name).open('wb') as out:
                            shutil.copyfileobj(src, out)
                    world = stage / 'world'
                    world.mkdir()
                    for n in range(-64,64):
                        row = world / f'row-{n}.bin'
                        with row.open('wb') as out:
                            out.truncate(ROW_BYTES)
                    ready = subprocess.run([str(exe), '--check-install'], cwd=stage,
                                           capture_output=True, timeout=45, check=False)
                    if ready.returncode:
                        raise ReleaseGateError('--check-install rejected staged package: '
                                               + ready.stderr.decode('utf-8', 'replace')[-200:])
    except (zipfile.BadZipFile, KeyError, json.JSONDecodeError, OSError,
            subprocess.TimeoutExpired) as exc:
        raise ReleaseGateError('Release preflight failed: ' + str(exc)) from exc
    return {'tag': tag, 'platform': platform, 'world': manifest['world'],
            'bootstrap': is_bootstrap, 'archive_size': path.stat().st_size,
            'sha256': sha256_file(path),
            'native_binary_validated': platform == 'linux' and verify_linux_binary,
            'zip_crc_validated': verify_crc}


def main() -> int:
    p = argparse.ArgumentParser(description='Validate !Scale ZIP for release publishing')
    p.add_argument('zip', type=Path)
    p.add_argument('--tag', required=True)
    p.add_argument('--platform', required=True, choices=('linux','windows'))
    p.add_argument('--skip-native', action='store_true')
    args = p.parse_args()
    try:
        print(json.dumps(inspect(args.zip, args.tag, args.platform,
                                 verify_linux_binary=not args.skip_native), indent=2, sort_keys=True))
        return 0
    except ReleaseGateError as exc:
        print('RELEASE BLOCKED: ' + str(exc), file=sys.stderr)
        return 2

if __name__ == '__main__':
    raise SystemExit(main())
