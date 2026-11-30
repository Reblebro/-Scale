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

    static MenuDirection direction(double x,double y,
                                   bool up,bool down,bool left,bool right){
        // The D-pad has priority when the player uses both inputs.
        if(up!=down)return up?MenuDirection::Up:MenuDirection::Down;
        if(left!=right)return left?MenuDirection::Left:MenuDirection::Right;
        if(!std::isfinite(x) || !std::isfinite(y))return MenuDirection::None;
        constexpr double threshold=.55; // processed SDL axes, after dead zone
        const double ax=std::abs(x),ay=std::abs(y);
        if(ax<threshold && ay<threshold)return MenuDirection::None;
        if(ay>=ax)return y<0?MenuDirection::Up:MenuDirection::Down;
        return x<0?MenuDirection::Left:MenuDirection::Right;
    }

public:
    void reset(){
        last=MenuDirection::None;
        untilRepeat=0;
        requireNeutral=true;
    }

    MenuDirection step(double x,double y,bool up,bool down,bool left,bool right,
                       double dt,bool active){
        if(!active || !std::isfinite(dt) || dt<=0 || dt>.2){
            reset();
            return MenuDirection::None;
        }
        const auto current=direction(x,y,up,down,left,right);
        // Entering a menu while still holding a movement direction must not
        // scroll immediately. Wait until all direction inputs are released.
        if(requireNeutral){
            if(current==MenuDirection::None)requireNeutral=false;
            return MenuDirection::None;
        }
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
        if(untilRepeat<=0){
            untilRepeat=.12; // one repeat at most per rendered frame
            return current;
        }
        return MenuDirection::None;
    }
};
} // namespace gamepad
