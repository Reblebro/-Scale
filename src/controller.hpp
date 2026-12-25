#pragma once

#include "platform.hpp"
#include "gamepad-bindings.hpp"
#include "gyro-controls.hpp"
#include <chrono>
#include <algorithm>
#include <array>
#include <cmath>

// SDL2 converts DualSense face buttons into the same logical slots as Xbox.
// Touch-surface gestures are tracked independently from the physical button 20.
class Controller {
    SDL_GameController* pad{};
    gamepad::Bindings defaults{},*mapping=&defaults;
    std::uint64_t mappingRevision=0,deviceRevision=0;
    bool lastAttached=false;
    std::array<bool,18> previous{},current{},blockedGameplay{};
    // 0..20 = SDL buttons; 21/22 = LT/RT digital threshold crossings.
    std::array<bool,23> rawPrevious{},rawCurrent{};
    std::array<bool,15> tapDown{},tapComplete{};
    std::array<bool,18> transientPressed{};
    bool allowTaps=false;
    bool captureActive=false,captureNeutral=false;
    enum class Mode { Idle, One, Two, Locked };
    enum class DualMode { Undecided, Scrub, Pinch, Pan, ScaleSwipe };
    Mode mode=Mode::Idle;
    DualMode dualMode=DualMode::Undecided;
    bool blocked=false,suppressClick=false,pendingClick=false,clickEvent=false;
    float originX=0,originY=0,originDistance=0,lastPanX=0,lastPanY=0;
    bool advancedTouch=false,mapTouch=false;
    double touchGain=1.;
    int zoomEvent=0;float panEventX=0,panEventY=0;
    int lastStep=0,scrubEvent=0,touchCount=0;
    struct FingerContact {bool active=false;float x=0,y=0;};
    std::array<FingerContact,8> streamedFingers{};
    bool sawTouchEvent=false,sawButtonRelease=false,frameStarted=false;
    bool releaseEventAwaitingPolledState=false,touchClickArmed=false;
    bool pendingDeviceTouchCancel=false;
    bool commandHeld=false,commandStarted=false,commandReleased=false;
    double touchHoldSeconds=0;
    float touchCursorX=.5f,touchCursorY=.5f;
    int commandDirection=0;
    void chooseCommand(float x,float y){
        const float dx=x-originX,dy=originY-y;
        if(std::hypot(dx,dy)<.11f){commandDirection=-1;return;}
        const double angle=std::atan2(double(dy),double(dx));
        commandDirection=(int(std::lround(angle*(3.0/3.141592653589793)))+6)%6;
    }
    enum class Scope { None, Gameplay, Menu };
    Scope scope=Scope::None;
public:
    enum Button {
        Jump=0,Back=1,Context=2,Weapon=3,View=4,Start=6,Sprint=7,Crouch=8,
        Grow=9,Shrink=10,DUp=11,DDown=12,DLeft=13,DRight=14,Aim=15,Fire=16,Touchpad=17
    };
    enum class Swipe { None, Day, Night, PreviousMaterial, NextMaterial, Map, Flashlight };
    // Raw sensor capability only. No gameplay/menu action consumes these rates.
    struct GyroSample {
        bool available=false,enabled=false,valid=false,streaming=false;
        // Angular rates: X=pitch, Y=yaw, Z=roll (radians per second).
        std::array<float,3> radiansPerSecond{};
    };
private:
    Swipe gesture=Swipe::None;
    GyroSample gyroReading{};
    gamepad::GyroStream gyroStream;
    bool hardwareTimestamp=false,receivedGyroEvent=false;
    std::chrono::steady_clock::time_point lastGyroEvent{};
    void clearGyroTrace(){
        gyroStream.reset();receivedGyroEvent=false;gyroReading.streaming=false;
    }
    void disableGyro(){
        if(pad && gyroReading.enabled)
            SDL_GameControllerSetSensorEnabled(pad,platform::SensorGyro,0);
        gyroReading.enabled=gyroReading.valid=false;
        clearGyroTrace();
        gyroReading.radiansPerSecond.fill(0.f);
    }
    void discoverGyro(){
        gyroReading={};clearGyroTrace();
        if(pad && SDL_GameControllerGetAttached(pad))
            gyroReading.available=SDL_GameControllerHasSensor(pad,platform::SensorGyro)!=0;
    }
    void sampleGyro(bool focused){
        if(!pad || !focused || !gyroReading.available ||
           !SDL_GameControllerGetAttached(pad)){
            disableGyro();
            return;
        }
        if(!gyroReading.enabled){
            if(SDL_GameControllerSetSensorEnabled(pad,platform::SensorGyro,1)!=0){
                gyroReading.valid=false;clearGyroTrace();
                gyroReading.radiansPerSecond.fill(0.f);
                return;
            }
            gyroReading.enabled=true;
        }
        float rates[3]{};
        const bool good=SDL_GameControllerGetSensorData(pad,platform::SensorGyro,rates,3)==0 &&
            std::all_of(std::begin(rates),std::end(rates),[](float v){return std::isfinite(v);});
        gyroReading.valid=good;
        if(good)gyroReading.radiansPerSecond={rates[0],rates[1],rates[2]};
        else {gyroReading.radiansPerSecond.fill(0.f);clearGyroTrace();}
        gyroReading.streaming=good && receivedGyroEvent &&
            std::chrono::steady_clock::now()-lastGyroEvent<std::chrono::milliseconds(150);
        if(!gyroReading.streaming && receivedGyroEvent)clearGyroTrace();
    }
    SDL_GameController* open(){
        SDL_GameController* fallback=nullptr;
        for(int i=0;i<SDL_NumJoysticks();++i){
            if(!SDL_IsGameController(i))continue;
            auto* candidate=SDL_GameControllerOpen(i);
            if(!candidate)continue;
            if(SDL_GameControllerHasSensor(candidate,platform::SensorGyro)){
                if(fallback)SDL_GameControllerClose(fallback);
                return candidate;
            }
            if(!fallback)fallback=candidate;
            else SDL_GameControllerClose(candidate);
        }
        return fallback;
    }
    void resetTouch(bool block){
        mode=Mode::Idle;dualMode=DualMode::Undecided;
        blocked=block;suppressClick=block;pendingClick=false;
        clickEvent=false;touchClickArmed=false;gesture=Swipe::None;lastStep=scrubEvent=touchCount=zoomEvent=0;
        panEventX=panEventY=originDistance=lastPanX=lastPanY=0;
        streamedFingers.fill({});
        commandHeld=commandStarted=commandReleased=false;
        touchHoldSeconds=0;commandDirection=-1;
    }
    void scanTouch(int contacts,float x,float y){
        touchCount=contacts;
        if(contacts==0){
            if(commandHeld){
                commandHeld=false;commandReleased=true;
                suppressClick=true;pendingClick=false;
            }
            touchHoldSeconds=0;
            if(pendingClick && !suppressClick)clickEvent=true;
            mode=Mode::Idle;dualMode=DualMode::Undecided;
            blocked=false;pendingClick=false;lastStep=0;
            // Keep click suppression until sample() checks the release edge.
            return;
        }
        // Once the radial wheel is active, any extra contact is an
        // ambiguous gesture. Cancel rather than interpret the centroid as
        // a command, even if all fingers lift in the same rendered frame.
        if(commandHeld && contacts!=1){
            commandHeld=false;commandReleased=true;commandDirection=-1;
            touchHoldSeconds=0;
            mode=Mode::Locked;blocked=suppressClick=true;pendingClick=false;
            return;
        }
        if(contacts>2){
            mode=Mode::Locked;blocked=suppressClick=true;pendingClick=false;return;
        }
        x/=contacts;y/=contacts;
        touchCursorX=x;touchCursorY=y;
        if(commandHeld){chooseCommand(x,y);return;}
        if(blocked)return; // A finished gesture requires a full finger release.
        if(contacts==1){
            if(mode==Mode::Two){
                mode=Mode::Locked;blocked=suppressClick=true;pendingClick=false;return;
            }
            if(mode==Mode::Idle){mode=Mode::One;originX=x;originY=y;}
            else if(mode==Mode::One){
                const float dx=x-originX,dy=y-originY;
                if(std::hypot(dx,dy)>.09f)touchHoldSeconds=0;
                Swipe next=Swipe::None;
                if(std::abs(dx)>=.28f && std::abs(dx)>std::abs(dy)*1.3f)
                    next=dx<0?Swipe::PreviousMaterial:Swipe::NextMaterial;
                else if(std::abs(dy)>=.28f && std::abs(dy)>std::abs(dx)*1.3f)
                    next=dy<0?Swipe::Day:Swipe::Night;
                if(next!=Swipe::None){
                    gesture=next;
                    mode=Mode::Locked;blocked=suppressClick=true;pendingClick=false;
                    touchHoldSeconds=0;
                }
            }
        }else{
            float distance=0.;
            if(advancedTouch){
                std::array<FingerContact,2> pair{};int n=0;
                for(const auto& f:streamedFingers)if(f.active&&n<2)pair[n++]=f;
                if(n==2)distance=std::hypot(pair[0].x-pair[1].x,pair[0].y-pair[1].y);
            }
            if(mode!=Mode::Two){
                mode=Mode::Two;dualMode=DualMode::Undecided;
                originX=x;originY=y;originDistance=distance;lastPanX=x;lastPanY=y;lastStep=0;
                suppressClick=true;pendingClick=false;
                return;
            }
            const float dx=x-originX,dy=y-originY;
            if(advancedTouch){
                const float spread=distance-originDistance;
                if(dualMode==DualMode::Undecided){
                    if(std::abs(spread)>.065f&&std::abs(spread)>std::hypot(dx,dy)*.80f)dualMode=DualMode::Pinch;
                    else if(mapTouch&&std::hypot(dx,dy)>.055f)dualMode=DualMode::Pan;
                    else if(!mapTouch&&std::abs(dy)>.10f&&std::abs(dy)>std::abs(dx)*1.3f)dualMode=DualMode::ScaleSwipe;
                }
                if(dualMode==DualMode::Pinch||dualMode==DualMode::ScaleSwipe){
                    const float offset=dualMode==DualMode::Pinch?spread:-dy;
                    const int step=std::clamp(int(std::lround(offset*9.f*float(touchGain))),-8,8);
                    zoomEvent+=step-lastStep;lastStep=step;return;
                }
                if(dualMode==DualMode::Pan){
                    panEventX+=float(touchGain)*(x-lastPanX);panEventY+=float(touchGain)*(y-lastPanY);
                    lastPanX=x;lastPanY=y;return;
                }
                if(mapTouch)return;
            }
            if(dualMode==DualMode::Undecided){
                if(std::abs(dy)>=.28f && std::abs(dy)>std::abs(dx)*1.35f){
                    gesture=dy<0?Swipe::Map:Swipe::Flashlight;
                    mode=Mode::Locked;blocked=true;
                }else if(std::abs(dx)>=.10f && std::abs(dx)>std::abs(dy)*1.25f)
                    dualMode=DualMode::Scrub;
            }
            if(dualMode==DualMode::Scrub){
                const int step=std::clamp(int(std::lround(dx*24.0f)),-24,24);
                scrubEvent+=step-lastStep; // accumulate every motion packet in frame
                lastStep=step;
            }
        }
    }
    void cancelTouchSequence(){
        const bool cancel=commandHeld||commandReleased;
        resetTouch(true);
        commandReleased=cancel;
    }
    void deliverDeviceTouchCancel(){
        if(!pendingDeviceTouchCancel)return;
        pendingDeviceTouchCancel=false;
        // A device change is never a deliberate release/selection, but
        // the UI still needs a release edge to close its touch-opened wheel.
        resetTouch(true);
        commandReleased=true;
    }
    void sampleTouch(){
        // The snapshot is authoritative on a frame with no touch events.
        // Synchronize the per-finger event cache as well as the centroid.
        streamedFingers.fill({});
        int contacts=0;
        float x=0,y=0;
        if(SDL_GameControllerGetNumTouchpads(pad)>0){
            const int fingers=std::clamp(SDL_GameControllerGetNumTouchpadFingers(pad,0),0,8);
            if(fingers==0 && commandHeld){cancelTouchSequence();return;}
            for(int i=0;i<fingers;++i){
                Uint8 state=0;
                float px=0,py=0,pressure=0;
                if(SDL_GameControllerGetTouchpadFinger(pad,0,i,&state,&px,&py,&pressure)!=0 ||
                   (state && (!std::isfinite(px)||!std::isfinite(py)))){
                    // A missed or malformed read isn't a finger release;
                    // never fire the last selected command on bad input.
                    cancelTouchSequence();
                    return;
                }
                if(state){
                    auto& contact=streamedFingers[std::size_t(i)];
                    contact={true,std::clamp(px,0.f,1.f),std::clamp(py,0.f,1.f)};
                    x+=contact.x;
                    y+=contact.y;
                    ++contacts;
                }
            }
        }else if(commandHeld){cancelTouchSequence();return;}
        scanTouch(contacts,x,y);
    }
    bool ownsEvent(std::int32_t which) const{
        if(!pad || !SDL_GameControllerGetAttached(pad))return false;
        auto* joystick=SDL_GameControllerGetJoystick(pad);
        return joystick && SDL_JoystickInstanceID(joystick)==which;
    }
public:
    Controller(){
        // SDL2's enhanced reports expose motion sensors on Bluetooth PS pads.
        // Default-priority hints still respect a user's environment override.
        SDL_SetHint("SDL_JOYSTICK_HIDAPI_PS4_RUMBLE","1");
        SDL_SetHint("SDL_JOYSTICK_HIDAPI_PS5_RUMBLE","1");
        SDL_version version{};SDL_GetVersion(&version);
        hardwareTimestamp=version.major==2 && version.minor>=26;
        if(SDL_InitSubSystem(0x2000)==0)pad=open();
        lastAttached=connected();
        discoverGyro();
    }
    ~Controller(){disableGyro();if(pad)SDL_GameControllerClose(pad);}
    Controller(const Controller&)=delete;
    Controller& operator=(const Controller&)=delete;
    void useBindings(gamepad::Bindings& active){
        mapping=&active;mappingRevision=active.revision;
        previous.fill(false);current.fill(false);
        blockedGameplay.fill(false);
        rawPrevious.fill(false);rawCurrent.fill(false);
        captureActive=captureNeutral=false;
        scope=Scope::None;
    }
    void reconnect(){
        if(pad && SDL_GameControllerGetAttached(pad)){
            // SDL remap notifications may expose/hide the gyro without a
            // physical disconnect, notably when Steam Input changes profile.
            const bool available=SDL_GameControllerHasSensor(pad,platform::SensorGyro)!=0;
            if(available!=gyroReading.available){
                disableGyro();
                gyroReading.available=available;
            }
            // An unrelated, gyro-capable pad joining must not steal an
            // attached player's controls. Startup/fallback still chooses
            // a gyro-capable pad first when nobody is active.
            return;
        }
        disableGyro();
        if(pad)SDL_GameControllerClose(pad);
        pad=open();
        lastAttached=connected();
        ++deviceRevision;
        discoverGyro();previous.fill(false);current.fill(false);
        rawPrevious.fill(false);rawCurrent.fill(false);
        captureActive=captureNeutral=false;
        blockedGameplay.fill(false);
        pendingDeviceTouchCancel|=commandHeld||commandReleased;
        resetTouch(true);
        // A new controller can connect with a button already held. Treat
        // its first sample as the baseline, never as a new button press.
        scope=Scope::None;
        sawTouchEvent=sawButtonRelease=releaseEventAwaitingPolledState=false;
        tapDown.fill(false);tapComplete.fill(false);transientPressed.fill(false);
        allowTaps=false;
    }
    double axis(int index) const{
        if(!pad || !SDL_GameControllerGetAttached(pad))return 0;
        const double raw=double(SDL_GameControllerGetAxis(pad,index))/32768;
        constexpr double deadZone=.17;
        return std::copysign(std::max(0.0,(std::abs(raw)-deadZone)/(1-deadZone)),raw);
    }
    // Begin before SDL_PollEvent() so even a complete down/move/up in one
    // rendered frame survives as one gesture instead of vanishing on release.
    void beginFrame(){
        tapDown.fill(false);tapComplete.fill(false);transientPressed.fill(false);
        allowTaps=false;
        gyroStream.beginFrame();
        frameStarted=true;gesture=Swipe::None;scrubEvent=zoomEvent=0;panEventX=panEventY=0;clickEvent=false;
        commandStarted=commandReleased=false;
        sawTouchEvent=false;sawButtonRelease=false;
    }
    void sensorEvent(const SDL_ControllerSensorEvent& event){
        if(!gyroReading.enabled || event.sensor!=platform::SensorGyro || !ownsEvent(event.which))return;
        if(gyroStream.push({event.data[0],event.data[1],event.data[2]},event.timestamp,
                          hardwareTimestamp?event.timestamp_us:0)){
            receivedGyroEvent=true;lastGyroEvent=std::chrono::steady_clock::now();
        }else clearGyroTrace();
    }
    void suspendGyro(){disableGyro();}
    // Invoke on the focus event itself. Polling can see focus already
    // restored when loss and regain both occur before the next sample.
    void suspendInput(){
        suspendGyro();
        pendingDeviceTouchCancel|=commandHeld||commandReleased;
        resetTouch(true);
        scope=Scope::None;
        previous.fill(false);current.fill(false);blockedGameplay.fill(false);
        rawPrevious.fill(false);rawCurrent.fill(false);
        tapDown.fill(false);tapComplete.fill(false);transientPressed.fill(false);
        captureActive=captureNeutral=allowTaps=false;
        sawTouchEvent=sawButtonRelease=releaseEventAwaitingPolledState=false;
    }
    bool mappingChanged(std::int32_t which){
        if(!ownsEvent(which))return false;
        suspendInput();
        discoverGyro();
        return true;
    }
    const gamepad::GyroStream& gyroTrace() const{return gyroStream;}
    void touchEvent(const SDL_ControllerTouchpadEvent& event){
        if(!ownsEvent(event.which) || event.touchpad!=0 ||
           event.finger<0 || event.finger>=int(streamedFingers.size()))return;
        sawTouchEvent=true;
        if(!std::isfinite(event.x) || !std::isfinite(event.y)){
            cancelTouchSequence();
            return;
        }
        auto& contact=streamedFingers[std::size_t(event.finger)];
        const bool lifted=event.type==platform::ControllerTouchpadUp;
        const float xPos=std::clamp(event.x,0.f,1.f),yPos=std::clamp(event.y,0.f,1.f);
        contact.x=xPos;
        contact.y=yPos;
        const auto scanStream=[&](){
            int count=0;float x=0,y=0;
            for(const auto& finger:streamedFingers)if(finger.active){
                ++count;x+=finger.x;y+=finger.y;
            }
            scanTouch(count,x,y);
        };
        // A driver's Lift packet can hold the only final coordinate.
        // Apply it before dropping the contact, for both a quick swipe
        // and the selected command on a held wheel.
        if(lifted && contact.active)scanStream();
        contact.active=!lifted;
        scanStream();
    }
    bool quickDigitalTap(int physical) const{
        return allowTaps && physical>=0 && physical<int(tapDown.size()) &&
            tapComplete[physical] && !tapDown[physical] &&
            !rawPrevious[physical] && !rawCurrent[physical];
    }
    void buttonEvent(const SDL_ControllerButtonEvent& event){
        if(!ownsEvent(event.which))return;
        if(event.button<tapDown.size()){
            // Preserve a real press+release that fits entirely between
            // snapshots. A lone delayed release cannot synthesize a tap.
            if(event.type==platform::ControllerButtonDown)tapDown[event.button]=true;
            else if(event.type==platform::ControllerButtonUp && tapDown[event.button]){
                tapComplete[event.button]=true;
                tapDown[event.button]=false;
            }
        }
        if(event.button==20){
            if(event.type==platform::ControllerButtonDown)touchClickArmed=true;
            if(event.type==platform::ControllerButtonUp){
                // A release seen after hotplug/focus or duplicate delivery
                // cannot confirm a menu unless we've seen its press.
                if((touchClickArmed||current[Touchpad]) && !releaseEventAwaitingPolledState){
                    sawButtonRelease=true;
                    // SDL may update its polled button on the next frame.
                    releaseEventAwaitingPolledState=true;
                }
                touchClickArmed=false;
            }
        }
    }
    void sample(bool focused,bool gameplay=false,bool menus=false){
        if(!frameStarted)beginFrame(); // Keep standalone tests and callers safe.
        frameStarted=false;
        previous=current;current.fill(false);
        rawPrevious=rawCurrent;rawCurrent.fill(false);
        // Poll capability and health; only timestamped sensor events drive aiming.
        sampleGyro(focused);
        const bool attached=connected();
        if(attached!=lastAttached){
            lastAttached=attached;
            ++deviceRevision;
        }
        if(!focused || !attached){
            cancelTouchSequence();
            deliverDeviceTouchCancel();
            scope=Scope::None;
            releaseEventAwaitingPolledState=false;return;}
        for(int i=0;i<15;++i)rawCurrent[i]=SDL_GameControllerGetButton(pad,i)!=0;
        rawCurrent[20]=SDL_GameControllerGetButton(pad,20)!=0;
        // Two thresholds prevent noisy trigger values from generating
        // multiple digital presses when resting near the actuation point.
        rawCurrent[21]=axis(4)>(rawPrevious[21]?.23:.28);
        rawCurrent[22]=axis(5)>(rawPrevious[22]?.23:.28);
        // Game actions read logical roles, not hard-coded physical buttons.
        // Start and touchpad click remain dedicated recovery/gesture inputs.
        for(const auto& action:gamepad::actions){
            const int code=mapping->physical(action.role);
            const int raw=code==gamepad::TriggerLeft?21:
                          code==gamepad::TriggerRight?22:code;
            current[action.role]=raw>=0 && raw<int(rawCurrent.size()) &&
                                 rawCurrent[raw];
        }
        const bool remapped=mappingRevision!=mapping->revision;
        if(remapped){
            // The button just used for rebinding remains physically down.
            // Re-baseline the logical roles so it is not interpreted as
            // a new menu confirmation, weapon action or gameplay press.
            mappingRevision=mapping->revision;
            previous=current;
            for(std::size_t i=0;i<current.size();++i)
                if(current[i])blockedGameplay[i]=true;
        }
        const Scope next=gameplay?Scope::Gameplay:menus?Scope::Menu:Scope::None;
        const bool entered=next!=scope;
        if(entered){
            resetTouch(true);
            scope=next;
            // Focus restoration and gameplay/menu transitions must not
            // synthesize a fresh press from buttons already held.
            previous=current;
            // Buttons consumed by a menu (especially A/Cross to resume)
            // may still be physically held when gameplay resumes. Ignore
            // those held actions until their next full release.
            for(std::size_t i=0;i<current.size();++i)
                blockedGameplay[i]=next==Scope::Gameplay && current[i];
        }
        for(std::size_t i=0;i<current.size();++i)
            if(!current[i])blockedGameplay[i]=false;
        if(scope==Scope::None){resetTouch(true);deliverDeviceTouchCancel();return;}
        allowTaps=!remapped && !entered;
        if(allowTaps)for(const auto& action:gamepad::actions)
            transientPressed[action.role]=quickDigitalTap(mapping->physical(action.role));
        if(!sawTouchEvent)sampleTouch(); // Snapshot fallback for SDL backends without events.
        const bool released=sawButtonRelease ||
            (previous[Touchpad] && !current[Touchpad] && !releaseEventAwaitingPolledState);
        if(released){
            touchClickArmed=false;
            if(!suppressClick){
                if(touchCount==0)clickEvent=true;
                else pendingClick=true;
            }
        }
        if(touchCount==0 && !current[Touchpad])suppressClick=false;
        if(!current[Touchpad])releaseEventAwaitingPolledState=false;
        deliverDeviceTouchCancel();
    }
    // Capture arms only after all buttons/triggers have been released.
    // Pressing A to begin capture cannot bind A by accident.
    int capturePhysical(bool active){
        if(!active || !connected()){
            captureActive=captureNeutral=false;
            return -1;
        }
        if(!captureActive){
            captureActive=true;captureNeutral=false;
            return -1;
        }
        // Start/Options is the hardwired capture cancel. In the same frame,
        // the caller reads capture before routing Start, so never return
        // another button from a chord with the cancel button.
        if(rawCurrent[Start] || quickDigitalTap(Start)){
            captureNeutral=false;
            return -1;
        }
        int heldCount=0, candidate=-1;
        for(int code=0;code<int(rawCurrent.size());++code){
            const int physical=code==21?gamepad::TriggerLeft:
                               code==22?gamepad::TriggerRight:code;
            if(!gamepad::validPhysical(physical)||
               !(rawCurrent[code]||quickDigitalTap(code)))continue;
            ++heldCount;
            if(!rawPrevious[code])candidate=physical;
        }
        if(heldCount>1){
            captureNeutral=false; // don't make the lowest SDL code win a chord
            return -1;
        }
        if(!captureNeutral){
            if(heldCount==0)captureNeutral=true;
            return -1;
        }
        if(candidate!=-1)captureActive=captureNeutral=false;
        return candidate;
    }
    bool held(Button button) const{return current[button];}
    bool gameplayHeld(Button button) const{
        return scope==Scope::Gameplay && current[button] && !blockedGameplay[button];
    }
    bool gameplayTapped(Button button) const{
        return scope==Scope::Gameplay && transientPressed[button];
    }
    bool pressed(Button button) const{
        return transientPressed[button] || (current[button] && !previous[button]);
    }
    bool timeTogglePressed() const{
        // Both members must pass the same resume/remap gate as movement.
        return gameplayHeld(Sprint) && gameplayHeld(Crouch) &&
            (pressed(Sprint) || pressed(Crouch));
    }
    void advancedGestures(bool enabled,bool mapContext,double gain){
        if(advancedTouch!=enabled||mapTouch!=mapContext){
            resetTouch(true);advancedTouch=enabled;mapTouch=mapContext;
        }
        touchGain=std::isfinite(gain)?std::clamp(gain,.5,2.):1.;
    }
    int zoomSteps() const{return zoomEvent;}
    std::pair<float,float> mapPan() const{return {panEventX,panEventY};}
    Swipe swipe() const{return gesture;}
    int scrubSteps() const{return scrubEvent;}
    bool touchpadClicked() const{return clickEvent;}
    bool touchpadVoiceHeld() const{return scope==Scope::Gameplay&&rawCurrent[20];}
    bool connected() const{return pad && SDL_GameControllerGetAttached(pad);}
    std::uint64_t connectionRevision() const{return deviceRevision;}
    bool hasTouchSurface() const{return connected() &&
        SDL_GameControllerGetNumTouchpads(pad)>0;}
    // Long hold takes priority only after a stationary finger has remained
    // for 380 ms. Fast swipes still retain all their original bindings.
    void updateTouchHold(double seconds){
        if(scope!=Scope::Gameplay || touchCount!=1 || mode!=Mode::One ||
           blocked || commandHeld){if(!commandHeld)touchHoldSeconds=0;return;}
        if(std::hypot(touchCursorX-originX,touchCursorY-originY)>.09f){
            touchHoldSeconds=0;return;
        }
        if(std::isfinite(seconds))touchHoldSeconds+=std::clamp(seconds,0.0,.10);
        if(touchHoldSeconds>=.38){
            commandHeld=commandStarted=true;
            suppressClick=true;pendingClick=false;
            commandDirection=-1; // A stationary hold is not a selection.
        }
    }
    bool commandWheelHeld() const{return commandHeld;}
    bool commandWheelStarted() const{return commandStarted;}
    bool commandWheelReleased() const{return commandReleased;}
    int commandWheelDirection() const{return commandDirection;}
    bool touchDown() const{return touchCount>0;}
    float touchX() const{return touchCursorX;}
    float touchY() const{return touchCursorY;}
    const GyroSample& gyroSample() const{return gyroReading;}
};
