"""Exact RGB and luma metrics for native GL/DX capture comparisons."""
import tempfile
import unittest
from pathlib import Path
from tools.verify_dx_parity_metrics import metrics, read_ppm

class ParityMetrics(unittest.TestCase):
    def test_identical_and_constant_offset(self):
        with tempfile.TemporaryDirectory() as tmp:
            a,b=Path(tmp)/"a.ppm",Path(tmp)/"b.ppm"
            pixels=bytes((x*x*3+y*y*7+c*9)%170+10 for y in range(12) for x in range(16) for c in range(3))
            header=b"P6\n16 12\n255\n"
            a.write_bytes(header+pixels);b.write_bytes(header+pixels)
            same=metrics(a,b)
            self.assertEqual(same["rgb_mae"],0)
            self.assertAlmostEqual(same["luma_correlation"],1)
            self.assertAlmostEqual(same["luma_gradient_correlation"],1)
            b.write_bytes(header+bytes(c+10 for c in pixels))
            offset=metrics(a,b)
            self.assertEqual(offset["rgb_mae"],10)
            self.assertAlmostEqual(offset["luma_gradient_correlation"],1)
    def test_invalid_size(self):
        with tempfile.TemporaryDirectory() as tmp:
            a=Path(tmp)/"a.ppm"
            a.write_bytes(b"P6\n16 12\n255\n"+bytes(10))
            with self.assertRaises(ValueError): read_ppm(a)
