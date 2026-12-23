"""Controller regression coverage for Settings and binding-capture isolation."""
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]

class ControllerSettingsNavigation(unittest.TestCase):
    def test_all_settings_actions_are_reachable(self):
        game=(ROOT/"src/game.cpp").read_text()
        self.assertIn("settingsRow=std::min(12,settingsRow+1);",game)
        self.assertIn("if(settingsRow==9)settingsPage=2;",game)
        self.assertIn("else if(settingsRow==10)settingsPage=3;",game)
        self.assertIn("else if(settingsRow==11)tuxedoKittenMeow();",game)
        self.assertIn("else if(settingsRow==12){settingsPage=4;dualSenseRow=0;}",game)
        self.assertNotIn("if(key==Enter || key==T)settingsPage=2;",game)
        # Mouse and gamepad must enter the same selected Settings action.
        self.assertIn("case 9:settingsRow=9;key(platform::Enter);break;",game)
        self.assertIn("case 10:settingsRow=10;key(platform::G);break;",game)
        self.assertIn("case 11:settingsRow=11;tuxedoKittenMeow();break;",game)
        self.assertIn("case 12:settingsRow=12;key(platform::Enter);break;",game)

    def test_gamepad_must_not_assign_keyboard_bindings(self):
        main=(ROOT/"src/main.cpp").read_text()
        self.assertIn("menuActive=focused && controller.connected() &&",main)
        self.assertIn("!(game && game->remapping()) && (picker ||",main)
        self.assertIn("else if(!game->remapping() || key==platform::Escape)game->key(key);",main)
        self.assertIn("controller.pressed(Pad::Back)||controller.pressed(Pad::Start)",main)
        self.assertIn("case Cancel:menuKey(platform::Escape);",main)
        self.assertIn("else if(focused&&(picker || (game && game->navigating())))",main)
        self.assertIn("controller.pressed(Pad::Jump)||controller.touchpadClicked()",main)
        self.assertIn("case Confirm:menuKey(platform::Enter);",main)

    def test_button_baseline_after_focus_or_reconnect(self):
        controller=(ROOT/"src/controller.hpp").read_text()
        smoke=(ROOT/"tests/dualsense-gesture-smoke.cpp").read_text()
        self.assertIn("previous=current;\n            // Buttons consumed by a menu",controller)
        self.assertIn("scope=Scope::None;\n        sawTouchEvent=",controller)
        self.assertIn("frame(false,true);\n    frame(true,true);",smoke)
        self.assertIn("connected=true;pad.reconnect();\n    buttons[0]=1;",smoke)
        self.assertIn("bool connected() const",controller)
        self.assertIn("controller.pressed(Controller::View)",(ROOT/"src/main.cpp").read_text())
        self.assertIn("if(game && !focused && game->commandWheelOpen())game->cancelCommandWheel();",(ROOT/"src/main.cpp").read_text())

    def test_resume_buttons_require_release_before_gameplay_actions(self):
        controller=(ROOT/"src/controller.hpp").read_text()
        main=(ROOT/"src/main.cpp").read_text()
        smoke=(ROOT/"tests/dualsense-gesture-smoke.cpp").read_text()
        self.assertIn("bool gameplayHeld(Button button) const",controller)
        self.assertIn("blockedGameplay[i]=next==Scope::Gameplay && current[i];",controller)
        for button in ("Aim","Fire","Crouch","Sprint","Jump"):
            self.assertIn("controller.gameplayHeld(Pad::"+button+")",main)
        self.assertIn("controller.gameplayTapped(Pad::Jump)",main)
        self.assertIn("controls.jump|=padJump;",main)
        self.assertIn("if(padJump)controls.rise=1;",main)
        self.assertIn("!pad.gameplayHeld(Controller::Jump)",smoke)
        self.assertIn("!pad.gameplayHeld(Controller::Fire)",smoke)
        self.assertIn("if(focused && !cancel)game->executeCommandWheel();",main)
        self.assertIn("controller.pressed(Controller::Start))game->cancelCommandWheel();",main)

if __name__=="__main__":
    unittest.main()
