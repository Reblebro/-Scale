#include "../src/vr-rig.hpp"
#include <cassert>
#include <iostream>
using namespace scalevr;
int main(){
    TrackingRig rig;Vec head{.31,.12,-.24};
    Pose left{head+Vec{-.032,0,0},{}},right{head+Vec{.032,0,0},{}};
    assert(!rig.snap(.99,head,true));assert(!rig.snap(0,head,true));
    assert(rig.snap(.9,head,true));assert(!rig.snap(.9,head,true));
    assert(length(rig.toWorld({head,{}}).position-head)<1e-9);
    assert(std::abs(length(rig.toWorld(left).position-rig.toWorld(right).position)-.064)<1e-9);
    assert(rotate(rig.toWorld({head,{}}).orientation,{0,0,-1}).x>.49);
    assert(!rig.snap(0,head,false));assert(!rig.snap(-.9,head,true));
    assert(!rig.snap(0,head,true));assert(rig.snap(-.9,head,true));
    assert(std::abs(rig.yaw)<1e-9&&length(rig.origin)<1e-9);
    auto m=model({head,{}});assert(std::abs(m[12]-head.x)<1e-6);
    std::cout<<"PASS neutral-gated 30-degree turns, head pivot, stereo spacing and tracked controller transform\n";
}
