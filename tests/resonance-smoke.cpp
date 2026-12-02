#include "resonance.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace resonance;
    assert(surface(::Grass)==Surface::Grass && surface(::Leaves)==Surface::Leaves);
    assert(surface(Dirt)==Surface::Earth && surface(Stone)==Surface::Rock);
    assert(surface(Timber)==Surface::Wood && surface(Plank)==Surface::Wood);
    assert(surface(::Water)==Surface::Water && surface(Steel)==Surface::Metal);
    assert(attenuation(0,22)==1 && attenuation(22,22)==0 && attenuation(10,22)>attenuation(15,22));
    CueClock clock{3,17}; double last=-1;int calls=0;
    for(int i=0;i<20000;++i)if(clock.tick(.05,true,17,49)){
        assert(clock.remaining>=17 && clock.remaining<49);
        assert(last!=clock.remaining);last=clock.remaining;++calls;
    }
    assert(calls>15 && calls<60);const double frozen=clock.remaining;
    for(int i=0;i<1000;++i)assert(!clock.tick(.05,false,17,49));
    assert(clock.remaining==frozen);
    for(double scale:{1.,.1,.00001}){
        for(int hz:{30,60,144}){
            Gait gait;int steps=0;const double dt=1./hz;
            for(int i=0;i<hz*10;++i)steps+=gait.advance(scale*2*dt,scale,dt,true,false,false);
            assert(steps>=25 && steps<=28);
            for(int i=0;i<hz;++i)assert(!gait.advance(0,scale,dt,true,false,false));
            for(int i=0;i<hz;++i)assert(!gait.advance(scale,scale,dt,false,false,false));
            assert(!gait.advance(scale*20,scale,dt,true,false,false));
        }
    }
    const auto wet=[](Vec p){return p.y>=0?Sample{::Water,1}:Sample{Stone,1};};
    const auto dry=[](Vec p){return p.y<-.09?Sample{Plank,1}:Sample{Air,0};};
    assert(contactMaterial({0,0,0},1,wet)==::Water);
    assert(contactMaterial({0,0,0},1,dry)==Plank);
    assert(contactMaterial({0,0,0},1,[](Vec){return Sample{};})==Air);
    std::cout<<"PASS: 8 material classes, randomized cooldown, quiet gating, 9 scale/frame-rate combinations, wet/solid/unsupported contacts\n";
}
