#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-hull-seat.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static std::optional<double> noFloor(Vec){return {};}
static TrackedPalms palms(double z){
    return {TrackedPalm{{-.30,.25,z},{0,0,1},{-.30,.25,z}},
            TrackedPalm{{.30,.25,z},{0,0,1},{.30,.25,z}}};
}
int main(){
    scalevr::LabWorld world(true);
    WaterArea area(world);
    TrackedSwimmer human;PilotedSub hull;HullSeat seat;
    LocalWater hullField{1.5,{-9,-15,-15}};
    scalevr::TrackingRig rig;
    hull.rigid.body.position={0,-1.2,-6.7};
    hull.rigid.orientation={0,std::sin(.1),0,std::cos(.1)};
    hull.rigid.body.velocity={.15,0,-.2};
    hull.rigid.angularMomentum={0,30,0};
    const Vec port{0,0,2.3};
    const Vec initial=hull.rigid.body.position+scalevr::rotate(hull.rigid.orientation,port);
    rig.origin=area.world(initial);
    // Establish actual partial tracking input before boarding.
    auto center=area.world(initial);
    assert(human.frame(area,center,{},palms(-.35),0,true,noFloor)==Vec{});
    assert(human.frame(area,center,{},palms(-.346),4'000'000,true,noFloor)==Vec{});
    assert(human.wet&&human.clock.fractionUnits()>0&&length(human.pendingSweep[0])>0);
    human.swimmer.rigid.body.velocity=hull.rigid.pointVelocity(initial-hull.rigid.body.position);
    SeatTransitionReport transition;
    assert(seat.board(hull,human,rig,port,true,true,transition));
    assert(!human.lastTime&&human.pendingSweep[0]==Vec{}&&human.clock.fractionUnits()==0);
    // The caller carries the human once per accepted hull tick, without
    // also calling the swimmer. This is a kinematic passenger fixture.
    for(int i=0;i<12;++i){
        PilotReport p;assert(hull.step(hullField,{.2},p,Step));
        assert(seat.carry(hull,human,rig,transition));
    }
    const Vec position=human.swimmer.rigid.body.position;
    const Vec velocity=human.swimmer.rigid.body.velocity;
    assert(length(velocity)>.05);
    // Actual finite swimming region, canonical construction occupancy,
    // plus a conservative local hull clearance for this chosen aft port.
    auto clear=[&](Vec p){
        auto relative=inverseRotate(hull.rigid.orientation,p-hull.rigid.body.position);
        return area.immersed(area.world(p),true)&&!swimBlockOverlap(world,area.world(p))&&
               relative.z>hull.halfExtent.z+.30;
    };
    assert(clear(position));
    assert(seat.leave(hull,human,rig,true,true,clear,transition));
    assert(!seat.seated&&human.swimmer.rigid.body.velocity==velocity);
    assert(!human.lastTime&&human.pendingSweep[0]==Vec{}&&human.clock.fractionUnits()==0);
    const Vec worldPosition=area.world(position);
    // Hands moved significantly during the seated period. A first sample
    // after exit MUST seed without interpreting that gap as a stroke.
    auto reacquired=palms(-.05);
    const auto seed=human.frame(area,worldPosition,{},reacquired,150'000'000,true,noFloor);
    assert(seed==Vec{}&&human.swimmer.rigid.body.velocity==velocity&&human.work==0);
    // Compare the first actual resumed tick with the authoritative force
    // and advance kernel at the same pose, with zero measured sweep.
    auto expected=human.swimmer;auto expectedField=human.water;
    TrackedPalms bounded=reacquired;
    for(size_t i=0;i<2;++i)bounded[i]=boundedPalm(*bounded[i],{},i);
    double work=0,wet=0;
    expected.rigid.body.position=area.local(worldPosition);
    assert(trackedPhysicalTick(expected,expectedField,area,bounded,{},work,wet));
    const auto resumed=human.frame(area,worldPosition,{},reacquired,158'333'334,true,noFloor);
    const double velocityError=length(human.swimmer.rigid.body.velocity-expected.rigid.body.velocity);
    const double positionError=length(human.swimmer.rigid.body.position-expected.rigid.body.position);
    assert(human.ticks==1&&human.clock.ticks()==1&&human.work==0&&work==0);
    assert(length(resumed)>.0001&&velocityError<1e-12&&positionError<1e-12);
    assert(human.water.velocity==expectedField.velocity);
    std::cout<<std::setprecision(12)<<"EXIT_TRACK inherited_mps="<<length(velocity)
             <<" seed_m="<<length(seed)<<" resumed_m="<<length(resumed)
             <<" velocity_error_mps="<<velocityError<<" position_error_m="<<positionError
             <<" active_work_J="<<human.work<<std::endl;
    std::cout<<"PASS actual tracked frame after exit; no stale stroke and inherited velocity retained\n";
}
