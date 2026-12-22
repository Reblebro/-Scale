"""Failure injection for update caching, resume, rollback and release safety."""
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch
import urllib.error

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'updater'))
import scale_update as u
from test_updater import fake_game, make_asset


class FakeResponse(io.BytesIO):
    def __init__(self, data, *, status=200, headers=None, final_url='https://release-assets.githubusercontent.com/ok'):
        super().__init__(data)
        self.status = status
        self.headers = headers or {}
        self._final_url = final_url

    def geturl(self):
        return self._final_url


class DownloadResilienceTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='scale-transfer-')
        self.directory = Path(self.temp.name)
        self.archive = self.directory / 'download-v0.7.21.part'
        self.data = b'!Scale reliable update data' * 1024
        self.asset = {
            'size': len(self.data),
            'digest': 'sha256:' + hashlib.sha256(self.data).hexdigest(),
            'browser_download_url': 'https://github.com/Reblebro/-Scale/releases/download/v0.7.21/Scale-v0.7.21-Linux-x64-update.zip',
        }

    def tearDown(self):
        self.temp.cleanup()

    def test_interrupted_download_resumes_using_verified_range(self):
        prefix = self.data[:1470]
        with self.assertRaises(u.UpdateError):
            u.download(self.asset, self.archive, urlopen=lambda *_args, **_kw: FakeResponse(prefix), max_retries=0)
        self.assertEqual(self.archive.read_bytes(), prefix)

        def resume(req, **_kw):
            self.assertEqual(req.headers['Range'], f'bytes={len(prefix)}-')
            return FakeResponse(self.data[len(prefix):], status=206,
                                headers={'Content-Range': f'bytes {len(prefix)}-{len(self.data)-1}/{len(self.data)}'})

        u.download(self.asset, self.archive, urlopen=resume)
        self.assertEqual(self.archive.read_bytes(), self.data)

    def test_server_ignores_range_restarts_cleanly(self):
        self.archive.write_bytes(self.data[:2048])
        def download(req, **_kw):
            self.assertIn('Range', req.headers)
            return FakeResponse(self.data, status=200)
        u.download(self.asset, self.archive, urlopen=download)
        self.assertEqual(self.archive.read_bytes(), self.data)

    def test_invalid_range_does_not_append(self):
        prefix = self.data[:2048]
        self.archive.write_bytes(prefix)
        with self.assertRaises(u.UpdateError):
            u.download(self.asset, self.archive, urlopen=lambda *_a, **_k: FakeResponse(
                self.data[2048:], status=206,
                headers={'Content-Range': f'bytes 0-{len(self.data)-1}/{len(self.data)}'}), max_retries=0)
        self.assertEqual(self.archive.read_bytes(), prefix)

    def test_bad_digest_discards_partial(self):
        self.asset['digest'] = 'sha256:' + 'e' * 64
        with self.assertRaises(u.UpdateError):
            u.download(self.asset, self.archive, urlopen=lambda *_a, **_k: FakeResponse(self.data), max_retries=0)
        self.assertFalse(self.archive.exists())

    def test_complete_valid_cache_needs_no_network(self):
        self.archive.write_bytes(self.data)
        u.download(self.asset, self.archive, urlopen=lambda *_a, **_k: self.fail('Unnecessary download'))

    def test_insecure_redirect_is_rejected(self):
        with self.assertRaises(u.UpdateError):
            u.download(self.asset, self.archive, urlopen=lambda *_a, **_k: FakeResponse(
                self.data, final_url='http://release-assets.githubusercontent.com/ok'))
        self.assertFalse(self.archive.exists())

    def test_symlink_cache_is_rejected(self):
        outside = self.directory / 'outside.txt'
        outside.write_text('keep')
        self.archive.symlink_to(outside)
        with self.assertRaises(u.UpdateError):
            u.download(self.asset, self.archive, urlopen=lambda *_a, **_k: self.fail('Unsafe network access'))
        self.assertEqual(outside.read_text(), 'keep')


class RetryAndRollbackTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='scale-recovery-')
        self.root = Path(self.temp.name)
        fake_game(self.root)
        self.zip = self.root / 'asset.zip'

    def tearDown(self):
        self.temp.cleanup()

    def stage(self, tag='v0.7.21'):
        release, asset = make_asset(self.zip, tag=tag)
        def fetch(_asset, destination):
            destination.write_bytes(self.zip.read_bytes())
        self.assertEqual(u.update(self.root, 'linux', get=lambda:release, fetch=fetch, force=True), f'staged {tag}')
        return release

    def test_backoff_after_offline_menu_does_not_hammer_github(self):
        calls = []
        def offline():
            calls.append(1)
            raise OSError('offline')
        self.assertEqual(u.update(self.root, 'linux', get=offline, menu_check=True), 'offline')
        self.assertEqual(u.update(self.root, 'linux', get=offline, menu_check=True), 'retry-backoff')
        self.assertEqual(len(calls), 1)
        state = json.loads((self.root / '.scale-updates/retry-state.json').read_text())
        self.assertEqual(state['count'], 1)
        self.assertGreaterEqual(state['until'], time.time())
        # A requested force check bypasses the cooldown; success clears it.
        self.assertEqual(u.update(self.root, 'linux', get=lambda: {
            'tag_name': 'v0.7.20', 'draft': False, 'prerelease': False, 'assets': []}, force=True), 'no-compatible-asset')
        self.assertFalse((self.root / '.scale-updates/retry-state.json').exists())

    def test_api_retry_after_is_respected(self):
        def limited():
            raise urllib.error.HTTPError('https://api.github.com/', 429, 'rate limited', {'Retry-After': '150'}, None)
        before = time.time()
        self.assertEqual(u.update(self.root, 'linux', get=limited), 'offline')
        state = json.loads((self.root / '.scale-updates/retry-state.json').read_text())
        self.assertGreaterEqual(state['until'], before + 149)

    def test_no_suffix_development_binary_cannot_be_downgraded(self):
        game = self.root / 'scale-frontier'
        game.write_text('#!/bin/sh\nif [ "$1" = "--version" ]; then echo "!Scale 0.8.3"; fi\n')
        game.chmod(0o755)
        release, asset = make_asset(self.zip, tag='v0.7.20')
        def reject_fetch(*_args):
            self.fail('Downgrade must not be downloaded')
        for is_menu in (False, True):
            self.assertEqual(u.update(self.root, 'linux', get=lambda:release,
                                      fetch=reject_fetch, force=True, menu_check=is_menu),
                             'development-build-newer')
        self.assertFalse((self.root/'.scale-updates/pending.txt').exists())

    def test_release_asset_cannot_point_at_other_tag(self):
        release, asset = make_asset(self.zip, tag='v0.7.21')
        asset['browser_download_url'] = asset['browser_download_url'].replace('/v0.7.21/', '/v0.7.22/')
        with self.assertRaises(u.UpdateError):
            u.choose_asset(release, 'linux')

    def test_status_transitions_are_atomic(self):
        release, asset = make_asset(self.zip, tag='v0.7.21')
        self.assertEqual(u.update(self.root, 'linux', get=lambda:release,
                                  fetch=lambda _asset, dest: dest.write_bytes(self.zip.read_bytes()), force=True),
                         'staged v0.7.21')
        self.assertEqual((self.root/'.scale-updates/status.txt').read_text().strip(), 'staged v0.7.21')
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        self.assertEqual((self.root/'.scale-updates/status.txt').read_text().strip(), 'activated v0.7.21')

    def test_invalid_pending_bytes_do_not_escape_offline_activation(self):
        folder = self.root / '.scale-updates'
        folder.mkdir(exist_ok=True)
        (folder / 'pending.txt').write_bytes(b'v0.7.\xff\n')
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activation-failed')
        self.assertFalse((folder / 'pending.txt').exists())
        self.assertFalse((folder / 'blocked.txt').exists())
        self.assertEqual(u.installed(self.root, 'linux')[0], self.root)

    def test_activated_pointer_survives_directory_flush_error_without_quarantine(self):
        self.stage()
        folder = self.root / '.scale-updates'
        write = u._atomic_state_text

        def write_then_fail(path, data):
            write(path, data)
            if path.name == 'current.txt':
                raise OSError('simulated directory flush failure after atomic rename')

        with patch.object(u, '_atomic_state_text', side_effect=write_then_fail):
            self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        self.assertEqual(u.installed(self.root, 'linux')[1], (0, 7, 21))
        self.assertFalse((folder / 'blocked.txt').exists())
        self.assertEqual((folder / 'startup-check.txt').read_text().strip(), 'v0.7.21')
        self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.21'), 'rolled-back v0.7.21')

    def test_post_commit_cleanup_error_does_not_quarantine_active_update(self):
        self.stage()
        folder = self.root / '.scale-updates'
        unlink = Path.unlink

        def reject_pending_cleanup(path, *args, **kwargs):
            if path == folder / 'pending.txt':
                raise PermissionError('simulated pending cleanup failure')
            return unlink(path, *args, **kwargs)

        with patch.object(Path, 'unlink', reject_pending_cleanup):
            self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        self.assertEqual(u.installed(self.root, 'linux')[1], (0, 7, 21))
        self.assertFalse((folder / 'blocked.txt').exists())
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'already-current')

    def test_rollback_after_failed_launch_preserves_base(self):
        self.stage()
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        self.assertEqual((self.root/'.scale-updates/previous.txt').read_text().strip(), 'root')
        self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.21'), 'rolled-back v0.7.21')
        self.assertFalse((self.root/'.scale-updates/current.txt').exists())
        self.assertEqual((self.root/'.scale-updates/blocked.txt').read_text().strip(), 'v0.7.21')
        self.assertTrue((self.root/'scale-frontier').exists())

    def test_rollback_rejects_different_version(self):
        self.stage()
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.22'), 'version-changed')
        self.assertEqual(u.installed(self.root, 'linux')[1], (0, 7, 21))
        self.assertFalse((self.root/'.scale-updates/blocked.txt').exists())

    def test_rollback_to_previous_version(self):
        self.stage('v0.7.21')
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        self.stage('v0.7.22')
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.22')
        self.assertEqual((self.root/'.scale-updates/previous.txt').read_text().strip(), 'v0.7.21')
        self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.22'), 'rolled-back v0.7.22')
        self.assertEqual(u.installed(self.root, 'linux')[1], (0, 7, 21))

    def test_wrong_shape_base_manifest_does_not_hide_active_install(self):
        self.stage()
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        for wrong_shape in ('[]', '"legacy"', 'null', '{"schema":1,"version":42}'):
            with self.subTest(manifest=wrong_shape):
                (self.root / 'scale-update.json').write_text(wrong_shape)
                self.assertEqual(u.installed(self.root, 'linux')[1], (0, 7, 21))
                self.assertEqual(u.release_channel(self.root, u.installed(self.root, 'linux')[0]), 'stable')

    def test_rolled_back_build_cannot_reactivate_from_leftover_pending_marker(self):
        self.stage()
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        folder = self.root / '.scale-updates'
        (folder / 'pending.txt').write_text('v0.7.21\n', encoding='ascii')
        self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.21'), 'rolled-back v0.7.21')
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'blocked-release')
        self.assertEqual(u.installed(self.root, 'linux')[0], self.root)
        self.assertFalse((folder / 'pending.txt').exists())
        self.stage('v0.7.22')
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.22')

    def test_rollback_committed_pointer_survives_receipt_cleanup_and_log_errors(self):
        self.stage()
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        self.stage('v0.7.22')
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.22')
        folder = self.root / '.scale-updates'
        unlink, write = Path.unlink, u._atomic_state_text

        def reject_receipt_unlink(path, *args, **kwargs):
            if path == folder / 'startup-check.txt':
                raise OSError('simulated receipt cleanup failure')
            return unlink(path, *args, **kwargs)

        def write_then_fail_sync(path, data):
            write(path, data)
            if path == folder / 'current.txt':
                raise OSError('simulated post-rename directory flush failure')

        def fail_before_pointer_rename(path, data):
            if path == folder / 'current.txt':
                raise OSError('simulated write failure before rename')
            write(path, data)

        with patch.object(u, '_atomic_state_text', side_effect=fail_before_pointer_rename):
            self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.22'), 'rollback-write-failed')
        self.assertEqual(u.installed(self.root, 'linux')[1], (0, 7, 22))
        self.assertEqual((folder / 'startup-check.txt').read_text().strip(), 'v0.7.22')
        self.assertFalse((folder / 'blocked.txt').exists())

        with patch.object(Path, 'unlink', reject_receipt_unlink), \
             patch.object(u, '_atomic_state_text', side_effect=write_then_fail_sync), \
             patch.object(u, 'log', side_effect=OSError('simulated log failure')):
            self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.22'), 'rolled-back v0.7.22')
        self.assertEqual(u.installed(self.root, 'linux')[1], (0, 7, 21))
        self.assertEqual((folder / 'blocked.txt').read_text().strip(), 'v0.7.22')
        self.assertEqual((folder / 'status.txt').read_text().strip(), 'rolled-back v0.7.22')
        self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.22'), 'version-changed')

    def test_corrupt_recovery_markers_prevent_recovery_without_crashing(self):
        self.stage()
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        folder = self.root / '.scale-updates'
        receipt = folder / 'startup-check.txt'
        previous = folder / 'previous.txt'
        receipt.write_bytes(b'v0.7.\xff\n')
        self.assertEqual(u.confirm_healthy_launch(self.root, 'linux', 'v0.7.21'), 'invalid-recovery-state')
        self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.21'), 'invalid-recovery-state')
        receipt.write_text('v0.7.21\n', encoding='ascii')
        previous.write_bytes(b' ' * 66 + b'root\n')
        self.assertEqual(u.rollback_failed_launch(self.root, 'linux', 'v0.7.21'), 'invalid-recovery-state')
        self.assertEqual(u.installed(self.root, 'linux')[1], (0, 7, 21))
        self.assertEqual(receipt.read_text().strip(), 'v0.7.21')
        self.assertFalse((folder / 'blocked.txt').exists())
        self.assertEqual(u.confirm_healthy_launch(self.root, 'linux', 'v0.7.21'), 'confirmed v0.7.21')

    def test_update_reads_active_version_after_acquiring_lock(self):
        release = self.stage()
        folder = self.root / '.scale-updates'
        original_flock = u.fcntl.flock
        switched = False

        def activate_just_before_lock(fd, action):
            nonlocal switched
            if not switched:
                switched = True
                self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
            return original_flock(fd, action)

        with patch.object(u.fcntl, 'flock', side_effect=activate_just_before_lock):
            self.assertEqual(u.update(self.root, 'linux', get=lambda: release, force=True), 'up-to-date')
        self.assertTrue(switched)
        self.assertFalse((folder / 'pending.txt').exists())

    def test_linux_first_launch_does_not_race_own_background_check(self):
        self.stage()
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        folder = self.root / '.scale-updates'
        updater = self.root / 'updater'
        updater.mkdir()
        shutil.copy2(Path(u.__file__), updater / 'actual.py')
        # Reproduce a slow checker with the real lock without any network.
        # All other operations still invoke the shipped updater's CLI.
        (updater / 'scale_update.py').write_text(
            'import fcntl, pathlib, sys, time\n'
            'from actual import main\n'
            'if not any(arg.startswith("--") and arg not in ("--root", "--force") for arg in sys.argv[1:]):\n'
            '    state = pathlib.Path(sys.argv[2]) / ".scale-updates"\n'
            '    with (state / "update.lock").open("a+b") as lock:\n'
            '        fcntl.flock(lock, fcntl.LOCK_EX)\n'
            '        (state / "background-ready").touch()\n'
            '        for _ in range(240):\n'
            '            if (state / "end-test").exists(): break\n'
            '            time.sleep(.025)\n'
            'else:\n'
            '    raise SystemExit(main())\n', encoding='utf-8')
        launcher = self.root / 'Play-!Scale.sh'
        shutil.copy2(Path(__file__).resolve().parents[1] / 'Play-!Scale.sh', launcher)
        bad = folder / 'versions/v0.7.21/scale-frontier'
        bad.write_text('#!/bin/sh\ni=0\nwhile [ ! -f .scale-updates/background-ready ] && [ "$i" -lt 30 ]; do\n'
                       '  sleep .05\n  i=$((i+1))\ndone\nexit 37\n')
        bad.chmod(0o755)
        try:
            result = subprocess.run(['sh', str(launcher)], cwd=self.root, timeout=10)
            self.assertEqual(result.returncode, 37)
            self.assertFalse((folder / 'current.txt').exists(), 'first-launch rollback lost the update lock')
            self.assertEqual((folder / 'blocked.txt').read_text().strip(), 'v0.7.21')
        finally:
            (folder / 'end-test').touch()

    def test_linux_launcher_rolls_back_quick_failure(self):
        self.stage()
        self.assertEqual(u.activate_pending(self.root, 'linux'), 'activated v0.7.21')
        updater_dir = self.root / 'updater'
        updater_dir.mkdir()
        shutil.copy2(Path(__file__).resolve().parents[1] / 'updater/scale_update.py', updater_dir / 'scale_update.py')
        launcher = self.root / 'Play-!Scale.sh'
        shutil.copy2(Path(__file__).resolve().parents[1] / 'Play-!Scale.sh', launcher)
        launcher.chmod(0o755)
        bad = self.root / '.scale-updates/versions/v0.7.21/scale-frontier'
        bad.write_text('#!/bin/sh\nexit 37\n')
        bad.chmod(0o755)
        # Skip network/activation but still recover after a bad startup.
        result = subprocess.run([str(launcher), '--skip-update'], cwd=self.root, timeout=8)
        self.assertEqual(result.returncode, 37)
        self.assertFalse((self.root/'.scale-updates/current.txt').exists())
        self.assertEqual((self.root/'.scale-updates/blocked.txt').read_text().strip(), 'v0.7.21')
        # Imitate a failed pending-marker cleanup. SteamAppId keeps the
        # separate network checker offline while direct activation still runs.
        (self.root/'.scale-updates/pending.txt').write_text('v0.7.21\n')
        result = subprocess.run([str(launcher)], cwd=self.root, timeout=8,
                                capture_output=True, text=True,
                                env={**os.environ, 'SteamAppId': 'test-fixture'})
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), 'old')
        self.assertFalse((self.root/'.scale-updates/current.txt').exists())
        self.assertFalse((self.root/'.scale-updates/pending.txt').exists())


if __name__ == '__main__':
    unittest.main(verbosity=2)
