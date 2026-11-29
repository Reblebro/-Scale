#include "../src/controller.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>

struct SDL_GameController {};
static SDL_GameController device;
static bool connected=true;
static Uint8 buttons[21]{};
static std::int16_t axes[6]{};
static int numFingers=2;
static struct Finger { bool pressed=false;float x=0,y=0; } fingers[2];
extern "C" {
int SDL_InitSubSystem(Uint32){return 0;}
int SDL_NumJoysticks(){return connected?1:0;}
int SDL_IsGameController(int i){return i==0;}
SDL_GameController* SDL_GameControllerOpen(int i){return connected&&i==0?&device:nullptr;}
void SDL_GameControllerClose(SDL_GameController*){}
int SDL_GameControllerGetAttached(SDL_GameController*){return connected;}
std::int16_t SDL_GameControllerGetAxis(SDL_GameController*,int i){return axes[i];}
Uint8 SDL_GameControllerGetButton(SDL_GameController*,int i){return buttons[i];}
int SDL_GameControllerGetNumTouchpads(SDL_GameController*){return numFingers>0?1:0;}
int SDL_GameControllerGetNumTouchpadFingers(SDL_GameController*,int){return numFingers;}
int SDL_GameControllerGetTouchpadFinger(SDL_GameController*,int,int i,Uint8* state,float* x,float* y,float* pressure){
    if(i>=numFingers)return -1;
    *state=fingers[i].pressed?1:0;
    *x=fingers[i].x;*y=fingers[i].y;
    if(pressure)*pressure=0.8f;
    return 0;
}
}
int main(){
    using Swipe=Controller::Swipe;
    Controller pad;
    auto still=[&](bool focused=true,bool gameplay=true){pad.sample(focused,gameplay);assert(pad.swipe()==Swipe::None);};
    auto release=[&](){fingers[0].pressed=false;fingers[1].pressed=false;still();};
    auto start=[&](float x,float y){fingers[0]={true,x,y};still();};
    still();
    assert(!pad.held(Controller::Touchpad));
    // Swipe up = daytime, once per touch.
    start(.5f,.8f);
    fingers[0].y=.65f;still();
    fingers[0].y=.45f;pad.sample(true,true);
    assert(pad.swipe()==Swipe::Day);
    fingers[0].y=.1f;still();
    release();
    // Swipe down = nighttime.
    start(.5f,.2f);
    fingers[0].y=.55f;pad.sample(true,true);
    assert(pad.swipe()==Swipe::Night);
    release();
    // A tap, little motion, or a diagonal movement does not count.
    start(.5f,.5f);fingers[0].y=.4f;still();release();
    start(.2f,.2f);fingers[0].x=.7f;fingers[0].y=.65f;still();release();
    // Two-finger motion is suppressed, even after the second finger lifts.
    start(.5f,.8f);fingers[1]={true,.6f,.75f};still();
    fingers[1].pressed=false;fingers[0].y=.2f;still();release();
    // Touchpad click toggles on release, without triggering a swipe.
    buttons[Controller::Touchpad]=1;still();
    assert(pad.held(Controller::Touchpad) && !pad.touchpadClicked());
    buttons[Controller::Touchpad]=0;pad.sample(true,true);
    assert(pad.touchpadClicked());still();
    // Click while swiping is suppressed: no double day/night command.
    buttons[Controller::Touchpad]=1;start(.5f,.8f);
    fingers[0].y=.3f;pad.sample(true,true);
    assert(pad.swipe()==Swipe::Day && !pad.touchpadClicked());
    buttons[Controller::Touchpad]=0;still();release();
    assert(!pad.touchpadClicked());
    // Menu or focus transitions invalidate ongoing finger movements.
    start(.5f,.8f);still(false,true);
    fingers[0].y=.3f;still(true,true);
    release();
    start(.5f,.8f);still(true,false);
    fingers[0].y=.3f;still(true,true);release();
    // Reconnect invalidates ongoing finger movements.
    start(.5f,.8f);
    connected=false;pad.reconnect();still();
    connected=true;pad.reconnect();fingers[0].y=.3f;still();release();
    start(.5f,.8f);fingers[0].y=.3f;pad.sample(true,true);assert(pad.swipe()==Swipe::Day);release();
    // Existing Xbox / PlayStation face-button mapping still works.
    buttons[Controller::Jump]=1;still();assert(pad.pressed(Controller::Jump));
    buttons[Controller::Jump]=0;still();
    // Gamepads without touch surfaces can still emit a click button.
    numFingers=0;still();buttons[Controller::Touchpad]=1;still();
    buttons[Controller::Touchpad]=0;pad.sample(true,true);assert(pad.touchpadClicked());
    std::cout<<"DualSense swipe, click, focus, menu, reconnect, Xbox fallback passed\n";
}
