"""Auto-updater handoff and platform-specific stable release selection contracts."""
from pathlib import Path
import unittest
R=Path(__file__).resolve().parents[1]

class WindowsUpdaterReliability(unittest.TestCase):
    def test_windows_launcher_handoff_precedes_session_lock(self):
        s=(R/'updater/Scale-Updater.ps1').read_text()
        handoff=s.index('# Handoff MUST occur before')
        lock=s.index('$sessionName = ')
        self.assertLess(handoff,lock)
        self.assertIn('-Launch:$Launch -Delegated -BackgroundCheck:$BackgroundCheck -MenuCheck:$MenuCheck @GameArguments',s)
        self.assertIn('if ($Launch) { exit $LASTEXITCODE }',s)
        self.assertIn('Versioned updater handoff failed:',s)
        self.assertEqual(s.count('if (-not $Delegated) {'),1)

    def test_newest_platform_compatible_stable_selection(self):
        s=(R/'updater/Scale-Updater.ps1').read_text()
        self.assertIn('function Find-WindowsCompatibleRelease($catalog, [bool]$allowPreview)',s)
        self.assertIn("Find-WindowsCompatibleRelease $catalog $false",s)
        self.assertIn('($entry.prerelease -and -not $allowPreview)',s)
        self.assertIn('$_ .unusedThisMustNotExist' .replace(' ', ''),s) if False else None
        self.assertIn('if ($latest -le $current.Version)',s)
        self.assertIn("releases?per_page=100",s)
        self.assertIn('sha256:[a-fA-F0-9]{64}',s)
        self.assertIn("($release.draft -or $release.prerelease)",s)

    def test_restart_checks_shorter_without_disabling_backoff(self):
        s=(R/'updater/Scale-Updater.ps1').read_text()
        self.assertIn('if ($MenuCheck) { 90 } else { 45 }',s)
        self.assertIn('if ($MenuCheck) { 15 } else { 25 }',s)
        self.assertIn("return 'retry-backoff'",s)
        self.assertIn('Recover-From-FailedStartup $selected.Directory',s)
        self.assertIn('if ($sessionOwned) { $session.ReleaseMutex() }',s)
        self.assertIn('$env:SCALE_UPDATE_RESTARTED=',s)

if __name__ == "__main__":
    unittest.main()
