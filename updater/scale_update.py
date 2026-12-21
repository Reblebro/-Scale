#!/usr/bin/env python3
"""!Scale standalone GitHub Release updater (Python 3 standard library only).

This updater never modifies the running game or the original installation.
The stable launcher starts the newest completely validated, versioned install.
"""
from __future__ import annotations

import argparse
from contextlib import suppress
import hashlib
import hmac
import errno
import fcntl
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid
import zipfile

OWNER, REPO = "Reblebro", "-Scale"
API = f"https://api.github.com/repos/{OWNER}/{REPO}/releases/latest"
PREVIEW_API = f"https://api.github.com/repos/{OWNER}/{REPO}/releases?per_page=100"
VERSION_PATTERN = re.compile(r"^v?(\d+)\.(\d+)\.(\d+)$")
CHECK_INTERVAL = 45  # relaunches notice newly published stable builds promptly
MENU_CHECK_INTERVAL = 90  # avoid repetitive checks while browsing the menu
PREVIEW_CHECK_INTERVAL = 25
PREVIEW_MENU_INTERVAL = 15
BACKOFF_INITIAL = 30
BACKOFF_CAP = 1800  # cap network-failure retries at 30 minutes
MAX_DOWNLOAD_SECONDS = 600  # avoid a stalled connection running forever
MAX_ARCHIVE = 2_000_000_000
MAX_UNCOMPRESSED = 4_000_000_000
MAX_ENTRIES = 2000
ROOT_FILES = {"scale-frontier", "!Scale.exe", "SDL2.dll", "SDL2-LICENSE.txt", "README.txt", "README.md", "scale-update.json", "Play-!Scale.sh", "Play-!Scale.cmd", "UPDATER-README.txt", "Start Here.txt", "Recover-!Scale.cmd"}


class UpdateError(Exception):
    pass


def version(value: str) -> tuple[int, int, int]:
    match = VERSION_PATTERN.fullmatch(value)
    if not match:
        raise UpdateError(f"Invalid release version: {value!r}")
    return tuple(map(int, match.groups()))


def version_name(v: tuple[int, int, int]) -> str:
    return "v" + ".".join(map(str, v))


def platform_asset(v: tuple[int, int, int], platform: str, suffix="") -> str:
    osname = {"linux": "Linux", "win32": "Windows"}.get(platform)
    if not osname:
        raise UpdateError("Updates require 64-bit Linux or Windows")
    return f"!Scale-{version_name(v)}-{osname}-x64{suffix}.zip"


def executable(root: Path, platform: str) -> Path:
    return root / ("!Scale.exe" if platform == "win32" else "scale-frontier")


def state(root: Path) -> Path:
    return root / ".scale-updates"


def _read_version_marker(path: Path) -> str:
    with path.open("rb") as marker:
        raw = marker.read(65)
    if len(raw) > 64:
        raise UpdateError(f"{path.name} version marker is too long")
    return raw.decode("ascii").strip()


def installed(root: Path, platform: str) -> tuple[Path, tuple[int, int, int]]:
    """Return the newest trusted local executable, never a downgrade."""
    root_version = (0, 7, 0)  # Only the legacy bootstrap has no manifest.
    try:
        metadata = root / "scale-update.json"
        if metadata.is_file() and not metadata.is_symlink():
            v = json.loads(metadata.read_text(encoding="utf-8"))
            if isinstance(v, dict) and v.get("schema") == 1 and isinstance(v.get("version"), str):
                root_version = version(v["version"])
    except (OSError, ValueError, KeyError, UnicodeError, UpdateError):
        pass
    pointer = state(root) / "current.txt"
    if pointer.is_file() and not pointer.is_symlink():
        try:
            tag = _read_version_marker(pointer)
            v = version(tag)
            if tag == version_name(v) and v > root_version:
                candidate = state(root) / "versions" / tag
                if candidate.is_dir() and not candidate.is_symlink() and executable(candidate, platform).is_file():
                    return candidate, v
        except (ValueError, OSError, UnicodeError, UpdateError):
            pass
    return root, root_version


def release_channel(root: Path, active: Path) -> str:
    """The experimental channel must be explicitly requested in a manifest."""
    for folder in (root, active):
        manifest = folder / "scale-update.json"
        try:
            if manifest.is_file() and not manifest.is_symlink():
                data = json.loads(manifest.read_text(encoding="utf-8"))
                if (isinstance(data, dict) and data.get("schema") == 1
                        and data.get("channel") in ("stable", "preview")):
                    return data["channel"]
        except (OSError, ValueError, UnicodeError):
            pass
    return "stable"


def get_release(urlopen=urllib.request.urlopen, *, preview=False) -> dict | list:
    req = urllib.request.Request(PREVIEW_API if preview else API, headers={
        "User-Agent": "Scale-Standalone-Updater/1.0",
        "Accept": "application/vnd.github+json",
        "X-GitHub-Api-Version": "2022-11-28",
    })
    with urlopen(req, timeout=4) as response:
        limit = 2 * 1024 * 1024 if preview else 512 * 1024
        data = response.read(limit + 1)
        if len(data) > limit:
            raise UpdateError("GitHub release metadata too large")
    result = json.loads(data)
    if preview and not isinstance(result, list):
        raise UpdateError("Invalid preview catalog")
    if not preview and (not isinstance(result, dict) or not isinstance(result.get("assets"), list)):
        raise UpdateError("Invalid release metadata")
    return result


def get_release_catalog() -> list:
    """Fetch recent releases when /latest lacks an asset for this OS.

    Do not treat the presence of a new Windows-only stable release as proof
    that Linux already has a matching build, or vice versa. Only fully
    published, compatible, digest-bearing assets are eligible.
    """
    return get_release(preview=True)


