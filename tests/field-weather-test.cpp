#include "field-weather.hpp"
#include "scenic-lighting.hpp"
#include <cassert>
#include <iostream>

int main(){
    using namespace fieldweather;
    constexpr std::uint64_t seed=62108432;
    double damp=0.,clear=1.,lowWind=2.,highWind=0.;
    for(int i=-1200;i<1200;++i){
        const auto a=at(seed,i),b=at(seed,i+Period),tiny=at(seed,i+1e-3);
        assert(a.active && a.overcast>=0 && a.overcast<=1);
        assert(a.moisture>=.29 && a.moisture<.95 && a.wind>=.64 && a.wind<=1.36);
        assert(std::abs(a.overcast-b.overcast)<1e-10 && std::abs(a.shift-b.shift)<1e-10);
        const double derivative=1.+(tiny.shift-a.shift)*1000.;
        assert(std::abs(derivative-a.wind)<6e-6);
        assert(std::abs(tiny.overcast-a.overcast)<2e-5);
        assert(std::abs(length(a.direction)-1.)<1e-12);
        damp=std::max(damp,a.overcast);clear=std::min(clear,a.overcast);
        lowWind=std::min(lowWind,a.wind);highWind=std::max(highWind,a.wind);
    }
    const auto climate=at(seed,52);
    const auto dawn=solarcycle::at(720.*6.75/24.);
    const auto dusk=solarcycle::at(720.*17.25/24.);
    const auto noon=solarcycle::at(360.);
    assert(clear<.14 && damp>.86 && highWind-lowWind>.45);
    assert(mist(climate,dawn.day,dawn.sun)>mist(climate,noon.day,noon.sun));
    assert(mist(climate,dawn.day,dawn.sun)>mist(climate,dusk.day,dusk.sun));
    assert(mist({},dawn.day,dawn.sun)==0.);
    assert(at(seed,55).overcast!=at(seed+4,55).overcast);
    const auto neutral=sceniclighting::at(.8,.23);
    const auto clouded=sceniclighting::clouded(neutral,at(seed,40),.8);
    assert(clouded.ambient<=neutral.ambient);
    assert(sceniclighting::clouded(neutral,{},.8).ambient==neutral.ambient);
    std::cout<<"PASS 2400 weather samples: wrap, bounded/positive wind phase, dawn fog, seeded transitions\n";
}
