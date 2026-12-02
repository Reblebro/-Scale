#!/usr/bin/env python3
"""Stable candidate acceptance: actual published old archive and exact unpublished candidate.

GitHub Actions downloads the genuine published 0.8.25 Linux ZIP and retrieves the exact unpublished candidate artifact.
Uses the shipped 0.8.25 executable and the complete 0.8.26 release package.
Never modifies a user's real save directory or contacts GitHub within tests.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from release_gate import inspect, ReleaseGateError
import importlib.util


def checksum(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for piece in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(piece)
    return h.hexdigest()


def published_asset(metadata: dict, tag: str) -> dict:
    if metadata.get("tag_name") != tag or metadata.get("prerelease") or metadata.get("draft"):
        raise AssertionError("Expected actual published stable GitHub release " + tag)
    asset_name = f"Scale-{tag}-Linux-x64.zip"
    matching = [asset for asset in metadata.get("assets", ()) if asset.get("name") == asset_name]
    if len(matching) != 1:
        raise AssertionError("Published stable Linux ZIP missing from " + tag)
    return matching[0]


def verify_public_bytes(zip_path: Path, release: dict, tag: str) -> dict:
    asset = published_asset(release, tag)
    if zip_path.stat().st_size != asset["size"]:
        raise AssertionError("Actual public ZIP byte length differs from release metadata")
    if asset["digest"] != "sha256:" + checksum(zip_path):
        raise AssertionError("Actual public ZIP SHA256 differs from GitHub's release metadata")
    # CRC can be costly for the 1 GB terrain payload; actual update stage
    # below reads the complete new ZIP, and its asset digest is verified.
    inspect(zip_path, tag, "linux", verify_crc=False, verify_linux_binary=False)
    with zipfile.ZipFile(zip_path) as z:
        bad = [name for name in z.namelist() if
               (name.casefold().endswith("world.save")
                or any(part.casefold() in {"worlds", "campaigns", "profiles", ".scale-updates"}
                       for part in name.split("/")))]
        if bad:
            raise AssertionError("Published ZIP bundles a player's actual world: " + repr(bad))
    return asset


def run(old: Path, new: Path, old_release: dict, new_release: dict) -> None:
    old_asset = verify_public_bytes(old, old_release, "v0.8.25")
    new_asset = verify_public_bytes(new, new_release, "v0.8.26")
    with tempfile.TemporaryDirectory(prefix="scale-historical-upgrade-") as temporary:
        base = Path(temporary)
        root = base / "Downloads with spaces" / "!Scale"
        root.mkdir(parents=True)
        with zipfile.ZipFile(old) as z:
            z.extractall(root)
        shipped = root / "updater/scale_update.py"
        if not shipped.is_file():
            raise AssertionError("Published Ascension package lacks shipped updater")
        spec = importlib.util.spec_from_file_location("lifebloom_shipped_updater", shipped)
        updater = importlib.util.module_from_spec(spec)
        sys.modules[spec.name] = updater
        spec.loader.exec_module(updater)
        shipped_hash = checksum(shipped)
        launcher = root / "Play-!Scale.sh"
        launcher_hash = checksum(launcher)
        previous_exe = root / "scale-frontier"
        previous_exe.chmod(previous_exe.stat().st_mode | 0o111)
        old_version = subprocess.run([str(previous_exe), "--version"], cwd=root,
                                     capture_output=True, text=True, timeout=15, check=True).stdout.strip()
        if old_version != "!Scale 0.8.25":
            raise AssertionError("Old executable does not match historical release: " + old_version)
        save_root = base / "user-data"
        actual_save = save_root / "scale-frontier/worlds/1/world.save"
        actual_save.parent.mkdir(parents=True)
        actual_save.write_bytes(b"actual player progression must never be overwritten" * 32)
        config = save_root / "scale-frontier/graphics.txt"
        config.write_text("individual display settings saved by the user\n")
        original_save, original_config = actual_save.read_bytes(), config.read_bytes()
        profile_paths = [save_root / "scale-frontier/character.wardrobe",
                         save_root / "scale-frontier/campaigns/0.6.0/character.wardrobe"]
        for file in profile_paths:
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(b"wardrobe1 3 3 1 1\n")
        original_profiles = {file: file.read_bytes() for file in profile_paths}
        def verify_profiles(backup=False):
            for file, expected in original_profiles.items():
                if file.read_bytes() != expected:
                    raise AssertionError("Historical upgrade changed character wardrobe")
                if backup:
                    relative = file.relative_to(save_root / "scale-frontier")
                    snapshot = save_root / "scale-frontier-update-backups/v0.8.26" / relative
                    if snapshot.read_bytes() != expected:
                        raise AssertionError("Historical upgrade backup omitted wardrobe")
        old_xdg = os.environ.get("XDG_DATA_HOME")
        os.environ["XDG_DATA_HOME"] = str(save_root)
        try:
            # Only the network transport is simulated; the old executable and release metadata are genuine; the
            # candidate ZIP and synthetic discovery metadata are hash-bound above.
            def fetch(asset: dict, path: Path) -> None:
                if asset != new_asset:
                    raise AssertionError("Updater chose the wrong historical release asset")
                shutil.copyfile(new, path)
                if "sha256:" + checksum(path) != asset["digest"]:
                    raise AssertionError("Downloaded ZIP integrity failed")
            outcome = updater.update(root, "linux", get=lambda: new_release,
                                     fetch=fetch, force=True)
            if outcome != "staged v0.8.26":
                raise AssertionError("Historical stable update did not stage: " + outcome)
            if actual_save.read_bytes() != original_save:
                raise AssertionError("Staging modified a live saved world")
            verify_profiles()
            if updater.activate_pending(root, "linux") != "activated v0.8.26":
                raise AssertionError("Activation failed on historical complete ZIP")
            active, tag = updater.installed(root, "linux")
            if tag != (0, 8, 26):
                raise AssertionError("Wrong version activated")
            identity = subprocess.run([str(active / "scale-frontier"), "--version"],
                                      cwd=root, capture_output=True, text=True,
                                      timeout=15, check=True).stdout.strip()
            if identity != "!Scale 0.8.26":
                raise AssertionError("Active game's true executable version is wrong")
            backup = save_root / "scale-frontier-update-backups/v0.8.26/worlds/1/world.save"
            if backup.read_bytes() != original_save:
                raise AssertionError("Update did not preserve a usable world backup")
            verify_profiles(backup=True)
            if actual_save.read_bytes() != original_save or config.read_bytes() != original_config:
                raise AssertionError("Activation changed player save or personal graphics settings")
            if updater.rollback_failed_launch(root, "linux", "v0.8.26") != "rolled-back v0.8.26":
                raise AssertionError("A failing new executable could not roll back")
            if updater.installed(root, "linux")[1] != (0, 8, 25):
                raise AssertionError("Rollback did not restore the old executable")
            if actual_save.read_bytes() != original_save or config.read_bytes() != original_config:
                raise AssertionError("Rollback modified user data")
            verify_profiles(backup=True)
            # Re-stage after rollback only within this isolated fixture; never clear player quarantine.
            blocked = root / ".scale-updates/blocked.txt"
            blocked.unlink(missing_ok=True)
            if updater.update(root, "linux", get=lambda: new_release, fetch=fetch, force=True) != "staged v0.8.26":
                raise AssertionError("Could not stage a second isolated test transaction")
            # Let the unchanged shipped launcher promote the second staged update.
            # The recent real staging transaction populated last-check.txt, so
            # the background update check is cache-limited on this invocation.
            env = dict(os.environ, SCALE_DISABLE_UPDATE_CHECKS="1")
            identity = subprocess.run(["sh", str(launcher), "--version"], cwd=root,
                                      env=env, capture_output=True, text=True, timeout=30, check=True).stdout.strip()
            if identity != "!Scale 0.8.26":
                raise AssertionError("Untouched Ascension launcher did not launch Lifebloom")
            if (root / ".scale-updates/pending.txt").exists() or updater.installed(root, "linux")[1] != (0, 8, 26):
                raise AssertionError("Historical launcher did not activate staged Lifebloom")
            if checksum(shipped) != shipped_hash or checksum(launcher) != launcher_hash:
                raise AssertionError("Historical launcher or updater was replaced during acceptance")
            if actual_save.read_bytes() != original_save or config.read_bytes() != original_config:
                raise AssertionError("Launch changed save or settings")
            verify_profiles(backup=True)
            print("PASS: actual old stable 0.8.25 -> exact unpublished stable 0.8.26, SHA256, staging, safe activation, save backup, rollback")
        finally:
            if old_xdg is None:
                os.environ.pop("XDG_DATA_HOME", None)
            else:
                os.environ["XDG_DATA_HOME"] = old_xdg


if __name__ == "__main__":
    a = argparse.ArgumentParser()
    a.add_argument("--old", type=Path, required=True)
    a.add_argument("--new", type=Path, required=True)
    a.add_argument("--old-metadata", type=Path, required=True)
    a.add_argument("--new-metadata", type=Path, required=True)
    args = a.parse_args()
    run(args.old, args.new,
        json.loads(args.old_metadata.read_text()),
        json.loads(args.new_metadata.read_text()))
