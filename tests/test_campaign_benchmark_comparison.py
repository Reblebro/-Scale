import importlib.util
import tempfile
import unittest
from pathlib import Path
from contextlib import redirect_stdout
import io

spec=importlib.util.spec_from_file_location("compare_campaign",Path(__file__).resolve().parents[1]/"tools"/"compare_campaign_benchmarks.py")
mod=importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)


def profile(mean=20.,pose="land",failure=0):
    header=f"GL_RENDERER=Example GPU\nCAMPAIGN seed=62108432 pose={pose} shore=-51,25,-64 output=1920x1080 render_scale=100 shadows=2 foliage=2 aa=1\n"
    return header+"".join(f"CAMPAIGN zoom={tier} anchor=-51,25.01,-64 frames=300 completed_fps={1000/mean} mean_ms={mean} p95_ms={mean+2} p99_ms={mean+4} budget_hits=0 fence_timeouts={failure} fence_failures=0 fence_creation_failures=0\n" for tier in (0,2,5))


class BenchmarkComparison(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name)
        self.a=self.root/"a.log"
        self.b=self.root/"b.log"
        self.a.write_text(profile())
        self.b.write_text(profile(19.))

    def run_gate(self):
        with redirect_stdout(io.StringIO()):
            return mod.main(["--baseline",str(self.a),"--candidate",str(self.b)])

    def test_pass_and_regression(self):
        self.assertEqual(self.run_gate(),0)
        self.b.write_text(profile(21.))
        self.assertEqual(self.run_gate(),1)
        # Average alone is not permission to hide worse tail latency.
        self.b.write_text(profile(19.).replace("p95_ms=21.0","p95_ms=23.0"))
        self.assertEqual(self.run_gate(),1)

    def test_improvement_threshold(self):
        with redirect_stdout(io.StringIO()):
            self.assertEqual(mod.main(["--baseline",str(self.a),"--candidate",str(self.b),"--min-improvement","4"]),0)
            self.assertEqual(mod.main(["--baseline",str(self.a),"--candidate",str(self.b),"--min-improvement","6"]),1)

    def test_mismatched_pose_and_incomplete(self):
        self.b.write_text(profile(pose="coast"))
        with self.assertRaises(ValueError):
            mod.compare([self.a],[self.b])
        self.b.write_text(profile().replace("Example GPU","Another GPU"))
        with self.assertRaises(ValueError):
            mod.compare([self.a],[self.b])
        self.b.write_text(profile().replace("anchor=-51,25.01,-64","anchor=-51,25.02,-64"))
        with self.assertRaises(ValueError):
            mod.compare([self.a],[self.b])
        self.b.write_text(profile().split("CAMPAIGN zoom=5")[0])
        with self.assertRaises(ValueError):
            mod.read_run(self.b)

    def test_reject_fence_errors_and_nan(self):
        self.b.write_text(profile(failure=1))
        with self.assertRaises(ValueError):
            mod.read_run(self.b)
        self.b.write_text(profile().replace("mean_ms=20.0","mean_ms=nan"))
        with self.assertRaises(ValueError):
            mod.read_run(self.b)

    def test_reject_invalid_gpu_and_repeated_tier(self):
        self.b.write_text(profile()+"GPU_TIMERS invalid (clock reset)\n")
        with self.assertRaises(ValueError):
            mod.read_run(self.b)
        self.b.write_text(profile()+profile().splitlines()[2]+"\n")
        with self.assertRaises(ValueError):
            mod.read_run(self.b)

    def test_gpu_phases_must_match(self):
        names=("simulation","setup","detail","chunks","shadows","terrain","actors","sky","hud_and_post")
        rows=profile().splitlines()
        measured="\n".join(rows[:2])+"\n"+"".join(row+"\n"+"".join(f"gpu_stream {phase} mean_ms=1 p95_ms=2\n" for phase in names) for row in rows[2:])
        self.b.write_text(measured)
        with self.assertRaises(ValueError):
            mod.compare([self.a],[self.b])
        self.a.write_text(measured)
        output,parity=mod.compare([self.a],[self.b])
        self.assertEqual(output[0][4]["terrain"],(1.,1.))
        self.assertIsNone(parity)
        self.b.write_text(measured.replace("gpu_stream terrain mean_ms=1 p95_ms=2\n","",1))
        with self.assertRaises(ValueError):
            mod.read_run(self.b)

    def test_native_image_integrity(self):
        images=self.root/"images"
        images.mkdir()
        for tier in mod.TIERS:
            (images/f"zoom-{tier}.ppm").write_bytes(b"P6\n1920 1080\n255\n"+bytes(1920*1080*3))
        hashes=mod.image_hashes(images)
        self.assertEqual(len(set(hashes.values())),1)
        (images/"zoom-2.ppm").write_bytes(b"P6\n1920 1080\n255\n")
        with self.assertRaises(ValueError):
            mod.image_hashes(images)


if __name__=="__main__":
    unittest.main()
