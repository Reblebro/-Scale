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
    TrackingRig recovered;
    using Hands=TrackingRig::Hands;
    const Hands both{left,right},leftOnly{left,std::nullopt};
    auto hands=recovered.turnAndLocateHands(0,head,true,both);
    assert(recovered.turnArmed&&hands[0]&&hands[1]);
    hands=recovered.turnAndLocateHands(.95,head,true,leftOnly);
    assert(!recovered.turnArmed&&recovered.yaw==0&&hands[0]&&!hands[1]);
    recovered.turnAndLocateHands(0,head,true,leftOnly);
    assert(!recovered.turnArmed);
    recovered.turnAndLocateHands(.95,head,true,both);
    assert(!recovered.turnArmed&&recovered.yaw==0);
    recovered.turnAndLocateHands(0,head,true,both);
    hands=recovered.turnAndLocateHands(.95,head,true,both);
    assert(std::abs(recovered.yaw+Pi/6)<1e-9&&length(recovered.toWorld({head,{}}).position-head)<1e-9);
    assert(hands[0]&&hands[1]&&length(hands[1]->position-recovered.toWorld(right).position)<1e-9);
    assert(rotate(hands[0]->orientation,{0,0,-1}).x>.49);
    recovered.turnAndLocateHands(0,head,true,both);
    hands=recovered.turnAndLocateHands(-.95,head,false,both);
    assert(!recovered.turnArmed&&hands[1]&&std::abs(recovered.yaw+Pi/6)<1e-9);
    std::cout<<"PASS neutral-gated 30-degree turns, head pivot, stereo spacing, tracked controller transform and safe tracking reacquisition\n";
}
