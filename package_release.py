#!/usr/bin/env python3
"""Build !Scale Github Release ZIPs from existing Linux/Windows game packages.

bootstrap:  add persistent update launcher and helper to the full release zip
update:     versioned game payload; optional explicit world-data reuse
"""
import argparse
import io
import json
from pathlib import Path
import re
import zipfile

BASE = Path(__file__).resolve().parent

# World rows are required procedural terrain data. Personal worlds, saves,
# profiles, crash logs and update caches must NEVER enter a release ZIP.
# Windows inputs expand a Linux bootstrap. Only known wrapper files may
# pass through source validation: they are discarded and regenerated below.
ALLOWED_ROOT = {'scale-frontier', '!Scale.exe', 'SDL2.dll',
                'SDL2-LICENSE.txt', 'README.txt', 'README.md',
                'scale-update.json', 'Play-!Scale.sh', 'Play-!Scale.cmd',
                'UPDATER-README.txt', 'Start Here.txt', 'Recover-!Scale.cmd',
                'Play-Leviathan-Lab.sh','Play-Leviathan-Lab.cmd','Leviathan-Lab.txt'}
ALLOWED_UPDATER = {'updater/scale_update.py', 'updater/Scale-Updater.ps1'}
TERRAIN_ROW = re.compile(r'world/row-(-?(?:0|[1-9][0-9]*))\.bin\Z')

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

def validate_game_payload(names):
    for name in names:
        if name.startswith('/') or '\\' in name or '..' in name.split('/'):
            raise ValueError('Unsafe input ZIP member: ' + name)
        if name in {'world/', 'assets/', 'updater/'}:
            continue
        parts = name.rstrip('/').split('/')
        if private_payload(parts):
            raise ValueError('Release contains player-generated state: ' + name)
        if len(parts) == 1:
            if name not in ALLOWED_ROOT:
                raise ValueError('Release contains forbidden root file or player save: ' + name)
        elif parts[0] == 'world':
            match = TERRAIN_ROW.fullmatch(name)
            if not match or not -64 <= int(match.group(1)) < 64:
                raise ValueError('Release world/ may contain generated terrain rows only: ' + name)
        elif parts[0] == 'assets':
            pass
        elif parts[0] == 'updater' and name in ALLOWED_UPDATER:
            pass
        else:
            raise ValueError('Release contains player state or unexpected directory: ' + name)

