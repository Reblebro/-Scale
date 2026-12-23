import tempfile
import unittest
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from verify_restored_camp_capture import check


class RestoredCampProof(unittest.TestCase):
    def fixture(self, folder, name, roi):
        # Synthetic negative controls exercise only the image validator, never
        # substitute for the hosted real generated-world screenshots.
        w,h=1280,720
        data=bytearray(w*h*3)
        for y in range(h):
            for x in range(w):
                if int(w*.06)<=x<int(w*.30) and int(h*.55)<=y<int(h*.85):
                    rgb=roi(x,y)
                else:
                    rgb=(x%256,y%256,(x+y)%256)
                k=3*(y*w+x);data[k:k+3]=bytes(rgb)
        path=Path(folder)/name
        path.write_bytes(b'P6\n1280 720\n255\n'+data)
        return path

    def test_cold_quantized_real_ground_is_not_full_art(self):
        with tempfile.TemporaryDirectory() as folder:
            shade=lambda x,y:(35+((x//2+y//2)%20),75+((x//2+y//2)%20),20)
            self.assertTrue(check(self.fixture(folder,'frame.pulse-streaming.ppm',shade))[0])
            self.assertFalse(check(self.fixture(folder,'frame.pulse-modules.ppm',shade))[0])

    def test_blank_green_fill_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            self.assertFalse(check(self.fixture(folder,'frame.pulse-streaming.ppm',lambda x,y:(42,91,20)))[0])

    def test_flat_cyan_old_frontier_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            self.assertFalse(check(self.fixture(folder,'frame.pulse-streaming.ppm',lambda x,y:(100,180,200)))[0])

    def test_cold_one_missing_quadrant_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            # 1/8 of whole ROI missing: global fraction still passes; local coverage does not.
            def shade(x,y):
                if x<230 and y<450:return (100,180,200)
                return (35+((x//2+y//2)%20),75+((x//2+y//2)%20),20)
            self.assertFalse(check(self.fixture(folder,'frame.pulse-streaming.ppm',shade))[0])

    def test_full_art_and_warp_threshold_retained(self):
        with tempfile.TemporaryDirectory() as folder:
            shade=lambda x,y:(24+((x//2+y//2)%80),110,18)
            self.assertTrue(check(self.fixture(folder,'frame.pulse-modules.ppm',shade))[0])
            self.assertTrue(check(self.fixture(folder,'frame.pulse-modules-WARP.ppm',shade))[0])


if __name__=='__main__':unittest.main()
