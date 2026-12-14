#include "../src/vr-rig.hpp"
#include <cassert>
#include <iostream>
#include <limits>

using namespace scalevr;
using namespace std::chrono_literals;
static SnapTurnInput::Time at(int ms){return SnapTurnInput::Time{}+1ms*ms;}

int main(){
    TrackingRig rig;Vec head{.31,.12,-.24};
    Pose left{head+Vec{-.032,0,0},{}},right{head+Vec{.032,0,0},{}};
    using Hands=TrackingRig::Hands;
    const Hands both{left,right},leftOnly{left,std::nullopt};
    auto update=[&](int ms,double x,double y,const Hands& poses,bool active=true){
        return rig.turnAndLocateHands(x,y,head,active,poses,at(ms));
    };
    // Held on entry, including a hard stuck stick, cannot cause a turn.
    for(int ms=0;ms<=250;ms+=10)update(ms,.99,0,both);
    assert(rig.yaw==0&&!rig.turnInput.armed);
    // A worn center (40% horizontal with vertical noise) can still rearm.
    for(int ms=260;ms<=400;ms+=10)update(ms,.38+(ms%20?.02:-.02),.08,both);
    assert(rig.turnInput.armed&&rig.yaw==0);
    update(410,.99,.01,both);update(420,.38,.08,both); // short spike
    for(int ms=430;ms<=500;ms+=10)update(ms,.92,.94,both); // diagonal
    for(int ms=510;ms<=570;ms+=10)update(ms,.74,0,both); // no full push
    assert(rig.yaw==0);
    for(int ms=580;ms<=630;ms+=10)update(ms,.92,.10,both);
    assert(rig.yaw==0);
    auto hands=update(640,.92,.10,both);
    assert(std::abs(rig.yaw+Pi/6)<1e-9&&hands[0]&&hands[1]);
    assert(length(rig.toWorld({head,{}}).position-head)<1e-9);
    assert(std::abs(length(hands[0]->position-hands[1]->position)-.064)<1e-9);
    assert(length(hands[1]->position-rig.toWorld(right).position)<1e-9);
    assert(rotate(hands[0]->orientation,{0,0,-1}).x>.49);
    for(int ms=650;ms<=850;ms+=10)update(ms,.92,.10,both);
    assert(std::abs(rig.yaw+Pi/6)<1e-9); // no repeat when held
    // Losing tracking partway through a lean discards the pending turn.
    for(int ms=860;ms<=970;ms+=10)update(ms,.38,.03,both);
    update(980,-.99,0,both);
    hands=update(1020,-.99,0,leftOnly);
    assert(!rig.turnInput.armed&&hands[0]&&!hands[1]);
    for(int ms=1030;ms<=1130;ms+=10)update(ms,-.99,0,both);
    assert(std::abs(rig.yaw+Pi/6)<1e-9);
    for(int ms=1140;ms<=1250;ms+=10)update(ms,-.38,.03,both);
    for(int ms=1260;ms<=1320;ms+=10)update(ms,-.97,0,both);
    assert(std::abs(rig.yaw)<1e-9&&length(rig.origin)<1e-9);
    hands=update(1330,0,0,both,false); // inactive stick still shows hands
    assert(!rig.turnInput.armed&&hands[1]);
    const auto m=model({head,{}});assert(std::abs(m[12]-head.x)<1e-6);

    SnapTurnInput gate;
    gate.update(0,0,true,at(0));gate.update(0,0,true,at(50));gate.update(0,0,true,at(100));
    assert(gate.armed&&!gate.update(.99,0,true,at(110)));
    assert(!gate.update(.99,0,true,at(320))&&!gate.armed); // stalled frame
    assert(!gate.update(0,std::numeric_limits<double>::quiet_NaN(),true,at(330)));
    assert(!gate.update(.99,0,true,at(340))&&!gate.armed);
    gate.update(0,0,true,at(350));gate.update(0,0,true,at(400));gate.update(0,0,true,at(450));
    assert(!gate.update(.99,0,true,at(460)));assert(!gate.update(-.99,0,true,at(509)));
    assert(!gate.update(-.99,0,true,at(512))&&gate.update(-.99,0,true,at(570))==-1);
    std::cout<<"PASS drifted center, spike rejection, diagonal rejection, stable turns, no repeat, tracking reacquisition and preserved head pivot\n";
}