def choose_asset(release: dict, platform: str, allow_prerelease=False, *, full_only=False) -> tuple[tuple[int, int, int], dict] | None:
    if release.get("draft") or release.get("prerelease"):
        if release.get("draft") or not allow_prerelease:
            return None
    latest = version(release["tag_name"])
    # Prefer small update bundles, but permit complete ZIP releases too.
    legacy_names = (platform_asset(latest, platform),) if full_only else (
        platform_asset(latest, platform, "-update"), platform_asset(latest, platform))
    expected = tuple(alias for name in legacy_names for alias in (name.removeprefix("!"), name))
    for name in expected:
        for item in release["assets"]:
            if item.get("name") == name and item.get("state", "uploaded") == "uploaded":
                link = item.get("browser_download_url", "")
                parsed = urllib.parse.urlsplit(link)
                prefix = f"/{OWNER}/{REPO}/releases/download/{version_name(latest)}/"
                exact_paths = {prefix + name, prefix + name.replace("!", "%21")}
                if parsed.scheme != "https" or parsed.hostname != "github.com" or parsed.path not in exact_paths:
                    raise UpdateError("Unexpected release asset host or path")
                # Reject userinfo, alternate port, query redirects, and URL fragments.
                if parsed.username or parsed.password or parsed.port not in (None, 443) or parsed.query or parsed.fragment:
                    raise UpdateError("Unexpected release URL components")
                size = item.get("size")
                digest = item.get("digest", "")
                if not isinstance(size, int) or not (0 < size <= MAX_ARCHIVE):
                    raise UpdateError("Invalid download size")
                if not re.fullmatch(r"sha256:[a-fA-F0-9]{64}", digest):
                    raise UpdateError("Release must publish a SHA-256 asset digest")
                return latest, item
    return None


def select_compatible_release(catalog: dict | list, platform: str, preview: bool):
    if isinstance(catalog, dict):
        return choose_asset(catalog, platform, allow_prerelease=preview)
    compatible = []
    for release in catalog:
        if not isinstance(release, dict):
            continue
        try:
            item = choose_asset(release, platform, allow_prerelease=preview)
            if item is not None:
                compatible.append(item)
        except (KeyError, ValueError, TypeError, UpdateError):
            continue
    return max(compatible, key=lambda pair: pair[0]) if compatible else None


def _download_fingerprint(asset: dict) -> tuple[int, str]:
    size = asset.get("size")
    digest = asset.get("digest", "")
    if not isinstance(size, int) or not (0 < size <= MAX_ARCHIVE):
        raise UpdateError("Invalid asset size")
    if not isinstance(digest, str) or not re.fullmatch(r"sha256:[a-fA-F0-9]{64}", digest):
        raise UpdateError("Invalid asset checksum")
    return size, digest.partition(":")[2].lower()


def _asset_channel(catalog, tag: str, asset: dict) -> str:
    """Keep the selected GitHub release's channel, not the ZIP's own label."""
    records = catalog if isinstance(catalog, list) else [catalog]
    channels = {"preview" if release["prerelease"] else "stable"
                for release in records if isinstance(release, dict)
                and release.get("tag_name") == tag and release.get("draft") is False
                and type(release.get("prerelease")) is bool
                and asset in release.get("assets", [])}
    if len(channels) != 1:
        raise UpdateError("Missing or ambiguous official release channel")
    return channels.pop()


def _full_asset_for(catalog, tag: str, asset: dict, platform: str, preview: bool):
    """Find a verified full sibling on the same release record, never another channel."""
    records = catalog if isinstance(catalog, list) else [catalog]
    rows = [r for r in records if isinstance(r, dict) and r.get("tag_name") == tag
            and r.get("draft") is False and type(r.get("prerelease")) is bool
            and asset in r.get("assets", [])]
    if len(rows) != 1:
        return None
    try:
        selected = choose_asset(rows[0], platform, allow_prerelease=preview, full_only=True)
    except (TypeError, ValueError, UpdateError):
        return None
    return selected[1] if selected else None


def _asset_receipt(tag: str, asset: dict, platform: str, channel: str) -> dict:
    size, digest = _download_fingerprint(asset)
    return {"schema": 1, "tag": tag, "channel": channel,
            "repository": f"{OWNER}/{REPO}", "platform": platform,
            "architecture": "x64", "size": size, "sha256": digest,
            "asset": asset["name"]}


def _write_asset_receipt(folder: Path, tag: str, asset: dict,
                         platform: str, channel: str) -> None:
    _atomic_state_text(folder / ".scale-asset-origin.json",
                       json.dumps(_asset_receipt(tag, asset, platform, channel),
                                  sort_keys=True) + "\n")


def _read_asset_receipt(folder: Path) -> dict | None:
    path = folder / ".scale-asset-origin.json"
    if path.is_symlink():
        raise UpdateError("Unsafe cached asset provenance")
    if not path.exists():
        return None
    if not path.is_file():
        raise UpdateError("Unsafe cached asset provenance")
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (UnicodeError, ValueError, OSError) as error:
        raise UpdateError("Invalid cached asset provenance") from error
    if not isinstance(data, dict):
        raise UpdateError("Invalid cached asset provenance")
    return data


def _check_asset_receipt(folder: Path, tag: str, asset: dict,
                         platform: str, channel: str) -> bool:
    """False means legacy cache must be downloaded and verified again."""
    saved = _read_asset_receipt(folder)
    if saved is None:
        return False
    expected = _asset_receipt(tag, asset, platform, channel)
    if saved == expected:
        return True
    legacy = {key: expected[key] for key in ("tag", "size", "sha256", "asset")}
    if saved == legacy:
        return False
    raise UpdateError("A GitHub asset or its release identity changed; refusing stale cached files")


