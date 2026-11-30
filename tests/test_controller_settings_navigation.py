"""Controller regression coverage for Settings and binding-capture isolation."""
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]

class ControllerSettingsNavigation(unittest.TestCase):
    def test_all_settings_actions_are_reachable(self):
        game=(ROOT/"src/game.cpp").read_text()
        self.assertIn("settingsRow=std::min(9,settingsRow+1);",game)
        self.assertIn("if(settingsRow==7)settingsPage=2;",game)
        self.assertIn("else if(settingsRow==8)settingsPage=3;",game)
        self.assertIn("else if(settingsRow==9)tuxedoKittenMeow();",game)
        self.assertNotIn("if(key==Enter || key==T)settingsPage=2;",game)
        # Mouse and gamepad must enter the same selected Settings action.
        self.assertIn("case 7:settingsRow=7;key(platform::Enter);break;",game)
        self.assertIn("case 8:settingsRow=8;key(platform::G);break;",game)
        self.assertIn("case 9:settingsRow=9;tuxedoKittenMeow();break;",game)

    def test_gamepad_must_not_assign_keyboard_bindings(self):
        main=(ROOT/"src/main.cpp").read_text()
        self.assertIn("menuActive=focused && controller.connected() &&",main)
        self.assertIn("!(game && game->remapping()) && (picker ||",main)
        self.assertIn("else if(!game->remapping() || key==platform::Escape)game->key(key);",main)
        self.assertIn("if(controller.pressed(Pad::Back) || controller.pressed(Pad::Start))menuKey(platform::Escape);",main)
        self.assertIn("if(controller.touchpadClicked())menuKey(platform::Enter);",main)

    def test_button_baseline_after_focus_or_reconnect(self):
        controller=(ROOT/"src/controller.hpp").read_text()
        smoke=(ROOT/"tests/dualsense-gesture-smoke.cpp").read_text()
        self.assertIn("previous=current;\n        }\n        if(scope==Scope::None)",controller)
        self.assertIn("scope=Scope::None;\n        sawTouchEvent=",controller)
        self.assertIn("frame(false,true);\n    frame(true,true);",smoke)
        self.assertIn("connected=true;pad.reconnect();\n    buttons[0]=1;",smoke)
        self.assertIn("bool connected() const",controller)
        self.assertIn("controller.pressed(Controller::View)",(ROOT/"src/main.cpp").read_text())
        self.assertIn("if(game && !focused && game->commandWheelOpen())game->cancelCommandWheel();",(ROOT/"src/main.cpp").read_text())

if __name__=="__main__":
    unittest.main()
