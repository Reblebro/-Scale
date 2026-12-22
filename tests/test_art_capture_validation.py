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

    def test_night_crust_known_region_not_global_brightness(self):
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)/"night.ppm"
            w,h=art.SIZE
            data=bytearray(bytes((5,8,18))*w*h)
            data[100:103]=bytes((255,255,255)) # unrelated bright star
            path.write_bytes(f"P6\n{w} {h}\n255\n".encode()+data)
            self.assertLess(art.night_crust_p90(path),20)
            for y in range(47,122):
                for x in range(625,662):
                    i=(y*w+x)*3
                    data[i:i+3]=bytes((190,170,140))
            path.write_bytes(f"P6\n{w} {h}\n255\n".encode()+data)
            self.assertGreater(art.night_crust_p90(path),85)

    def test_height_hud_requires_dark_backing_and_ink(self):
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)/"height.ppm"
            w,h=art.SIZE
            data=bytearray(bytes((190,200,210))*w*h)
            for y in range(200,400):
                for x in range(400,700):
                    i=(y*w+x)*3
                    data[i:i+3]=bytes((80,115,145))
            header=f"P6\n{w} {h}\n255\n".encode()
            path.write_bytes(header+data)
            luma,ink=art.height_hud_metrics(path)
            self.assertGreater(luma,50)
            self.assertLess(ink,100)
            for y in range(60,90):
                for x in range(15,165):
                    i=(y*w+x)*3
                    data[i:i+3]=bytes((26,30,34))
            for y in range(68,79):
                for x in range(30,42):
                    i=(y*w+x)*3
                    data[i:i+3]=bytes((250,232,199))
            path.write_bytes(header+data)
            luma,ink=art.height_hud_metrics(path)
            self.assertLess(luma,50)
            self.assertEqual(ink,132)

    def test_mirrored_map_badge(self):
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)/"map.ppm"
            w,h=art.SIZE
            data=bytearray(bytes((190,200,210))*w*h)
            for y in range(200,400):
                for x in range(400,700):
                    ix=(y*w+x)*3
                    data[ix:ix+3]=bytes((80,115,145))
            header=f"P6\n{w} {h}\n255\n".encode()
            path.write_bytes(header+data)
            luma,ink=art.map_hud_metrics(path)
            self.assertGreater(luma,50)
            self.assertLess(ink,100)
            for y in range(60,90):
                for x in range(1020,1265):
                    i=(y*w+x)*3
                    data[i:i+3]=bytes((26,30,34))
            for y in range(68,79):
                for x in range(1210,1222):
                    i=(y*w+x)*3
                    data[i:i+3]=bytes((250,232,199))
            path.write_bytes(header+data)
            luma,ink=art.map_hud_metrics(path)
            self.assertLess(luma,50)
            self.assertEqual(ink,132)
