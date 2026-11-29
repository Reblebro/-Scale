"""DualSense touchpad and legacy Xbox mapping regression tests."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

class DualSenseControllerTests(unittest.TestCase):
    def test_touchpad_index_and_gameplay_shortcut(self):
        controller = (ROOT / "src/controller.hpp").read_text()
        main = (ROOT / "src/main.cpp").read_text()
        self.assertIn("Touchpad=20", controller)
        self.assertIn("std::array<bool,21>", controller)
        self.assertIn("current[Touchpad]=SDL_GameControllerGetButton(pad,Touchpad)!=0;", controller)
        self.assertIn("if(controller.pressed(Pad::Touchpad))game->key(platform::P);", main)
        self.assertIn("if(controller.pressed(Pad::Context))game->controllerContextAction();", main)
        self.assertIn("if(controller.pressed(Pad::Weapon))game->key(platform::X);", main)
        self.assertIn("controller.held(Pad::Sprint) && controller.held(Pad::Crouch)", main)
        self.assertLess(main.index("}else if(game && focused){"), main.index("if(controller.pressed(Pad::Touchpad))"))
        self.assertLess(main.index("if(controller.pressed(Pad::Touchpad))"), main.index("if(!running || (picker && picker->finished())"))

    @unittest.skipUnless(shutil.which("c++"), "C++ compiler unavailable")
    def test_native_edge_focus_and_reconnect(self):
        source = ROOT / "tests/dualsense-controller-smoke.cpp"
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "dualsense-smoke"
            subprocess.run(["c++", "-std=c++20", "-Wall", "-Wextra", "-Werror", str(source),
                            "-o", str(executable)], check=True, capture_output=True, text=True)
            subprocess.run([str(executable)], check=True, capture_output=True, text=True)

if __name__ == "__main__":
    unittest.main()
