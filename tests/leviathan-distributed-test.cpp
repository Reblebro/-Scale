#include "../src/leviathan-distributed-drag.hpp"
#include "../src/leviathan-hull.hpp"
#include "../src/leviathan-flow.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;

struct Pass {double roll{},speed{};};
static Pass pass(bool distributed){
    LocalWater water(4.,{-24,-32,-24});
    Swimmer giant(Leviathan,{0,-12,4.});
    giant.body.velocity={0.,0.,-3.};
    RockingSub sub;
    sub.body.position={2.3,-12.8,0.};
    WaterFlow flow;
    Pass out;
    for(int i=0;i<180;++i){
        if(distributed)stepLongSwimmer(giant,water,{.55,0.});
        else giant.step(water,{.55,0.});
        sub.step(water,{0,0,-1},0.);
        assert(flow.step(water));
        out.roll=std::max(out.roll,std::abs(sub.roll));
        out.speed=std::max(out.speed,length(sub.body.velocity));
    }
    return out;
}

int main(){
    LocalWater water(3.,{-18,-30,-18}),pointWater(3.,{-18,-30,-18});
    Swimmer shape(Leviathan,{0,-12,0}),point=shape;
    shape.body.velocity=point.body.velocity={0.,0.,-3.};
    const auto p=shape.body.momentum()+water.momentum();
    const double e=shape.body.energy()+water.kineticEnergy();
    const auto report=distributedHullDrag(shape,shape.body,water,Step);
    dragImpulse(point.body,pointWater,Step);
    assert(report.wetStations==10&&std::abs(report.activeArea-shape.body.area)<1e-10);
    assert(report.impulse.z>0&&shape.body.velocity.z>-3.);
    assert(length(shape.body.momentum()+water.momentum()-p)<1e-7);
    assert(shape.body.energy()+water.kineticEnergy()<e);
    assert(std::abs(report.impulse.z-point.body.mass*(point.body.velocity.z+3.))<.02*report.impulse.z);
    const auto nose=water.sample({0,-12,-14.4});
    const auto pointNose=pointWater.sample({0,-12,-14.4});
    assert(nose&&pointNose&&nose->velocity.z<0&&pointNose->velocity.z==0);
    assert(!distributedHullDrag(shape,shape.body,water,2*Step).wetStations);
    shape.body.position.y=20.;assert(!distributedHullDrag(shape,shape.body,water,Step).wetStations);

    const auto original=pass(false),distributed=pass(true);
    assert(std::isfinite(original.roll)&&std::isfinite(distributed.roll));
    assert(distributed.roll>0&&distributed.speed>0);
    std::cout<<"PASS distributed hull force, same area, monotone drag, momentum conservation, dry/out-of-range guards, and wake response\n";
    std::cout<<"3 m/s pass, center roll="<<original.roll*180/Pi<<" deg, distributed roll="<<distributed.roll*180/Pi<<" deg\n";
    std::cout<<"3 m/s pass, center max sub speed="<<original.speed<<" m/s, distributed max sub speed="<<distributed.speed<<" m/s\n";
}
