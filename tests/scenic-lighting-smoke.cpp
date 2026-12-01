// c++ -std=c++20 -O1 -Isrc tests/scenic-lighting-smoke.cpp -o /tmp/scale-scenic-lighting
// /tmp/scale-scenic-lighting
#include "scenic-lighting.hpp"
#include "daylight.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

int main(){
    using sceniclighting::at;
    const auto dark=at(0,0),bright=at(1,0),golden=at(.5,1);
    assert(dark.ambient>=.16f && dark.ambient<.20f);
    assert(bright.ambient>.80f && bright.ambient<.91f);
    assert(golden.ambient>dark.ambient && golden.ambient<bright.ambient);
    assert(golden.sunlight.r>bright.sunlight.r && golden.sunlight.b<bright.sunlight.b);
    assert(golden.sky.r>at(.5,0).sky.r);
    // Test every part of the 12-minute cycle, including the wrap point.
    for(int i=0;i<=7200;++i){
        const double t=solarcycle::CycleSeconds*i/7200.0;
        const auto solar=solarcycle::at(t);
        const auto palette=at(solar.day,solar.twilight);
        const auto next=solarcycle::at(t+.01);
        const auto after=at(next.day,next.twilight);
        assert(std::abs(palette.sky.r-after.sky.r)<.004);
        assert(std::abs(palette.sky.g-after.sky.g)<.004);
        assert(std::abs(palette.sky.b-after.sky.b)<.004);
        assert(std::abs(palette.ambient-after.ambient)<.004);
        assert(palette.ambient>=.17f && palette.ambient<=.91f);
        assert(palette.sky.r>=0 && palette.sky.r<=1 &&
               palette.sky.g>=0 && palette.sky.g<=1);
    }
    std::cout<<"PASS: smooth warm twilight, readable night and restrained midday light\n";
}
