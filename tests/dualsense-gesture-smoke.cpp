#include "../src/controller.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>

struct SDL_GameController {};
struct SDL_Joystick {};
static SDL_GameController device,sparePad;
static SDL_Joystick joystick,spareJoystick;
static bool connected=true,spareAttached=false,touchSupported=true,touchReadError=false;
static Uint8 buttons[21]{};
static std::int16_t axes[6]{};
static bool gyroPresent=true,gyroEnabled=false,gyroError=false,gyroEnableError=false;
static float gyroValues[3]{.20f,-.30f,.40f};
static int gyroReadCalls=0,gyroEnableCalls=0,gyroDisableCalls=0;
static struct Finger { bool down=false; float x=0,y=0; } fingers[3];
extern "C" {
int SDL_SetHint(const char*,const char*){return 1;}
void SDL_GetVersion(SDL_version* version){*version={2,26,0};}
int SDL_InitSubSystem(Uint32){return 0;}
int SDL_NumJoysticks(){return spareAttached?2:connected?1:0;}
int SDL_IsGameController(int i){return (connected&&i==0)||(spareAttached&&i==1);}
SDL_GameController* SDL_GameControllerOpen(int i){
    if(connected&&i==0)return &device;
    if(spareAttached&&i==1)return &sparePad;
    return nullptr;
}
void SDL_GameControllerClose(SDL_GameController*){}
SDL_Joystick* SDL_GameControllerGetJoystick(SDL_GameController* c){
    return c==&sparePad?&spareJoystick:&joystick;
}
std::int32_t SDL_JoystickInstanceID(SDL_Joystick* j){return j==&spareJoystick?43:42;}
int SDL_GameControllerGetAttached(SDL_GameController* c){return c==&sparePad?spareAttached:connected;}
std::int16_t SDL_GameControllerGetAxis(SDL_GameController*,int i){return axes[i];}
Uint8 SDL_GameControllerGetButton(SDL_GameController*,int i){return i>=0&&i<21?buttons[i]:0;}
int SDL_GameControllerHasSensor(SDL_GameController* c,int type){
    return type==platform::SensorGyro && (c==&sparePad||gyroPresent);
}
int SDL_GameControllerSetSensorEnabled(SDL_GameController*,int type,int enabled){
    if(type!=platform::SensorGyro || !gyroPresent || (enabled && gyroEnableError))return -1;
    gyroEnabled=enabled!=0;
    if(enabled)++gyroEnableCalls;else ++gyroDisableCalls;
    return 0;
}
int SDL_GameControllerGetSensorData(SDL_GameController*,int type,float* rates,int count){
    ++gyroReadCalls;
    if(type!=platform::SensorGyro || !gyroEnabled || gyroError || count!=3)return -1;
    for(int i=0;i<3;++i)rates[i]=gyroValues[i];
    return 0;
}
int SDL_GameControllerGetNumTouchpads(SDL_GameController*){return touchSupported?1:0;}
int SDL_GameControllerGetNumTouchpadFingers(SDL_GameController*,int){return 3;}
int SDL_GameControllerGetTouchpadFinger(SDL_GameController*,int,int i,Uint8* down,float* x,float* y,float* pressure){
    if(touchReadError)return -1;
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
    // Focus restoration must not interpret an already-held button as
    // a new A/Cross press (which would confirm a menu action).
    buttons[0]=1;frame();
    assert(pad.pressed(Controller::Jump));
    frame(false,true);
    frame(true,true);
    assert(pad.held(Controller::Jump) && !pad.pressed(Controller::Jump));
    frame();
    assert(!pad.pressed(Controller::Jump));
    buttons[0]=0;frame();
    buttons[0]=1;frame();
    assert(pad.pressed(Controller::Jump));
    // Switching into a menu must likewise baseline held face buttons.
    pad.sample(true,false,true);
    assert(pad.held(Controller::Jump) && !pad.pressed(Controller::Jump));
    buttons[0]=0;pad.sample(true,false,true);
    buttons[0]=1;pad.sample(true,false,true);
    assert(pad.pressed(Controller::Jump));
    buttons[0]=0;frame();
    // Reconnecting with A/Cross physically held does not confirm a menu.
    connected=false;pad.reconnect();frame();
    connected=true;pad.reconnect();
    buttons[0]=1;pad.sample(true,false,true);
    assert(pad.held(Controller::Jump) && !pad.pressed(Controller::Jump));
    buttons[0]=0;pad.sample(true,false,true);
    buttons[0]=1;pad.sample(true,false,true);
    assert(pad.pressed(Controller::Jump));
    buttons[0]=0;frame();
    // A/Cross may be held while it confirms Resume. The button must not
    // jump or ascend until the player releases and presses it again.
    buttons[0]=1;pad.sample(true,false,true);
    assert(!pad.gameplayHeld(Controller::Jump));
    pad.sample(true,true);
    assert(pad.held(Controller::Jump) && !pad.gameplayHeld(Controller::Jump));
    frame();
    assert(!pad.gameplayHeld(Controller::Jump));
    buttons[0]=0;frame();
    buttons[0]=1;frame();
    assert(pad.pressed(Controller::Jump) && pad.gameplayHeld(Controller::Jump));
    // The day/night shortcut is gameplay too. Neither carried stick
    // button may turn the other button's fresh press into a chord.
    buttons[0]=0;frame();
    for(int carried:{7,8}){
        const int fresh=carried==7?8:7;
        buttons[carried]=1;pad.sample(true,false,true);
        pad.sample(true,true);
        buttons[fresh]=1;frame();
        assert(!pad.timeTogglePressed());
        buttons[carried]=0;frame();
        buttons[carried]=1;frame();
        assert(pad.timeTogglePressed()); // both now deliberate since resume
        frame();assert(!pad.timeTogglePressed()); // no repeat
        buttons[carried]=buttons[fresh]=0;frame();
    }
    // A held fire trigger is similarly blocked after menu exit.
    axes[5]=26000;pad.sample(true,false,true);
    pad.sample(true,true);
    assert(pad.held(Controller::Fire) && !pad.gameplayHeld(Controller::Fire));
    axes[5]=0;frame();
    axes[5]=26000;frame();
    assert(pad.gameplayHeld(Controller::Fire));
    axes[5]=0;buttons[0]=0;frame();
    // Pressure jitter around actuation is not a second trigger edge.
    axes[5]=13800;frame();assert(pad.pressed(Controller::Fire));
    axes[5]=12500;frame();assert(pad.held(Controller::Fire));
    axes[5]=13750;frame();assert(!pad.pressed(Controller::Fire));
    axes[5]=11400;frame();assert(!pad.held(Controller::Fire));
    axes[5]=13800;frame();assert(pad.pressed(Controller::Fire));
    axes[5]=0;frame();
    // Device removal can precede SDL's hotplug callback. Never leave a
    // stale button, stick movement or touch capability active meanwhile.
    buttons[0]=1;axes[0]=24576;frame();
    assert(pad.held(Controller::Jump) && pad.axis(0)>.5);
    connected=false;frame();
    assert(!pad.held(Controller::Jump) && !pad.pressed(Controller::Jump));
    assert(pad.axis(0)==0 && !pad.hasTouchSurface());
    connected=true;pad.reconnect();
    buttons[0]=0;axes[0]=0;frame();
    assert(!pad.held(Controller::Jump) && pad.hasTouchSurface());
    // Virtual Xbox exposes no touch surface. Neither fingers nor gestures required for click.
    touchSupported=false;buttons[20]=1;frame();
    buttons[20]=0;frame();assert(pad.touchpadClicked());
    // SDL may deliver all packets between frames; polling only the final
    // snapshot used to lose this swipe. Both events and button edges are covered.
    buttons[20]=0;touchSupported=true;empty();
    auto event=[](Uint32 type,int which,int finger,float x,float y){
        return SDL_ControllerTouchpadEvent{type,0,which,0,finger,x,y,0.8f};
    };
    auto click=[](Uint32 type,int which){
        return SDL_ControllerButtonEvent{type,0,which,20,1,0,0};
    };
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadDown,42,0,.5f,.8f));
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.5f,.4f));
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,0,.5f,.4f));
    pad.sample(true,true);
    assert(pad.swipe()==Swipe::Day && !pad.touchpadClicked());
    frame();assert(pad.swipe()==Swipe::None);
    // Cross-device events cannot control the selected pad.
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadDown,99,0,.5f,.8f));
    pad.touchEvent(event(platform::ControllerTouchpadMotion,99,0,.5f,.1f));
    pad.touchEvent(event(platform::ControllerTouchpadUp,99,0,.5f,.1f));
    pad.sample(true,true);assert(pad.swipe()==Swipe::None);
    // Swipe and physical button release inside one frame must not toggle twice.
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadDown,42,0,.5f,.8f));
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.5f,.3f));
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,0,.5f,.3f));
    pad.buttonEvent(click(platform::ControllerButtonUp,42));
    pad.sample(true,true);
    assert(pad.swipe()==Swipe::Day && !pad.touchpadClicked());
    frame();assert(!pad.touchpadClicked());
    // Switch into menu mode. The first transition cannot leak a held gesture.
    pad.sample(true,false,true);
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadDown,42,0,.8f,.5f));
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.4f,.5f));
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,0,.4f,.5f));
    pad.sample(true,false,true);
    assert(pad.swipe()==Swipe::PreviousMaterial);
    // Same-frame physical button down/up remains a menu confirm.
    pad.sample(true,false,true);
    pad.beginFrame();
    pad.buttonEvent(click(platform::ControllerButtonDown,42));
    pad.buttonEvent(click(platform::ControllerButtonUp,42));
    pad.sample(true,false,true);
    assert(pad.touchpadClicked());
    pad.sample(true,false,true);assert(!pad.touchpadClicked());
    // A release-only packet with no observed button press is not Confirm.
    pad.beginFrame();
    pad.buttonEvent(click(platform::ControllerButtonUp,42));
    pad.sample(true,false,true);assert(!pad.touchpadClicked());
    // A Down delivered in the preceding frame still arms a real click.
    pad.beginFrame();
    pad.buttonEvent(click(platform::ControllerButtonDown,42));
    pad.sample(true,false,true);assert(!pad.touchpadClicked());
    pad.beginFrame();
    pad.buttonEvent(click(platform::ControllerButtonUp,42));
    pad.sample(true,false,true);assert(pad.touchpadClicked());
    // Some drivers delay updating SDL_GetButton until the frame AFTER
    // the SDL_CONTROLLERBUTTONUP event. Do not confirm twice.
    buttons[20]=1;pad.sample(true,false,true);
    pad.beginFrame();
    pad.buttonEvent(click(platform::ControllerButtonUp,42));
    pad.sample(true,false,true);
    assert(pad.touchpadClicked());
    // Some backends repeat the Up notification while polling is still stale.
    pad.beginFrame();
    pad.buttonEvent(click(platform::ControllerButtonUp,42));
    pad.sample(true,false,true);
    assert(!pad.touchpadClicked());
    buttons[20]=0;pad.sample(true,false,true);
    assert(!pad.touchpadClicked());
    // A pressed and released button can land in one rendered frame.
    // SDL's sampled levels never show the tap, but menus need its edge.
    const auto pressEvent=[](Uint32 type,int device,int button){
        return SDL_ControllerButtonEvent{type,0,device,Uint8(button),0,0,0};
    };
    auto tap=[&](int device,int button){
        pad.buttonEvent(pressEvent(platform::ControllerButtonDown,device,button));
        pad.buttonEvent(pressEvent(platform::ControllerButtonUp,device,button));
    };
    pad.beginFrame();tap(42,0);pad.sample(true,false,true);
    assert(pad.pressed(Controller::Jump)&&!pad.held(Controller::Jump));
    assert(!pad.gameplayTapped(Controller::Jump));
    pad.sample(true,false,true);assert(!pad.pressed(Controller::Jump));
    pad.beginFrame();tap(99,0);pad.sample(true,false,true);
    assert(!pad.pressed(Controller::Jump)); // another pad cannot move our menu
    pad.beginFrame();
    pad.buttonEvent(pressEvent(platform::ControllerButtonUp,42,0));
    pad.sample(true,false,true);
    assert(!pad.pressed(Controller::Jump)); // stale Up isn't a new tap
    pad.beginFrame();tap(42,0);pad.sample(true,true);
    assert(!pad.pressed(Controller::Jump)); // crossed from menu into play
    assert(!pad.gameplayTapped(Controller::Jump));
    pad.beginFrame();tap(42,0);pad.sample(true,true);
    assert(!pad.gameplayHeld(Controller::Jump) && pad.gameplayTapped(Controller::Jump));
    frame();
    assert(!pad.gameplayTapped(Controller::Jump)); // one physics frame only
    buttons[0]=1;frame();
    assert(pad.gameplayHeld(Controller::Jump) && !pad.gameplayTapped(Controller::Jump));
    buttons[0]=0;frame();
    pad.beginFrame();tap(42,0);pad.sample(false,true);
    assert(!pad.pressed(Controller::Jump));
    pad.beginFrame();tap(42,0);pad.sample(true,false,true);
    assert(!pad.pressed(Controller::Jump)); // focus return must baseline
    // The same transient input is available to a neutral-armed remap,
    // but its reserved cancel role still wins a chord over a candidate.
    assert(pad.capturePhysical(true)==-1);
    pad.sample(true,false,true);assert(pad.capturePhysical(true)==-1);
    pad.beginFrame();tap(42,2);pad.sample(true,false,true);
    assert(pad.capturePhysical(true)==2);
    pad.sample(true,false,true);assert(pad.capturePhysical(true)==-1);
    pad.sample(true,false,true);assert(pad.capturePhysical(true)==-1);
    pad.beginFrame();tap(42,6);tap(42,2);pad.sample(true,false,true);
    assert(pad.capturePhysical(true)==-1 && pad.pressed(Controller::Start));
    pad.capturePhysical(false);
    // Focus loss cancels all pending menu gestures.
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadDown,42,0,.5f,.8f));
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.5f,.3f));
    pad.sample(false,false,true);
    assert(pad.swipe()==Swipe::None);
    pad.sample(true,true); // Resume focus after the preceding focus-loss test.
    // Passive gyro support: SDL reports angular rate but nothing moves the
    // game camera or fires the weapon. The snapshot is read-only.
    auto gyro=pad.gyroSample();
    assert(gyro.available && gyro.enabled && gyro.valid);
    assert(gyro.radiansPerSecond[0]==.20f);
    assert(gyro.radiansPerSecond[1]==-.30f);
    assert(gyro.radiansPerSecond[2]==.40f);
    // Exercise the actual controller event boundary, not only the math filter.
    pad.beginFrame();
    SDL_ControllerSensorEvent reading{};
    reading.type=platform::ControllerSensorUpdate;reading.sensor=platform::SensorGyro;
    reading.which=42;reading.timestamp=1000;reading.timestamp_us=1000000;
    reading.data[0]=.45f;reading.data[1]=-.65f;
    pad.sensorEvent(reading);
    reading.which=99;reading.timestamp=1005;reading.timestamp_us=1005000;
    pad.sensorEvent(reading); // unrelated device must not advance timestamp
    reading.which=42;reading.timestamp=1010;reading.timestamp_us=1010000;
    pad.sensorEvent(reading);
    pad.sample(true,true);
    assert(pad.gyroSample().streaming);
    assert(pad.gyroTrace().samples().size()==1);
    assert(std::abs(pad.gyroTrace().samples()[0].seconds-.01)<1e-9);
    pad.suspendGyro();
    assert(!pad.gyroSample().streaming && pad.gyroTrace().samples().empty());
    pad.sample(true,true);
    assert(pad.gyroSample().valid && !pad.gyroSample().streaming);
    const int enabledBeforeFocus=gyroEnableCalls;
    pad.sample(false,true);
    gyro=pad.gyroSample();
    assert(gyro.available && !gyro.enabled && !gyro.valid && !gyroEnabled);
    assert((gyro.radiansPerSecond==std::array<float,3>{}));
    assert(gyroDisableCalls>=1);
    pad.sample(true,true);
    assert(pad.gyroSample().valid && gyroEnableCalls>enabledBeforeFocus);
    gyroValues[0]=std::numeric_limits<float>::quiet_NaN();
    pad.sample(true,true);
    assert(!pad.gyroSample().valid);
    assert((pad.gyroSample().radiansPerSecond==std::array<float,3>{}));
    gyroValues[0]=.7f;
    gyroError=true;pad.sample(true,true);
    assert(pad.gyroSample().available && !pad.gyroSample().valid);
    gyroError=false;pad.sample(true,true);
    assert(pad.gyroSample().valid && pad.gyroSample().radiansPerSecond[0]==.7f);
    // Reconnect to a device whose SDL mapping does not expose a gyro.
    connected=false;pad.reconnect();pad.sample(true,true);
    assert(!pad.gyroSample().available && !pad.gyroSample().valid);
    gyroPresent=false;connected=true;pad.reconnect();
    const int gyroReadsBeforeNoSensor=gyroReadCalls;
    pad.sample(true,true);
    assert(!pad.gyroSample().available && !pad.gyroSample().enabled &&
           !pad.gyroSample().valid && gyroReadCalls==gyroReadsBeforeNoSensor);
    // Failure enabling a previously discovered sensor stays nonintrusive.
    connected=false;pad.reconnect();gyroPresent=true;gyroEnableError=true;
    connected=true;pad.reconnect();pad.sample(true,true);
    assert(pad.gyroSample().available && !pad.gyroSample().enabled &&
           !pad.gyroSample().valid);
    gyroEnableError=false;pad.sample(true,true);
    assert(pad.gyroSample().enabled && pad.gyroSample().valid);
    // A Steam Input mapping change may alter the exposed sensor in place.
    gyroPresent=false;pad.reconnect();
    assert(!pad.gyroSample().available && !pad.gyroSample().enabled);
    gyroPresent=true;pad.reconnect();
    assert(pad.gyroSample().available);
    pad.sample(true,true);assert(pad.gyroSample().valid);
    // A brief excursion and return within one rendered frame breaks a
    // stationary hold even though the last packet is at the starting point.
    empty();
    one(.5f,.5f);
    for(int i=0;i<4;++i){frame();pad.updateTouchHold(.08);}
    assert(!pad.commandWheelHeld());
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.63f,.5f));
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.5f,.5f));
    pad.sample(true,true);pad.updateTouchHold(.08);
    assert(!pad.commandWheelHeld());
    // A malformed time sample must not disable holds for the remaining contact.
    empty();one(.5f,.5f);
    pad.updateTouchHold(std::numeric_limits<double>::quiet_NaN());
    for(int i=0;i<5;++i){frame();pad.updateTouchHold(.08);}
    assert(pad.commandWheelHeld());
    empty();
    // Long-hold activates the wheel; touching for less time does not.
    fingers[0]={true,.5f,.5f};
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadDown,42,0,.5f,.5f));
    pad.sample(true,true);pad.updateTouchHold(.08);
    assert(!pad.commandWheelStarted() && pad.touchDown());
    for(int i=0;i<4;++i){
        pad.beginFrame();pad.sample(true,true);pad.updateTouchHold(.08);
    }
    assert(pad.commandWheelStarted() && pad.commandWheelHeld());
    pad.beginFrame();
    fingers[0].x=.18f;
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.18f,.5f));
    pad.sample(true,true);
    assert(pad.commandWheelDirection()==3); // left = craft
    fingers[0].down=false;
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,0,.18f,.5f));
    pad.sample(true,true);
    assert(pad.commandWheelReleased() && !pad.commandWheelHeld());
    assert(!pad.touchpadClicked() && pad.swipe()==Swipe::None);
    pad.beginFrame();pad.sample(true,true);
    assert(!pad.commandWheelReleased());
    // A stationary hold must not implicitly choose Inspect (index zero).
    auto openAtCenter=[&](){
        fingers[0]={true,.5f,.5f};
        pad.beginFrame();
        pad.touchEvent(event(platform::ControllerTouchpadDown,42,0,.5f,.5f));
        pad.sample(true,true);pad.updateTouchHold(.08);
        for(int i=0;i<4;++i){
            pad.beginFrame();pad.sample(true,true);pad.updateTouchHold(.08);
        }
        assert(pad.commandWheelHeld() && pad.commandWheelDirection()==-1);
    };
    openAtCenter();
    fingers[0].down=false;
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,0,.5f,.5f));
    pad.sample(true,true);
    assert(pad.commandWheelReleased() && pad.commandWheelDirection()==-1);
    assert(!pad.touchpadClicked());
    // Motion away, back into the dead zone, and release can all arrive
    // between rendered frames. Final selection must be Cancel, not Craft.
    openAtCenter();
    fingers[0].down=false;
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.18f,.5f));
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.5f,.5f));
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,0,.5f,.5f));
    pad.sample(true,true);
    assert(pad.commandWheelReleased() && pad.commandWheelDirection()==-1);
    assert(!pad.touchpadClicked());
    // Additional fingers while a wheel is active cancel rather than
    // rotating the centroid into a potentially destructive action.
    openAtCenter();
    fingers[1]={true,.75f,.5f};
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadDown,42,1,.75f,.5f));
    pad.sample(true,true);
    assert(pad.commandWheelReleased() && !pad.commandWheelHeld());
    assert(pad.commandWheelDirection()==-1 && !pad.touchpadClicked());
    fingers[0].down=fingers[1].down=false;
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,1,.75f,.5f));
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,0,.5f,.5f));
    pad.sample(true,true);
    assert(!pad.touchpadClicked());
    // Some controllers report the last coordinate only on the Lift packet.
    // Returning to the neutral area before lifting must cancel the command.
    openAtCenter();
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.18f,.5f));
    pad.sample(true,true);assert(pad.commandWheelDirection()==3);
    fingers[0].down=false;pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,0,.5f,.5f));
    pad.sample(true,true);
    assert(pad.commandWheelReleased()&&pad.commandWheelDirection()==-1);
    // A malformed packet must explicitly cancel, not strand the held wheel.
    openAtCenter();pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,
                         std::numeric_limits<float>::quiet_NaN(),.5f));
    pad.sample(true,true);
    assert(pad.commandWheelReleased()&&!pad.commandWheelHeld());
    assert(pad.commandWheelDirection()==-1);
    empty();
    // A first finger observed by polling is still counted when an event
    // reports a second finger. That extra contact cancels the wheel.
    fingers[0]={true,.5f,.5f};
    for(int i=0;i<5;++i){frame();pad.updateTouchHold(.08);}
    assert(pad.commandWheelHeld());
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadDown,42,1,.75f,.5f));
    pad.sample(true,true);
    assert(pad.commandWheelReleased()&&pad.commandWheelDirection()==-1);
    empty();
    // Polling errors and a lost touch capability are not release actions.
    openAtCenter();one(.18f,.5f);
    assert(pad.commandWheelDirection()==3);
    touchReadError=true;frame();touchReadError=false;
    assert(pad.commandWheelReleased()&&pad.commandWheelDirection()==-1);
    empty();
    openAtCenter();one(.18f,.5f);
    assert(pad.commandWheelDirection()==3);
    touchSupported=false;frame();touchSupported=true;
    assert(pad.commandWheelReleased()&&pad.commandWheelDirection()==-1);
    empty();
    // Disconnection through either the polled state or a hotplug event
    // must close the existing wheel with a cancelled (not selected) release.
    openAtCenter();one(.18f,.5f);assert(pad.commandWheelDirection()==3);
    connected=false;frame();
    assert(pad.commandWheelReleased()&&!pad.commandWheelHeld()&&pad.commandWheelDirection()==-1);
    frame();assert(!pad.commandWheelReleased());
    connected=true;pad.reconnect();empty();
    openAtCenter();one(.18f,.5f);assert(pad.commandWheelDirection()==3);
    connected=false;pad.reconnect();
    connected=true;pad.reconnect();empty();
    assert(pad.commandWheelReleased()&&!pad.commandWheelHeld()&&pad.commandWheelDirection()==-1);
    frame();assert(!pad.commandWheelReleased());
    // The window can lose and regain focus entirely between samples.
    // An immediate focus-loss notice must still close the held wheel and
    // baseline any new button events, even though sample() sees focus true.
    openAtCenter();one(.18f,.5f);assert(pad.commandWheelDirection()==3);
    pad.beginFrame();pad.suspendInput();tap(42,0);
    pad.sample(true,true);
    assert(pad.commandWheelReleased()&&pad.commandWheelDirection()==-1);
    assert(!pad.commandWheelHeld()&&!pad.pressed(Controller::Jump));
    empty();
    // Hot-remapping an attached controller (e.g. Steam Input) can change
    // what a held physical button reports. Treat the first report as a baseline.
    const auto epochBeforeRemap=pad.connectionRevision();
    buttons[0]=1;assert(pad.mappingChanged(42));frame();
    assert(!pad.pressed(Controller::Jump) && !pad.gameplayHeld(Controller::Jump));
    assert(pad.connectionRevision()==epochBeforeRemap);
    buttons[0]=0;frame();buttons[0]=1;frame();
    assert(pad.pressed(Controller::Jump) && pad.gameplayHeld(Controller::Jump));
    buttons[0]=0;frame();
    pad.beginFrame();tap(42,0);
    assert(!pad.mappingChanged(99)); // a spare device's remap cannot discard input
    frame();assert(pad.gameplayTapped(Controller::Jump));
    openAtCenter();one(.18f,.5f);
    pad.beginFrame();assert(pad.mappingChanged(42));frame();
    assert(pad.commandWheelReleased() && pad.commandWheelDirection()==-1);
    empty();
    // Existing fast swipes remain one-shot and never open the wheel.
    fingers[0]={true,.5f,.8f};
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadDown,42,0,.5f,.8f));
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.5f,.35f));
    fingers[0].down=false;
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,0,.5f,.35f));
    pad.sample(true,true);pad.updateTouchHold(.08);
    assert(pad.swipe()==Swipe::Day && !pad.commandWheelStarted());
    // Coalesced motion: a fast swipe with only Down and Lift reports the
    // gesture from the final position and must not also click.
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadDown,42,0,.5f,.8f));
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,0,.5f,.35f));
    pad.sample(true,true);
    assert(pad.swipe()==Swipe::Day && !pad.touchpadClicked());
    // When a second contact starts in the same frame, the first swipe's
    // output flag must not block that newer finger from choosing a wheel.
    fingers[0]={true,.5f,.5f};
    pad.beginFrame();
    pad.touchEvent(event(platform::ControllerTouchpadDown,42,0,.5f,.8f));
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.5f,.35f));
    pad.touchEvent(event(platform::ControllerTouchpadUp,42,0,.5f,.35f));
    pad.touchEvent(event(platform::ControllerTouchpadDown,42,0,.51f,.5f));
    pad.touchEvent(event(platform::ControllerTouchpadMotion,42,0,.5f,.5f));
    pad.sample(true,true);
    assert(pad.swipe()==Swipe::Day);
    for(int i=0;i<5;++i){frame();pad.updateTouchHold(.08);}
    assert(pad.commandWheelHeld()&&pad.swipe()==Swipe::None);
    empty();
    // Menu contacts never open the gameplay command wheel.
    pad.sample(true,false,true);
    fingers[0]={true,.5f,.5f};
    for(int i=0;i<7;++i){
        pad.beginFrame();pad.sample(true,false,true);pad.updateTouchHold(.08);
    }
    assert(!pad.commandWheelStarted() && !pad.commandWheelHeld());
    fingers[0].down=false;pad.sample(true,false,true);
    // Live mappings replace SDL hard-coded role lookups, including Xbox
    // face buttons and the L2/R2 virtual button thresholds.
    gamepad::Bindings custom;
    assert(custom.assign(0,1)); // B / Circle is now Jump
    assert(custom.assign(14,105)); // Fire trigger now Aim
    pad.useBindings(custom);
    buttons[0]=1;buttons[1]=0;pad.sample(true,true);
    assert(pad.held(Controller::Back) && !pad.held(Controller::Jump));
    buttons[0]=0;buttons[1]=1;pad.sample(true,true);
    assert(pad.held(Controller::Jump) && !pad.held(Controller::Back));
    buttons[1]=0;axes[5]=26000;pad.sample(true,true);
    assert(pad.held(Controller::Aim) && !pad.held(Controller::Fire));
    axes[5]=0;pad.sample(true,false,true);
    // Capture waits until the button that entered remapping is released,
    // then accepts a fresh button edge, never the existing held input.
    buttons[0]=1;pad.sample(true,false,true);
    assert(pad.capturePhysical(true)==-1);
    buttons[0]=0;pad.sample(true,false,true);
    assert(pad.capturePhysical(true)==-1);
    buttons[2]=1;pad.sample(true,false,true);
    assert(pad.capturePhysical(true)==2);
    buttons[2]=0;pad.sample(true,false,true);
    assert(pad.capturePhysical(false)==-1);
    // A two-button chord cannot silently assign the lowest SDL code, and
    // lifting just one button cannot make the other become a new candidate.
    assert(pad.capturePhysical(true)==-1);
    assert(pad.capturePhysical(true)==-1);
    buttons[2]=buttons[3]=1;frame(true,false);
    assert(pad.capturePhysical(true)==-1);
    buttons[2]=0;frame(true,false);
    assert(pad.capturePhysical(true)==-1);
    buttons[2]=1;frame(true,false);
    assert(pad.capturePhysical(true)==-1);
    buttons[2]=buttons[3]=0;frame(true,false);
    assert(pad.capturePhysical(true)==-1);
    buttons[3]=1;frame(true,false);
    assert(pad.capturePhysical(true)==3);
    buttons[3]=0;pad.sample(true,false,true);
    // Reserved Start cannot be captured even after neutral arming.
    assert(pad.capturePhysical(true)==-1);
    pad.sample(true,false,true);
    assert(pad.capturePhysical(true)==-1);
    buttons[6]=buttons[2]=1;pad.sample(true,false,true);
    assert(pad.pressed(Controller::Start)); // the caller will cancel
    assert(pad.capturePhysical(true)==-1); // simultaneous X must not be saved
    buttons[6]=buttons[2]=0;pad.sample(true,false,true);
    assert(pad.capturePhysical(false)==-1);
    // The newly assigned button is still being held on the following
    // frame. A mapping revision must NOT turn it into a second menu Confirm.
    gamepad::Bindings revised;
    pad.useBindings(revised);
    buttons[0]=buttons[1]=0;pad.sample(true,false,true);
    buttons[1]=1;pad.sample(true,false,true);
    assert(pad.pressed(Controller::Back));
    assert(revised.assign(0,1)); // B now maps to Jump / Confirm
    pad.sample(true,false,true);
    assert(pad.held(Controller::Jump) && !pad.pressed(Controller::Jump));
    buttons[1]=0;pad.sample(true,false,true);
    buttons[1]=1;pad.sample(true,false,true);
    assert(pad.pressed(Controller::Jump)); // a genuine new press
    buttons[1]=0;pad.sample(true,false,true);
    // A second pad joining cannot steal actively held inputs from the
    // first pad, even if the new pad has a gyro and the original lacks it.
    gamepad::Bindings stableDefault;pad.useBindings(stableDefault);
    gyroPresent=false;pad.reconnect();
    pad.sample(true,true);
    buttons[0]=1;pad.sample(true,true);assert(pad.gameplayHeld(Controller::Jump));
    const auto activeRevision=pad.connectionRevision();
    spareAttached=true;pad.reconnect();
    pad.sample(true,true);
    assert(pad.gameplayHeld(Controller::Jump));
    assert(!pad.gyroSample().available && pad.connectionRevision()==activeRevision);
    // A polled disconnect has a distinct epoch, and swapping into the
    // fallback creates a second epoch even if both states share one frame.
    connected=false;pad.sample(true,true);
    const auto lostRevision=pad.connectionRevision();
    assert(lostRevision!=activeRevision && !pad.connected());
    pad.sample(true,true);assert(pad.connectionRevision()==lostRevision);
    pad.reconnect();pad.sample(true,true);
    assert(pad.connected() && pad.connectionRevision()!=lostRevision);
    assert(pad.gyroSample().available && !pad.pressed(Controller::Jump));
    assert(!pad.gameplayHeld(Controller::Jump)); // new device inherits no hold
    // New contextual gestures coexist with the previous default binding.
    buttons[0]=0;pad.advancedGestures(true,false,1.);empty();
    fingers[0]={true,.43f,.5f};fingers[1]={true,.57f,.5f};frame();
    fingers[0].x=.24f;fingers[1].x=.76f;frame();
    assert(pad.zoomSteps()>0&&pad.scrubSteps()==0&&pad.swipe()==Swipe::None);
    frame();assert(pad.zoomSteps()==0);
    fingers[0].x=.40f;fingers[1].x=.60f;frame();assert(pad.zoomSteps()<0);
    empty();pad.advancedGestures(true,true,1.);
    const auto mapFrame=[&](){pad.sample(true,false,true);};
    mapFrame();mapFrame();
    fingers[0]={true,.32f,.40f};fingers[1]={true,.52f,.40f};mapFrame();
    fingers[0].x+=.18f;fingers[1].x+=.18f;fingers[0].y+=.12f;fingers[1].y+=.12f;mapFrame();
    const auto [panX,panY]=pad.mapPan();assert(panX>.15f&&panY>.09f&&pad.zoomSteps()==0);
    // Leaving the map while still touching cannot produce a stale scale action.
    pad.advancedGestures(true,false,1.);frame();assert(pad.zoomSteps()==0);
    empty();
    std::cout<<"PASS DualSense snapshots, SDL events, remapped buttons and gyro lifecycle\\n";
}
