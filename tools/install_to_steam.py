#!/usr/bin/env python3
"""Install the published stable !Scale build and add a Non-Steam shortcut."""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
import os
from pathlib import Path
import platform
import re
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib

# Reuse the release resolver, byte verification and complete-package checks.
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import steam_installer as release

NAME = b'!Scale'
MAX_VDF = 16 * 1024 * 1024
MARKER = '.scale-shortcut-install-v1'
MARKER_DATA = b'Scale standalone directory; not a Steam depot\n'
WIDTH = {2: 4, 3: 4, 6: 4, 7: 8}
InstallError = release.InstallError


class Vdf:
    """Binary KeyValues. Retain key order, original field types and raw strings."""
    def __init__(self, data):
        if len(data) > MAX_VDF:
            raise InstallError('Steam shortcuts file is too large')
        self.data, self.pos = data, 0

    def take(self, count):
        end = self.pos + count
        if end > len(self.data):
            raise InstallError('Steam shortcuts file is truncated')
        value = self.data[self.pos:end]
        self.pos = end
        return value

    def string(self):
        end = self.data.find(b'\0', self.pos)
        if end < 0:
            raise InstallError('Steam shortcuts file has an unterminated string')
        return self.take(end - self.pos + 1)[:-1]

    def fields(self, depth=0):
        if depth >= 16:
            raise InstallError('Steam shortcuts file is nested too deeply')
        fields = []
        while True:
            kind = self.take(1)[0]
            if kind == 8:
                return fields
            if kind not in (0, 1, *WIDTH):
                raise InstallError(f'Unsupported Steam shortcuts field type {kind}; the file was not changed')
            key = self.string()
            if kind == 0:
                value = self.fields(depth + 1)
            elif kind == 1:
                value = self.string()
            else:
                value = self.take(WIDTH[kind])
            fields.append((kind, key, value))


def parse(data):
    reader = Vdf(data)
    roots = reader.fields()
    if reader.pos != len(data) or len(roots) != 1 or roots[0][:2] != (0, b'shortcuts'):
        raise InstallError('Unrecognized Steam shortcuts file; the file was not changed')
    return roots[0][2]


def encode(fields):
    out = bytearray()
    def write(entries):
        for kind, key, value in entries:
            out.extend(bytes([kind]) + key + b'\0')
            if kind == 0:
                write(value)
            elif kind == 1:
                out.extend(value + b'\0')
            else:
                out.extend(value)
        out.append(8)
    write([(0, b'shortcuts', fields)])
    if len(out) > MAX_VDF:
        raise InstallError('Steam shortcuts file would exceed its size limit')
    return bytes(out)


def value(fields, key, kind):
    selected = [v for k, name, v in fields if name.lower() == key.lower() and k == kind]
    return selected[0] if len(selected) == 1 else None


def field_text(path):
    text = str(path)
    if any(c in text for c in '\n\r\0"'):
        raise InstallError('Install path cannot be represented safely in Steam')
    return text.encode('utf-8')


def shortcut_target(root, windows, comspec=None):
    target = root / ('Play-!Scale.cmd' if windows else 'Play-!Scale.sh')
    start = b'"' + field_text(root) + b'"'
    script = field_text(target)
    if windows:
        # CreateProcess cannot execute a batch file directly. Point Steam at
        # system cmd.exe and pass the exact managed entrypoint as its only command.
        comspec = Path(comspec) if comspec else Path(os.environ.get('SystemRoot', r'C:\Windows')) / 'System32' / 'cmd.exe'
        if not comspec.is_file() or b'%' in script:
            raise InstallError('Windows launch path needs system cmd.exe and cannot contain a percent sign')
        return (b'"' + field_text(comspec) + b'"', start,
                b'/d /v:off /s /c ""' + script + b'""')
    return (b'"' + script + b'"', start, b'')


def put_shortcut(raw, target):
    fields = [] if raw is None else parse(raw)
    exe, start, opts = target
    found = [(i, key, row) for i, (kind, key, row) in enumerate(fields)
             if kind == 0 and (value(row, b'AppName', 1) or b'').lower() == NAME.lower()]
    if len(found) > 1:
        raise InstallError('More than one existing !Scale shortcut. Remove the duplicate in Steam first.')
    wanted = [(1, b'AppName', NAME), (1, b'Exe', exe), (1, b'StartDir', start),
              (1, b'LaunchOptions', opts)]
    if found:
        index, key, old = found[0]
        updated = list(old)
        for kind, name, v in wanted:
            matches = [j for j, (_, p, _) in enumerate(updated) if p.lower() == name.lower()]
            if len(matches) > 1:
                raise InstallError('Existing !Scale shortcut has ambiguous fields; it was not changed')
            if matches:
                updated[matches[0]] = (kind, name, v)
            else:
                updated.append((kind, name, v))
        fields[index] = (0, key, updated)
    else:
        used = {key for _, key, _ in fields}
        key = next(str(i).encode() for i in range(len(used) + 1) if str(i).encode() not in used)
        appid = zlib.crc32(exe + NAME) | 0x80000000
        fields.append((0, key, [(2, b'appid', struct.pack('<I', appid)), *wanted,
                                (2, b'IsHidden', b'\0'*4), (2, b'AllowDesktopConfig', b'\x01\0\0\0'),
                                (2, b'AllowOverlay', b'\x01\0\0\0'), (0, b'tags', [])]))
    return encode(fields)


