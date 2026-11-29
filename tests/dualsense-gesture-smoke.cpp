#include "../src/controller.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>

struct SDL_GameController {};
static SDL_GameController device;
static bool connected=true,touchSupported=true;
static Uint8 buttons[21]{};
static std::int16_t axes[6]{};
static struct Finger { bool down=false; float x=0,y=0; } fingers[3];
extern "C" {
int SDL_InitSubSystem(Uint32){return 0;}
int SDL_NumJoysticks(){return connected?1:0;}
int SDL_IsGameController(int i){return i==0;}
SDL_GameController* SDL_GameControllerOpen(int i){return connected&&i==0?&device:nullptr;}
void SDL_GameControllerClose(SDL_GameController*){}
int SDL_GameControllerGetAttached(SDL_GameController*){return connected;}
std::int16_t SDL_GameControllerGetAxis(SDL_GameController*,int i){return axes[i];}
Uint8 SDL_GameControllerGetButton(SDL_GameController*,int i){return i>=0&&i<21?buttons[i]:0;}
int SDL_GameControllerGetNumTouchpads(SDL_GameController*){return touchSupported?1:0;}
int SDL_GameControllerGetNumTouchpadFingers(SDL_GameController*,int){return 3;}
int SDL_GameControllerGetTouchpadFinger(SDL_GameController*,int,int i,Uint8* down,float* x,float* y,float* pressure){
    *down=fingers[i].down;*x=fingers[i].x;*y=fingers[i].y;*pressure=.8f;return 0;
}
}
int main(){
    using Swipe=Controller::Swipe;
    Controller pad;
    auto frame=[&](bool focused=true,bool gameplay=true){pad.sample(focused,gameplay);};
    auto empty=[&](){for(auto& f:fingers)f.down=false;frame();};
    auto one=[&](float x,float y){fingers[0]={true,x,y};frame();};
    auto two=[&](float x,float y){fingers[0]={true,x,y};fingers[1]={true,x+.04f,y};frame();};
    frame();
    one(.5f,.8f);fingers[0].y=.47f;frame();assert(pad.swipe()==Swipe::Day);
    fingers[0].y=.15f;frame();assert(pad.swipe()==Swipe::None);empty();
    one(.5f,.2f);fingers[0].y=.52f;frame();assert(pad.swipe()==Swipe::Night);empty();
    one(.8f,.5f);fingers[0].x=.47f;frame();assert(pad.swipe()==Swipe::PreviousMaterial);empty();
    one(.2f,.5f);fingers[0].x=.55f;frame();assert(pad.swipe()==Swipe::NextMaterial);empty();
    // Incidental movement and diagonals are not gestures.
    one(.5f,.5f);fingers[0].x=.6f;fingers[0].y=.6f;frame();assert(pad.swipe()==Swipe::None);empty();
    one(.2f,.2f);fingers[0].x=.65f;fingers[0].y=.65f;frame();assert(pad.swipe()==Swipe::None);empty();
    two(.4f,.8f);fingers[0].y=fingers[1].y=.45f;frame();assert(pad.swipe()==Swipe::Map);empty();
    two(.4f,.2f);fingers[0].y=fingers[1].y=.55f;frame();assert(pad.swipe()==Swipe::Flashlight);empty();
    two(.4f,.5f);
    fingers[0].x=.65f;fingers[1].x=.69f;frame();assert(pad.scrubSteps()==6);
    frame();assert(pad.scrubSteps()==0);
    fingers[0].x=.56f;fingers[1].x=.60f;frame();assert(pad.scrubSteps()==-2);
    fingers[1].down=false;frame();assert(pad.scrubSteps()==0 && pad.swipe()==Swipe::None);
    empty();
    // No accidental trigger when 3 fingers are touching.
    fingers[0]={true,.4f,.8f};fingers[1]={true,.5f,.8f};fingers[2]={true,.6f,.8f};frame();
    fingers[0].y=fingers[1].y=fingers[2].y=.3f;frame();assert(pad.swipe()==Swipe::None);
    fingers[2].down=false;frame();assert(pad.swipe()==Swipe::None);empty();
    // Physical touchpad click toggles only on release; holding does not repeat.
    buttons[20]=1;frame();assert(pad.pressed(Controller::Touchpad) && !pad.touchpadClicked());
    frame();assert(!pad.pressed(Controller::Touchpad) && !pad.touchpadClicked());
    buttons[20]=0;frame();assert(pad.touchpadClicked());frame();assert(!pad.touchpadClicked());
    // A click during a recognized swipe never adds a second toggle.
    buttons[20]=1;one(.5f,.8f);fingers[0].y=.4f;frame();assert(pad.swipe()==Swipe::Day);
    buttons[20]=0;frame();assert(!pad.touchpadClicked());empty();assert(!pad.touchpadClicked());
    // Finger release BEFORE button release must not create a delayed click.
    buttons[20]=1;one(.5f,.8f);fingers[0].y=.4f;frame();assert(pad.swipe()==Swipe::Day);
    empty();assert(!pad.touchpadClicked());
    buttons[20]=0;frame();assert(!pad.touchpadClicked());
    // Menu, focus, reconnect, or hardware removal blocks active finger movement.
    one(.5f,.8f);frame(true,false);fingers[0].y=.3f;frame();assert(pad.swipe()==Swipe::None);empty();
    one(.5f,.8f);frame(false,true);fingers[0].y=.3f;frame();assert(pad.swipe()==Swipe::None);empty();
    one(.5f,.8f);connected=false;pad.reconnect();frame();
    connected=true;pad.reconnect();fingers[0].y=.3f;frame();assert(pad.swipe()==Swipe::None);empty();
    one(.5f,.8f);fingers[0].y=.3f;frame();assert(pad.swipe()==Swipe::Day);empty();
    // Basic face buttons and Xbox shoulders unaffected.
    buttons[0]=buttons[1]=buttons[2]=buttons[3]=buttons[9]=buttons[10]=1;frame();
    assert(pad.pressed(Controller::Jump)&&pad.pressed(Controller::Back)&&pad.pressed(Controller::Context));
    assert(pad.pressed(Controller::Weapon)&&pad.pressed(Controller::Grow)&&pad.pressed(Controller::Shrink));
    buttons[0]=buttons[1]=buttons[2]=buttons[3]=buttons[9]=buttons[10]=0;frame();
    // Virtual Xbox exposes no touch surface. Neither fingers nor gestures required for click.
    touchSupported=false;buttons[20]=1;frame();
    buttons[20]=0;frame();assert(pad.touchpadClicked());
    std::cout<<"PASS DualSense directional, multitouch, scrub, click and lifecycle checks\n";
}
