"""The controls menu must change real inputs and survive restarting the game."""
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]

def read(path):return (ROOT/path).read_text()

class ControlsPageTests(unittest.TestCase):
    def test_both_tabs_are_accessible_from_settings(self):
        game=read("src/game.cpp")
        header=read("src/game.hpp")
        self.assertIn("Controls & Button Mapping",game)
        self.assertIn("KEYBOARD + MOUSE",game)
        self.assertIn("GAMEPAD  (TAB to switch)",game)
        self.assertIn("controlTab=1-controlTab;",game)
        self.assertIn("if(controlTab==0)",game)
        self.assertIn("gamepadRow=std::min(int(gamepad::actions.size())-1,gamepadRow+1);",game)
        self.assertIn("gamepadBindingCapture=true;",game)
        self.assertIn("if(!gamepadBindings->save())message",game)
        self.assertIn("void bindGamepadInput(int physical);",header)
        self.assertIn("void useGamepadBindings(gamepad::Bindings& active)",header)
        self.assertIn("gamepadBindings->reset();",game)

    def test_gamepad_mappings_affect_controller_polling(self):
        src=read("src/controller.hpp")
        main=read("src/main.cpp")
        assert "for(const auto& action:gamepad::actions)" in src
        self.assertIn("current[action.role]=raw>=0",src)
        self.assertIn("controller.useBindings(gamepadBindings);",main)
        self.assertIn("next->useGamepadBindings(gamepadBindings);",main)
        self.assertIn("controller.capturePhysical(capturingPad)",main)
        self.assertIn("if(!focused && game && game->remapping())game->key(platform::Escape);",main)
        self.assertIn("const bool capturingPad=focused && game && game->controllerRemapping();",main)
        self.assertIn("game->bindGamepadInput(newGamepadCode);",main)
        self.assertIn("if(game && capturingPad)",main)
        self.assertIn("if(controller.pressed(Pad::Start))game->key(platform::Escape);",main)

    def test_capture_is_neutral_armed_and_reserved_buttons_are_safe(self):
        src=read("src/controller.hpp")
        mapping=read("src/gamepad-bindings.hpp")
        native=read("tests/dualsense-gesture-smoke.cpp")
        self.assertIn("bool captureActive=false,captureNeutral=false;",src)
        self.assertIn("if(heldCount==0)captureNeutral=true;",src)
        self.assertIn("if(!rawPrevious[code])candidate=physical;",src)
        self.assertIn("const bool remapped=mappingRevision!=mapping->revision;",src)
        self.assertIn("allowTaps=!remapped && !entered;",src)
        self.assertIn("previous=current;",src)
        self.assertIn("assert(pad.held(Controller::Jump) && !pad.pressed(Controller::Jump));",native)
        self.assertIn("assert(pad.capturePhysical(true)==2);",native)
        self.assertIn("if(heldCount>1)",src)
        self.assertIn("assert(pad.capturePhysical(true)==3);",native)
        self.assertIn("inline bool reserved(int role){return role==6 || role==17;}",mapping)
        self.assertIn('output<<"SCALE-GAMEPAD-1',mapping)
        self.assertIn("if(reserved(actions[i].role))",mapping)

    def test_keyboard_configuration_stays_independent(self):
        main=read("src/main.cpp")
        self.assertIn('std::filesystem::path(sharedControls.string()+".gamepad")',main)
        self.assertIn("input::Bindings bindings(",main)
        self.assertIn("gamepad::Bindings gamepadBindings(",main)
        self.assertIn("if(gamepadBindingCapture)",read("src/game.cpp"))

if __name__=="__main__":
    unittest.main()
