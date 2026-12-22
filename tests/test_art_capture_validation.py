from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
import verify_art_captures as art


class ArtCaptureValidation(unittest.TestCase):
    def test_complete_distinct_proof(self):
        with tempfile.TemporaryDirectory() as temp:
            base = Path(temp)/"art"
            for scene in art.SCENES:
                for i, preset in enumerate(art.PRESETS):
                    Path(f"{base}-{scene}-{preset}.ppm").write_bytes(
                        b"P6\n4 4\n255\n"+bytes((j+i*13)%256 for j in range(48)))
            self.assertEqual(len(art.verify(base, (4, 4))), 12)
            hi, lo = (Path(f"{base}-roots-{p}.ppm") for p in ("high", "low"))
            self.assertGreater(art.mean_abs_delta(hi, lo), 0)
            hi.write_bytes(lo.read_bytes())
            with self.assertRaises(ValueError):
                art.verify(base, (4, 4))
            self.assertEqual(art.mean_abs_delta(hi, lo), 0)
