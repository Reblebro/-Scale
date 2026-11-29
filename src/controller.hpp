#pragma once

#include "platform.hpp"
#include <algorithm>
#include <array>
#include <cmath>

// SDL2 converts DualSense face buttons into the same logical slots as Xbox.
// Touch-surface gestures are tracked independently from the physical button 20.
class Controller {
    SDL_GameController* pad{};
    std::array<bool,18> previous{},current{};
    enum class Mode { Idle, One, Two, Locked };
    enum class DualMode { Undecided, Scrub };
    Mode mode=Mode::Idle;
    DualMode dualMode=DualMode::Undecided;
    bool blocked=false,suppressClick=false,pendingClick=false,clickEvent=false;
    float originX=0,originY=0;
    int lastStep=0,scrubEvent=0;
public:
    enum Button {
        Jump=0,Back=1,Context=2,Weapon=3,View=4,Start=6,Sprint=7,Crouch=8,
        Grow=9,Shrink=10,DUp=11,DDown=12,DLeft=13,DRight=14,Aim=15,Fire=16,Touchpad=17
    };
    enum class Swipe { None, Day, Night, PreviousMaterial, NextMaterial, Map, Flashlight };
private:
    Swipe gesture=Swipe::None;
    SDL_GameController* open(){
        for(int i=0;i<SDL_NumJoysticks();++i)
            if(SDL_IsGameController(i))if(auto* result=SDL_GameControllerOpen(i))return result;
        return nullptr;
    }
    void resetTouch(bool block){
        mode=Mode::Idle;dualMode=DualMode::Undecided;
        blocked=block;suppressClick=block;pendingClick=false;
        clickEvent=false;gesture=Swipe::None;lastStep=scrubEvent=0;
    }
    void sampleTouch(){
        int contacts=0;
        float x=0,y=0;
        if(SDL_GameControllerGetNumTouchpads(pad)>0){
            const int fingers=std::clamp(SDL_GameControllerGetNumTouchpadFingers(pad,0),0,8);
            for(int i=0;i<fingers;++i){
                Uint8 state=0;
                float fx=0,fy=0,pressure=0;
                if(SDL_GameControllerGetTouchpadFinger(pad,0,i,&state,&fx,&fy,&pressure)==0 && state){
                    x+=fx;y+=fy;++contacts;
                }
            }
        }
        if(contacts==0){
            if(pendingClick && !suppressClick)clickEvent=true;
            if(previous[Touchpad] && !current[Touchpad] && !suppressClick)clickEvent=true;
            mode=Mode::Idle;dualMode=DualMode::Undecided;
            blocked=false;pendingClick=false;lastStep=0;
            // If the physical click is still held after the fingers leave,
            // keep it suppressed until release to prevent a second action.
            suppressClick=suppressClick && current[Touchpad];
            return;
        }
        if(contacts>2){
            mode=Mode::Locked;blocked=suppressClick=true;pendingClick=false;return;
        }
        x/=contacts;y/=contacts;
        if(blocked)return; // All fingers must leave after cancelled/successful gesture.
        if(contacts==1){
            if(mode==Mode::Two){
                mode=Mode::Locked;blocked=suppressClick=true;pendingClick=false;return;
            }
            if(mode==Mode::Idle){mode=Mode::One;originX=x;originY=y;}
            else if(mode==Mode::One){
                const float dx=x-originX,dy=y-originY;
                if(std::abs(dx)>=.28f && std::abs(dx)>std::abs(dy)*1.3f)
                    gesture=dx<0?Swipe::PreviousMaterial:Swipe::NextMaterial;
                else if(std::abs(dy)>=.28f && std::abs(dy)>std::abs(dx)*1.3f)
                    gesture=dy<0?Swipe::Day:Swipe::Night;
                if(gesture!=Swipe::None){
                    mode=Mode::Locked;blocked=suppressClick=true;pendingClick=false;
                }
            }
        }else{
            if(mode!=Mode::Two){
                mode=Mode::Two;dualMode=DualMode::Undecided;
                originX=x;originY=y;lastStep=0;
                suppressClick=true;pendingClick=false;
                return;
            }
            const float dx=x-originX,dy=y-originY;
            if(dualMode==DualMode::Undecided){
                if(std::abs(dy)>=.28f && std::abs(dy)>std::abs(dx)*1.35f){
                    gesture=dy<0?Swipe::Map:Swipe::Flashlight;
                    mode=Mode::Locked;blocked=true;
                }else if(std::abs(dx)>=.10f && std::abs(dx)>std::abs(dy)*1.25f)
                    dualMode=DualMode::Scrub;
            }
            if(dualMode==DualMode::Scrub){
                // A full-width horizontal drag spans 12 hours at 30-minute steps.
                // Negative deltas reverse earlier movement without accumulating drift.
                const int step=std::clamp(int(std::lround(dx*24.0f)),-24,24);
                scrubEvent=step-lastStep;
                lastStep=step;
            }
        }
        if(previous[Touchpad] && !current[Touchpad] && !suppressClick)pendingClick=true;
    }
public:
    Controller(){if(SDL_InitSubSystem(0x2000)==0)pad=open();}
    ~Controller(){if(pad)SDL_GameControllerClose(pad);}
    Controller(const Controller&)=delete;
    Controller& operator=(const Controller&)=delete;
    void reconnect(){
        if(pad && SDL_GameControllerGetAttached(pad))return;
        if(pad)SDL_GameControllerClose(pad);
        pad=open();previous.fill(false);current.fill(false);resetTouch(true);
    }
    double axis(int index) const{
        if(!pad)return 0;
        const double raw=double(SDL_GameControllerGetAxis(pad,index))/32768;
        constexpr double deadZone=.17;
        return std::copysign(std::max(0.0,(std::abs(raw)-deadZone)/(1-deadZone)),raw);
    }
    void sample(bool focused,bool gameplay=false){
        previous=current;current.fill(false);
        gesture=Swipe::None;scrubEvent=0;clickEvent=false;
        if(!pad || !focused){resetTouch(true);return;}
        for(int i=0;i<15;++i)current[i]=SDL_GameControllerGetButton(pad,i)!=0;
        current[Aim]=axis(4)>.28;current[Fire]=axis(5)>.28;
        // SDL_CONTROLLER_BUTTON_TOUCHPAD is physical index 20, action slot 17.
        current[Touchpad]=SDL_GameControllerGetButton(pad,20)!=0;
        if(gameplay)sampleTouch();
        else resetTouch(true);
    }
    bool held(Button button) const{return current[button];}
    bool pressed(Button button) const{return current[button] && !previous[button];}
    Swipe swipe() const{return gesture;}
    int scrubSteps() const{return scrubEvent;}
    bool touchpadClicked() const{return clickEvent;}
    bool hasTouchSurface() const{return pad && SDL_GameControllerGetNumTouchpads(pad)>0;}
};
