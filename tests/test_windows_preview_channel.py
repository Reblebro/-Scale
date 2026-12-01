"""Windows preview channel has the same stable isolation as Linux."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]

class WindowsPreviewTests(unittest.TestCase):
    def test_windows_only_reads_preview_when_explicit_manifest(self):
        ps=(ROOT/'updater/Scale-Updater.ps1').read_text()
        self.assertIn('function Update-Channel {',ps)
        self.assertIn("if ($metadata.schema -eq 1 -and $metadata.channel -ceq 'preview')",ps)
        self.assertIn("if ($channel -eq 'preview') { $PreviewApi } else { $Api }",ps)
        self.assertIn("if ($channel -ne 'preview' -and ($release.draft -or $release.prerelease))",ps)
        self.assertIn("Find-WindowsCompatibleRelease $release ($channel -eq 'preview')",ps)
        self.assertIn("if (-not $best -or $ver -gt $best.Version)",ps)

    def test_windows_packaging_explicitly_marks_preview(self):
        build=(ROOT/'Build-Windows.ps1').read_text()
        self.assertIn("[ValidateSet('stable','preview')]",build)
        self.assertIn('--kind bootstrap --channel $Channel',build)
        self.assertIn('--kind update --channel $Channel',build)

    def test_installer_rejects_preview_bundles(self):
        installer=(ROOT/'steam_installer.py').read_text()
        self.assertIn("manifest.get('channel','stable') != 'stable'",installer)
        gate=(ROOT/'release_gate.py').read_text()
        self.assertIn("manifest.get('channel','stable') not in ('stable','preview')",gate)

if __name__=='__main__':
    unittest.main()
