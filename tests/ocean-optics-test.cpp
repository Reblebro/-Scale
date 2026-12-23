// c++ -std=c++20 -O2 -Wall -Wextra -Werror tests/ocean-optics-test.cpp -o /tmp/ocean-optics
#include "../src/ocean-optics.hpp"
#include "../src/campaign-water-sensory.hpp"
#include <cassert>
#include <iostream>
#include <limits>

int main(){
    using namespace ocean_optics;
    constexpr double inf=std::numeric_limits<double>::infinity();
    assert(seaDepth(24.,22.)==2.&&seaDepth(24.,24.1)==0.&&seaDepth(24.,inf)==0.);
    const auto top=medium(0.,1.),bottom=medium(9.,1.),night=medium(0.,0.);
    assert(top.deep==0.&&bottom.deep==1.&&top.scatter.y>top.scatter.x*5.&&bottom.scatter.z>bottom.scatter.y*3.);
    assert(night.scatter.y<top.scatter.y*.4&&bottom.scatter.y<top.scatter.y*.15);
    for(int k=0;k<400;++k){
        const auto optics=medium(k*.03,1.);
        const auto next=medium((k+1)*.03,1.);
        assert(length(optics.scatter-next.scatter)<.002&&next.deep>=optics.deep);
        const auto near=transmission(optics.extinction,1.),far=transmission(optics.extinction,8.);
        assert((transmission(optics.extinction,0.)==Vec{1,1,1}));
        assert(near.x<near.y&&near.y<near.z&&far.x<near.x&&far.y<near.y&&far.z<near.z);
    }
    const auto mixed=averageExtinction(0.,8.);
    assert(length(averageExtinction(8.,0.)-mixed)<1.e-12);
    assert(mixed.x>top.extinction.x&&mixed.x<bottom.extinction.x);
    assert(mixed.y>top.extinction.y&&mixed.y<bottom.extinction.y);
    assert(length(averageExtinction(2.,2.)-medium(2.,1.).extinction)<1.e-12);
    for(int tier=0;tier<9;++tier){
        const double size=std::ldexp(1.,-2*tier),step=snowSpacing(size);
        const Cell c{-56231,421,13529};
        const auto a=snow(c,size,0.,{.35,0,-.26});
        const auto b=snow(c,size,32.,{.35,0,-.26});
        assert(a.position==b.position&&a.radius==b.radius&&a.radius>=.003*size&&a.radius<=.009*size);
        for(int phase=0;phase<32;++phase){
            const auto p=snow(c,size,phase,{.52,0,-.52}).position/step-c.v();
            assert(p.x>=0.&&p.x<=1.&&p.y>=0.&&p.y<=1.&&p.z>=0.&&p.z<=1.);
        }
        assert(length(a.position-snow(c,size,2.,{.35,0,-.26}).position)>.0001*size);
    }
    campaign_sensory::Audio wet,hull;
    wet.set(true,1.);hull.set(true,1.);hull.hull(.8);
    double energy=0;
    for(int i=0;i<24000;++i){
        const double sound=hull.sample(0.,0.)-wet.sample(0.,0.);
        assert(std::isfinite(sound)&&std::abs(sound)<.045);
        energy+=sound*sound;
    }
    assert(energy>2.);
    hull.hull(0.);
    for(int i=0;i<24000;++i)(void)hull.sample(0.,0.);
    assert(hull.hullGain<1e-5);
    hull.set(false,1.);
    for(int i=0;i<24000;++i)(void)hull.sample(0.,0.);
    assert(hull.sample(.25,1.)==.25);
    std::cout<<"PASS depth and Beer-Lambert channels, nine-scale deterministic marine snow and bounded Scout hull audio\n";
}
