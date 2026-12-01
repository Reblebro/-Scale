"""Rehearse 0.7.20 -> 0.8.21 metadata and prevent accidental stable promotion.

Does not contact GitHub; uses synthetic world/font fixtures and therefore cannot
replace validation of a genuine full game release on Windows and Linux.
"""
import hashlib
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.release_gate import inspect
from updater import scale_update as updater
from tests.test_updater import fake_game

class ReleaseCompatibilityTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='scale-release-compat-')
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        fake_game(self.root)
        (self.root / 'scale-update.json').write_text(json.dumps({'schema': 1, 'version': 'v0.7.20', 'world': 'bundled'}))
        self.source = Path(__file__).resolve().parents[1]
        self.zip = self.root / 'candidate.zip'
        exe = self.source / 'scale-frontier'
        if not exe.exists(): self.skipTest('Compiled development binary unavailable')
        with zipfile.ZipFile(self.zip, 'w', compression=zipfile.ZIP_DEFLATED) as z:
            z.write(exe, 'scale-frontier')
            z.writestr('assets/font.gray', b'F' * 46080)
            z.writestr('assets/menu.gray', b'M' * 78336)
            z.writestr('updater/scale_update.py', (self.source / 'updater/scale_update.py').read_bytes())
            z.writestr('scale-update.json', json.dumps({'schema': 1, 'version': 'v0.8.21',
                                                           'world': 'inherit', 'world_format': 'terrain-rows-v1'}))
        self.report = inspect(self.zip, 'v0.8.21', 'linux')
        digest = hashlib.sha256(self.zip.read_bytes()).hexdigest()
        self.asset = {
            'name':'Scale-v0.8.21-Linux-x64-update.zip',
            'size':self.zip.stat().st_size,
            'digest':'sha256:'+digest,
            'state':'uploaded',
            'browser_download_url':'https://github.com/Reblebro/-Scale/releases/download/v0.8.21/Scale-v0.8.21-Linux-x64-update.zip'
        }

    def release(self, prerelease):
        return {'tag_name':'v0.8.21','draft':False,'prerelease':prerelease,'assets':[self.asset]}

    def fetch(self, _asset, dest):
        shutil.copyfile(self.zip,dest)

    def test_stable_channel_must_ignore_prerelease(self):
        result=updater.update(self.root,'linux',get=lambda:self.release(True),fetch=self.fetch,force=True)
        self.assertEqual(result,'no-compatible-asset')
        self.assertFalse((self.root/'.scale-updates/current.txt').exists())

    def test_hypothetical_stable_release_rehearses_activate_and_rollback(self):
        result=updater.update(self.root,'linux',get=lambda:self.release(False),fetch=self.fetch,force=True)
        self.assertEqual(result,'staged v0.8.21')
        self.assertEqual(updater.activate_pending(self.root,'linux'),'activated v0.8.21')
        self.assertEqual(updater.installed(self.root,'linux')[1],(0,8,21))
        self.assertEqual(updater.rollback_failed_launch(self.root,'linux','v0.8.21'),'rolled-back v0.8.21')
        self.assertEqual(updater.installed(self.root,'linux')[1],(0,7,20))
        self.assertEqual(updater.update(self.root,'linux',get=lambda:self.release(False),fetch=self.fetch,force=True),'blocked-release')

if __name__=='__main__': unittest.main(verbosity=2)
