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

    def opt_in(self, channel="preview"):
        (self.root/'scale-update.json').write_text(json.dumps(
            {'schema':1,'version':'v0.7.0','channel':channel,'world':'bundled'}))

    def test_preview_staged_before_opt_out_cannot_activate(self):
        self.opt_in()
        self.assertEqual(u.update(self.root,'linux',get=lambda:[self.release],
                         fetch=self.fetch,force=True),'staged v0.8.24')
        self.opt_in("stable")
        self.assertEqual(u.activate_pending(self.root,'linux'),'channel-mismatch')
        self.assertEqual(u.installed(self.root,'linux')[1],(0,7,0))
        self.assertFalse((self.root/'.scale-updates/blocked.txt').exists())
        self.opt_in()
        self.assertEqual(u.update(self.root,'linux',get=lambda:[self.release],
                         fetch=lambda *_:self.fail("verified cache should be reused"),
                         force=True),'staged v0.8.24')
        self.assertEqual(u.activate_pending(self.root,'linux'),'activated v0.8.24')

    def test_legacy_pending_requires_fresh_verified_download(self):
        self.opt_in()
        self.assertEqual(u.update(self.root,'linux',get=lambda:[self.release],
                         fetch=self.fetch,force=True),'staged v0.8.24')
        path=self.root/'.scale-updates/versions/v0.8.24/.scale-asset-origin.json'
        old=json.loads(path.read_text())
        path.write_text(json.dumps({k:old[k] for k in ("tag","size","sha256","asset")}))
        self.assertEqual(u.activate_pending(self.root,'linux'),'release-recheck-required')
        self.assertEqual(u.installed(self.root,'linux')[1],(0,7,0))
        attempts=[]
        def fetch(asset,dest):
            attempts.append(asset)
            self.fetch(asset,dest)
        self.assertEqual(u.update(self.root,'linux',get=lambda:[self.release],
                         fetch=fetch,force=True),'staged v0.8.24')
        self.assertEqual(len(attempts),1)
        self.assertEqual(json.loads(path.read_text())["channel"],"preview")
        self.assertEqual(u.activate_pending(self.root,'linux'),'activated v0.8.24')

    def test_bad_receipt_architecture_cannot_activate(self):
        self.opt_in()
        self.assertEqual(u.update(self.root,'linux',get=lambda:[self.release],
                         fetch=self.fetch,force=True),'staged v0.8.24')
        path=self.root/'.scale-updates/versions/v0.8.24/.scale-asset-origin.json'
        data=json.loads(path.read_text())
        data["architecture"]="arm64"
        path.write_text(json.dumps(data))
        self.assertEqual(u.activate_pending(self.root,'linux'),'activation-failed')
        self.assertEqual(u.installed(self.root,'linux')[1],(0,7,0))

    def test_explicit_root_stable_overrides_active_preview(self):
        self.opt_in("stable")
        active=self.root/"active"
        active.mkdir()
        (active/"scale-update.json").write_text(json.dumps({"schema":1,"channel":"preview"}))
        self.assertEqual(u.release_channel(self.root,active),"stable")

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
