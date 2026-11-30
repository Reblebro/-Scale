"""Keyboard controls are discoverable, remappable and backwards compatible."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]

class KeyboardBindingTests(unittest.TestCase):
    def test_context_keys_are_regular_bindings(self):
        bindings=(ROOT/"src/controls.hpp").read_text()
        main=(ROOT/"src/main.cpp").read_text()
        game=(ROOT/"src/game.cpp").read_text()
        self.assertIn('{T,"Command wheel"}',bindings)
        self.assertIn('{K,"Inspect object"}',bindings)
        self.assertIn("LegacyActionCount=actions.size()-2",bindings)
        self.assertIn('tag!="SCALE-CONTROLS-4"',bindings)
        self.assertIn('config<<"SCALE-CONTROLS-4',bindings)
        self.assertIn('keys[i]=action==Control?Shift:action==Shift?Control:action;',bindings)
        self.assertIn("if(physical==RControl)return logical(Control);",bindings)
        self.assertIn("if(physical==229)return logical(Shift);",bindings)
        self.assertIn("else if(logical==T || logical==K)",game)
        self.assertIn("key(logical);",game)
        self.assertIn("input::category(input::actions[bindingRow].first)",game)
        self.assertIn("Used keys swap",game)
        self.assertIn("bindings->name(input::actions[i].first)",game)
        self.assertNotIn("keyName(input::actions[i].first)",game)
        self.assertIn('bindings->name(Space)+" up, "+bindings->name(Q)+" down"',game)
        self.assertIn('bindings->name(platform::I)+"            Test load',game)
        self.assertIn('bindings->name(platform::M)+"            "',game)
        self.assertIn('bindings->name(platform::E)+" / ESC  Close"',game)
        self.assertIn("game->bindInput(amount>0?input::WheelUp:input::WheelDown);",main)
        self.assertIn("game && game->navigating() && !game->remapping()",main)
        self.assertIn("game->menuInput(code,bindings.logical(code));",main)
        self.assertIn("game && (game->commandWheelOpen() || game->inspectingObject())",main)
        self.assertIn("if(mapped==platform::T || mapped==platform::K)game->key(mapped);",main)
        self.assertIn("(code==Up || code==Down || code==Left || code==Right)",main)

    def test_existing_saved_controls_are_not_overwritten(self):
        source=(ROOT/"src/controls.hpp").read_text()
        self.assertIn('tag=="SCALE-CONTROLS-4"?actions.size():LegacyActionCount;',source)
        self.assertIn('for(std::size_t i=0;i<count;i++)',source)
        self.assertIn("parsed[i]=preferred;",source)
        self.assertIn("keys=parsed;",source)

    @unittest.skipUnless(shutil.which("c++"),"Native compiler unavailable")
    def test_native_keyboard_binding_migration(self):
        with tempfile.TemporaryDirectory() as temp:
            exe=Path(temp)/"keyboard-smoke"
            build=subprocess.run(["c++","-std=c++20","-Wall","-Wextra","-Werror","-O0",
                                  str(ROOT/"tests/keyboard-bindings-smoke.cpp"),"-o",str(exe)],
                                 capture_output=True,text=True,timeout=60)
            self.assertEqual(build.returncode,0,build.stderr)
            run=subprocess.run([str(exe)],capture_output=True,text=True,timeout=20)
            self.assertEqual(run.returncode,0,run.stdout+"\n"+run.stderr)

if __name__=="__main__":
    unittest.main()
