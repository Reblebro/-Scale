"""Preview updates are explicit opt-in; stable clients ignore prereleases."""
import json
from pathlib import Path
import shutil
import tempfile
import unittest
from updater import scale_update as u
from tests.test_updater import fake_game, make_asset

class PreviewChannelTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='scale-preview-')
        self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name)
        fake_game(self.root)
        self.archive=self.root/'candidate.zip'
        self.release,self.asset=make_asset(self.archive,tag='v0.8.24')
        self.release['prerelease']=True

    def fetch(self, _asset, target):
        shutil.copyfile(self.archive,target)

    def test_stable_refuses_prerelease_catalog(self):
        self.assertEqual(u.release_channel(self.root,self.root),'stable')
        self.assertEqual(u.update(self.root,'linux',get=lambda:[self.release],
                     fetch=self.fetch,force=True),'no-compatible-asset')

    def test_opt_in_stages_only_matching_prerelease(self):
        (self.root/'scale-update.json').write_text(json.dumps(
            {'schema':1,'version':'v0.7.0','channel':'preview','world':'bundled'}))
        self.assertEqual(u.release_channel(self.root,self.root),'preview')
        self.assertEqual(u.update(self.root,'linux',get=lambda:[self.release],
                     fetch=self.fetch,force=True),'staged v0.8.24')
        self.assertEqual(u.activate_pending(self.root,'linux'),'activated v0.8.24')

    def test_selects_latest_compatible_semver(self):
        candidate=u.select_compatible_release(
            [dict(self.release,draft=True,tag_name='v0.9.0'),self.release],
            'linux',True)
        self.assertEqual(candidate[0],(0,8,24))
        self.assertIsNone(u.select_compatible_release([self.release],'linux',False))

    def test_packager_supports_preview_manifest(self):
        package=(Path(__file__).resolve().parents[1]/'package_release.py').read_text()
        self.assertIn("choices=['stable','preview']",package)
        self.assertIn("'channel':channel",package)

if __name__=='__main__':
    unittest.main()
