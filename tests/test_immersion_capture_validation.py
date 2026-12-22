import importlib.util
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("immersion_capture", Path(__file__).resolve().parents[1]/"tools"/"verify_immersion_captures.py")
capture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(capture)


class ImmersionCaptureValidation(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.prefix = Path(self.temp.name)/"frame"
        self.size = (4, 4)
        for p in capture.VIEWPOINTS:
            for n, v in enumerate(capture.VARIANTS):
                self.file(p, v).write_bytes(b"P6\n4 4\n255\n" + bytes((i+n*7)%256 for i in range(48)))

    def file(self, place, variant):
        return Path(f"{self.prefix}-{place}-{variant}.ppm")

    def test_complete_matrix(self):
        self.assertEqual(len(capture.verify(self.prefix, self.size)), 14)

    def test_missing_or_truncated_frame(self):
        p = self.file("coast", "night")
        p.unlink()
        with self.assertRaises(OSError):
            capture.verify(self.prefix, self.size)
        p.write_bytes(b"P6\n4 4\n255\n"+b"too small")
        with self.assertRaises(ValueError):
            capture.verify(self.prefix, self.size)

    def test_solid_or_repeated_frame_rejected(self):
        p = self.file("coast", "night")
        p.write_bytes(b"P6\n4 4\n255\n"+b"\x01\x02\x03"*16)
        with self.assertRaises(ValueError):
            capture.verify(self.prefix, self.size)
        p.write_bytes(self.file("coast", "noon").read_bytes())
        with self.assertRaises(ValueError):
            capture.verify(self.prefix, self.size)
