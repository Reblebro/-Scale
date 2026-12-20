#include "../src/coastal-shoal.hpp"
#include <cassert>
#include <iostream>

int main(){
    const Vec reef{0,2,0},observer{0,2,-12};
    constexpr std::uint64_t key=62108432;
    const auto dry=[](Vec){return false;};
    // Wet chamber with a solid barrier (and no water at the surface/bottom).
    const auto wet=[](Vec p){
        return p.y>1. && p.y<4. && std::abs(p.x)<5 && std::abs(p.z)<6 &&
            !(p.x>.7&&p.x<1.45&&p.z>-3.&&p.z<3.);
    };
    coastfish::Shoal none;
    coastfish::advance(none,reef,observer,1./60.,key,dry);
    for(const auto& f:none.fish)assert(!f.live);
    coastfish::Shoal s,t;
    for(int i=0;i<180;++i)coastfish::advance(s,reef,observer,1./30.,key,wet);
    for(int i=0;i<720;++i)coastfish::advance(t,reef,observer,1./120.,key,wet);
    assert(s.phaseTick==t.phaseTick&&s.revision==t.revision);
    int count=0,amber=0;
    for(std::size_t i=0;i<s.fish.size();++i){
        const auto& p=s.fish[i];const auto& q=t.fish[i];
        assert(p.live==q.live && p.position==q.position);
        if(p.live){++count;amber+=p.amber;assert(wet(p.position)&&length(p.velocity)<=2.01);}
    }
    assert(count>=14&&amber>=4);
    auto distant=s;
    coastfish::advance(s,reef,{100,2,100},5.,key,wet);
    assert(distant.revision==s.revision);
    // Let a swimmer cross the group. The change must come from the observer
    // condition, not a different clock, seed, or set of initial positions.
    const Vec approaching=s.fish[0].position+Vec{.3,0,0};
    for(int i=0;i<30;++i){
        coastfish::advance(s,reef,approaching,1./30.,key,wet);
        coastfish::advance(distant,reef,observer,1./30.,key,wet);
    }
    assert(length(s.fish[0].position-distant.fish[0].position)>.02);
    coastfish::advance(s,reef,observer,2.,key,dry);
    for(const auto& f:s.fish)assert(!f.live);
    std::cout<<"PASS two shoals, 30/120 Hz equivalence, wet boundaries, swimmer avoidance, and distance budget\n";
}
