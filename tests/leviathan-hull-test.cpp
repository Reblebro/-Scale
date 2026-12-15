#include "../src/leviathan-hull.hpp"
#include "../src/leviathan-world-step.hpp"
#include "../src/leviathan-flow.hpp"
#include <cassert>
#include <iostream>

using namespace leviathan;
static double drivenPass(bool moving){
    LocalWater water(3.,{-18,-30,-18});
    Swimmer giant(Leviathan,{0,-12,0});
    RockingSub sub;
    sub.body.position={2.,-13.25,9.};
    WaterFlow flow;
    OceanClock clock;
    double peak=0.;
    for(int i=0;i<90;++i)clock.advance(std::chrono::nanoseconds(i%3==2?8333334:8333333),
        [&](auto,double dt){
            giant.step(water,{moving?1.:0.,0},dt);
            sub.step(water,{0,0,-1},.04,dt);
            assert(flow.step(water,dt));
            assert(sub.valid());
            peak=std::max(peak,std::abs(sub.roll));
        });
    assert(clock.ticks()==90);
    return peak;
}
int main(){
    LocalWater still;
    RockingSub idle;
    for(int i=0;i<120;++i)idle.step(still,{0,0,-1},0.);
    assert(idle.roll==0.&&idle.rollRate==0.&&length(idle.body.velocity)<1e-9);

    LocalWater shear;
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x)
        shear.velocity[LocalWater::index(x,y,z)]={0.,x<LocalWater::Side/2?-.85:.85,0.};
    RockingSub rolling;
    const Vec p=rolling.body.momentum()+shear.momentum();
    const double e=rolling.kineticEnergy()+shear.kineticEnergy();
    assert(rolling.exchangeHullDrag(shear,rolling.station(-1),Step));
    assert(rolling.exchangeHullDrag(shear,rolling.station(1),Step));
    assert(rolling.rollRate>0.);
    assert(length(rolling.body.momentum()+shear.momentum()-p)<1e-7);
    assert(rolling.kineticEnergy()+shear.kineticEnergy()<=e+1e-8);
    RockingSub dry;dry.body.position.y=5.;
    assert(!dry.exchangeHullDrag(shear,dry.station(1),Step));

    RockingSub tilted;tilted.roll=.2;
    for(int i=0;i<24;++i)tilted.step(still,{0,0,-1},0.);
    assert(tilted.roll>0&&tilted.roll<.2&&tilted.rollRate<0.);

    const double quiet=drivenPass(false),wake=drivenPass(true);
    assert(wake>quiet+1e-9);
    std::cout<<"PASS neutral hull, wet/dry drag, momentum and energy, keel recovery, and powered sub in a leviathan wake\n";
    std::cout<<"Peak model roll: wake="<<wake*180/Pi<<" degrees, no-wake="<<quiet*180/Pi<<" degrees\n";
}
