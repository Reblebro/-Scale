"""Release ZIP preflight: publish only assets the installed updater can accept."""
import io
import json
from pathlib import Path
import shutil
import tempfile
import unittest
import zipfile
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.release_gate import inspect, ReleaseGateError

TAG = 'v0.8.15'

class ReleaseGateTests(unittest.TestCase):
    def setUp(self):
        self.work = tempfile.TemporaryDirectory(prefix='scale-release-gate-test-')
        self.addCleanup(self.work.cleanup)
        self.root = Path(self.work.name)
        self.archive = self.root / 'test.zip'

    def make_zip(self, *, platform='linux', tag=TAG, mode='inherit', overrides=None, remove=()):
        exe = 'scale-frontier' if platform == 'linux' else '!Scale.exe'
        updater = 'updater/scale_update.py' if platform == 'linux' else 'updater/Scale-Updater.ps1'
        content = {
            'scale-update.json': json.dumps({'schema':1, 'version':tag, 'world':mode,
                                               **({'world_format':'terrain-rows-v1'} if mode == 'inherit' else {})}),
            exe: f'#!/bin/sh\nif [ "$1" = "--version" ]; then echo "!Scale {tag[1:]}"; exit 0; fi\nif [ "$1" = "--check-install" ]; then exit 0; fi\nexit 1\n',
            updater: '# updater fixture',
            'assets/font.gray': b'F' * 46080,
            'assets/menu.gray': b'M' * 78336,
        }
        if platform == 'windows': content['SDL2.dll'] = b'win-sdl2-placeholder'
        if overrides: content.update(overrides)
        for key in remove: content.pop(key, None)
        with zipfile.ZipFile(self.archive, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=1) as z:
            for name, data in content.items(): z.writestr(name, data)
        return self.archive

    def gate(self, platform='linux'):
        return inspect(self.archive,TAG,platform)

    def test_inherited_world_linux_is_eligible_for_preflight(self):
        self.make_zip()
        result = self.gate()
        self.assertTrue(result['native_binary_validated'])
        self.assertTrue(result['zip_crc_validated'])
        self.assertEqual(result['world'],'inherit')

    def test_wrong_manifest_tag_blocks_release(self):
        self.make_zip(tag='v0.8.14')
        with self.assertRaisesRegex(ReleaseGateError,'manifest'): self.gate()

    def test_wrong_binary_identity_blocks_release(self):
        self.make_zip(overrides={'scale-frontier': '#!/bin/sh\necho "!Scale 0.8.14"\n'})
        with self.assertRaisesRegex(ReleaseGateError,'executable'): self.gate()

    def test_missing_updater_blocks_release(self):
        self.make_zip(remove=('updater/scale_update.py',))
        with self.assertRaisesRegex(ReleaseGateError,'updater'): self.gate()

    def test_wrong_font_size_blocks_release(self):
        self.make_zip(overrides={'assets/menu.gray': b'bad'})
        with self.assertRaisesRegex(ReleaseGateError,'font'): self.gate()

    def test_world_inherit_cannot_contain_rows(self):
        self.make_zip(overrides={'world/row-0.bin': b'bad'})
        with self.assertRaisesRegex(ReleaseGateError,'Inherit'): self.gate()

    def test_prevent_symlink_zip_payload(self):
        self.make_zip()
        with zipfile.ZipFile(self.archive,'a') as z:
            entry=zipfile.ZipInfo('assets/link')
            entry.create_system=3
            entry.external_attr=(0o120777 << 16)
            z.writestr(entry, '/etc/passwd')
        with self.assertRaisesRegex(ReleaseGateError,'Non-regular'): self.gate()

    def test_duplicate_names_block_release(self):
        self.make_zip()
        with zipfile.ZipFile(self.archive,'a') as z:
            z.writestr('assets/FONT.gray', b'duplicate')
        with self.assertRaisesRegex(ReleaseGateError,'Duplicate'): self.gate()

    def test_traversal_blocks_release(self):
        self.make_zip(overrides={'../outside.txt': 'oops'})
        with self.assertRaisesRegex(ReleaseGateError,'Unsafe'): self.gate()

    def test_windows_static_preflight_requires_dll(self):
        self.make_zip(platform='windows')
        report = self.gate('windows')
        self.assertFalse(report['native_binary_validated'])
        self.make_zip(platform='windows',remove=('SDL2.dll',))
        with self.assertRaisesRegex(ReleaseGateError,'SDL2.dll'): self.gate('windows')

    def test_bundled_world_missing_rows_blocks_release(self):
        self.make_zip(mode='bundled')
        with self.assertRaisesRegex(ReleaseGateError,'128 terrain'): self.gate()

    def test_bootstrap_requires_platform_launcher(self):
        self.make_zip(overrides={'Play-!Scale.cmd': 'wrong platform launcher'})
        with self.assertRaisesRegex(ReleaseGateError,'Play-!Scale.sh'): self.gate()

    def test_noncanonical_release_tag_rejected(self):
        self.make_zip()
        with self.assertRaisesRegex(ReleaseGateError,'canonical'):
            inspect(self.archive,'v0.8.015','linux')

    def test_corrupt_zip_blocks_release(self):
        self.make_zip()
        data = bytearray(self.archive.read_bytes())
        # Truncating central directory is guaranteed to invalidate the archive.
        self.archive.write_bytes(data[:-15])
        with self.assertRaises(ReleaseGateError): self.gate()

if __name__ == '__main__': unittest.main(verbosity=2)
