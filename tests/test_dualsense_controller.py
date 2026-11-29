"""DualSense and Xbox SDL2 button regression tests. No physical gamepad required."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
MOCK=r'''
#include "controller.hpp"
#include <cassert>
#include <cstdint>
struct SDL_GameController { int marker; };
static SDL_GameController fakePad{};
static unsigned char buttons[21]{};
static std::int16_t axes[6]{};
static bool connected=true;
extern "C" {
int SDL_InitSubSystem(Uint32) { return 0; }
int SDL_NumJoysticks() { return connected?1:0; }
int SDL_IsGameController(int i) { return i==0; }
SDL_GameController* SDL_GameControllerOpen(int) { return &fakePad; }
void SDL_GameControllerClose(SDL_GameController*) {}
int SDL_GameControllerGetAttached(SDL_GameController*) { return connected?1:0; }
std::int16_t SDL_GameControllerGetAxis(SDL_GameController*, int i) { return axes[i]; }
Uint8 SDL_GameControllerGetButton(SDL_GameController*, int i) { return i>=0 && i<21?buttons[i]:0; }
}
int main() {
    Controller p;
    p.sample(true);
    assert(!p.pressed(Controller::Touchpad));
    // Cross/Circle/Square/Triangle map to the same 0/1/2/3 as A/B/X/Y.
    buttons[0]=buttons[1]=buttons[2]=buttons[3]=1;
    p.sample(true);
    assert(p.pressed(Controller::Jump));
    assert(p.pressed(Controller::Back));
    assert(p.pressed(Controller::Context));
    assert(p.pressed(Controller::Weapon));
    p.sample(true);
    assert(p.held(Controller::Weapon) && !p.pressed(Controller::Weapon));
    buttons[0]=buttons[1]=buttons[2]=buttons[3]=0;
    // The DualSense touchpad physical click is SDL_CONTROLLER_BUTTON_TOUCHPAD (20).
    buttons[20]=1;
    p.sample(true);
    assert(p.pressed(Controller::Touchpad));
    p.sample(true);
    assert(p.held(Controller::Touchpad) && !p.pressed(Controller::Touchpad));
    buttons[20]=0;
    p.sample(true);
    assert(!p.held(Controller::Touchpad));
    buttons[20]=1;
    p.sample(true);
    assert(p.pressed(Controller::Touchpad));
    // Focus loss and reconnect must not preserve stale input state.
    p.sample(false);
    assert(!p.held(Controller::Touchpad));
    connected=false;
    p.reconnect();
    p.sample(true);
    assert(!p.held(Controller::Touchpad));
    connected=true;
    buttons[20]=0;
    p.reconnect();
    p.sample(true);
    assert(!p.pressed(Controller::Touchpad));
    // Xbox has no touchpad and its LB/RB bindings must remain unchanged.
    buttons[9]=buttons[10]=1;
    p.sample(true);
    assert(p.pressed(Controller::Grow) && p.pressed(Controller::Shrink));
    assert(!p.pressed(Controller::Touchpad));
    return 0;
}
'''
class PlayStationControllerTests(unittest.TestCase):
    def test_ps5_pad_click_routes_to_day_night(self):
        controller=(ROOT/'src/controller.hpp').read_text()
        main=(ROOT/'src/main.cpp').read_text()
        self.assertIn('Touchpad=17',controller)
        self.assertIn('std::array<bool,18>',controller)
        self.assertIn('SDL_GameControllerGetButton(pad,20)',controller)
        self.assertIn('controller.pressed(Pad::Touchpad) || sticksTime',main)
        self.assertIn('game->key(platform::P);',main)
        self.assertIn('Pad::Context))game->controllerContextAction()',main)
        self.assertIn('Pad::Weapon))game->key(platform::X)',main)
        self.assertIn('controller.held(Pad::Jump)',main)
        self.assertNotIn('if(controller.pressed(Pad::Touchpad))menuKey',main)
    @unittest.skipUnless(shutil.which('c++'),'C++ compiler unavailable')
    def test_press_release_focus_and_xbox_compatibility_in_real_cpp(self):
        with tempfile.TemporaryDirectory(prefix='scale-dualsense-') as tmp:
            executable=Path(tmp)/'pad-smoke'
            build=subprocess.run(['c++','-std=c++20','-O0','-Wall','-Wextra','-Werror',
                                  '-I',str(ROOT/'src'),'-x','c++','-','-o',str(executable)],
                                 input=MOCK,text=True,capture_output=True,timeout=60)
            self.assertEqual(build.returncode,0,build.stderr)
            run=subprocess.run([str(executable)],text=True,capture_output=True,timeout=10)
            self.assertEqual(run.returncode,0,run.stderr)
if __name__=='__main__':
    unittest.main()
