"""Keep externally compiled SM5 sources representable in native MSVC C++."""
import pathlib
import re
import unittest


class HlslLiteralLimits(unittest.TestCase):
    def test_native_raw_literals_fit_msvc(self):
        root = pathlib.Path(__file__).resolve().parents[1] / 'src'
        pattern = re.compile(r'R"([^\s(\\]{0,16})\((.*?)\)\1"', re.S)
        count = 0
        for path in sorted(root.glob('dx-*')):
            if path.suffix not in ('.hpp', '.cpp'):
                continue
            for m in pattern.finditer(path.read_text(encoding='utf-8')):
                count += 1
                # Native cl.exe rejects individual narrow literals near 16 KB
                # (C2026). Adjacent tokens concatenate without changing HLSL.
                self.assertLessEqual(len(m.group(2).encode('utf-8')), 12000,
                                     f'{path.name} has an oversized raw token')
        self.assertGreater(count, 10, 'HLSL source scan must find actual tokens')
