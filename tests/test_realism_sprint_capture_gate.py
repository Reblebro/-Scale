import contextlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import verify_realism_sprint as gate


class RealismSprintCaptureGate(unittest.TestCase):
    @staticmethod
    def witness(prefix, label, size=(1280, 720)):
        if prefix == "weather" and "-low-" in label:
            return label.rsplit("-", 1)[0]
        expected = (960, 540) if label.startswith(("ground-tier-", "floor-")) else (1280, 720)
        if size != expected:
            raise ValueError("wrong expected camera size")
        return f"{prefix}/{label}"

    def run_gate(self, witness):
        with patch.object(gate, "digest", side_effect=witness), contextlib.redirect_stdout(io.StringIO()):
            gate.verify("weather", "story", "tactile", "floor")

    def test_all_expected_frames(self):
        self.run_gate(self.witness)

    def test_low_must_not_change(self):
        def broken(prefix, label, size=(1280, 720)):
            return label if prefix == "weather" and "-low-" in label else self.witness(prefix, label, size)
        with patch.object(gate, "low_raster_delta", side_effect=ValueError("Low weather control changed")):
            with self.assertRaisesRegex(ValueError, "Low weather control changed"):
                self.run_gate(broken)

    def test_low_raster_tolerance_is_tight(self):
        with tempfile.TemporaryDirectory() as tmp:
            prefix = Path(tmp) / "frame"
            header = b"P6\n1280 720\n255\n"
            data = bytearray(1280 * 720 * 3)
            Path(f"{prefix}-front-low-base.ppm").write_bytes(header + data)
            live = Path(f"{prefix}-front-low-live.ppm")
            data[0] = data[6] = 1
            live.write_bytes(header + data)
            self.assertEqual(gate.low_raster_delta(prefix, "front"), (2, 1))
            data[6] = 2
            live.write_bytes(header + data)
            with self.assertRaisesRegex(ValueError, "peak 2"):
                gate.low_raster_delta(prefix, "front")
            data[:] = b"\0" * len(data)
            for i in range(17):
                data[3*i] = 1
            live.write_bytes(header + data)
            with self.assertRaisesRegex(ValueError, "17 pixels"):
                gate.low_raster_delta(prefix, "front")

    def test_active_weather_must_differ(self):
        def broken(prefix, label, size=(1280, 720)):
            if prefix == "weather" and "-high-" in label:
                return label.rsplit("-", 1)[0]
            return self.witness(prefix, label, size)
        with self.assertRaisesRegex(ValueError, "identical captured control"):
            self.run_gate(broken)

    def test_missing_new_scene_is_failure(self):
        def broken(prefix, label, size=(1280, 720)):
            if prefix == "story" and label == "reef-ultra":
                raise FileNotFoundError(label)
            return self.witness(prefix, label, size)
        with self.assertRaises(FileNotFoundError):
            self.run_gate(broken)


if __name__ == "__main__":
    unittest.main()
