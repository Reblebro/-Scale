"""Installer safety, Steam discovery, and transaction test cases."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import steam_installer as si

class SteamInstallTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.lib = self.root / 'Library'
        (self.lib / 'steamapps/common').mkdir(parents=True)
        self.zip = self.root / 'game.zip'
        self.original_size = si.ROW_SIZE
        self.original_fonts = si.FONTS
        si.ROW_SIZE = 16
        si.FONTS = {'assets/font.gray':3,'assets/menu.gray':5}
        self.addCleanup(self._restore)

    def _restore(self):
        si.ROW_SIZE = self.original_size
        si.FONTS = self.original_fonts

    def archive(self, platform='Linux', version='v0.8.16', extra=None):
        exe = 'scale-frontier' if platform == 'Linux' else '!Scale.exe'
        updater = 'updater/scale_update.py' if platform == 'Linux' else 'updater/Scale-Updater.ps1'
        launcher = 'Play-!Scale.sh' if platform == 'Linux' else 'Play-!Scale.cmd'
        with zipfile.ZipFile(self.zip, 'w', compression=zipfile.ZIP_DEFLATED) as z:
            z.writestr('scale-update.json', json.dumps({'schema':1,'version':version,'world':'bundled'}))
            z.writestr(exe,b'fake game')
            z.writestr(updater,b'test updater')
            z.writestr(launcher,b'test launcher')
            if platform == 'Windows':z.writestr('SDL2.dll', b'dll')
            z.writestr('assets/font.gray', b'abc')
            z.writestr('assets/menu.gray', b'abcde')
            for n in range(-64,64):z.writestr(f'world/row-{n}.bin',b'\0'*16)
            for n, b in (extra or []):z.writestr(n,b)

    def test_valid_linux_bundle(self):
        self.archive()
        self.assertEqual('v0.8.16', si.inspect_zip(self.zip,'Linux', 'v0.8.16'))

    def test_valid_windows_bundle(self):
        self.archive('Windows')
        self.assertEqual('v0.8.16', si.inspect_zip(self.zip,'Windows', 'v0.8.16'))

    def test_wrong_version_blocks(self):
        self.archive()
        with self.assertRaisesRegex(si.InstallError,'disagrees'):
            si.inspect_zip(self.zip,'Linux','v0.8.15')

    def test_traversal_blocks(self):
        self.archive(extra=[('assets/../bad.txt',b'bad')])
        with self.assertRaisesRegex(si.InstallError,'Unsafe'):
            si.inspect_zip(self.zip,'Linux',None)

    def test_terminal_traversal_blocks(self):
        self.archive(extra=[('assets/..',b'bad')])
        with self.assertRaisesRegex(si.InstallError,'Unsafe'):
            si.inspect_zip(self.zip,'Linux',None)

    def test_unexpected_folder_blocks(self):
        self.archive(extra=[('.scale-updates/current.txt',b'v9.9.9')])
        with self.assertRaisesRegex(si.InstallError,'Unexpected'):
            si.inspect_zip(self.zip,'Linux',None)

    def test_duplicate_case_blocks(self):
        self.archive(extra=[('ASSETS/font.gray',b'bad')])
        with self.assertRaises(si.InstallError):
            si.inspect_zip(self.zip,'Linux',None)

    def test_existing_install_requires_optin(self):
        self.archive()
        dest = self.lib/'steamapps/common/!Scale'
        dest.mkdir()
        (dest/'sentinel').write_text('important')
        with self.assertRaisesRegex(si.InstallError,'--replace'):
            si.install(self.zip,self.lib,'v0.8.16','Linux',False)
        self.assertEqual((dest/'sentinel').read_text(),'important')

    def test_rollback_preserves_old_dir_on_staging_error(self):
        self.archive()
        dest = self.lib/'steamapps/common/!Scale'
        dest.mkdir()
        (dest/'sentinel').write_text('important')
        with mock.patch.object(si,'verify_executable',side_effect=si.InstallError('bad game')):
            with self.assertRaisesRegex(si.InstallError,'bad game'):
                si.install(self.zip,self.lib,'v0.8.16','Linux',True)
        self.assertEqual((dest/'sentinel').read_text(),'important')
        self.assertFalse(list((self.lib/'steamapps/common').glob('.scale-install-*')))

    def test_successful_replacement_keeps_backup(self):
        self.archive()
        dest = self.lib/'steamapps/common/!Scale'
        dest.mkdir()
        (dest/'sentinel').write_text('important')
        with mock.patch.object(si,'verify_executable'):
            si.install(self.zip,self.lib,'v0.8.16','Linux',True)
        self.assertTrue((dest/'scale-update.json').is_file())
        copies=list((self.lib/'steamapps/.scale-install-backups').glob('!Scale-*/sentinel'))
        self.assertEqual(len(copies),1)
        self.assertEqual(copies[0].read_text(),'important')

    def test_steam_owned_directory_blocks(self):
        self.archive()
        (self.lib/'steamapps/appmanifest_123.acf').write_text('"installdir"  "!Scale"')
        with mock.patch.object(si,'verify_executable'):
            with self.assertRaisesRegex(si.InstallError,'Steam itself manages'):
                si.install(self.zip,self.lib,'v0.8.16','Linux',False)

    def release_metadata(self, tag, platform, preview=False):
        name=f'Scale-{tag}-{platform}-x64.zip'
        return {'tag_name': tag, 'draft': False, 'prerelease': preview, 'assets': [{
            'name': name, 'state': 'uploaded', 'size': self.zip.stat().st_size,
            'digest': 'sha256:'+si.sha256(self.zip),
            'browser_download_url': f'https://github.com/Reblebro/-Scale/releases/download/{tag}/{name}',
        }]}

    def test_mislabeled_local_preview_rejected_by_published_channel(self):
        self.archive(version='v0.8.23')
        tag=si.inspect_zip(self.zip,'Linux',None)
        self.assertEqual(tag,'v0.8.23')  # Old ZIP has no preview manifest marker.
        with mock.patch.object(si,'_fetch_release_json',return_value=self.release_metadata(tag,'Linux',True)):
            with self.assertRaisesRegex(si.InstallError,'preview package'):
                si.verify_local_release(self.zip,tag,'Linux')

    def test_local_stable_archive_verified_online_or_pinned_offline(self):
        self.archive()
        tag='v0.8.16'
        release=self.release_metadata(tag,'Linux')
        with mock.patch.object(si,'_fetch_release_json',return_value=release) as fetch:
            si.verify_local_release(self.zip,tag,'Linux')
            self.assertIn('/releases/tags/'+tag,fetch.call_args.args[0])
        saved=self.root/'trusted-release.json'
        saved.write_text(json.dumps(release))
        with mock.patch.object(si,'_fetch_release_json',side_effect=AssertionError('offline metadata must not use network')):
            si.verify_local_release(self.zip,tag,'Linux',saved)
            with self.zip.open('ab') as stream:
                stream.write(b'changed')
            with self.assertRaisesRegex(si.InstallError,'SHA-256 or size'):
                si.verify_local_release(self.zip,tag,'Linux',saved)

    def test_local_archive_metadata_must_match_tag_and_explicit_stable_flags(self):
        self.archive()
        release=self.release_metadata('v0.8.16','Linux')
        saved=self.root/'release.json'
        saved.write_text(json.dumps(dict(release,tag_name='v0.8.17')))
        with self.assertRaisesRegex(si.InstallError,'does not match'):
            si.verify_local_release(self.zip,'v0.8.16','Linux',saved)
        del release['prerelease']
        saved.write_text(json.dumps(release))
        with self.assertRaisesRegex(si.InstallError,'preview package or draft'):
            si.verify_local_release(self.zip,'v0.8.16','Linux',saved)

    def test_explicit_library(self):
        self.assertEqual(si.choose_library(str(self.lib)),self.lib.resolve())

if __name__ == '__main__':unittest.main()
