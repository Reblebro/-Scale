#!/usr/bin/env python3
"""Regression: GitHub Release asset filenames may omit leading punctuation."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from updater.scale_update import choose_asset, platform_asset, version

for platform in ("linux", "win32"):
    for suffix in ("", "-update"):
        expected = platform_asset(version("v0.7.21"), platform, suffix)
        published_name = expected.removeprefix("!")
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
