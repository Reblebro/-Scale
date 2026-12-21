#pragma once
#include <algorithm>
#include <cmath>
namespace menu_frame_input {
enum class Action { None, Cancel, Confirm, Cycle, Direction, Gesture };
inline int wheelSteps(double& carry,double amount){
    if(!std::isfinite(carry))carry=0.;
    if(!std::isfinite(amount))return 0;
    carry+=std::clamp(amount,-8.,8.);
    const int steps=int(std::trunc(carry));
    carry-=steps;
    return steps;
}
inline Action select(bool cancel,bool confirm,bool cycle,bool direction,bool gesture){
    if(cancel)return Action::Cancel;
    if(confirm)return Action::Confirm;
    if(cycle)return Action::Cycle;
    if(direction)return Action::Direction;
    if(gesture)return Action::Gesture;
    return Action::None;
}
}
