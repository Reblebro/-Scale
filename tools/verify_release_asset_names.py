#!/usr/bin/env python3
"""Regression: accept exact asset names GitHub exposes after ZIP upload."""
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]

if sys.platform == "win32":
    # The Windows updater is PowerShell, not the Linux-only Python module
    # (which correctly depends on fcntl on Linux).
    updater = (root / "updater/Scale-Updater.ps1").read_text(encoding="utf-8")
    for expected in (
        'Scale-$tag-Windows-x64-update.zip',
        'Scale-$tag-Windows-x64.zip',
        '!Scale-$tag-Windows-x64-update.zip',
        '!Scale-$tag-Windows-x64.zip',
    ):
        if expected not in updater:
            raise SystemExit("Windows updater cannot recognize " + expected)
    print("Windows normalized/legacy GitHub asset names: passed")
else:
    sys.path.insert(0, str(root))
    from updater.scale_update import choose_asset, platform_asset, version

    for platform in ("linux", "win32"):
        for suffix in ("", "-update"):
            legacy_name = platform_asset(version("v0.7.21"), platform, suffix)
            published_name = legacy_name.removeprefix("!")
            release = {
                "tag_name": "v0.7.21",
                "draft": False,
                "prerelease": False,
                "assets": [{
                    "name": published_name,
                    "state": "uploaded",
                    "size": 100,
                    "digest": "sha256:" + ("a" * 64),
                    "browser_download_url":
                        f"https://github.com/Reblebro/-Scale/releases/download/v0.7.21/{published_name}",
                }],
            }
            result = choose_asset(release, platform)
            if result is None or result[1]["name"] != published_name:
                raise SystemExit(f"Cannot select normalized GitHub asset: {published_name}")
            print("selected:", platform, published_name)
    print("GitHub release name compatibility passed")
