// Compile with src/world.cpp and -ffunction-sections -fdata-sections
// -Wl,--gc-sections on Linux; no game window, save, or renderer required.
#include "../src/goblin-grounding.hpp"
#include "../src/settlement.hpp"
#include <cassert>
#include <iostream>
int main(){
    constexpr double c=settlement::Fortress::cell, size=settlement::GuardScale*c;
    World world([](Cell){return Air;});
    const Cell base={4*subdivisions(FineDepth),48*subdivisions(FineDepth),4*subdivisions(FineDepth)};
    auto voxel=[&](int x,int y,int z){world.apply({FineDepth,base+Cell{x,y,z},Stone,{},true},false);};
    auto overlap=[&](Vec p){return world.overlaps(p,size,1.44);};
    auto supported=[&](Vec p){
        return goblingrounding::reachedFloor(-.42*c,world.sweep(p,size,1,-.42*c,1.44),c);
    };
    auto ready=[](Vec){return true;};
    const Vec initial=(Vec{double(base.x),double(base.y),double(base.z)}+Vec{.5,1.001,.5})*c;
    voxel(0,0,0);voxel(0,0,1);voxel(0,0,2);
    assert(!overlap(initial) && supported(initial));
    // A live edit fills the old ankle/body column. The stone roof prevents a
    // vertical recovery, while the first horizontally free tile is a ledge.
    for(int y=1;y<=4;++y)voxel(0,y,0);
    assert(overlap(initial));
    for(double dy:{.12,.25,.45,.75,1.1})assert(overlap(initial+Vec{0,dy*c,0}));
    assert(!overlap(initial+Vec{1.5*c,0,0}) && !supported(initial+Vec{1.5*c,0,0}));
    auto feet=initial;
    assert(goblingrounding::unstick(feet,c,ready,overlap,supported));
    assert(feet==initial+Vec(0,0,1.5*c));
    assert(!overlap(feet) && supported(feet));
    feet=initial;
    assert(!goblingrounding::unstick(feet,c,[&](Vec p){return p.z==initial.z;},overlap,supported));
    assert(feet==initial);
    // Real world sweeps at a fine-tier support detect contact before the
    // old absolute threshold would allow the fall clock to ramp up.
    const Vec resting=feet+Vec{0,0,1.5*c};
    Vec onFloor=resting;
    onFloor.y+=world.sweep(onFloor,size,1,-.1*c,1.44);
    const double step=-18.*c/(120.*120.);
    const double down=world.sweep(onFloor,size,1,step,1.44);
    assert(!(down>step+1e-7));
    assert(goblingrounding::reachedFloor(step,down,c));
    std::cout<<"PASS: real fine-voxel chest-height obstruction, supported recovery, unloaded neighbors, 120Hz floor contact\n";
}
