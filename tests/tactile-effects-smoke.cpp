#include "pulse-vfx.hpp"
#include "lantern-art.hpp"
#include <cassert>
#include <iostream>
int main(){
    int probes=0;
    const auto entry=pulsefx::waterEntry([&](double u){++probes;return u>=.29 && u<.61;});
    assert(entry>=.29 && entry<.292 && probes<=19);
    assert(pulsefx::waterEntry([](double){return false;})==-1);
    assert(pulsefx::waterEntry([](double){return true;})==-1);
    const auto close=pulsefx::waterEntry([](double u){return u>=.094 && u<.117;},8./37.5);
    assert(close>=.094 && close<.095);
    for(int i=0;i<1000;++i){
        const auto tilt=lanternart::trailSway(i*.013,{7.4,2.2,9.1});
        assert(std::abs(tilt)<=.0731);
        assert(length(lanternart::swayPoint({},tilt))==0.);
        assert(std::abs(length(lanternart::swayPoint({0,-.4,0},tilt))-.4)<1e-12);
    }
    assert(pulsefx::toolFragments(0)==2 && pulsefx::toolFragments(3)==7);
    assert(pulsefx::waterDrops(0)==0 && pulsefx::waterDrops(3)==6);
    assert(pulsefx::droplet(0,0,1)==Vec{});
    assert(pulsefx::droplet(0,.11,1).y>0);
    std::cout<<"PASS tactile water probe, lean caps, pendulum pivot/length, plume rise\n";
}
