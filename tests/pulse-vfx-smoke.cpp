#include "pulse-vfx.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

int main(){
    using namespace pulsefx;
    assert(travel(-1)==0 && travel(0)==0);
    assert(travel(Flight)==1 && travel(Flight*10)==1);
    assert(!impactVisible(Impact::None,Flight+.1));
    assert(!impactVisible(Impact::Terrain,Flight-.001));
    assert(impactVisible(Impact::Creature,Flight+.02));
    assert(impactVisible(Impact::Witness,MarkEnd-.01));
    assert(!impactVisible(Impact::Terrain,MarkEnd));
    assert(glow(Flight+.01)>0 && glow(.21)==0);
    assert(trailSamples(3,2)>trailSamples(2,1));
    assert(trailSamples(2,1)>trailSamples(1,0));
    assert(trailSamples(3,2)<=16);
    assert(sparkPasses(3,2)==3);
    const Vec direction=unit({.2,-.4,1.});
    const Vec n=outwardNormal({},direction);
    assert(length(n+direction)<1e-10);
    const Vec edge=outwardNormal({1.,0.,0.},direction);
    assert((edge==Vec{1.,0.,0.}));
    const auto cold=tint(Impact::Terrain), flesh=tint(Impact::Creature);
    assert(cold.b>cold.r && flesh.r>flesh.b);
    std::cout<<"Pulse VFX: collision type, normal, lifecycle and bounded quality PASS\n";
}
