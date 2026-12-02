"""Fresh distributions cannot contain another player's save data."""
from pathlib import Path
import tempfile
import unittest
import sys
import zipfile
import package_release
import steam_installer as si

class FreshInstallWorldTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root=Path(self.tmp.name)

    def source(self, extra=()):
        path=self.root/'source.zip'
        with zipfile.ZipFile(path,'w') as out:
            out.writestr('!Scale.exe',b'game')
            out.writestr('SDL2.dll',b'library')
            out.writestr('assets/menu.gray',b'font')
            out.writestr('world/row-0.bin',b'terrain')
            for filename in extra:out.writestr(filename,b'personal world')
        return path

    def test_reject_player_state_hidden_inside_assets(self):
        samples = (
            'assets/worlds/3/world.save',
            'assets/Campaigns/0.6.0/world.save',
            'assets/profiles/player.json',
            'assets/backup/graphics.txt',
            'assets/backup/controls.gamepad',
            'assets/.scale-updates/current.txt',
            'assets/private/seed.txt',
            'assets/character.wardrobe',
            'assets/backup/CHARACTER.WARDROBE.TMP',
            'assets/backup/CHARACTER.WARDROBE.LOCK',
        )
        for name in samples:
            with self.subTest(name=name):
                with self.assertRaisesRegex(ValueError, 'player-generated'):
                    package_release.build(self.source([name]),self.root/'release.zip',
                                          'windows','v0.8.24','update',False)

    @unittest.skipIf(sys.platform == 'win32', 'Linux updater depends on fcntl')
    def test_linux_updater_rejects_hidden_saved_world(self):
        from updater import scale_update
        with self.assertRaisesRegex(scale_update.UpdateError, 'player-generated'):
            scale_update.valid_parts('assets/worlds/1/world.save')

    @unittest.skipIf(sys.platform == 'win32', 'Linux updater depends on fcntl')
    def test_updater_rejects_nonprocedural_world_row(self):
        from updater import scale_update
        for name in ('world/row-64.bin', 'world/row--65.bin',
                     'world/secret.dat', 'world/deep/row-0.bin'):
            with self.subTest(name=name):
                with self.assertRaisesRegex(scale_update.UpdateError, 'procedural terrain'):
                    scale_update.valid_parts(name)

    def test_release_gate_rejects_hidden_saved_world(self):
        import release_gate
        with self.assertRaisesRegex(release_gate.ReleaseGateError, 'player-generated'):
            release_gate.valid_parts('assets/profiles/player.json')

    def test_wardrobe_is_private_at_every_distribution_boundary(self):
        import release_gate
        for name in ('assets/character.wardrobe', 'assets/backup/CHARACTER.WARDROBE.TMP', 'assets/backup/CHARACTER.WARDROBE.LOCK'):
            with self.subTest(name=name):
                with self.assertRaisesRegex(release_gate.ReleaseGateError, 'player-generated'):
                    release_gate.valid_parts(name)
                with self.assertRaisesRegex(si.InstallError, 'Player saves'):
                    si.inspect_zip(self.source([name]), 'Windows', None)
                if sys.platform != 'win32':
                    from updater import scale_update
                    with self.assertRaisesRegex(scale_update.UpdateError, 'player-generated'):
                        scale_update.valid_parts(name)

    def test_reject_world_saves_and_profiles(self):
        for name in ('world/world.save','worlds/1/world.save',
                     'campaigns/0.6.0/world.save','name.txt',
                     '.scale-updates/current.txt','world/seed.txt','world/row-999.bin'):
            with self.subTest(name=name):
                with self.assertRaises(ValueError):
                    package_release.build(self.source([name]),self.root/'release.zip',
                                          'windows','v0.8.24','update',False)

    def test_windows_source_accepts_known_linux_wrapper_files(self):
        source=self.source(['Play-!Scale.sh','scale-update.json',
                            'UPDATER-README.txt','updater/scale_update.py'])
        package_release.build(source,self.root/'release.zip','windows','v0.8.24',
                              'update',False)
        with zipfile.ZipFile(self.root/'release.zip') as bundle:
            names=set(bundle.namelist())
        self.assertNotIn('Play-!Scale.sh',names)
        self.assertNotIn('UPDATER-README.txt',names)
        self.assertIn('updater/Scale-Updater.ps1',names)

    def test_terrain_rows_are_allowed_but_worlds_are_not(self):
        package_release.build(self.source(),self.root/'release.zip',
                              'windows','v0.8.24','update',False)
        with zipfile.ZipFile(self.root/'release.zip') as archive:
            names=set(archive.namelist())
        self.assertIn('world/row-0.bin',names)
        self.assertFalse(any('world.save' in name or name.startswith('worlds/') for name in names))

    def test_steam_extraction_rejects_saved_world(self):
        with zipfile.ZipFile(self.root/'unsafe.zip','w') as archive:
            archive.writestr('world/world.save',b'personal world')
        with self.assertRaisesRegex(si.InstallError,'Player saves'):
            si.inspect_zip(self.root/'unsafe.zip','Windows',None)

if __name__=='__main__':
    unittest.main()
