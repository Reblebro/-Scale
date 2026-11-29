#include "../src/controller.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>

struct SDL_GameController {};
static SDL_GameController device;
static bool connected=true;
static Uint8 buttons[21]{};
static std::int16_t axes[6]{};
extern "C" {
int SDL_InitSubSystem(Uint32){return 0;}
int SDL_NumJoysticks(){return connected?1:0;}
int SDL_IsGameController(int i){return i==0;}
SDL_GameController* SDL_GameControllerOpen(int i){return connected&&i==0?&device:nullptr;}
void SDL_GameControllerClose(SDL_GameController*){}
int SDL_GameControllerGetAttached(SDL_GameController*){return connected;}
std::int16_t SDL_GameControllerGetAxis(SDL_GameController*,int i){return axes[i];}
Uint8 SDL_GameControllerGetButton(SDL_GameController*,int i){return buttons[i];}
}
int main(){
    Controller pad;
    pad.sample(true);
    assert(!pad.held(Controller::Touchpad));
    buttons[Controller::Touchpad]=1;
    pad.sample(true);
    assert(pad.held(Controller::Touchpad) && pad.pressed(Controller::Touchpad));
    pad.sample(true);
    assert(pad.held(Controller::Touchpad) && !pad.pressed(Controller::Touchpad));
    buttons[Controller::Touchpad]=0;
    pad.sample(true);
    assert(!pad.held(Controller::Touchpad));
    buttons[Controller::Touchpad]=1;
    pad.sample(false);
    assert(!pad.held(Controller::Touchpad) && !pad.pressed(Controller::Touchpad));
    pad.sample(true);
    assert(pad.pressed(Controller::Touchpad));
    buttons[Controller::Touchpad]=0;
    connected=false;
    pad.reconnect();
    pad.sample(true);
    assert(!pad.held(Controller::Touchpad));
    connected=true;
    pad.reconnect();
    buttons[Controller::Jump]=1;
    pad.sample(true);
    assert(pad.pressed(Controller::Jump));
    assert(!pad.held(Controller::Touchpad));
    buttons[Controller::Jump]=0;
    buttons[Controller::Touchpad]=1;
    pad.sample(true);
    assert(pad.pressed(Controller::Touchpad));
    std::cout<<"DualSense button edge/focus/reconnect checks passed\n";
}
