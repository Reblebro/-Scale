"""DualSense swipe, click, and legacy Xbox mapping regression tests."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

class DualSenseControllerTests(unittest.TestCase):
    def test_touchpad_polling_and_gameplay_shortcut(self):
        controller = (ROOT / "src/controller.hpp").read_text()
        platform = (ROOT / "src/platform.hpp").read_text()
        main = (ROOT / "src/main.cpp").read_text()
        game = (ROOT / "src/game.cpp").read_text()
        header = (ROOT / "src/game.hpp").read_text()
        self.assertIn("Touchpad=20", controller)
        self.assertIn("std::array<bool,21>", controller)
        self.assertIn("SDL_GameControllerGetNumTouchpads", platform)
        self.assertIn("SDL_GameControllerGetTouchpadFinger", platform)
        self.assertIn("SDL_GameControllerGetTouchpadFinger(pad,0,i", controller)
        self.assertIn("std::abs(dy)>=0.28f", controller)
        self.assertIn("Swipe::Day:Swipe::Night", controller)
        self.assertIn("if(controller.swipe()!=Pad::Swipe::None)", main)
        self.assertIn("game->setDaytime(controller.swipe()==Pad::Swipe::Day)", main)
        self.assertIn("else if(controller.touchpadClicked())game->key(platform::P);", main)
        self.assertIn("controller.sample(focused,game && captured && !game->navigating());", main)
        self.assertIn("if(controller.pressed(Pad::Context))game->controllerContextAction();", main)
        self.assertIn("if(controller.pressed(Pad::Weapon))game->key(platform::X);", main)
        self.assertIn("controller.held(Pad::Sprint) && controller.held(Pad::Crouch)", main)
        self.assertIn("void setDaytime(bool daytime);", header)
        self.assertIn("void Game::setDaytime(bool daytime)", game)
        self.assertIn("solarClock=daytime?solarcycle::CycleSeconds*.5:0", game)
        self.assertIn("if(key==P)setDaytime(night);", game)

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
