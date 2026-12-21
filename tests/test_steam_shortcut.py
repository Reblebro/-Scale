import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from tools import install_to_steam as app


class EncodedReleaseTests(unittest.TestCase):
    def test_only_expected_bang_spelling_is_allowed(self):
        if os.name != 'nt':
            from updater import scale_update
        errors = (app.InstallError, scale_update.UpdateError) if os.name != 'nt' else (app.InstallError,)
        name = '!Scale-v0.8.25-Linux-x64.zip'
        prefix = 'https://github.com/Reblebro/-Scale/releases/download/v0.8.25/'
        for suffix in (name, name.replace('!','%21'), name.replace('!','%2521'),
                       '%2f'+name, name+'?extra=1'):
            with self.subTest(suffix=suffix):
                release = {'tag_name':'v0.8.25','draft':False,'prerelease':False,
                           'assets':[{'name':name,'size':10,'digest':'sha256:'+'a'*64,
                                      'browser_download_url':prefix+suffix}]}
                select = (lambda: app.release._eligible_stable_asset(release,'Linux'),
                          lambda: scale_update.choose_asset(release,'linux')) if os.name != 'nt' else (
                          lambda: app.release._eligible_stable_asset(release,'Linux'),)
                for check in select:
                    if suffix in (name, name.replace('!','%21')):
                        self.assertIsNotNone(check())
                    else:
                        with self.assertRaises(errors):
                            check()


class SteamShortcutTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix='scale steam tests ')
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.path = self.root/'shortcuts.vdf'
        if os.name == 'nt':
            self.target = app.shortcut_target(self.root/'ScaleGame', True)
        else:
            self.target = app.shortcut_target(self.root/'ScaleGame', False)

    def test_roundtrip_preserves_other_shortcuts_and_their_types(self):
        # Hand-authored Valve binary KeyValues fixture, not encoded by the parser.
        raw = (b'\x00shortcuts\x00\x000\x00\x02appid\x00\x01\x02\x03\x84'
               b'\x01AppName\x00Another game\x00\x07LastPlayed64\x0012345678'
               b'\x00tags\x00\x010\x00Favorites\x00\x08\x08\x08\x08')
        self.assertEqual(app.encode(app.parse(raw)), raw)
        self.path.write_bytes(raw)
        changed, backup = app.register(self.path, self.target, lambda: None)
        self.assertTrue(changed)
        self.assertEqual(backup.read_bytes(), raw)
        first = self.path.read_bytes()
        self.assertEqual(app.parse(first)[0], app.parse(raw)[0])
        self.assertEqual(app.register(self.path, self.target, lambda: None), (False, None))
        self.assertEqual(self.path.read_bytes(), first)
        self.assertEqual(list(self.root.glob('*.bak')), [backup])

    def test_existing_shortcut_retargets_preserving_appid_and_tags(self):
        tags = [(1,b'0',b'Favorites')]
        appid = struct.pack('<I', 0xf1234567)
        row = [(1,b'AppName',b'!Scale'),(2,b'appid',appid),(1,b'Exe',b'/old/path'),
               (1,b'icon',b'custom'),(0,b'tags',tags)]
        self.path.write_bytes(app.encode([(0,b'8',row)]))
        self.assertTrue(app.register(self.path, self.target, lambda: None)[0])
        entries = app.parse(self.path.read_bytes())
        self.assertEqual(len(entries), 1)
        kind,key,updated = entries[0]
        self.assertEqual((kind,key),(0,b'8'))
        self.assertIn((2,b'appid',appid), updated)
        self.assertIn((0,b'tags',tags), updated)
        self.assertIn((1,b'icon',b'custom'), updated)
        self.assertIn((1,b'Exe',self.target[0]), updated)

    def test_invalid_input_never_rewrites_shortcuts(self):
        for data in [b'',b'\x00shortcuts\x00\x05key\x00\x08\x08',b'\x00shortcuts\x00\x08']:
            with self.subTest(data=data):
                self.path.write_bytes(data)
                with self.assertRaises(app.InstallError):
                    app.register(self.path, self.target, lambda: None)
                self.assertEqual(self.path.read_bytes(), data)
                self.assertFalse(list(self.root.glob('*.bak')))

    def test_open_steam_refuses_write_and_safe_create(self):
        def open_steam():
            raise app.InstallError('Steam is running')
        self.assertRaises(app.InstallError, app.register, self.path, self.target, open_steam)
        self.assertFalse(self.path.exists())
        self.assertEqual(app.register(self.path,self.target,lambda: None), (True,None))
        self.assertEqual(app.register(self.path,self.target,lambda: None), (False,None))

    def test_replace_failure_keeps_backup_and_original(self):
        raw = app.encode([])
        self.path.write_bytes(raw)
        with patch.object(app.os, 'replace', side_effect=PermissionError('locked by Steam')):
            with self.assertRaises(PermissionError):
                app.register(self.path, self.target, lambda: None)
        self.assertEqual(self.path.read_bytes(), raw)
        backups = list(self.root.glob('*.bak'))
        self.assertEqual(len(backups),1)
        self.assertEqual(backups[0].read_bytes(), raw)
        self.assertFalse(list(self.root.glob('.scale-shortcut-*')))

    def test_second_steam_check_or_changed_file_leaves_updates_alone(self):
        self.path.write_bytes(app.encode([]))
        manual = app.encode([(0,b'0',[(1,b'AppName',b'Unrelated')])])
        calls = []
        def steam_starts():
            if calls:
                self.path.write_bytes(manual)
            calls.append(True)
        with self.assertRaises(app.InstallError):
            app.register(self.path,self.target,steam_starts)
        self.assertEqual(self.path.read_bytes(),manual)

    def test_profile_prefers_recent_and_never_guesses_multiple(self):
        steam = self.root/'Steam'
        one = steam/'userdata/123/config'
        two = steam/'userdata/789/config'
        one.mkdir(parents=True)
        two.mkdir(parents=True)
        (steam/'config').mkdir()
        with self.assertRaises(app.InstallError):
            app.profile([steam])
        self.assertEqual(app.profile([steam], '123'),(one/'shortcuts.vdf').resolve())
        number = 76561197960265728 + 789
        (steam/'config/loginusers.vdf').write_text(f'"users" {{ "{number}" {{ "MostRecent" "1" }} }}')
        self.assertEqual(app.profile([steam]),(two/'shortcuts.vdf').resolve())

    def test_windows_shortcut_uses_cmd_with_quoted_launcher(self):
        cmd = self.root/'cmd.exe'
        cmd.touch()
        exe,start,opts = app.shortcut_target(self.root,True,cmd)
        self.assertEqual(exe,b'"'+str(cmd).encode()+b'"')
        self.assertEqual(start,b'"'+str(self.root).encode()+b'"')
        self.assertEqual(opts,b'/d /v:off /s /c ""'+str(self.root/'Play-!Scale.cmd').encode()+b'""')

    def test_managed_entry_launches_child_and_works_with_legacy_updater(self):
        install = self.root/'managed'
        game = install/'game'
        game.mkdir(parents=True)
        env = dict(os.environ,SteamGameId='12345',SteamAppId='23456')
        if os.name == 'nt':
            app.write_entry(install,True)
            (game/'Play-!Scale.cmd').write_bytes(
                b'@echo off\r\nif defined SteamAppId exit /b 11\r\n'
                b'if defined SteamGameId exit /b 12\r\nexit /b 37\r\n')
            exe,_,options=app.shortcut_target(install,True)
            command=exe.decode()+' '+options.decode()
        else:
            app.write_entry(install,False)
            (game/'Play-!Scale.sh').write_text('#!/bin/sh\n[ -z "${SteamAppId+x}${SteamGameId+x}" ] && exit 37\nexit 11\n')
            (game/'Play-!Scale.sh').chmod(0o755)
            command=[str(install/'Play-!Scale.sh')]
        result = subprocess.run(command, env=env, timeout=10)
        self.assertEqual(result.returncode,37)
        self.assertEqual(env['SteamAppId'],'23456')

    def test_managed_install_stage_hash_and_idempotent_rerun(self):
        install = self.root/'ScaleGame'
        windows = os.name == 'nt'
        launch = 'Play-!Scale.cmd' if windows else 'Play-!Scale.sh'
        fixture = self.root/'fixture.zip'
        with zipfile.ZipFile(fixture,'w') as z:
            z.writestr(launch,'synthetic')
        meta = {'tag_name':'v0.8.25'}
        asset={'size':fixture.stat().st_size,'digest':'sha256:'+hashlib.sha256(fixture.read_bytes()).hexdigest()}
        def obtain(_): return meta,asset
        def copy(_,p): p.write_bytes(fixture.read_bytes())
        with patch.object(app.release,'inspect_zip'), patch.object(app.release,'verify_executable'):
            with self.assertRaises(app.InstallError):
                app.prepare_install(install,app.release.PLATFORM,obtain_release=obtain,fetch=lambda _,p:p.write_bytes(b'wrong'))
            self.assertFalse(install.exists())
            self.assertTrue(app.prepare_install(install,app.release.PLATFORM,obtain_release=obtain,fetch=copy))
            self.assertTrue((install/'game'/launch).exists())
            self.assertFalse(app.prepare_install(install,app.release.PLATFORM,obtain_release=lambda _:self.fail('downloaded again')))
        self.path.touch()
        with self.assertRaises(app.InstallError):
            app.prepare_install(self.path,app.release.PLATFORM,obtain_release=lambda _:self.fail('downloaded over unknown folder'))


if __name__ == '__main__':
    unittest.main()