def _activation_channel(folder: Path, tag: str, platform: str) -> str | None:
    """Offline check of a previously verified exact release receipt."""
    saved = _read_asset_receipt(folder)
    if saved is None or "schema" not in saved:
        return None
    if (saved.get("schema") != 1 or saved.get("tag") != tag
            or saved.get("repository") != f"{OWNER}/{REPO}"
            or saved.get("platform") != platform or saved.get("architecture") != "x64"
            or saved.get("channel") not in ("stable", "preview")
            or type(saved.get("size")) is not int or not 0 < saved["size"] <= MAX_ARCHIVE
            or not isinstance(saved.get("sha256"), str)
            or not re.fullmatch(r"[a-f0-9]{64}", saved["sha256"])):
        raise UpdateError("Invalid staged asset identity")
    names = {platform_asset(version(tag), platform, suffix)
             for suffix in ("", "-update")}
    if saved.get("asset") not in names | {name.removeprefix("!") for name in names}:
        raise UpdateError("Invalid staged asset name")
    return saved["channel"]


def _atomic_state_text(path: Path, value: str) -> None:
    """Write important update state with rename plus durable file/directory sync.

    A crash between writing and selecting an executable must not leave a
    partially written current pointer or rollback receipt.
    """
    temp = path.parent / (path.name + "." + uuid.uuid4().hex + ".tmp")
    try:
        with temp.open("w", encoding="utf-8") as stream:
            stream.write(value)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temp, path)
        # fsyncing the directory makes the rename durable on POSIX filesystems.
        try:
            directory = os.open(path.parent, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
        except OSError as error:
            # Some network/virtual filesystems do not permit directory fds.
            if error.errno not in (errno.EINVAL, errno.ENOTSUP, errno.EOPNOTSUPP, errno.EACCES):
                raise
        else:
            try:
                try:
                    os.fsync(directory)
                except OSError as error:
                    if error.errno not in (errno.EINVAL, errno.ENOTSUP, errno.EOPNOTSUPP):
                        raise
            finally:
                os.close(directory)
    finally:
        temp.unlink(missing_ok=True)


def _file_sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def _secure_destination(path: Path) -> None:
    if path.is_symlink() or (path.exists() and not path.is_file()):
        raise UpdateError("Unsafe download cache path")


def download(asset: dict, destination: Path, urlopen=urllib.request.urlopen, *, max_retries=2) -> None:
    """Stream, resume and verify a GitHub release asset across interrupted runs.

    A 206 response must begin at exactly the cached offset. Servers that ignore
    Range and reply 200 are supported by replacing the partial download.
    The caller chooses a version-specific persistent .part file; no downloaded
    bytes are extracted or executed until the published digest matches.
    """
    size, digest = _download_fingerprint(asset)
    _secure_destination(destination)
    started = time.monotonic()
    for attempt in range(max_retries + 1):
        _secure_destination(destination)
        offset = destination.stat().st_size if destination.exists() else 0
        if offset > size:
            destination.unlink()
            offset = 0
        if offset == size:
            if hmac.compare_digest(_file_sha256(destination), digest):
                return
            # Same version/tag may have been repackaged on GitHub. A complete
            # cached ZIP with the wrong digest is *not* a verified download.
            # Discard it and retry immediately with the current asset digest.
            destination.unlink()
            offset = 0
        headers = {"User-Agent": "Scale-Standalone-Updater/1.1"}
        if offset:
            headers["Range"] = f"bytes={offset}-"
        req = urllib.request.Request(asset["browser_download_url"], headers=headers)
        try:
            with urlopen(req, timeout=30) as response:
                # urllib follows redirects. Reject plaintext downgrade or an
                # unexpected scheme before touching the local cache.
                if hasattr(response, "geturl"):
                    final_url = response.geturl()
                    if final_url and urllib.parse.urlsplit(final_url).scheme.lower() != "https":
                        raise UpdateError("Insecure asset download redirect")
                status = getattr(response, "status", None)
                if status is None and hasattr(response, "getcode"):
                    status = response.getcode()
                if status is None:
                    status = 200  # in-memory test streams
                if offset and status == 206:
                    header = response.headers.get("Content-Range", "") if hasattr(response, "headers") else ""
                    match = re.fullmatch(r"bytes (\d+)-(\d+)/(\d+)", header)
                    if not match or int(match[1]) != offset or int(match[3]) != size or int(match[2]) < offset:
                        raise UpdateError("Invalid resumed download range")
                    mode = "ab"
                elif status == 200:
                    mode = "wb"  # Range unsupported: safely begin again
                    offset = 0
                else:
                    raise UpdateError(f"Unexpected asset HTTP status: {status}")
                with destination.open(mode) as out:
                    remaining = size - offset
                    while remaining:
                        if time.monotonic() - started > MAX_DOWNLOAD_SECONDS:
                            raise TimeoutError("Asset download exceeded time budget")
                        block = response.read(min(1024 * 1024, remaining + 1))
                        if not block:
                            break
                        remaining -= len(block)
                        if remaining < 0:
                            raise UpdateError("Download is larger than declared asset")
                        out.write(block)
                    out.flush()
                    os.fsync(out.fileno())
                if remaining:
                    raise OSError("Download interrupted; retaining partial bytes")
            if not hmac.compare_digest(_file_sha256(destination), digest):
                destination.unlink(missing_ok=True)
                raise UpdateError("Download checksum failed; deleted corrupt cache")
            return
        except (OSError, TimeoutError, urllib.error.URLError, urllib.error.HTTPError) as err:
            if attempt >= max_retries or time.monotonic() - started > MAX_DOWNLOAD_SECONDS:
                raise UpdateError(f"Download interrupted after {attempt + 1} attempt(s): {err}") from err
            time.sleep(0.25 * (attempt + 1))


def _retry_state(folder: Path) -> dict:
    try:
        path = folder / "retry-state.json"
        if path.is_symlink():
            return {}
        item = json.loads(path.read_text(encoding="utf-8"))
        if isinstance(item, dict) and isinstance(item.get("count"), int) and isinstance(item.get("until"), (int, float)):
            return item
    except (ValueError, OSError, UnicodeError):
        pass
    return {}


def _set_retry_state(folder: Path, value: dict | None) -> None:
    path = folder / "retry-state.json"
    if value is None:
        path.unlink(missing_ok=True)
        return
    tmp = folder / ("retry-" + uuid.uuid4().hex + ".tmp")
    try:
        tmp.write_text(json.dumps(value, sort_keys=True), encoding="utf-8")
        tmp.replace(path)
    finally:
        tmp.unlink(missing_ok=True)


def _delay_from_http_error(error: Exception, now: float) -> float:
    if not isinstance(error, urllib.error.HTTPError):
        return 0.0
    headers = getattr(error, "headers", None)
    if headers is None:
        return 0.0
    try:
        retry_after = float(headers.get("Retry-After", "0"))
        reset = float(headers.get("X-RateLimit-Reset", "0")) - now
        return min(86400.0, max(0.0, retry_after, reset))
    except (ValueError, TypeError):
        return 0.0


def _record_failure(folder: Path, now: float, error: Exception) -> None:
    prior = _retry_state(folder)
    count = min(12, max(0, prior.get("count", 0)) + 1)
    wait = max(min(BACKOFF_CAP, BACKOFF_INITIAL * 2 ** (count - 1)),
               _delay_from_http_error(error, now))
    _set_retry_state(folder, {"count": count, "until": now + wait})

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
        raise UpdateError("Unsafe archive path")
    parts = PurePosixPath(name).parts
    if not parts or any(p in (".", "..") for p in name.split("/")):
        raise UpdateError("Unsafe archive path")
    if private_payload(parts):
        raise UpdateError("Release contains player-generated state: " + name)
    if parts[0] == "world" and len(parts) > 1:
        if len(parts) != 2:
            raise UpdateError("World directory may only contain procedural terrain rows")
        match = re.fullmatch(r"row-(-?(?:0|[1-9][0-9]*))\.bin", parts[1])
        if not match or not -64 <= int(match.group(1)) < 64:
            raise UpdateError("Release world/ may contain only procedural terrain rows: " + name)
    if parts[0] not in ("world", "assets", "updater") and (len(parts) != 1 or parts[0] not in ROOT_FILES):
        raise UpdateError("Unexpected file in release archive: " + name)
    if any(p in ("", ".", "..") or p.endswith(" ") or p.endswith(".") or ":" in p for p in parts):
        raise UpdateError("Unsafe filename")
    return parts


def extract(package: Path, destination: Path) -> dict:
    seen = set()
    with zipfile.ZipFile(package) as archive:
        files = archive.infolist()
        if len(files) > MAX_ENTRIES or sum(x.file_size for x in files) > MAX_UNCOMPRESSED:
            raise UpdateError("Release archive exceeds safety limits")
        for entry in files:
            parts = valid_parts(entry.filename)
            normalized = "/".join(parts).casefold()
            if normalized in seen:
                raise UpdateError("Duplicate archive path: " + entry.filename)
            seen.add(normalized)
            mode = (entry.external_attr >> 16) & 0xffff
            if stat.S_IFMT(mode) not in (0, stat.S_IFREG, stat.S_IFDIR):
                raise UpdateError("Release archives cannot contain symbolic links or devices")
            target = destination.joinpath(*parts)
            if entry.is_dir():
                target.mkdir(parents=True, exist_ok=True)
            else:
                target.parent.mkdir(parents=True, exist_ok=True)
                with archive.open(entry) as source, target.open("xb") as output:
                    shutil.copyfileobj(source, output, length=1024 * 1024)
    manifest = destination / "scale-update.json"
    if manifest.exists():
        info = json.loads(manifest.read_text(encoding="utf-8"))
        if not isinstance(info, dict) or info.get("schema") != 1 or info.get("world") not in ("bundled", "inherit"):
            raise UpdateError("Invalid update manifest")
        return info
    return {"schema": 1, "world": "bundled"}


def reusable_world_rows(existing: Path) -> tuple[Path, ...]:
    """Check for the installed immutable terrain set without opening saves or reading gigs."""
    source = existing / "world"
    if not stat.S_ISDIR(source.lstat().st_mode):
        raise UpdateError("No reusable world folder found")
    rows = tuple(source / f"row-{i}.bin" for i in range(-64, 64))
    for row in rows:
        info = row.lstat()
        if not stat.S_ISREG(info.st_mode) or info.st_size != 8_388_608:
            raise UpdateError("Existing world data cannot be reused")
    return rows


def inherit_world(existing: Path, new: Path) -> None:
    """Existing world rows are immutable. Link each into the staged version.

    Update ZIPs must explicitly opt in to sharing this world-data format.
    """
    target = new / "world"
    if target.exists():
        raise UpdateError("Inherit-world bundles must not contain world files")
    rows = reusable_world_rows(existing)
    target.mkdir()
    # Link or copy only expected immutable terrain rows. Do not import saves.
    for old in rows:
        new_file = target / old.name
        try:
            os.link(old, new_file)
        except OSError:
            shutil.copy2(old, new_file)


def snapshot_saves(tag: str, platform: str) -> None:
    """Back up per-user campaign saves before switching to a new build.

    Backups live alongside, not inside, the live saves, avoiding recursion.
    The updater never deletes or modifies existing save files.
    """
    if platform == "win32":
        local = os.getenv("LOCALAPPDATA")
        if not local:
            return
        parent = Path(local)
    else:
        xdg = os.getenv("XDG_DATA_HOME")
        home = os.getenv("HOME")
        if not xdg and not home:
            return
        parent = Path(xdg) if xdg else Path(home) / ".local" / "share"
    original = parent / "scale-frontier"
    if not original.is_dir() or original.is_symlink():
        return
    backup_parent = parent / "scale-frontier-update-backups"
    backup = backup_parent / tag
    if backup.exists():
        return
    backup_parent.mkdir(parents=True, exist_ok=True)
    temporary = backup_parent / ("snapshot-" + uuid.uuid4().hex)
    temporary.mkdir()
    total, count = 0, 0
    try:
        for directory, directories, files in os.walk(original, followlinks=False):
            # Do not copy outside the save directory via symbolic links.
            directories[:] = [d for d in directories if not (Path(directory)/d).is_symlink()]
            relative = Path(directory).relative_to(original)
            for file in files:
                source = Path(directory) / file
                if source.is_symlink() or file.endswith(('.lock', '.tmp', '.part')):
                    continue
                if not source.is_file():
                    continue
                count += 1
                total += source.stat().st_size
                if count > 10000 or total > MAX_UNCOMPRESSED:
                    raise UpdateError("Save backup exceeds safety limit")
                target = temporary / relative / file
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(source, target)
        # No need to create a backup marker if there are no saves.
        if count:
            temporary.replace(backup)
    finally:
        if temporary.exists():
            shutil.rmtree(temporary)


def basic_validate(folder: Path, platform: str) -> None:
    exe = executable(folder, platform)
    if not exe.is_file() or exe.stat().st_size == 0:
        raise UpdateError("Release lacks the game executable")
    if (folder / "assets/font.gray").stat().st_size != 46080:
        raise UpdateError("Release has no valid font data")
    if (folder / "assets/menu.gray").stat().st_size != 78336:
        raise UpdateError("Release has no valid menu data")
    for row in range(-64, 64):
        if (folder / "world" / f"row-{row}.bin").stat().st_size != 8_388_608:
            raise UpdateError("Release has missing terrain rows")
    if platform == "linux":
        exe.chmod(exe.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    # This validation is deliberately performed before the active pointer changes.
    result = subprocess.run([str(exe), "--check-install"], cwd=folder,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            timeout=60, check=False)
    if result.returncode != 0:
        raise UpdateError("New game failed --check-install: " + result.stderr.decode("utf-8", "replace")[-300:])
    # A digest-verified archive must contain the actual version advertised by its
    # GitHub tag. A manifest alone can never override executable identity.
    manifest = folder / "scale-update.json"
    if manifest.is_file():
        info = json.loads(manifest.read_text(encoding="utf-8"))
        expected = info.get("version", "")
        if version_name(version(expected)) != expected:
            raise UpdateError("Noncanonical release version in manifest")
        reported = subprocess.run([str(exe), "--version"], cwd=folder,
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                  timeout=10, check=False)
        if reported.returncode != 0 or reported.stdout.strip() != ("!Scale " + expected[1:]).encode("ascii"):
            raise UpdateError("New game executable version differs from release tag")


def clean_abandoned(folder: Path) -> None:
    """Reclaim interrupted staging files after acquiring the updater lock."""
    now = time.time()
    for pattern in ("stage-*", "download-*.zip", "download-*.part"):
        for path in folder.glob(pattern):
            try:
                if now - path.stat().st_mtime < (30 * 86400 if path.suffix == ".part" else 3600) or path.is_symlink():
                    continue
                if path.is_dir():
                    shutil.rmtree(path)
                elif path.is_file():
                    path.unlink()
            except OSError:
                pass


def update_status(root: Path, message: str) -> None:
    """Best-effort, atomic one-line status for the world-selection menu."""
    if not re.fullmatch(r"[a-z0-9 .-]{1,80}", message):
        return
    folder = state(root)
    try:
        folder.mkdir(exist_ok=True)
        temporary = folder / ("status-" + uuid.uuid4().hex + ".tmp")
        try:
            temporary.write_text(message + "\n", encoding="ascii")
            temporary.replace(folder / "status.txt")
        finally:
            temporary.unlink(missing_ok=True)
    except OSError:
        pass

def log(root: Path, message: str) -> None:
    folder = state(root)
    folder.mkdir(exist_ok=True)
    path = folder / "update.log"
    if path.exists() and path.stat().st_size > 64000:
        path.write_text("[log truncated]\n", encoding="utf-8")
    with path.open("a", encoding="utf-8") as out:
        out.write(time.strftime("%Y-%m-%d %H:%M:%S") + " " + message + "\n")


def steam_depot_managed(root: Path) -> bool:
    """Steam shortcut variables describe the launcher, not ownership."""
    return os.getenv("SCALE_STEAM_DEPOT") == "1" or any(
        (root / name).is_file()
        for name in ("steam_appid.txt", "steam_api64.dll", "libsteam_api.so")
    )


def update(root: Path, platform: str, *, get=get_release, fetch=download,
           validator=basic_validate, force=False, menu_check=False,
           get_catalog=get_release_catalog) -> str:
    """Try one update. Return a status string; never block the existing game on failure."""
    root = root.resolve()
    if steam_depot_managed(root):
        return "steam-managed"
    folder = state(root)
    folder.mkdir(exist_ok=True)
    # OS-owned advisory lock: safely released even if a game/update process crashes.
    lock_file = (folder / "update.lock").open("a+b")
    try:
        try:
            fcntl.flock(lock_file.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return "already-checking"
        # A launch can switch the installation as this check acquires its
        # lock. Choose the version and channel from the now-stable pointer.
        base, current = installed(root, platform)
        preview = release_channel(root, base) == "preview"
        if not executable(base, platform).exists():
            raise UpdateError("Could not find existing game in " + str(base))
        clean_abandoned(folder)
        now = time.time()
        last = folder / "last-check.txt"
        if last.exists() and not force:
            try:
                age = now - float(last.read_text())
                ttl = ((PREVIEW_MENU_INTERVAL if menu_check else PREVIEW_CHECK_INTERVAL)
                       if preview else (MENU_CHECK_INTERVAL if menu_check else CHECK_INTERVAL))
                if 0 <= age < ttl:
                    return "check-cached"
            except (ValueError, OSError):
                pass
        if not force and _retry_state(folder).get("until", 0) > now:
            return "retry-backoff"
        update_status(root, "checking")
        try:
            release = get_release(preview=preview) if get is get_release else get()
        except (OSError, ValueError, urllib.error.URLError, json.JSONDecodeError, UpdateError) as e:
            _record_failure(folder, now, e)
            update_status(root, "offline")
            log(root, "GitHub unavailable: " + str(e))
            return "offline"
        try:
            candidate = select_compatible_release(release, platform, preview)
            if candidate is None and not preview and (get is get_release or get_catalog is not get_release_catalog):
                # GitHub /releases/latest is global, not per-platform. A
                # staged Windows-only release must not block an older
                # complete Linux build (nor the other way around).
                # Keep the stable filter even though the catalog mixes
                # prereleases and release candidates.
                catalog = get_catalog()
                candidate = select_compatible_release(catalog, platform, False)
                release = catalog
            if candidate is None:
                last.write_text(str(now))
                _set_retry_state(folder, None)
                update_status(root, "no-compatible-asset")
                return "no-compatible-asset"
            latest, asset = candidate
            # A local dev build may have no manifest or pre-release suffix.
            # Check its executable's actual version for *both* background and
            # menu requests, otherwise a 0.8.xx developer can get downgraded
            # to 0.7.xx on the next natural launch.
            try:
                completed = subprocess.run([str(executable(base, platform)), '--version'],
                                           capture_output=True, text=True, timeout=3, check=False)
                detected = re.fullmatch(r'!Scale (\d+)\.(\d+)\.(\d+)(?:-[a-zA-Z0-9.-]+)?',
                                        completed.stdout.strip())
                if completed.returncode == 0 and detected:
                    actual = tuple(map(int, detected.groups()))
                    if actual > current and actual >= latest:
                        last.write_text(str(now))
                        _set_retry_state(folder, None)
                        update_status(root, "development-build-newer")
                        return 'development-build-newer'
            except (OSError, subprocess.TimeoutExpired):
                pass
            if latest <= current:
                last.write_text(str(now))
                _set_retry_state(folder, None)
                update_status(root, "up-to-date-preview" if preview else "up-to-date")
                return "up-to-date-preview" if preview else "up-to-date"
            tag = version_name(latest)
            channel = _asset_channel(release, tag, asset)
            if channel == "preview" and not preview:
                raise UpdateError("Stable channel refused a prerelease")
            blocked = folder / "blocked.txt"
            if blocked.is_file() and not blocked.is_symlink() and _read_version_marker(blocked) == tag:
                update_status(root, "blocked-release")
                return "blocked-release"
            versions = folder / "versions"
            versions.mkdir(exist_ok=True)
            new = versions / tag
            use_full_fallback = False
            if asset["name"].endswith("-update.zip"):
                full = _full_asset_for(release, tag, asset, platform, preview)
                if full is not None:
                    # An exact previously verified full package stays eligible,
                    # even if the player restores the old terrain before restart.
                    saved = _read_asset_receipt(new) if new.is_dir() and not new.is_symlink() else None
                    use_full_fallback = saved == _asset_receipt(tag, full, platform, channel)
                    if not use_full_fallback and saved != _asset_receipt(tag, asset, platform, channel):
                        try:
                            reusable_world_rows(base)
                        except (OSError, UpdateError):
                            use_full_fallback = True
                    if use_full_fallback:
                        asset = full
                        log(root, f"Using the full {tag} package for this installation")
            legacy_cache = False
            if new.is_symlink():
                raise UpdateError("Unsafe cached update directory")
            if new.exists():
                if not new.is_dir():
                    raise UpdateError("Unsafe cached update directory")
                legacy_cache = not _check_asset_receipt(new, tag, asset, platform, channel)
            if not new.exists() or legacy_cache:
                staged = folder / ("stage-" + uuid.uuid4().hex)
                staged.mkdir()
                # Stable per-version partial survives restarts and can resume.
                archive = folder / ("download-" + tag + (".full.part" if use_full_fallback else ".part"))
                fetched = False
                try:
                    print(f"!Scale: downloading {tag} from GitHub Releases...", file=sys.stderr)
                    update_status(root, f"downloading {tag}")
                    fetch(asset, archive)
                    fetched = True
                    update_status(root, f"verifying {tag}")
                    manifest = extract(archive, staged)
                    if manifest.get("version") != tag:
                        raise UpdateError("Update archive version does not match the release")
                    if use_full_fallback and manifest["world"] != "bundled":
                        raise UpdateError("Full fallback must include terrain")
                    if manifest["world"] == "inherit":
                        if manifest.get("world_format") != "terrain-rows-v1":
                            raise UpdateError("Unknown inherited world format")
                        inherit_world(base, staged)
                    validator(staged, platform)
                    # Bind the cached extracted tree to the exact GitHub asset
                    # that we verified. If a maintainer silently replaces the
                    # download for an existing tag, never reuse stale files.
                    _write_asset_receipt(staged, tag, asset, platform, channel)
                    # A legacy cache is not proof of official channel. Preserve
                    # it until the freshly verified replacement is complete.
                    if legacy_cache:
                        preserved = versions / (tag + ".legacy-" + uuid.uuid4().hex)
                        new.replace(preserved)
                        try:
                            staged.replace(new)
                        except OSError:
                            preserved.replace(new)
                            raise
                    else:
                        staged.replace(new)
                finally:
                    # Keep unfinished partial bytes for the next attempt; never
                    # retain a complete download after processing the ZIP.
                    if fetched:
                        archive.unlink(missing_ok=True)
                    if staged.exists():
                        shutil.rmtree(staged)
            else:
                if not new.is_dir() or new.is_symlink():
                    raise UpdateError("Unsafe cached update directory")
                manifest_path = new / "scale-update.json"
                if not manifest_path.is_file() or manifest_path.is_symlink() or json.loads(manifest_path.read_text()).get("version") != tag:
                    raise UpdateError("Cached update version mismatch")
                _check_asset_receipt(new, tag, asset, platform, channel)
                validator(new, platform)
            # Stage *only*. Never inspect or back up saves while a game may
            # have them open for writing. Activate on the next natural launch.
            _atomic_state_text(folder / "pending.txt", tag + "\n")
            last.write_text(str(now))
            _set_retry_state(folder, None)
            update_status(root, f"staged {tag}")
            log(root, f"Staged {tag}; will activate next launch")
            return f"staged {tag}"
        except Exception as e:
            _record_failure(folder, now, e)
            update_status(root, "update-failed")
            log(root, "Update failed, original game untouched: " + str(e))
            return "update-failed"
    finally:
        lock_file.close()



def game_session_active(root: Path) -> bool:
    """Probe the launcher game-session lock without following a game process.

    The launcher owns this lock until its child game exits. A second updater
    process must not snapshot saves or switch versions during that period.
    """
    folder = state(root)
    folder.mkdir(exist_ok=True)
    with (folder / "game-active.lock").open("a+b") as lock:
        try:
            fcntl.flock(lock.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return True
        fcntl.flock(lock.fileno(), fcntl.LOCK_UN)
    return False


def activate_pending(root: Path, platform: str, *, validator=basic_validate) -> str:
    """Offline activation, called BEFORE opening a world, never during play.

    If validation or save backup fails, leave the previous executable active
    and quarantine this exact bad version so it cannot strand the player.
    """
    root = root.resolve()
    if steam_depot_managed(root):
        return "steam-managed"
    folder = state(root)
    pending = folder / "pending.txt"
    if not pending.is_file() or pending.is_symlink():
        return "no-pending"
    folder.mkdir(exist_ok=True)
    lock_file = (folder / "update.lock").open("a+b")
    try:
        try:
            fcntl.flock(lock_file.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return "already-checking"
        # Only the launcher holding the session lock may activate on startup.
        # Direct CLI activation must check that no active game owns the lock.
        if os.getenv("SCALE_UPDATER_LAUNCH_GUARD") != "1" and game_session_active(root):
            return "game-running"
        if not pending.is_file() or pending.is_symlink():
            return "no-pending"
        checked_tag = None
        pointer = folder / "current.txt"
        receipt = folder / "startup-check.txt"
        try:
            tag = _read_version_marker(pending)
            target = version(tag)
            if version_name(target) != tag:
                raise UpdateError("Noncanonical pending version")
            active, current = installed(root, platform)
            if target <= current:
                with suppress(OSError):
                    pending.unlink(missing_ok=True)
                return "already-current"
            # Activation is offline and cannot rely on the download check:
            # an interrupted cleanup can leave this marker after a rollback.
            blocked = folder / "blocked.txt"
            if not blocked.is_symlink() and blocked.is_file():
                try:
                    is_blocked = _read_version_marker(blocked) == tag
                except (OSError, UnicodeError, UpdateError):
                    update_status(root, "invalid-recovery-state")
                    return "invalid-recovery-state"
                if is_blocked:
                    with suppress(OSError):
                        pending.unlink(missing_ok=True)
                    update_status(root, "blocked-release")
                    return "blocked-release"
            checked_tag = tag
            candidate = folder / "versions" / tag
            manifest_path = candidate / "scale-update.json"
            if not candidate.is_dir() or candidate.is_symlink() or not manifest_path.is_file() or manifest_path.is_symlink():
                raise UpdateError("Missing staged version or manifest")
            info = json.loads(manifest_path.read_text(encoding="utf-8"))
            if info.get("schema") != 1 or info.get("version") != tag:
                raise UpdateError("Staged version manifest mismatch")
            channel = _activation_channel(candidate, tag, platform)
            if channel is None:
                pending.unlink()
                # Do not quarantine the tag: a subsequent official check can
                # re-download this legacy cache and establish provenance.
                (folder / "last-check.txt").unlink(missing_ok=True)
                update_status(root, "release-recheck-required")
                return "release-recheck-required"
            if release_channel(root, active) == "stable" and (
                    channel == "preview" or info.get("channel") == "preview"):
                pending.unlink()
                update_status(root, "channel-mismatch")
                return "channel-mismatch"
            validator(candidate, platform)
            snapshot_saves(tag, platform)
            old_directory, _ = installed(root, platform)
            previous = ("root" if old_directory == root else old_directory.name)
            _atomic_state_text(folder / "previous.txt", previous + "\n")
            # Write recovery state BEFORE changing the active pointer. A power
            # failure cannot leave a newly selected version without a receipt.
            _atomic_state_text(receipt, tag + "\n")
            try:
                _atomic_state_text(pointer, tag + "\n")
            except OSError:
                # A directory flush can fail after rename. Recognize the
                # completed switch only if both exact markers are visible.
                if (pointer.is_symlink() or not pointer.is_file() or
                        pointer.read_bytes() != (tag + "\n").encode("ascii") or
                        receipt.read_bytes() != (tag + "\n").encode("ascii")):
                    raise
                with suppress(OSError):
                    log(root, f"Activated {tag}; filesystem did not confirm pointer durability")
        except Exception as e:
            with suppress(OSError):
                log(root, "Activation failed; using last working game: " + str(e))
            # Malformed markers cannot quarantine a version. Clean the
            # marker independently even if saving quarantine state fails.
            if checked_tag is not None:
                with suppress(OSError):
                    (folder / "blocked.txt").write_text(checked_tag + "\n", encoding="ascii")
            with suppress(OSError):
                pending.unlink(missing_ok=True)
            update_status(root, "activation-failed")
            return "activation-failed"
        # current.txt is the commit point. A cleanup or log failure cannot
        # unselect a valid executable or quarantine the now-active version.
        with suppress(OSError):
            pending.unlink(missing_ok=True)
        update_status(root, f"activated {tag}")
        with suppress(OSError):
            log(root, f"Activated {tag} at natural launch")
        return f"activated {tag}"
    finally:
        lock_file.close()

def rollback_failed_launch(root: Path, platform: str, failed_tag: str) -> str:
    """Revert a freshly activated version after a quick startup failure.

    Only rollback the exact version the launcher ran. Never delete game data or
    undo a newer activation that may have occurred in another process.
    """
    root = root.resolve()
    folder = state(root)
    try:
        if version_name(version(failed_tag)) != failed_tag:
            return "invalid-failed-version"
    except UpdateError:
        return "invalid-failed-version"
    if not folder.is_dir():
        return "no-update-state"
    with (folder / "update.lock").open("a+b") as lock:
        try:
            fcntl.flock(lock.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return "already-checking"
        pointer = folder / "current.txt"
        previous_file = folder / "previous.txt"
        if not pointer.is_file() or not previous_file.is_file() or pointer.is_symlink() or previous_file.is_symlink():
            return "no-rollback-target"
        receipt = folder / "startup-check.txt"
        try:
            if _read_version_marker(pointer) != failed_tag:
                return "version-changed"
            if not receipt.is_file() or receipt.is_symlink() or _read_version_marker(receipt) != failed_tag:
                return "startup-already-confirmed"
            old_tag = _read_version_marker(previous_file)
        except (OSError, UnicodeError, UpdateError):
            return "invalid-recovery-state"
        if old_tag == "root":
            previous_game = root
        else:
            try:
                if version_name(version(old_tag)) != old_tag:
                    return "invalid-previous-version"
            except UpdateError:
                return "invalid-previous-version"
            previous_game = folder / "versions" / old_tag
        if previous_game.is_symlink() or not executable(previous_game, platform).is_file():
            return "previous-version-missing"
        if old_tag == "root":
            pointer.unlink()
        else:
            try:
                _atomic_state_text(pointer, old_tag + "\n")
            except OSError:
                # Rename may have committed before directory sync failed.
                # A pre-rename failure must not disarm the startup receipt.
                try:
                    committed = not pointer.is_symlink() and _read_version_marker(pointer) == old_tag
                except (OSError, UnicodeError, UpdateError):
                    committed = False
                if not committed:
                    return "rollback-write-failed"
        # These are independent post-commit steps: one failed filesystem
        # operation should not stop another or change the rollback result.
        blocked = folder / "blocked.txt"
        with suppress(OSError):
            _atomic_state_text(blocked, failed_tag + "\n")
        with suppress(OSError):
            receipt.unlink(missing_ok=True)
        update_status(root, f"rolled-back {failed_tag}")
        with suppress(OSError):
            log(root, f"Quick startup failure; reverted {failed_tag} to {old_tag}")
        return f"rolled-back {failed_tag}"

def confirm_healthy_launch(root: Path, platform: str, launched_tag: str) -> str:
    """Disarm rollback after the activated game proves it can start.

    This is intentionally local and network-free. The receipt is never
    cleared for a different version or while another updater holds the lock.
    """
    root = root.resolve()
    folder = state(root)
    try:
        if version_name(version(launched_tag)) != launched_tag:
            return "invalid-confirmation-tag"
    except UpdateError:
        return "invalid-confirmation-tag"
    if not folder.is_dir():
        return "no-update-state"
    with (folder / "update.lock").open("a+b") as lock:
        try:
            fcntl.flock(lock.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return "already-checking"
        receipt = folder / "startup-check.txt"
        pointer = folder / "current.txt"
        if not receipt.is_file() or receipt.is_symlink() or not pointer.is_file() or pointer.is_symlink():
            return "no-pending-startup-check"
        try:
            if _read_version_marker(receipt) != launched_tag or _read_version_marker(pointer) != launched_tag:
                return "version-changed"
        except (OSError, UnicodeError, UpdateError):
            return "invalid-recovery-state"
        receipt.unlink()
        update_status(root, f"installed {launched_tag}")
        with suppress(OSError):
            log(root, f"Confirmed startup of {launched_tag}; rollback disarmed")
        return f"confirmed {launched_tag}"


def main() -> int:
    p = argparse.ArgumentParser(description="Check !Scale's official GitHub releases")
    p.add_argument("--root", type=Path, required=True)
    p.add_argument("--force", action="store_true", help="ignore hourly check cache")
    p.add_argument("--menu-check", action="store_true", help="check after entering the main menu; retain failed-release quarantine")
    p.add_argument("--print-game", action="store_true", help="output the chosen game path")
    p.add_argument("--activate-pending", action="store_true", help="offline activation before launching the game")
    p.add_argument("--rollback-on-failure", metavar="TAG", help="revert a quickly crashing newly activated build")
    p.add_argument("--confirm-startup", metavar="TAG", help="mark a newly activated build as started successfully")
    args = p.parse_args()
    platform = "win32" if sys.platform == "win32" else "linux"
    try:
        message = (rollback_failed_launch(args.root, platform, args.rollback_on_failure)
                   if args.rollback_on_failure else confirm_healthy_launch(args.root, platform, args.confirm_startup)
                   if args.confirm_startup else activate_pending(args.root, platform)
                   if args.activate_pending else update(args.root, platform, force=args.force, menu_check=args.menu_check))
        if args.print_game:
            print(executable(installed(args.root.resolve(), platform)[0], platform))
        else:
            print("!Scale updater:", message, file=sys.stderr)
        return 0
    except Exception as e:
        print("!Scale updater:", e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
