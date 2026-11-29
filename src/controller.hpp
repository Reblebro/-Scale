#pragma once

#include "platform.hpp"
#include <algorithm>
#include <array>
#include <cmath>

class Controller {
    SDL_GameController* pad{};
    std::array<bool,21> previous{},current{};
    bool trackingTouch{},touchBlocked{},swipedTouch{},suppressClick{},pendingClick{},clickEvent{};
    float startTouchX{},startTouchY{};
public:
    enum class Swipe { None, Day, Night };
private:
    Swipe swipeEvent=Swipe::None;
    void resetTouch(bool block){
        trackingTouch=false;touchBlocked=block;swipedTouch=false;
        suppressClick=block;pendingClick=clickEvent=false;swipeEvent=Swipe::None;
    }
    void pollTouchpad(){
        int active=0;
        float x=0,y=0;
        if(SDL_GameControllerGetNumTouchpads(pad)>0){
            const int fingers=std::clamp(SDL_GameControllerGetNumTouchpadFingers(pad,0),0,10);
            for(int i=0;i<fingers;i++){
                Uint8 state=0;
                float fx=0,fy=0,pressure=0;
                if(SDL_GameControllerGetTouchpadFinger(pad,0,i,&state,&fx,&fy,&pressure)==0 && state){
                    if(++active==1){x=fx;y=fy;}
                }
            }
        }
        if(active>1){
            // Multi-finger movements are not day/night commands.
            trackingTouch=false;touchBlocked=true;suppressClick=true;pendingClick=false;
        }else if(active==1){
            if(!touchBlocked){
                if(!trackingTouch){
                    trackingTouch=true;swipedTouch=false;startTouchX=x;startTouchY=y;
                }else if(!swipedTouch){
                    const float dx=x-startTouchX,dy=y-startTouchY;
                    // 28% of the pad; reject diagonal travel to prevent accidental changes.
                    if(std::abs(dy)>=0.28f && std::abs(dy)>std::abs(dx)*1.25f){
                        swipeEvent=dy<0?Swipe::Day:Swipe::Night;
                        swipedTouch=true;suppressClick=true;pendingClick=false;
                    }
                }
            }
        }else{
            if(pendingClick && !suppressClick)clickEvent=true;
            trackingTouch=false;touchBlocked=false;swipedTouch=false;pendingClick=false;
        }
        // A click is delivered on release, not on press, so swiping and clicking
        // the pad in one gesture cannot change the time twice.
        if(previous[Touchpad] && !current[Touchpad] && !suppressClick){
            if(active==1)pendingClick=true;
            else if(active==0)clickEvent=true;
        }
        if(active==0 && !current[Touchpad])suppressClick=false;
    }
    SDL_GameController* open(){
        for(int i=0;i<SDL_NumJoysticks();i++)
            if(SDL_IsGameController(i))if(auto* device=SDL_GameControllerOpen(i))return device;
        return nullptr;
    }
public:
    enum Button {
        Jump=0,Back=1,Context=2,Weapon=3,View=4,Start=6,Sprint=7,Crouch=8,
        Grow=9,Shrink=10,DUp=11,DDown=12,DLeft=13,DRight=14,Aim=15,Fire=16,
        Touchpad=20 // SDL_CONTROLLER_BUTTON_TOUCHPAD (PS4/PS5 click; SDL2 2.0.14+)
    };
    Controller(){if(SDL_InitSubSystem(0x2000)==0)pad=open();}
    ~Controller(){if(pad)SDL_GameControllerClose(pad);}
    Controller(const Controller&)=delete;
    Controller& operator=(const Controller&)=delete;
    void reconnect(){
        if(pad && SDL_GameControllerGetAttached(pad))return;
        if(pad)SDL_GameControllerClose(pad);
        pad=open();
        previous.fill(false);current.fill(false);resetTouch(true);
    }
    double axis(int index) const {
        if(!pad)return 0;
        const double raw=double(SDL_GameControllerGetAxis(pad,index))/32768;
        constexpr double deadZone=0.17;
        return std::copysign(std::max(0.0,(std::abs(raw)-deadZone)/(1-deadZone)),raw);
    }
    void sample(bool focused,bool gameplay=false){
        previous=current;
        current.fill(false);
        swipeEvent=Swipe::None;clickEvent=false;
        if(!pad || !focused){resetTouch(true);return;}
        for(int i=0;i<15;i++)current[i]=SDL_GameControllerGetButton(pad,i)!=0;
        // Unsupported gamepads report zero; Xbox mappings stay unchanged.
        current[Touchpad]=SDL_GameControllerGetButton(pad,Touchpad)!=0;
        current[Aim]=axis(4)>0.28;
        current[Fire]=axis(5)>0.28;
        if(gameplay)pollTouchpad();
        else resetTouch(true); // Menu input works, but gestures cannot leak out of menus.
    }
    bool held(Button button) const{return current[button];}
    bool pressed(Button button) const{return current[button] && !previous[button];}
    Swipe swipe() const{return swipeEvent;}
    bool touchpadClicked() const{return clickEvent;}
};