def read_vdf(path):
    if path.is_symlink():
        raise InstallError('Refusing to edit a shortcuts file that is a link')
    if not path.exists():
        return None
    if not path.is_file():
        raise InstallError('Steam shortcuts path is not a file')
    with path.open('rb') as stream:
        data = stream.read(MAX_VDF + 1)
    if len(data) > MAX_VDF:
        raise InstallError('Steam shortcuts file is too large')
    return data


def check_steam_closed():
    if os.name == 'nt':
        result = subprocess.run(['tasklist.exe', '/fo', 'csv', '/nh'], capture_output=True,
                                check=True, timeout=10)
        running = any(line.lower().startswith(b'"steam.exe",') for line in result.stdout.splitlines())
    else:
        running = False
        for proc in Path('/proc').iterdir():
            if not proc.name.isdecimal():
                continue
            try:
                if proc.stat().st_uid == os.getuid() and (proc/'comm').read_bytes().strip().lower() in (b'steam', b'steam.exe'):
                    running = True
                    break
            except (FileNotFoundError, ProcessLookupError, PermissionError):
                continue
    if running:
        raise InstallError('Exit Steam completely, then run this installer again. It will not close Steam for you.')


def register(path, target, ensure_closed=check_steam_closed):
    ensure_closed()
    old = read_vdf(path)
    new = put_shortcut(old, target)
    if old == new:
        return False, None
    backup = None
    with tempfile.NamedTemporaryFile(dir=path.parent, prefix='.scale-shortcut-', delete=False) as out:
        tmp = Path(out.name)
        try:
            out.write(new)
            out.flush()
            os.fsync(out.fileno())
        except BaseException:
            out.close()
            tmp.unlink(missing_ok=True)
            raise
    try:
        if read_vdf(path) != old:
            raise InstallError('Steam changed shortcuts during installation. Exit Steam and retry.')
        if old is not None:
            stamp = datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S%fZ')
            backup = path.with_name(f'{path.name}.scale-{stamp}.bak')
            with backup.open('xb') as stream:
                stream.write(old)
                stream.flush()
                os.fsync(stream.fileno())
        ensure_closed()
        if read_vdf(path) != old:
            raise InstallError('Steam changed shortcuts during installation. Exit Steam and retry.')
        if old is None:
            # Do not replace a file created by Steam between the check and publish.
            os.link(tmp, path)
        else:
            os.replace(tmp, path)
        return True, backup
    finally:
        tmp.unlink(missing_ok=True)


def preferred_profile(root):
    path = root/'config/loginusers.vdf'
    if not path.is_file():
        return None
    with path.open('rb') as stream:
        raw = stream.read(256*1024 + 1)
    if len(raw) > 256*1024:
        return None
    # Match only Steam numeric user blocks and the exact MostRecent field.
    ids = re.findall(rb'"(\d{17})"\s*\{([^{}]*)\}', raw)
    recent = [int(num) & 0xffffffff for num, block in ids
              if re.search(rb'"MostRecent"\s*"1"', block, re.I)]
    return str(recent[0]) if len(recent) == 1 else None


def profile(roots, requested=None):
    choices = {}
    preferred = set()
    for item in roots:
        root = item.resolve()
        userdata = root/'userdata'
        if not userdata.is_dir():
            continue
        current = preferred_profile(root)
        for p in userdata.iterdir():
            config = p/'config'
            if (p.name.isascii() and p.name.isdecimal() and int(p.name) != 0
                    and not p.is_symlink() and config.is_dir() and not config.is_symlink()):
                path = config/'shortcuts.vdf'
                if requested is None or p.name == requested:
                    choices[path] = p.name
                    if p.name == current:
                        preferred.add(path)
    if len(choices) == 1:
        return next(iter(choices))
    if len(preferred) == 1 and requested is None:
        return next(iter(preferred))
    if not choices:
        raise InstallError('No Steam profile found. Sign in to Steam once and exit it completely.')
    raise InstallError('Multiple Steam profiles found. Rerun with --steam-user ID: '
                       + ', '.join(sorted(set(choices.values()))))


