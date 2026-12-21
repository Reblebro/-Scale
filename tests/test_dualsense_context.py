"""DualSense context separation, accessibility and filtered gyro regression checks."""
from pathlib import Path
import shutil, subprocess, tempfile, unittest
ROOT=Path(__file__).resolve().parents[1]
def source(name):return (ROOT/name).read_text()
class ContextTests(unittest.TestCase):
    def test_gyro_never_controls_outside_selected_modes(self):
        game=source("src/game.cpp");header=source("src/game.hpp");main=source("src/main.cpp")
        self.assertIn("int gyroAimMode=1;",header)
        self.assertIn("bool gyroAimAllowed() const",header)
        self.assertIn("bool gyroInspectionAllowed() const",header)
        self.assertIn("captured && game->gyroAimActive(controls.aim)",main)
        self.assertIn("focused && gyro.streaming",main)
        self.assertIn("nextGyroContext==gyroContext",main)
        self.assertIn("controller.gyroTrace().samples()",main)
        self.assertIn("gyroAimAllowed() && (gyroAimMode==2 || ads)",header)
        self.assertIn("game->gyroInspectionAllowed()",main)
        self.assertIn("if(!gyro.streaming || !focused)gyroMotion.reset();",main)
        self.assertIn("void Game::applyGyroAim",game)
        self.assertIn("void Game::rotateInspection",game)
        self.assertIn('out<<"gyrocontrols "',game)
        self.assertIn('key=="gyrocontrols"',game)
        self.assertIn("Gyro aim mode",game)
        self.assertIn("Gyro inspection  ",game)
    def test_wheel_has_touchpad_and_fallback_controls(self):
        pad=source("src/controller.hpp");main=source("src/main.cpp");game=source("src/game.cpp")
        self.assertIn("void updateTouchHold(double seconds)",pad)
        self.assertIn("touchHoldSeconds>=.38",pad)
        self.assertIn("if(commandHeld){chooseCommand(x,y);return;}",pad)
        self.assertIn("if(focused&&controller.commandWheelReleased()",main)
        self.assertIn("if(viewHeldSeconds>=.42)",main)
        self.assertIn("game->pointCommandWheel(",main)
        self.assertIn("game->executeCommandWheel()",main)
        self.assertIn("if(key==T){openCommandWheel();return;}",game)
        self.assertIn("if(key==K){beginInspection();return;}",game)
        self.assertIn("void Game::drawCommandWheel",game)
    def test_stationary_touch_hold_cancels_instead_of_inspecting(self):
        pad=source("src/controller.hpp");game=source("src/game.cpp")
        self.assertIn("commandDirection=-1; // A stationary hold is not a selection.",pad)
        self.assertIn("if(std::hypot(dx,dy)<.11f){commandDirection=-1;return;}",pad)
        self.assertIn("commandWheelIndex=-1;commandWheelOpenFlag=true;",game)
        self.assertIn("commandWheelIndex=index<0?-1:",game)
        self.assertIn("if(action<0 || action>=6)return;",game)
        self.assertIn("controller.commandWheelHeld() || controller.commandWheelReleased()",
                      source("src/main.cpp"))
        self.assertIn("if(commandHeld && contacts!=1)",pad)
    def test_inspection_and_north_touch_contexts(self):
        header=source("src/game.hpp");game=source("src/game.cpp");main=source("src/main.cpp")
        self.assertIn("void Game::beginInspection()",game)
        self.assertIn("void Game::drawInspectionObject()",game)
        self.assertIn("void Game::drawInspectionHud(float s)",game)
        self.assertIn("game->rotateInspection(controller.axis(2)*dt*2.6,",main)
        self.assertIn("game->rotateInspection(event.motion.xrel*.008",main)
        self.assertIn("game->setNorthTouchCursor(focused&&controller.touchDown()",main)
        self.assertIn("game&&game->northTerminalOpen()?Pad::Swipe::None:controller.swipe()",main)
        self.assertIn("renderer.rect(px-6*s,py-1*s",game)
        self.assertIn("northTerminal || commandWheelOpenFlag || objectInspection",header)
        self.assertIn("if(!northTouchCursor",game)
    @unittest.skipUnless(shutil.which("c++"),"C++ compiler unavailable")
    def test_native_gyro_filter(self):
        with tempfile.TemporaryDirectory() as temp:
            exe=Path(temp)/"gyro-context"
            built=subprocess.run(["c++","-std=c++20","-Wall","-Wextra","-Werror",
                                  str(ROOT/"tests/gyro-context-smoke.cpp"),"-o",str(exe)],
                                 capture_output=True,text=True,timeout=60)
            self.assertEqual(built.returncode,0,built.stderr)
            result=subprocess.run([str(exe)],capture_output=True,text=True,timeout=15)
            self.assertEqual(result.returncode,0,result.stderr)
if __name__=="__main__":unittest.main()
