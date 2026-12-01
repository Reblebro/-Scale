"""Attack the GitHub/menu-to-activation tether at the contract boundaries."""
import fcntl
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'updater'))
import scale_update as u
from test_updater import fake_game, make_asset


class TetherTests(unittest.TestCase):
    def setUp(self):
        self.scratch = tempfile.TemporaryDirectory(prefix='scale-tether-')
        self.root = Path(self.scratch.name)
        fake_game(self.root)
        self.zip = self.root / 'candidate.zip'

    def tearDown(self):
        self.scratch.cleanup()

    def stage(self, tag='v0.7.21', *, fake_tag=None):
        release, asset = make_asset(self.zip, tag=tag)
        if fake_tag:
            # Correct manifest, valid digest, but wrong executable identity.
            import zipfile
            with zipfile.ZipFile(self.zip, 'w', compression=zipfile.ZIP_DEFLATED) as bundle:
                import json
                bundle.writestr('scale-update.json', json.dumps({'schema': 1, 'version': tag,
                          'world': 'inherit', 'world_format': 'terrain-rows-v1'}))
                bundle.writestr('scale-frontier', '#!/bin/sh\nif [ "$1" = "--check-install" ]; then exit 0; fi\nif [ "$1" = "--version" ]; then echo "!Scale ' + fake_tag + '"; exit 0; fi\n')
                bundle.writestr('assets/font.gray', b'X'*46080)
                bundle.writestr('assets/menu.gray', b'M'*78336)
            import hashlib
            asset['size'] = self.zip.stat().st_size
            asset['digest'] = 'sha256:' + hashlib.sha256(self.zip.read_bytes()).hexdigest()
        return u.update(self.root, 'linux', get=lambda: release,
                        fetch=lambda _asset, dest: dest.write_bytes(self.zip.read_bytes()), force=True)

    def test_confirmed_success_cannot_be_rolled_back_later(self):
        self.assertEqual(self.stage(), 'staged v0.7.21')
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        receipt = self.root / '.scale-updates/startup-check.txt'
        self.assertEqual(receipt.read_text().strip(), 'v0.7.21')
        self.assertEqual(u.confirm_healthy_launch(self.root, 'linux', 'v0.7.21'), 'confirmed v0.7.21')
        self.assertFalse(receipt.exists())
        self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.21'), 'startup-already-confirmed')
        self.assertEqual(u.installed(self.root, 'linux')[1], (0, 7, 21))

    def test_old_version_cannot_confirm_new_pending_rollback(self):
        self.assertEqual(self.stage(), 'staged v0.7.21')
        u.activate_pending(self.root, 'linux')
        self.assertEqual(u.confirm_healthy_launch(self.root, 'linux', 'v0.7.22'), 'version-changed')
        self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.21'), 'rolled-back v0.7.21')

    def test_mismatched_executable_version_never_stages(self):
        self.assertEqual(self.stage(fake_tag='0.7.19'), 'update-failed')
        self.assertFalse((self.root / '.scale-updates/pending.txt').exists())
        self.assertEqual(u.installed(self.root, 'linux')[1], (0,7,0))

    def test_menu_success_cache_avoids_github_rate_exhaustion(self):
        state = self.root / '.scale-updates'
        state.mkdir()
        last = state / 'last-check.txt'
        last.write_text(str(time.time() - 300))
        calls = []
        def probe():
            calls.append(1)
            return {'tag_name': 'v0.7.20', 'draft': False,
                    'prerelease': False, 'assets': []}
        self.assertEqual(u.update(self.root,'linux',get=probe,menu_check=True), 'check-cached')
        self.assertEqual(len(calls), 0)
        last.write_text(str(time.time() - 601))
        self.assertEqual(u.update(self.root,'linux',get=probe,menu_check=True), 'no-compatible-asset')
        self.assertEqual(len(calls), 1)

    def test_direct_activation_defers_while_session_lock_held(self):
        self.assertEqual(self.stage(), 'staged v0.7.21')
        lock_path = self.root / '.scale-updates/game-active.lock'
        with lock_path.open('a+b') as game_lock:
            fcntl.flock(game_lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            self.assertEqual(u.activate_pending(self.root,'linux'), 'game-running')
            self.assertTrue((self.root / '.scale-updates/pending.txt').exists())
        self.assertEqual(u.activate_pending(self.root,'linux'), 'activated v0.7.21')

    def test_linux_launcher_disarms_rollback_after_success(self):
        self.assertEqual(self.stage(), 'staged v0.7.21')
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        scripts = self.root / 'updater'
        scripts.mkdir(exist_ok=True)
        shutil.copy2(Path(__file__).resolve().parents[1] / 'updater/scale_update.py',scripts/'scale_update.py')
        launcher=self.root/'Play-!Scale.sh'
        shutil.copy2(Path(__file__).resolve().parents[1] / 'tools/Play-!Scale.sh', launcher)
        launcher.chmod(0o755)
        # Good launch: confirms receipt, so later startup failure is not mistaken
        # for a newly installed bad version.
        good=subprocess.run([str(launcher),'--skip-update'],cwd=self.root,capture_output=True,text=True,timeout=8)
        self.assertEqual(good.returncode, 0, good.stderr)
        self.assertFalse((self.root/'.scale-updates/startup-check.txt').exists())
        bad=self.root/'.scale-updates/versions/v0.7.21/scale-frontier'
        bad.write_text('#!/bin/sh\nexit 71\n')
        bad.chmod(0o755)
        result=subprocess.run([str(launcher),'--skip-update'],cwd=self.root,capture_output=True,text=True,timeout=8)
        self.assertEqual(result.returncode, 71)
        self.assertTrue((self.root/'.scale-updates/current.txt').exists())

    def test_linux_launcher_refuses_second_simultaneous_session(self):
        launcher = self.root / 'Play-!Scale.sh'
        shutil.copy2(Path(__file__).resolve().parents[1] / 'tools/Play-!Scale.sh', launcher)
        launcher.chmod(0o755)
        game=self.root/'scale-frontier'
        game.write_text('#!/bin/sh\nsleep 1.5\necho done\n')
        game.chmod(0o755)
        first=subprocess.Popen([str(launcher), '--skip-update'],cwd=self.root,
                               stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
        try:
            # Wait for session lock to be taken. Do not rely on arbitrary sleeps.
            acquired=False
            for _ in range(120):
                if u.game_session_active(self.root):
                    acquired=True; break
                time.sleep(.01)
            self.assertTrue(acquired, 'First game did not acquire session lock')
            other=subprocess.run([str(launcher),'--skip-update'],cwd=self.root,
                                 capture_output=True,text=True,timeout=8)
            self.assertEqual(other.returncode, 2)
            self.assertIn('already running',other.stderr)
        finally:
            first.communicate(timeout=8)


if __name__ == '__main__':
    unittest.main()


class DiamondTetherV085Tests(unittest.TestCase):
    """Guard the failure paths that can silently undo an otherwise safe update."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix='scale-085-')
        self.root = Path(self.tmp.name)
        fake_game(self.root)
        self.archive = self.root / 'asset.zip'

    def tearDown(self):
        self.tmp.cleanup()

    def stage(self, tag='v0.7.21'):
        release, asset = make_asset(self.archive,tag=tag)
        result = u.update(self.root, 'linux', get=lambda: release,
                          fetch=lambda _a,d: d.write_bytes(self.archive.read_bytes()),
                          force=True)
        return result, release, asset

    def test_crashed_quarantined_release_not_reinstalled_even_with_force(self):
        result, release, asset = self.stage()
        self.assertEqual(result, 'staged v0.7.21')
        self.assertEqual(u.activate_pending(self.root,'linux'), 'activated v0.7.21')
        self.assertEqual(u.rollback_failed_launch(self.root,'linux','v0.7.21'), 'rolled-back v0.7.21')
        attempts=[]
        result = u.update(self.root, 'linux',get=lambda:release,
                          fetch=lambda *_:attempts.append('downloaded'),force=True)
        self.assertEqual(result,'blocked-release')
        self.assertFalse(attempts)
        self.assertEqual(u.installed(self.root,'linux')[1],(0,7,0))

    def test_verified_staging_records_exact_asset_identity(self):
        result, release, asset = self.stage()
        self.assertEqual(result,'staged v0.7.21')
        path=self.root/'.scale-updates/versions/v0.7.21/.scale-asset-origin.json'
        import json
        receipt=json.loads(path.read_text())
        self.assertEqual(receipt['sha256'],asset['digest'][7:])
        self.assertEqual(receipt['size'],asset['size'])
        self.assertEqual(receipt['tag'],'v0.7.21')

    def test_replaced_github_release_asset_cannot_reuse_old_cache(self):
        result, release, asset = self.stage()
        self.assertEqual(result,'staged v0.7.21')
        import copy
        modified=copy.deepcopy(release)
        modified['assets'][0]['digest']='sha256:'+'f'*64
        result=u.update(self.root,'linux',get=lambda:modified,
                        fetch=lambda *_:self.fail('must not re-download old tag'),force=True)
        self.assertEqual(result,'update-failed')
        self.assertEqual(u.installed(self.root,'linux')[1],(0,7,0))

    def test_corrupted_receipt_does_not_fall_back_to_unverified_cache(self):
        result, release, asset = self.stage()
        self.assertEqual(result,'staged v0.7.21')
        receipt=self.root/'.scale-updates/versions/v0.7.21/.scale-asset-origin.json'
        receipt.write_text('corrupted')
        result=u.update(self.root,'linux',get=lambda:release,force=True)
        self.assertEqual(result,'update-failed')

    def test_linux_activation_state_uses_fsync(self):
        self.assertEqual(self.stage()[0], 'staged v0.7.21')
        from unittest.mock import patch
        calls=[]
        old=u.os.fsync
        def recorded(fd):
            calls.append(fd)
            return old(fd)
        with patch.object(u.os,'fsync',side_effect=recorded):
            self.assertEqual(u.activate_pending(self.root,'linux'),'activated v0.7.21')
        self.assertGreaterEqual(len(calls),6)  # 3 durable state files, each file and parent directory

    def test_windows_session_mutex_and_quarantine_contract(self):
        ps=(Path(__file__).resolve().parents[1]/'updater/Scale-Updater.ps1').read_text()
        self.assertIn('Local\\ScaleSession-',ps)
        self.assertIn('WaitOne(0)',ps)
        self.assertIn('ReleaseMutex()',ps)
        self.assertLess(ps.index('WaitOne(0)'),ps.index('Promote-Pending }'))
        self.assertIn("if ((Test-Path -LiteralPath $blocked",ps)
        self.assertIn("Join-Path $stage '.scale-asset-origin.json'",ps)

class DownloadRevalidationV085Tests(unittest.TestCase):
    def test_complete_stale_download_is_refetched_once(self):
        import hashlib
        import io
        with tempfile.TemporaryDirectory(prefix='scale-cache-') as tmp:
            cached=Path(tmp)/'download-v0.7.21.part'
            expected=b'correct downloaded release bytes' * 8
            cached.write_bytes(b'0'*len(expected))
            asset={'size':len(expected),'digest':'sha256:'+hashlib.sha256(expected).hexdigest(),
                   'browser_download_url':'https://github.com/Reblebro/-Scale/releases/download/v0.7.21/release.zip'}
            attempts=[]
            def receive(req, **kwargs):
                attempts.append(req)
                return io.BytesIO(expected)
            u.download(asset,cached,urlopen=receive,max_retries=0)
            self.assertEqual(cached.read_bytes(),expected)
            self.assertEqual(len(attempts),1)

    def test_directory_fsync_not_supported_keeps_atomic_update_functional(self):
        import errno
        from unittest.mock import patch
        with tempfile.TemporaryDirectory(prefix='scale-state-') as tmp:
            p=Path(tmp)/'state.txt'
            real=u.os.fsync
            calls=[]
            def fsync(fd):
                calls.append(fd)
                if len(calls)==2:
                    raise OSError(errno.EINVAL,'filesystem does not fsync directories')
                return real(fd)
            with patch.object(u.os,'fsync',side_effect=fsync):
                u._atomic_state_text(p,'v0.7.21\n')
            self.assertEqual(p.read_text(),'v0.7.21\n')
