#pragma once

#include <algorithm>
#include <cmath>

// Shared Xbox and PlayStation menu navigation. The game receives one logical
// directional key at a time, independent of keyboard, mouse, and touch gestures.
namespace gamepad {

enum class MenuDirection { None, Up, Down, Left, Right };

class MenuNavigator {
    MenuDirection last=MenuDirection::None;
    double untilRepeat=0;
    bool requireNeutral=true;
    bool lastWasStick=false;

    MenuDirection direction(double x,double y,
                                   bool up,bool down,bool left,bool right) const{
        // The D-pad has priority when the player uses both inputs.
        if(up!=down)return up?MenuDirection::Up:MenuDirection::Down;
        if(left!=right)return left?MenuDirection::Left:MenuDirection::Right;
        if(!std::isfinite(x) || !std::isfinite(y))return MenuDirection::None;
        constexpr double threshold=.55, release=.49, axisBias=.05;
        const double ax=std::abs(x),ay=std::abs(y);
        const auto vertical=y<0?MenuDirection::Up:MenuDirection::Down;
        const auto horizontal=x<0?MenuDirection::Left:MenuDirection::Right;
        // Retain the current axis through small stick fluctuations near
        // its release threshold or a 45-degree diagonal.
        if(lastWasStick && last==vertical && ay>=release && ay+axisBias>=ax)return vertical;
        if(lastWasStick && last==horizontal && ax>=release && ax+axisBias>=ay)return horizontal;
        if(ax<threshold && ay<threshold)return MenuDirection::None;
        return ay>=ax?vertical:horizontal;
    }

public:
    void reset(){
        last=MenuDirection::None;
        untilRepeat=0;
        requireNeutral=true;
        lastWasStick=false;
    }

    MenuDirection step(double x,double y,bool up,bool down,bool left,bool right,
                       double dt,bool active){
        if(!active || !std::isfinite(dt) || dt<=0 || dt>.2){
            reset();
            return MenuDirection::None;
        }
        // Opposing physical direction roles are ambiguous, not neutral.
        // Do not fall through to the stick or move when just one is released.
        if((up&&down)||(left&&right)){
            reset();
            return MenuDirection::None;
        }
        const auto current=direction(x,y,up,down,left,right);
        // Entering a menu while still holding a movement direction must not
        // scroll immediately. Missing readings don't count as a release.
        if(requireNeutral){
            if(!up&&!down&&!left&&!right&&std::isfinite(x)&&std::isfinite(y)&&
               std::max(std::abs(x),std::abs(y))<.49)
                requireNeutral=false;
            return MenuDirection::None;
        }
        // Only a previously admitted stick direction can use its release
        // threshold. A D-pad step must not turn stick drift into a hold.
        lastWasStick=current!=MenuDirection::None && !(up||down||left||right);
        if(current==MenuDirection::None){
            last=MenuDirection::None;
            untilRepeat=0;
            return MenuDirection::None;
        }
        if(current!=last){
            last=current;
            untilRepeat=.36;
            return current;
        }
        untilRepeat-=dt;
        if(untilRepeat<=1e-12){
            // Carry the frame's overshoot into the next repeat. A slow frame
            // may skip a beat, but never fires a burst or slows every beat.
            constexpr double period=.12;
            untilRepeat=period-std::fmod(std::max(0.,-untilRepeat),period);
            return current;
        }
        return MenuDirection::None;
    }
};
} // namespace gamepad
