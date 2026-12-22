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

    def test_fixture_sentinel_rejected_but_legitimate_magenta_allowed(self):
        size=(32,32)
        path=Path(self.temp.name)/"marker.ppm"
        pixels=bytearray((i%251 for i in range(32*32*3)))
        def write():
            path.write_bytes(b"P6\n32 32\n255\n"+pixels)
        def patch(x,y,c):
            for yy in range(y,y+14):
                for xx in range(x,x+14):
                    i=(yy*32+xx)*3
                    pixels[i:i+3]=bytes(c)
        patch(0,0,(255,0,255))
        write()
        capture.ppm(path,size) # wrong footprint, legitimate art
        patch(5,5,(255,0,255))
        write()
        with self.assertRaises(ValueError):
            capture.ppm(path,size)
        patch(5,5,(250,6,251))
        write()
        with self.assertRaisesRegex(ValueError,"fixture-only HUD sentinel"):
            capture.ppm(path,size)

    def test_preset_capture_set_must_be_complete_and_distinct(self):
        for n,name in enumerate(("low","high","ultra")):
            Path(f"{self.prefix}-{name}.ppm").write_bytes(
                b"P6\n4 4\n255\n"+bytes((i+n*13)%256 for i in range(48)))
        self.assertEqual(len(capture.verify_presets(self.prefix,self.size)),3)
        Path(f"{self.prefix}-ultra.ppm").write_bytes(Path(f"{self.prefix}-high.ppm").read_bytes())
        with self.assertRaises(ValueError):
            capture.verify_presets(self.prefix,self.size)

    def test_active_preset_color_signature_and_custom(self):
        size=(960,540)
        data=bytearray(bytes((20,33,51))*size[0]*size[1])
        self.assertEqual(capture.highlighted_preset(data,size),[])
        for n in range(5):
            scale=.75
            x=int((size[0]-1200*scale)/2+(22+126*n+7)*scale)
            y=int((size[1]-665*scale)/2+(563+4)*scale)
            i=(y*size[0]+x)*3
            data[i:i+3]=bytes((66,48,24))
            self.assertEqual(capture.highlighted_preset(data,size),[n])
            data[i:i+3]=bytes((20,33,51))
        self.assertEqual(capture.highlighted_preset(data,size),[])
