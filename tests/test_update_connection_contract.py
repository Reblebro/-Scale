"""Catch regressions that disconnect the menu from the release updater."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class GitHubConnectionContract(unittest.TestCase):
    def test_menu_dispatches_from_first_entry_and_reentry(self):
        source = (ROOT / 'src/main.cpp').read_text()
        self.assertIn('void checkStableReleasesAtMenu(', source)
        self.assertGreaterEqual(source.count('checkStableReleasesAtMenu(base);'), 2)
        self.assertIn('"--menu-check"', source)
        self.assertIn('-BackgroundCheck -MenuCheck', source)
        self.assertIn('steamDepotManaged(root)', source)
        self.assertNotIn('std::getenv("SteamAppId")', source)
        self.assertIn('std::getenv("SCALE_DISABLE_UPDATE_CHECKS")', source)

    def test_both_update_engines_use_official_stable_latest_endpoint(self):
        linux = (ROOT / 'updater/scale_update.py').read_text()
        windows = (ROOT / 'updater/Scale-Updater.ps1').read_text()
        self.assertIn('api.github.com/repos/{OWNER}/{REPO}/releases/latest', linux)
        self.assertIn('https://api.github.com/repos/Reblebro/-Scale/releases/latest', windows)
        self.assertIn('release.get("draft") or release.get("prerelease")', linux)
        self.assertIn('$release.draft -or $release.prerelease', windows)
        self.assertIn('sha256:', linux)
        self.assertIn('sha256:', windows)

    def test_menu_worker_never_activates_running_game(self):
        main = (ROOT / 'src/main.cpp').read_text()
        dispatch = main[main.index('void checkStableReleasesAtMenu('):main.index('struct Window {')]
        self.assertNotIn('--activate-pending', dispatch)
        self.assertNotIn('Promote-Pending', dispatch)
        self.assertIn('--menu-check', dispatch)
        self.assertIn('-MenuCheck', dispatch)

    def test_release_packager_replaces_updaters_in_update_bundles(self):
        package = (ROOT / 'package_release.py').read_text()
        self.assertIn('dst.writestr(updater, (BASE / updater).read_bytes())', package)
        self.assertIn("'world_format'", package)
        self.assertIn('scale-update.json', package)


if __name__ == '__main__':
    unittest.main()
