#pragma once
#include "campaign-current.hpp"
#include <array>
#include <cstddef>

namespace coastfish {
inline constexpr std::size_t Count=20;
inline constexpr double Step=1./30.,ActiveRange=42.;
struct Fish{
    Vec position{},velocity{},heading{1,0,0};
    double phase{},length{};
    bool live{},amber{};
};
struct Shoal{
    std::array<Fish,Count> fish{};
    double elapsed{},pending{};
    unsigned revision{},phaseTick{};
    bool initialized{};
    void reset(){*this={};}
};
inline Vec limit(Vec v,double maximum){
    const auto n=length(v);
    return n>maximum?v*(maximum/n):v;
}
template<class Wet>
bool clear(Vec p,Vec heading,double size,const Wet& wet){
    const Vec side=unit(Vec{-heading.z,0,heading.x});
    // Keep the moving render silhouette out of stone, including the
    // longer tail, its maximum lateral bend, and the upright dorsal fin.
    const Vec tail=p-heading*(size*.67);
    const Vec bend=side*(size*.17);
    return wet(p)&&wet(p+heading*(size*.50))&&
        wet(tail+bend+Vec{0,size*.18,0})&&wet(tail-bend+Vec{0,size*.18,0})&&
        wet(tail+bend-Vec{0,size*.15,0})&&wet(tail-bend-Vec{0,size*.15,0})&&
        wet(p+side*(size*.23)-heading*(size*.14)-Vec{0,size*.12,0})&&
        wet(p-side*(size*.23)-heading*(size*.14)-Vec{0,size*.12,0})&&
        wet(p-heading*(size*.11)+Vec{0,size*.26,0})&&wet(p-Vec{0,size*.205,0});
}
template<class Wet>
bool findHabitat(Shoal& s,std::size_t i,Vec reef,const Wet& wet,const Vec* swimmer=nullptr){
    auto& f=s.fish[i];
    for(int probe=0;probe<9;++probe){
        const double a=f.phase+probe*.73,r=.9+double((i+probe)%6)*.67;
        const Vec at=reef+Vec{std::cos(a)*r,.55-double((i+probe)%4)*.22,std::sin(a)*r};
        const Vec direction{-std::sin(a),0,std::cos(a)};
        if(swimmer&&length(at-*swimmer)<2.8)continue;
        bool occupied=false;
        for(std::size_t j=0;j<Count;++j){
            if(j==i||!s.fish[j].live)continue;
            const Vec d=at-s.fish[j].position;
            const double gap=(f.length+s.fish[j].length)*.5;
            if(dot(d,d)<gap*gap){occupied=true;break;}
        }
        if(occupied||!clear(at,direction,f.length,wet))continue;
        f.position=at;f.heading=direction;f.velocity=direction*.4;f.live=true;
        return true;
    }
    return false;
}
template<class Wet>
void seed(Shoal& s,Vec reef,std::uint64_t key,const Wet& wet){
    s.initialized=true;
    const double phi=double(key&1023)*Pi/512.;
    for(std::size_t i=0;i<Count;++i){
        auto& f=s.fish[i];
        f.amber=i>=12;
        f.length=(f.amber?.47:.26)+double(i%4)*.029;
        f.phase=std::fmod(phi+i*2.39996323,2*Pi);
        findHabitat(s,i,reef,wet);
    }
    ++s.revision;
}
template<class Wet>
bool directWater(Vec from,Vec to,const Wet& wet){
    const Vec along=to-from;
    const double reach=length(along);
    if(!std::isfinite(reach)||reach>4.)return false;
    // Only do the bounded line probes after the alert-radius check. Dry
    // shelves and walls can separate two submerged points at short range.
    const int segments=std::max(1,int(std::ceil(reach/.25)));
    for(int i=1;i<segments;++i)
        if(!wet(from+along*(double(i)/segments)))return false;
    return true;
}
template<class Wet>
void advance(Shoal& s,Vec reef,Vec observer,double dt,std::uint64_t key,const Wet& wet){
    const double distance=length(observer-reef);
    if(!std::isfinite(dt)||dt<=0||!std::isfinite(distance)||distance>ActiveRange)return;
    if(!s.initialized)seed(s,reef,key,wet);
    // A player on dry ground does not spook underwater fish through the shore.
    const Vec* swimmer=wet(observer)?&observer:nullptr;
    s.pending+=std::min(dt,Step*3);
    while(s.pending+1e-12>=Step){
        s.pending=std::max(0.,s.pending-Step);
        s.elapsed=std::fmod(s.elapsed+Step,120.);
        s.phaseTick=(s.phaseTick+1u)%3600u;
        // Find neighbours at the same simulation instant, not after each
        // earlier fish in the array has already moved.
        const auto previous=s.fish;
        bool redraw=false;
        for(std::size_t i=0;i<Count;++i){
            auto& f=s.fish[i];
            if(!f.live){
                // One bounded habitat retry per tick. Partial losses no longer
                // permanently shrink a school after a chunk unload or edit.
                if(s.phaseTick%90u==(i*13u)%90u)
                    redraw|=findHabitat(s,i,reef,wet,swimmer);
                continue;
            }
            redraw=true;
            if(!clear(f.position,f.heading,f.length,wet)){
                f.live=false;f.velocity={};continue;
            }
            const double beat=2.*Pi*s.elapsed/120.;
            const double orbit=beat*(f.amber?2.:4.)+(f.amber?2.5:0.)+f.phase*.27;
            const Vec center=reef+Vec{std::cos(orbit)*(f.amber?3.6:2.6),
                (f.amber?.1:.58)+std::sin(beat*3.+f.phase)*.29,std::sin(orbit)*(f.amber?3.6:2.6)};
            Vec target=center+Vec{std::cos(f.phase),0.,std::sin(f.phase)}*.76;
            Vec flee=f.position-observer;
            flee.y*=.7;
            const double range=length(flee),alert=f.amber?2.1:2.65;
            if(swimmer&&range<alert&&range>.001&&directWater(f.position,*swimmer,wet))
                target+=flee*((alert-range)*1.80/range);
            // Short-range spacing so neighbours fan out rather than stack
            // in the same orbit. This is bounded by the fixed 20-fish budget.
            for(std::size_t j=0;j<Count;++j){
                if(j==i||!previous[j].live)continue;
                const Vec d=f.position-previous[j].position;
                const double r=dot(d,d);
                if(r>.00001&&r<.22)target+=d*(.12*(.22-r)/r);
            }
            Vec want=limit((target-f.position)*1.25,f.amber?1.30:1.65);
            want+=campaign_water::current(f.position,key)*.56;
            const Vec v=limit(f.velocity+(want-f.velocity)*.16,2.);
            bool moved=false;
            const double parity=i%2?1.:-1.;
            for(const Vec choice:{v,Vec{v.z*parity,.10,-v.x*parity},Vec{-v.z*parity,-.10,v.x*parity},v*-.42}){
                if(length(choice)<.001)continue;
                const Vec flat=unit(Vec{choice.x,0,choice.z});
                const Vec direction=length(flat)>.01?flat:f.heading;
                const Vec end=f.position+choice*Step;
                const Vec facing=unit(f.heading*.8+direction*.2);
                const Vec nextHeading=length(facing)>.001?facing:direction;
                if(!wet(f.position+choice*(Step*.5))||!clear(end,nextHeading,f.length,wet))continue;
                f.position=end;f.velocity=choice;f.heading=nextHeading;
                moved=true;break;
            }
            if(!moved)f.velocity={};
        }
        if(redraw)++s.revision;
    }
}
}
