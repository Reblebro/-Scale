"""DualSense touch-surface native simulation plus real gameplay routing checks."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
class DualSenseTests(unittest.TestCase):
    def test_gesture_routing_and_xbox_compatibility(self):
        pad=(ROOT/'src/controller.hpp').read_text()
        main=(ROOT/'src/main.cpp').read_text()
        platform=(ROOT/'src/platform.hpp').read_text()
        game=(ROOT/'src/game.cpp').read_text()
        header=(ROOT/'src/game.hpp').read_text()
        self.assertIn("Touchpad=17",pad)
        self.assertIn("SDL_GameControllerHasSensor",platform)
        self.assertIn("SDL_GameControllerSetSensorEnabled",platform)
        self.assertIn("SDL_GameControllerGetSensorData",platform)
        self.assertIn("SensorGyro=2",platform)
        self.assertIn("struct GyroSample",pad)
        self.assertIn("sampleGyro(focused);",pad)
        self.assertIn("gyroReading.radiansPerSecond",pad)
        self.assertIn("const auto& gyro=controller.gyroSample();",main)
        self.assertIn("game->setGyroStatus(gyro.available,gyro.streaming);",main)
        self.assertIn("Gyro: SAMPLING",game)
        self.assertNotIn("controller.gyroSample().radiansPerSecond",main)
        self.assertNotIn("game->look(gyro",main)
        self.assertIn("std::array<bool,18>",pad)
        self.assertIn("SDL_GameControllerGetButton(pad,20)",pad)
        self.assertIn("SDL_GameControllerGetTouchpadFinger",platform)
        self.assertIn("ControllerTouchpadDown=0x656",platform)
        self.assertIn("ControllerTouchpadUp=0x658",platform)
        self.assertIn("void touchEvent(const SDL_ControllerTouchpadEvent& event)",pad)
        self.assertIn("void buttonEvent(const SDL_ControllerButtonEvent& event)",pad)
        self.assertIn("case ControllerTouchpadDown:case ControllerTouchpadMotion:case ControllerTouchpadUp:",main)
        self.assertIn("case ControllerAdded:case ControllerRemoved:",main)
        self.assertIn("case ControllerRemapped:",main)
        self.assertIn("controller.mappingChanged(event.cdevice.which)",main)
        self.assertIn("controller.beginFrame();",main)
        self.assertIn("controller.pressed(Pad::Jump)||controller.touchpadClicked()",main)
        self.assertIn("case Confirm:menuKey(platform::Enter);",main)
        self.assertIn("std::abs(dx)>=.28f",pad)
        self.assertIn("std::lround(dx*24.0f)",pad)
        self.assertIn("controller.sample(focused,game && (captured||wheelContext)",main)
        for event in ["Swipe::Day","Swipe::Night","Swipe::PreviousMaterial",
                      "Swipe::NextMaterial","Swipe::Map","Swipe::Flashlight"]:
            self.assertIn(event,main)
        self.assertIn("game->shiftSolarTime(controller.scrubSteps())",main)
        self.assertIn("sticksTime=controller.timeTogglePressed();",main)
        self.assertIn("controller.touchpadClicked() || sticksTime",main)
        self.assertIn("void Game::setDaytime(bool daytime)",game)
        self.assertIn("void Game::shiftSolarTime(int halfHours)",game)
        self.assertIn("void setDaytime(bool daytime);",header)
        self.assertIn("if(key==P)setDaytime(night);",game)
        self.assertIn("Pad::Context))game->controllerContextAction()",main)
        self.assertIn("Pad::Weapon))game->key(platform::X)",main)
        self.assertNotIn("if(controller.pressed(Pad::Touchpad))menuKey",main)
    @unittest.skipUnless(shutil.which("c++"),"No C++ compiler available")
    def test_native_touch_state_machine(self):
        with tempfile.TemporaryDirectory(prefix="scale-touchpad-") as work:
            exe=Path(work)/"touchpad-test"
            p=subprocess.run(["c++","-std=c++20","-O0","-Wall","-Wextra","-Werror",
                              str(ROOT/"tests/dualsense-gesture-smoke.cpp"),"-o",str(exe)],
                              text=True,capture_output=True,timeout=60)
            self.assertEqual(p.returncode,0,p.stderr)
            run=subprocess.run([str(exe)],text=True,capture_output=True,timeout=15)
            self.assertEqual(run.returncode,0,run.stdout+"\n"+run.stderr)
if __name__=="__main__":
    unittest.main()