def build(source, output, platform, version, kind, reuse_world, world_reference=None, channel='stable'):
    if channel not in ('stable', 'preview'):
        raise ValueError('Invalid update channel')
    if platform not in ('linux', 'windows'):
        raise ValueError('Platform must be linux or windows')
    if not re.fullmatch(r'v\d+\.\d+\.\d+', version):
        raise ValueError('Expected vMAJOR.MINOR.PATCH')
    if source.resolve() == output.resolve():
        raise ValueError('Output cannot replace input')
    if kind == 'bootstrap' and reuse_world:
        raise ValueError('Initial bootstrap ZIP needs complete terrain assets')
    if reuse_world and world_reference is None:
        raise ValueError('Inherited-world updates require --world-reference (the prior full game ZIP)')
    if reuse_world:
        # ZIP entries carry uncompressed size and CRC32. This is a reproducible
        # packaging equivalence guard, NOT a cryptographic integrity proof.
        # SHA-256 of the published release archive is checked at install time.
        with zipfile.ZipFile(source) as candidate, zipfile.ZipFile(world_reference) as baseline:
            for n in range(-64,64):
                name=f'world/row-{n}.bin'
                try:
                    a,b=candidate.getinfo(name),baseline.getinfo(name)
                except KeyError:
                    raise ValueError('Missing terrain row for inherited-world update: '+name)
                if a.file_size != 8388608 or b.file_size != 8388608 or a.CRC != b.CRC:
                    raise ValueError('Terrain data changed, cannot safely inherit: '+name)
    executable = 'scale-frontier' if platform == 'linux' else '!Scale.exe'
    launcher = 'Play-!Scale.sh' if platform == 'linux' else 'Play-!Scale.cmd'
    updater = 'updater/scale_update.py' if platform == 'linux' else 'updater/Scale-Updater.ps1'
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(source) as src, zipfile.ZipFile(output, 'w') as dst:
        filenames = {i.filename for i in src.infolist()}
        validate_game_payload(filenames)
        if executable not in filenames:
            raise ValueError('Source archive is missing ' + executable)
        if not any(n.startswith('assets/') and not n.endswith('/') for n in filenames):
            raise ValueError('Source archive is missing assets/')
        if kind == 'bootstrap' and not any(n.startswith('world/') and not n.endswith('/') for n in filenames):
            raise ValueError('Bootstrap needs generated terrain rows')
        if platform == 'windows' and 'SDL2.dll' not in filenames:
            raise ValueError('Windows package must include SDL2.dll')
        for info in src.infolist():
            name = info.filename
            if name == 'scale-update.json' or name.startswith('updater/') or name in {'Play-!Scale.sh', 'Play-!Scale.cmd', 'UPDATER-README.txt','Recover-!Scale.cmd','Play-Leviathan-Lab.sh','Play-Leviathan-Lab.cmd','Leviathan-Lab.txt'} or (platform == 'windows' and name == 'Start Here.txt'):
                continue
            if kind == 'update' and reuse_world and name.startswith('world/'):
                continue
            if name.startswith('/') or '\\' in name or '..' in name.split('/'):
                raise ValueError('Unsafe input ZIP member: ' + name)
            with src.open(info) as r, dst.open(info, 'w') as w:
                while True:
                    chunk = r.read(1024 * 1024)
                    if not chunk:
                        break
                    w.write(chunk)
        if kind == 'bootstrap':
            launch_info = zipfile.ZipInfo(launcher)
            launch_info.external_attr = 0o100755 << 16 if platform == 'linux' else 0o100644 << 16
            launch_info.compress_type = zipfile.ZIP_DEFLATED
            dst.writestr(launch_info, (BASE / launcher).read_bytes())
            dst.writestr(updater, (BASE / updater).read_bytes())
            if platform == 'windows':
                dst.writestr('Recover-!Scale.cmd', (BASE / 'Recover-!Scale.cmd').read_bytes())
            dst.writestr('scale-update.json',json.dumps({'schema':1,'version':version,'world':'bundled','channel':channel},sort_keys=True))
            if channel == 'preview' and (BASE / 'Leviathan-Lab.txt').is_file():
                lab_launcher = 'Play-Leviathan-Lab.sh' if platform == 'linux' else 'Play-Leviathan-Lab.cmd'
                lab_info = zipfile.ZipInfo(lab_launcher)
                lab_info.external_attr = (0o100755 if platform == 'linux' else 0o100644) << 16
                lab_info.compress_type = zipfile.ZIP_DEFLATED
                dst.writestr(lab_info,(BASE / lab_launcher).read_bytes())
                dst.writestr('Leviathan-Lab.txt',(BASE / 'Leviathan-Lab.txt').read_bytes())
            note = ('!Scale automatic updates\n\n'
                    + ('Launch with Play-!Scale.sh (or configure Steam to launch it).\n' if platform == 'linux'
                       else 'Double-click Play-!Scale.cmd or the main !Scale.exe for the update-aware launcher.\n')
                    + 'Stable GitHub Releases download in the background while you play.\n'
                    + 'A staged update activates on a safe main-menu relaunch or next launch.\n'
                    + 'Saves are stored in your usual per-user folder, not in the update cache.\n'
                    + 'Run the launcher with --skip-update on Linux to bypass checking.\n'
                    + 'Offline or failed updates leave the current game runnable.\n'
                    + 'This updater does not override Steam-managed installations.\n')
            dst.writestr('UPDATER-README.txt', note)
            if platform == 'windows':
                dst.writestr('Start Here.txt', '!Scale ' + version + '\n\nDouble-click Play-!Scale.cmd or !Scale.exe.\nUpdates stage in the background while you play and activate from a safe main-menu restart or next launch.\nStable installations ignore prereleases unless explicitly opted in.\nSaves remain in %LOCALAPPDATA%\\scale-frontier.\n')
        else:
            # Every game version carries its own updater, allowing the stable
            # launcher to delegate to newer code on subsequent launches.
            dst.writestr(updater, (BASE / updater).read_bytes())
            manifest = {'schema': 1, 'version': version, 'world': 'inherit' if reuse_world else 'bundled', 'channel': channel}
            if reuse_world:
                manifest['world_format'] = 'terrain-rows-v1'
            dst.writestr('scale-update.json', json.dumps(manifest, sort_keys=True))
    print(output)


def main():
    parser = argparse.ArgumentParser(description='Package an update-enabled !Scale release')
    parser.add_argument('--input', required=True, type=Path, help='existing full game ZIP')
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--platform', choices=['linux','windows'], required=True)
    parser.add_argument('--version', required=True)
    parser.add_argument('--kind', choices=['bootstrap','update'], required=True)
    parser.add_argument('--channel', choices=['stable','preview'], default='stable')
    parser.add_argument('--reuse-world', action='store_true', help='Reuse old terrain only if every row matches the baseline')
    parser.add_argument('--world-reference', type=Path, help='Required baseline full ZIP for --reuse-world')
    parser.add_argument('--no-preflight', action='store_true',
                        help='development fixtures only; NEVER publish an unverified ZIP')
    args = parser.parse_args()
    build(args.input, args.output, args.platform, args.version, args.kind, args.reuse_world,args.world_reference,args.channel)
    if not args.no_preflight:
        from release_gate import inspect
        try:
            report = inspect(args.output, args.version, args.platform)
            print('Release preflight passed:', report)
        except Exception:
            args.output.unlink(missing_ok=True)
            raise

if __name__ == '__main__':
    main()
