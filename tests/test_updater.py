import hashlib
import io
import json
from pathlib import Path
import os
import shutil
import tempfile
import unittest
import zipfile
import sys
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'updater'))
import scale_update as u
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))


def fake_game(root: Path, marker: str = 'old'):
    (root / 'world').mkdir(parents=True, exist_ok=True)
    (root / 'assets').mkdir(parents=True, exist_ok=True)
    (root / 'assets/font.gray').write_bytes(b'X'*46080)
    (root / 'assets/menu.gray').write_bytes(b'M'*78336)
    for i in range(-64,64):
        with (root / 'world' / f'row-{i}.bin').open('wb') as f:
            f.truncate(8388608)  # sparse; test does not consume 1GB
    exe = root / 'scale-frontier'
    exe.write_text('#!/bin/sh\nif [ "$1" = "--check-install" ]; then exit 0; fi\necho ' + marker + '\n')
    exe.chmod(0o755)


def make_asset(archive_path, tag='v0.7.1', extra=None, corrupt=False):
    data = {'schema': 1, 'version': tag, 'world': 'inherit', 'world_format': 'terrain-rows-v1'}
    with zipfile.ZipFile(archive_path, 'w', compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr('scale-update.json', json.dumps(data))
        z.writestr('scale-frontier', '#!/bin/sh\nif [ "$1" = "--check-install" ]; then exit 0; fi\nif [ "$1" = "--version" ]; then echo "!Scale ' + tag[1:] + '"; exit 0; fi\necho new\n')
        z.writestr('assets/font.gray', b'X'*46080)
        z.writestr('assets/menu.gray', b'M'*78336)
        if extra:
            z.writestr(extra[0], extra[1])
    content = archive_path.read_bytes()
    asset = {
        'name': u.platform_asset(u.version(tag), 'linux', '-update'),
        'state': 'uploaded',
        'size': len(content),
        'digest': 'sha256:' + hashlib.sha256(content + (b'Z' if corrupt else b'')).hexdigest(),
        'browser_download_url': f'https://github.com/Reblebro/-Scale/releases/download/{tag}/' + u.platform_asset(u.version(tag), 'linux', '-update')
    }
    release = {'tag_name': tag, 'draft': False, 'prerelease': False, 'assets': [asset]}
    return release, asset


class UpdaterTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='scale-updater-test-')
        self.root=Path(self.temp.name)
        fake_game(self.root)
        self.zip=self.root/'release.zip'

    def tearDown(self):
        self.temp.cleanup()

    def attempt(self, release, asset, force=True):
        def copy(_asset, path):
            self.assertEqual(_asset,asset)
            with path.open('xb') as out:
                out.write(self.zip.read_bytes())
            if _asset['digest'] != 'sha256:'+hashlib.sha256(path.read_bytes()).hexdigest():
                raise u.UpdateError('Checksum mismatch')
        return u.update(self.root,'linux',get=lambda:release,fetch=copy,force=force)

    def test_install_keeps_original_and_reuses_world(self):
        release,asset=make_asset(self.zip)
        self.assertEqual(self.attempt(release,asset),'staged v0.7.1')
        self.assertEqual(u.activate_pending(self.root,'linux'),'activated v0.7.1')
        folder,current=u.installed(self.root,'linux')
        self.assertEqual(current,(0,7,1))
        self.assertEqual((self.root/'scale-frontier').read_text().splitlines()[-1],'echo old')
        self.assertEqual((folder/'scale-frontier').read_text().splitlines()[-1],'echo new')
        a=self.root/'world/row-0.bin'
        b=folder/'world/row-0.bin'
        self.assertEqual(os.stat(a).st_ino,os.stat(b).st_ino)
        self.assertEqual(self.attempt(release,asset,force=False),'check-cached')
        self.assertEqual(self.attempt(release,asset),'up-to-date')

    def fixture_with_full(self, *, format="bundled"):
        release, _ = make_asset(self.zip)
        compact = release["assets"][0]
        full_bytes = io.BytesIO()
        with zipfile.ZipFile(self.zip) as original, zipfile.ZipFile(full_bytes, "w") as bundled:
            for name in original.namelist():
                if name != "scale-update.json":
                    bundled.writestr(name, original.read(name))
            bundled.writestr("scale-update.json", json.dumps(
                {"schema": 1, "version": "v0.7.1", "world": format, "world_format": "terrain-rows-v1"}))
            if format == "bundled":
                # This unit test stands in for the separate native 128-row validator.
                bundled.writestr("world/row-0.bin", b"replacement terrain")
        full_name = "Scale-v0.7.1-Linux-x64.zip"
        expected = full_bytes.getvalue()
        full = dict(compact, name=full_name, size=len(expected),
                    browser_download_url=f"https://github.com/Reblebro/-Scale/releases/download/v0.7.1/{full_name}",
                    digest="sha256:" + hashlib.sha256(expected).hexdigest())
        release["assets"].append(full)
        blobs = {compact["name"]: self.zip.read_bytes(), full["name"]: expected}
        return release, compact, full, blobs

    def test_missing_rows_download_only_verified_full_sibling_and_keep_saves(self):
        release, compact, full, blobs = self.fixture_with_full()
        missing = self.root / "world/row-0.bin"
        missing.unlink()
        state = self.root / ".scale-updates"
        state.mkdir()
        old_partial = state / "download-v0.7.1.part"
        old_partial.write_bytes(b"compact prefix")
        profile = self.root / "profile"
        save = profile / "scale-frontier/worlds/camp-1/world.save"
        save.parent.mkdir(parents=True)
        save.write_bytes(b"existing player progress")
        fetches = []

        def fetch(asset, destination):
            fetches.append(asset["name"])
            self.assertEqual(destination.name, "download-v0.7.1.full.part")
            u.download(asset, destination, urlopen=lambda *a, **kw: io.BytesIO(blobs[asset["name"]]))

        def check(folder, platform):
            self.assertEqual((folder / "world/row-0.bin").read_bytes(), b"replacement terrain")

        with patch.dict(os.environ, {"XDG_DATA_HOME": str(profile)}):
            self.assertEqual(u.update(self.root, "linux", get=lambda: release, fetch=fetch,
                                      validator=check, force=True), "staged v0.7.1")
            self.assertEqual(fetches, [full["name"]])
            self.assertFalse(missing.exists())
            self.assertEqual(old_partial.read_bytes(), b"compact prefix")
            self.assertEqual(save.read_bytes(), b"existing player progress")
            self.assertFalse((state / "current.txt").exists())
            cached = state / "versions/v0.7.1/.scale-asset-origin.json"
            self.assertEqual(json.loads(cached.read_bytes())["asset"], full["name"])
            # Player repairs their old copy before restarting; still reuse the exact verified full cache.
            with missing.open("wb") as row:
                row.truncate(8_388_608)
            self.assertEqual(u.update(self.root, "linux", get=lambda: release, fetch=fetch,
                                      validator=check, force=True), "staged v0.7.1")
            self.assertEqual(fetches, [full["name"]])
            self.assertEqual(u.activate_pending(self.root, "linux", validator=check), "activated v0.7.1")
            self.assertEqual(save.read_bytes(), b"existing player progress")
            backup = profile / "scale-frontier-update-backups/v0.7.1/worlds/camp-1/world.save"
            self.assertEqual(backup.read_bytes(), save.read_bytes())

    def test_complete_terrain_still_downloads_only_compact_sibling(self):
        release, compact, _, blobs = self.fixture_with_full()
        fetched = []

        def fetch(asset, destination):
            fetched.append(asset["name"])
            u.download(asset, destination, urlopen=lambda *a, **kw: io.BytesIO(blobs[asset["name"]]))

        self.assertEqual(u.update(self.root, "linux", get=lambda: release, fetch=fetch,
                                  validator=lambda *args: None, force=True), "staged v0.7.1")
        self.assertEqual(fetched, [compact["name"]])

    def test_bad_fallback_digest_or_missing_world_does_not_stage(self):
        for kind in ("bad digest", "inherit-only full"):
            with self.subTest(kind=kind):
                release, _, full, blobs = self.fixture_with_full(
                    format="inherit" if kind == "inherit-only full" else "bundled")
                (self.root / "world/row-0.bin").unlink(missing_ok=True)
                if kind == "bad digest":
                    full["digest"] = "sha256:" + "1" * 64
                downloads = []
                def fetch(asset, destination):
                    downloads.append(asset["name"])
                    u.download(asset, destination, urlopen=lambda *a, **kw: io.BytesIO(blobs[asset["name"]]))
                self.assertEqual(u.update(self.root, "linux", get=lambda: release, fetch=fetch,
                                          validator=lambda *args: None, force=True), "update-failed")
                self.assertEqual(downloads, [full["name"]])
                self.assertFalse((self.root / ".scale-updates/pending.txt").exists())

    def test_invalid_full_sibling_is_never_downloaded(self):
        release, compact, full, blobs = self.fixture_with_full()
        full["browser_download_url"] = "https://example.invalid/" + full["name"]
        (self.root / "world/row-0.bin").unlink()
        fetches = []
        def fetch(asset, destination):
            fetches.append(asset["name"])
            u.download(asset, destination, urlopen=lambda *a, **kw: io.BytesIO(blobs[asset["name"]]))
        self.assertEqual(u.update(self.root, "linux", get=lambda: release, fetch=fetch,
                                  validator=lambda *args: None, force=True), "update-failed")
        self.assertEqual(fetches, [compact["name"]])

    def test_corrupt_download_preserves_version(self):
        release,asset=make_asset(self.zip,corrupt=True)
        self.assertEqual(self.attempt(release,asset),'update-failed')
        self.assertFalse((self.root/'.scale-updates/current.txt').exists())

    def test_zip_path_traversal_rejected(self):
        release,asset=make_asset(self.zip,extra=('../escape.txt','oops'))
        self.assertEqual(self.attempt(release,asset),'update-failed')
        self.assertFalse((self.root/'escape.txt').exists())

    def test_streamed_download_integrity(self):
        release,asset=make_asset(self.zip)
        destination=self.root/'downloaded.zip'
        u.download(asset,destination,urlopen=lambda *args,**kwargs:io.BytesIO(self.zip.read_bytes()))
        self.assertEqual(hashlib.sha256(destination.read_bytes()).hexdigest(),asset['digest'][7:])

    def test_streamed_download_checksum_failure(self):
        release,asset=make_asset(self.zip,corrupt=True)
        destination=self.root/'downloaded.zip'
        with self.assertRaises(u.UpdateError):
            u.download(asset,destination,urlopen=lambda *args,**kwargs:io.BytesIO(self.zip.read_bytes()))

    def test_malicious_symlink_entry_rejected(self):
        release,asset=make_asset(self.zip)
        with zipfile.ZipFile(self.zip,'a') as z:
            info=zipfile.ZipInfo('assets/evil')
            info.create_system=3
            info.external_attr=(0o120777<<16)
            z.writestr(info,'../../outside')
        asset['size']=self.zip.stat().st_size
        asset['digest']='sha256:'+hashlib.sha256(self.zip.read_bytes()).hexdigest()
        self.assertEqual(self.attempt(release,asset),'update-failed')

    def test_no_asset(self):
        release,_=make_asset(self.zip)
        release['assets']=[]
        self.assertEqual(u.update(self.root,'linux',get=lambda:release,force=True),'no-compatible-asset')

    def test_launcher_selects_new_version_without_changing_save_working_dir(self):
        import subprocess
        from pathlib import Path
        launcher_source = Path(__file__).resolve().parents[1] / 'Play-!Scale.sh'
        launcher=self.root/'Play-!Scale.sh'
        shutil.copy2(launcher_source, launcher)
        launcher.chmod(0o755)
        before=subprocess.run([str(launcher),'--skip-update'],cwd='/tmp',capture_output=True,text=True)
        self.assertEqual(before.returncode,0)
        self.assertIn('old',before.stdout)
        release,asset=make_asset(self.zip)
        self.assertEqual(self.attempt(release,asset),'staged v0.7.1')
        self.assertEqual(u.activate_pending(self.root,'linux'),'activated v0.7.1')
        after=subprocess.run([str(launcher),'--skip-update'],cwd='/tmp',capture_output=True,text=True)
        self.assertEqual(after.returncode,0)
        self.assertIn('new',after.stdout)

    def test_launcher_force_update_flag_not_passed_to_game(self):
        import subprocess
        launcher=self.root/'Play-!Scale.sh'
        shutil.copy2(Path(__file__).resolve().parents[1]/'Play-!Scale.sh',launcher)
        launcher.chmod(0o755)
        # No updater module in this fake installation, so only argument
        # filtering is tested here; a live download is not required.
        result=subprocess.run([str(launcher),'--force-update','--self-test'],
                              capture_output=True,text=True)
        self.assertEqual(result.returncode,0)
        self.assertIn('old',result.stdout)

    def test_offline(self):
        self.assertEqual(u.update(self.root,'linux',get=lambda:(_ for _ in ()).throw(OSError('offline')),force=True),'offline')

    def test_old_version_not_installed(self):
        release,asset=make_asset(self.zip)
        self.assertEqual(self.attempt(release,asset),'staged v0.7.1')
        self.assertEqual(u.activate_pending(self.root,'linux'),'activated v0.7.1')
        release_old,old=make_asset(self.zip,tag='v0.7.0')
        self.assertEqual(self.attempt(release_old,old),'up-to-date')

    def test_save_backup_before_switch(self):
        saves=self.root/'test-user-data'
        folder=saves/'scale-frontier/worlds/camp-1'
        folder.mkdir(parents=True)
        (folder/'world.save').write_text('existing save: important progress')
        release,asset=make_asset(self.zip)
        with patch.dict(os.environ,{'XDG_DATA_HOME':str(saves)}):
            self.assertEqual(self.attempt(release,asset),'staged v0.7.1')
            self.assertEqual(u.activate_pending(self.root,'linux'),'activated v0.7.1')
        backed=saves/'scale-frontier-update-backups/v0.7.1/worlds/camp-1/world.save'
        self.assertEqual(backed.read_text(),'existing save: important progress')
        self.assertEqual((folder/'world.save').read_text(),'existing save: important progress')

    def test_bad_url(self):
        release,asset=make_asset(self.zip)
        asset['browser_download_url']='https://example.com/evil.zip'
        self.assertEqual(self.attempt(release,asset),'update-failed')

    def test_missing_world_manifest_fails(self):
        release,asset=make_asset(self.zip)
        with zipfile.ZipFile(self.zip,'w') as z:
            z.writestr('scale-frontier','fake')
        asset['size']=self.zip.stat().st_size
        asset['digest']='sha256:'+hashlib.sha256(self.zip.read_bytes()).hexdigest()
        self.assertEqual(self.attempt(release,asset),'update-failed')

    def test_pointer_injection_ignored(self):
        (self.root/'.scale-updates').mkdir()
        (self.root/'.scale-updates/current.txt').write_text('v0.7.1/../../../bad')
        path,v=u.installed(self.root,'linux')
        self.assertEqual(path,self.root)
        self.assertEqual(v,(0,7,0))

    def test_non_steam_shortcut_checks_release(self):
        with patch.dict(os.environ, {'SteamAppId':'9999', 'SteamGameId':'123456', 'SCALE_STEAM_DEPOT':'0'}):
            def get():
                return {'tag_name':'v0.8.25','draft':False,'prerelease':False,'assets':[]}
            fetch = __import__('unittest').mock.Mock(side_effect=get)
            self.assertEqual(u.update(self.root,'linux',get=fetch,get_catalog=lambda:[],force=True),'no-compatible-asset')
            fetch.assert_called_once_with()

    def test_depot_markers_skip_checks_and_pending_activation(self):
        for marker in ('steam_appid.txt','steam_api64.dll','libsteam_api.so'):
            with self.subTest(marker=marker):
                path = self.root / marker
                path.touch()
                try:
                    self.assertEqual(u.update(self.root,'linux',get=lambda:self.fail('download attempted')),'steam-managed')
                    self.assertEqual(u.activate_pending(self.root,'linux'),'steam-managed')
                finally:
                    path.unlink()
        with patch.dict(os.environ, {'SCALE_STEAM_DEPOT':'1'}):
            self.assertEqual(u.update(self.root,'linux',get=lambda:self.fail('download attempted')),'steam-managed')
            self.assertEqual(u.activate_pending(self.root,'linux'),'steam-managed')

    def test_only_stable_releases_are_eligible(self):
        release,asset=make_asset(self.zip,tag='v0.8.1')
        release['prerelease']=True
        release['tag_name']='v0.8.1-preview.1'
        self.assertEqual(u.update(self.root,'linux',get=lambda:release,fetch=lambda *args: self.fail('Downloaded prerelease'),force=True),'no-compatible-asset')
        release['prerelease']=False
        release['tag_name']='v0.8.1'
        release['draft']=True
        self.assertEqual(u.update(self.root,'linux',get=lambda:release,fetch=lambda *args: self.fail('Downloaded draft'),force=True),'no-compatible-asset')

    def test_mismatched_archive_version_never_activates(self):
        release,asset=make_asset(self.zip,tag='v0.7.20')
        with zipfile.ZipFile(self.zip,'w') as z:
            z.writestr('scale-update.json',json.dumps({'schema':1,'world':'inherit','world_format':'terrain-rows-v1','version':'v0.7.19'}))
        asset['size']=self.zip.stat().st_size
        asset['digest']='sha256:'+hashlib.sha256(self.zip.read_bytes()).hexdigest()
        self.assertEqual(self.attempt(release,asset),'update-failed')
        self.assertFalse((self.root/'.scale-updates/current.txt').exists())

    def test_base_install_0_7_20_never_downgrades_to_earlier_pointer(self):
        (self.root/'scale-update.json').write_text(json.dumps({'schema':1,'world':'bundled','version':'v0.7.20'}))
        (self.root/'.scale-updates/versions/v0.7.1').mkdir(parents=True)
        (self.root/'.scale-updates/versions/v0.7.1/scale-frontier').write_text('older')
        (self.root/'.scale-updates/current.txt').write_text('v0.7.1')
        root,ver=u.installed(self.root,'linux')
        self.assertEqual(root,self.root)
        self.assertEqual(ver,(0,7,20))

    def test_staging_does_not_change_current_or_touch_live_saves(self):
        release,asset=make_asset(self.zip,tag='v0.7.20')
        saves=self.root/'test-saves'
        live=saves/'scale-frontier/worlds/camp-1'
        live.mkdir(parents=True)
        (live/'world.save').write_text('live save')
        with patch.dict(os.environ,{'XDG_DATA_HOME':str(saves)}):
            self.assertEqual(self.attempt(release,asset),'staged v0.7.20')
        self.assertEqual(u.installed(self.root,'linux')[1],(0,7,0))
        self.assertFalse((self.root/'.scale-updates/current.txt').exists())
        self.assertFalse((saves/'scale-frontier-update-backups').exists())
        with patch.dict(os.environ,{'XDG_DATA_HOME':str(saves)}):
            self.assertEqual(u.activate_pending(self.root,'linux'),'activated v0.7.20')
        self.assertEqual(u.installed(self.root,'linux')[1],(0,7,20))
        self.assertEqual((saves/'scale-frontier-update-backups/v0.7.20/worlds/camp-1/world.save').read_text(),'live save')

    def test_bad_pending_version_is_quarantined_and_last_game_survives(self):
        release,asset=make_asset(self.zip,tag='v0.7.20')
        self.assertEqual(self.attempt(release,asset),'staged v0.7.20')
        self.assertEqual(u.activate_pending(self.root,'linux',validator=lambda *_: (_ for _ in ()).throw(u.UpdateError('bad binary'))),'activation-failed')
        self.assertEqual(u.installed(self.root,'linux')[1],(0,7,0))
        self.assertEqual((self.root/'.scale-updates/blocked.txt').read_text().strip(),'v0.7.20')
        self.assertEqual(self.attempt(release,asset,force=False),'check-cached')
        self.assertEqual(self.attempt(release,asset,force=True),'blocked-release')

    def test_stable_version_0_7_20_upgrade(self):
        release,asset=make_asset(self.zip,tag='v0.7.20')
        self.assertEqual(self.attempt(release,asset),'staged v0.7.20')
        self.assertEqual(u.activate_pending(self.root,'linux'),'activated v0.7.20')
        root,ver=u.installed(self.root,'linux')
        self.assertEqual(ver,(0,7,20))
        self.assertEqual(json.loads((root/'scale-update.json').read_text())['version'],'v0.7.20')

    def test_linux_launcher_does_not_wait_for_network(self):
        import subprocess,time
        launcher=self.root/'Play-!Scale.sh'
        shutil.copy2(Path(__file__).resolve().parents[1]/'Play-!Scale.sh',launcher)
        launcher.chmod(0o755)
        updater_dir=self.root/'updater';updater_dir.mkdir()
        checker=updater_dir/'scale_update.py'
        checker.write_text('import sys,time\nif \"--activate-pending\" not in sys.argv: time.sleep(3)\n')
        begin=time.monotonic()
        result=subprocess.run([str(launcher)],capture_output=True,text=True,timeout=2)
        duration=time.monotonic()-begin
        self.assertEqual(result.returncode,0)
        self.assertIn('old',result.stdout)
        self.assertLess(duration,2)

