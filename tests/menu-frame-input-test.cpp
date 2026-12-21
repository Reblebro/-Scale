#include "../src/menu-frame-input.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace menu_frame_input;
    using enum Action;
    assert(select(true,true,true,true,true)==Cancel);
    assert(select(false,true,true,true,true)==Confirm);
    assert(select(false,false,true,true,true)==Cycle);
    assert(select(false,false,false,true,true)==Direction);
    assert(select(false,false,false,false,true)==Gesture);
    assert(select(false,false,false,false,false)==None);
    std::cout<<"PASS menu frame arbitration prevents simultaneous cancel/purchase and duplicate navigation\n";
}
