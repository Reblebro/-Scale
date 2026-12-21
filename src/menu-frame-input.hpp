#pragma once
namespace menu_frame_input {
enum class Action { None, Cancel, Confirm, Cycle, Direction, Gesture };
inline Action select(bool cancel,bool confirm,bool cycle,bool direction,bool gesture){
    if(cancel)return Action::Cancel;
    if(confirm)return Action::Confirm;
    if(cycle)return Action::Cycle;
    if(direction)return Action::Direction;
    if(gesture)return Action::Gesture;
    return Action::None;
}
}
