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
    assert(trailSamples(3,2)<=8);
    assert(sparkPasses(3,2)==3);
    assert(fragmentCount(3,2)==14 && fragmentCount(0,0)==4);
    assert(flightTime(2,1)<flightTime(24,1));
    assert(flightTime(24,.5)==flightTime(48,1));
    assert(flightTime(0,1)==.012);
    assert(std::abs(visualPitch({0,1,0})+Pi/2)<1e-12);
    assert(std::abs(visualPitch({0,-1,0})-Pi/2)<1e-12);
    assert(classifySurface(Dirt)==SurfaceKind::Soil);
    assert(classifySurface(Timber)==SurfaceKind::Wood);
    assert(classifySurface(Steel)==SurfaceKind::Metal);
    assert(classifySurface(Quartz)==SurfaceKind::Crystal);
    assert(classifySurface(Stone)==SurfaceKind::Stone);
    assert(impactVisible(Impact::Terrain,.049,.032));
    assert(!impactVisible(Impact::Terrain,.031,.032));
    assert(glow(.048,.040)>0 && glow(.25,.040)==0);
    const Vec surfaceNormal{0,0,-1};
    const Vec start=fragmentOffset(surfaceNormal,19u,2,0,1);
    const Vec flying=fragmentOffset(surfaceNormal,19u,2,.12,1);
    const Vec falling=fragmentOffset(surfaceNormal,19u,2,.27,1);
    assert(flying!=start && falling.y<flying.y);
    assert(fragmentOffset(surfaceNormal,19u,2,.12,1)==flying);
    assert(fragmentSize(.3,.3)==0 && fragmentSize(0,.3)==1);
    const Vec direction=unit({.2,-.4,1.});
    const Vec n=outwardNormal({},direction);
    assert(length(n+direction)<1e-10);
    const Vec edge=outwardNormal({1.,0.,0.},direction);
    assert((edge==Vec{1.,0.,0.}));
    const auto stoneTint=tint(Impact::Terrain);
    const auto metalTint=tint(Impact::Terrain,SurfaceKind::Metal);
    const auto flesh=tint(Impact::Creature);
    assert(stoneTint.r>stoneTint.b && metalTint.r>metalTint.b && flesh.r>flesh.b);
    for(auto kind:{SurfaceKind::Soil,SurfaceKind::Wood,SurfaceKind::Metal,SurfaceKind::Crystal}){
        assert(fragmentOffset(surfaceNormal,19u,2,.12,1,Impact::Terrain,kind)!=flying);
    }
    assert(confirmation(Impact::Creature,.031,.032)==0);
    assert(confirmation(Impact::Creature,.032,.032)==1);
    assert(confirmation(Impact::Witness,.057,.032)>0);
    assert(confirmation(Impact::Witness,.2,.032)==0);
    assert(confirmation(Impact::None,.1,.032)==0);
    assert(confirmation(Impact::Terrain,.1,.032)==0);
    assert(flash(1)==1 && flash(.8)>0 && flash(.7)==0);
    std::cout<<"Pulse VFX: collision type, normal, lifecycle and bounded quality PASS\n";
}
