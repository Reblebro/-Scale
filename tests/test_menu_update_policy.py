"""Menu reentry must trigger release discovery without touching active game data."""
from pathlib import Path
import sys
import tempfile
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "updater"))
import scale_update as updater


class MenuUpdatePolicy(unittest.TestCase):
    def test_restart_and_menu_checks_are_fast_but_cached(self):
        with tempfile.TemporaryDirectory(prefix="scale-menu-check-") as folder:
            root = Path(folder)
            (root / "scale-frontier").write_bytes(b"working game")
            state = root / ".scale-updates"
            state.mkdir()
            last = state / "last-check.txt"
            last.write_text(str(time.time() - 25))
            calls = []

            def release():
                calls.append("read release")
                return {"tag_name": "v0.7.20", "prerelease": False, "draft": False, "assets": []}

            # Recent launches still share a short, bounded network cache.
            self.assertEqual(updater.update(root, "linux", get=release), "check-cached")
            self.assertEqual(len(calls), 0)
            # A new launch refreshes after 45 seconds.
            last.write_text(str(time.time() - 55))
            self.assertEqual(updater.update(root, "linux", get=release), "no-compatible-asset")
            self.assertEqual(len(calls), 1)
            # Re-entering the menu immediately must not hammer GitHub.
            self.assertEqual(updater.update(root, "linux", get=release, menu_check=True), "check-cached")
            self.assertEqual(len(calls), 1)
            # A later return to the menu checks again after 90 seconds.
            last.write_text(str(time.time() - 95))
            self.assertEqual(updater.update(root, "linux", get=release, menu_check=True), "no-compatible-asset")
            self.assertEqual(len(calls), 2)
            self.assertFalse((state / "current.txt").exists())
            self.assertFalse((state / "pending.txt").exists())

    def test_alpha_build_is_not_downgraded_at_menu(self):
        with tempfile.TemporaryDirectory(prefix="scale-menu-alpha-") as folder:
            root = Path(folder)
            game = root / "scale-frontier"
            game.write_text('#!/bin/sh\necho "!Scale 0.8.1-alpha.1"\n')
            game.chmod(0o755)
            tag = "v0.7.20"
            name = updater.platform_asset(updater.version(tag), "linux", "-update").removeprefix("!")
            release = lambda: {"tag_name": tag, "draft": False, "prerelease": False,
                               "assets": [{"name": name, "state": "uploaded", "size": 32,
                                           "digest": "sha256:" + "0" * 64,
                                           "browser_download_url":
                                           f"https://github.com/Reblebro/-Scale/releases/download/{tag}/{name}"}]}
            self.assertEqual(updater.update(root, "linux", menu_check=True, get=release),
                             "development-build-newer")
            self.assertFalse((root / ".scale-updates/pending.txt").exists())

    def test_published_prerelease_is_ignored(self):
        with tempfile.TemporaryDirectory(prefix="scale-menu-check-") as folder:
            root = Path(folder)
            (root / "scale-frontier").write_bytes(b"working game")
            tag = "v0.8.2"
            asset_name = updater.platform_asset(updater.version(tag), "linux", "-update")
            # Even a correctly named, digest-bearing 0.8.xx asset is invisible
            # to stable players when its release is marked as a prerelease.
            release = lambda: {"tag_name": tag, "prerelease": True,
                               "draft": False, "assets": [{
                                   "name": asset_name, "state": "uploaded", "size": 1024,
                                   "digest": "sha256:" + "a" * 64,
                                   "browser_download_url":
                                       f"https://github.com/Reblebro/-Scale/releases/download/{tag}/{asset_name}"
                               }]}
            self.assertIsNone(updater.choose_asset(release(), "linux"))
            self.assertEqual(updater.update(root, "linux", get=release, menu_check=True), "no-compatible-asset")
            self.assertFalse((root / ".scale-updates/pending.txt").exists())


if __name__ == "__main__":
    unittest.main()