def managed_root(shortcut=None):
    if os.name == 'nt':
        folder = os.environ.get('LOCALAPPDATA')
        if not folder or not Path(folder).is_absolute():
            raise InstallError('Windows did not supply an absolute LOCALAPPDATA folder')
        return Path(folder)/'ScaleGame'
    flatpak = Path.home()/'.var/app/com.valvesoftware.Steam'
    if shortcut is not None and flatpak.resolve() in shortcut.resolve().parents:
        return flatpak/'data/ScaleGame'
    return Path.home()/'.local/share/ScaleGame'


def write_entry(root, windows):
    if windows:
        path = root/'Play-!Scale.cmd'
        path.write_bytes(b'@echo off\r\nsetlocal DisableDelayedExpansion\r\n'
                         b'rem Compatibility with the published standalone base.\r\n'
                         b'set "SteamAppId="\r\nset "SteamGameId="\r\n'
                         b'call "%~dp0game\\Play-!Scale.cmd" %*\r\nexit /b %errorlevel%\r\n')
    else:
        path = root/'Play-!Scale.sh'
        path.write_bytes(b'#!/bin/sh\nset -eu\n'
                         b'ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)\n'
                         b'# Compatibility with the published standalone base.\n'
                         b'unset SteamAppId SteamGameId\n'
                         b'exec "$ROOT/game/Play-!Scale.sh" "$@"\n')
        path.chmod(0o755)


def prepare_install(root, os_platform, *, obtain_release=release.fetch_release, fetch=release.download):
    windows = os_platform == 'Windows'
    root.parent.mkdir(parents=True, exist_ok=True)
    if root.exists() or root.is_symlink():
        marker = root/MARKER
        entry = root/('Play-!Scale.cmd' if windows else 'Play-!Scale.sh')
        game = root/'game'
        if (root.is_symlink() or game.is_symlink() or marker.is_symlink() or entry.is_symlink()
                or not root.is_dir() or not marker.is_file() or marker.read_bytes() != MARKER_DATA
                or not entry.is_file() or not (game/entry.name).is_file()):
            raise InstallError('ScaleGame already exists but is not a complete managed install; it was left untouched')
        return False
    meta, asset = obtain_release(os_platform)
    tag = meta['tag_name']
    with tempfile.TemporaryDirectory(dir=root.parent, prefix='.ScaleGame-') as work:
        work = Path(work)
        package, stage = work/'release.zip', work/'install'
        game = stage/'game'
        game.mkdir(parents=True)
        fetch(asset, package)
        # Custom fetchers in the test harness must not bypass integrity checks.
        if package.stat().st_size != asset['size'] or release.sha256(package) != asset['digest'][7:].lower():
            raise InstallError('Release package does not match its published size and SHA-256')
        release.inspect_zip(package, os_platform, tag)
        with zipfile.ZipFile(package) as archive:
            archive.extractall(game)
        release.verify_executable(game, tag, os_platform)
        write_entry(stage, windows)
        (stage/MARKER).write_bytes(MARKER_DATA)
        if root.exists() or root.is_symlink():
            raise InstallError('Another installer created ScaleGame; no existing install was changed')
        stage.rename(root)
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--steam-user', help='Steam userdata numeric ID if several profiles exist')
    parser.add_argument('--steam-root', type=Path, help='Use a specific Steam client directory')
    args = parser.parse_args()
    try:
        if sys.platform not in ('linux', 'win32') or platform.machine().lower() not in ('x86_64', 'amd64'):
            raise InstallError('!Scale currently ships for Windows x64 and Linux x64')
        check_steam_closed()
        roots = [args.steam_root] if args.steam_root else release.existing_steam_roots()
        if not args.steam_root and sys.platform == 'linux':
            roots += [Path.home()/'.var/app/com.valvesoftware.Steam/data/Steam']
        shortcut = profile(roots, args.steam_user)
        root = managed_root(shortcut)
        target = shortcut_target(root, os.name == 'nt')
        # Refuse malformed shortcuts before spending bandwidth or creating a game install.
        put_shortcut(read_vdf(shortcut), target)
        print('Checking the latest stable !Scale for this computer...', flush=True)
        installed = prepare_install(root, release.PLATFORM)
        changed, backup = register(shortcut, target)
        print('!Scale is ready. Start Steam and open !Scale from your Library.')
        if backup:
            print(f'Previous shortcuts saved beside the original as {backup.name}.')
        if not installed and not changed:
            print('Already installed and registered. No files changed.')
        return 0
    except (InstallError, OSError, ValueError, KeyError, TypeError, zipfile.BadZipFile, subprocess.SubprocessError) as error:
        print(f'!Scale: {error}', file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