class PackagingTests(unittest.TestCase):
    def test_bootstrap_and_small_update_zip(self):
        from package_release import build
        with tempfile.TemporaryDirectory() as temp:
            p=Path(temp)
            full=p/'full.zip'
            with zipfile.ZipFile(full,'w') as z:
                z.writestr('scale-frontier', b'game')
                z.writestr('assets/font.gray', b'A'*46080)
                z.writestr('assets/menu.gray', b'B'*78336)
                
                row_content=b'W'*8388608
                for row in range(-64,64):
                    z.writestr(f'world/row-{row}.bin',row_content,compress_type=zipfile.ZIP_DEFLATED)
            initial=p/'bootstrap.zip'
            build(full,initial,'linux','v0.7.0','bootstrap',False)
            with zipfile.ZipFile(initial) as z:
                self.assertIn('Play-!Scale.sh',z.namelist())
                self.assertIn('updater/scale_update.py',z.namelist())
                self.assertIn('world/row-0.bin',z.namelist())
                self.assertEqual(json.loads(z.read('scale-update.json'))['version'],'v0.7.0')
            small=p/'update.zip'
            build(full,small,'linux','v0.7.1','update',True,full)
            with zipfile.ZipFile(small) as z:
                self.assertNotIn('world/row-0.bin',z.namelist())
                self.assertEqual(json.loads(z.read('scale-update.json'))['world'],'inherit')
                self.assertEqual(json.loads(z.read('scale-update.json'))['version'],'v0.7.1')
                self.assertIn('updater/scale_update.py', z.namelist())

if __name__ == '__main__': unittest.main(verbosity=2)
