#pragma once
#include "campaign-current.hpp"
#include <array>
#include <cstddef>

namespace coastfish {
inline constexpr std::size_t Count=20;
inline constexpr double Step=1./30.,ActiveRange=42.;
struct Wake {Vec hull{},velocity{};};
struct Fish{
    Vec position{},velocity{},heading{1,0,0},escape{};
    double phase{},length{},alarm{},tailPhase{};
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
        f.alarm=0.;f.escape={};f.tailPhase=f.phase;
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
bool directWater(Vec from,Vec to,const Wet& wet,double limit=4.){
    const Vec along=to-from;
    const double reach=length(along);
    if(!std::isfinite(reach)||reach>limit)return false;
    // Only do the bounded line probes after the alert-radius check. Dry
    // shelves and walls can separate two submerged points at short range.
    const int segments=std::max(1,int(std::ceil(reach/.25)));
    for(int i=1;i<segments;++i)
        if(!wet(from+along*(double(i)/segments)))return false;
    return true;
}
// Pressure is stronger behind a moving hull than on its quiet flank.
inline double wakeStrength(Vec position,Vec hull,Vec velocity){
    if(!campaign_water::finite(position)||!campaign_water::finite(hull)||
       !campaign_water::finite(velocity))return 0.;
    const double speed=std::hypot(velocity.x,velocity.z);
    if(!std::isfinite(speed)||speed<=.75)return 0.;
    const Vec along{velocity.x/speed,0,velocity.z/speed};
    const Vec d=position-hull;
    const double stern=-dot(d,along),lateral=length(d+along*stern);
    const double power=std::clamp((speed-.75)/2.,0.,1.);
    const double radius=2.5;
    const double bow=.70*std::max(0.,1.-length(d)/radius);
    const double spill=1.0+.36*stern;
    const double trail=stern<=0.||stern>=5.6?0.:
        std::max(0.,1.-lateral/spill)*std::min(1.,(5.6-stern)/1.4)*
        std::min(1.,stern/1.25);
    return power*std::max(bow,trail);
}
template<class Wet>
void advance(Shoal& s,Vec reef,Vec observer,double dt,std::uint64_t key,const Wet& wet,const std::optional<Wake>& motor={}){
    const double distance=length(observer-reef);
    if(!std::isfinite(dt)||dt<=0||!std::isfinite(distance)||distance>ActiveRange)return;
    if(!s.initialized)seed(s,reef,key,wet);
    // A player on dry ground does not spook underwater fish through the shore.
    const Vec* swimmer=!motor&&wet(observer)?&observer:nullptr;
    const Wake* wake=motor&&campaign_water::finite(motor->hull)&&
        campaign_water::finite(motor->velocity)&&length(motor->hull-reef)<ActiveRange&&
        wet(motor->hull)?&*motor:nullptr;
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
                f.live=false;f.velocity={};f.alarm=0.;continue;
            }
            const double beat=2.*Pi*s.elapsed/120.;
            const double orbit=beat*(f.amber?2.:4.)+(f.amber?2.5:0.)+f.phase*.27;
            const Vec center=reef+Vec{std::cos(orbit)*(f.amber?3.6:2.6),
                (f.amber?.1:.58)+std::sin(beat*3.+f.phase)*.29,std::sin(orbit)*(f.amber?3.6:2.6)};
            Vec target=center+Vec{std::cos(f.phase),0.,std::sin(f.phase)}*.76;
            // Alarm decays when the source passes. Lower-strength responses
            // can ripple from a turning neighbour, never through solid terrain.
            f.alarm=std::max(0.,f.alarm-1.1*Step);
            const auto alarm=[&](double strength,Vec away){
                const double n=length(away);
                if(strength>f.alarm&&n>.001){f.alarm=strength;f.escape=away/n;}
            };
            if(swimmer){
                Vec flee=f.position-*swimmer;
                flee.y*=.7;
                const double range=length(flee),alert=f.amber?2.1:2.65;
                if(range<alert&&range>.001&&directWater(f.position,*swimmer,wet))
                    alarm(std::clamp((alert-range)*.56,0.,.96),flee);
            }
            if(wake){
                const double pressure=wakeStrength(f.position,wake->hull,wake->velocity);
                if(pressure>f.alarm&&directWater(f.position,wake->hull,wet,6.)){
                    // Peel across the slipstream instead of swimming along it.
                    const Vec velocity{wake->velocity.x,0,wake->velocity.z};
                    Vec side=unit(Vec{-velocity.z,0,velocity.x});
                    const Vec d=f.position-wake->hull;
                    const double left=dot(d,side);
                    if(left<-.015||(std::abs(left)<=.015&&i%2))side=side*-1.;
                    alarm(pressure,side*.86+unit(d)*.48);
                }
            }
            for(std::size_t j=0;j<Count;++j){
                if(j==i||!previous[j].live)continue;
                const Vec d=f.position-previous[j].position;
                const double r=dot(d,d);
                if(r>.00001&&r<.22)target+=d*(.12*(.22-r)/r);
                // Attenuation and decay rule out a self-sustaining loop.
                if(r<1.69&&previous[j].amber==f.amber){
                    const double ripple=previous[j].alarm*.58;
                    if(ripple>f.alarm&&ripple>.12&&directWater(f.position,previous[j].position,wet))
                        alarm(ripple,previous[j].escape+d*.28);
                }
            }
            target+=f.escape*(f.alarm*3.5);
            Vec want=limit((target-f.position)*1.25,(f.amber?1.30:1.65)+.43*f.alarm);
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
            // A per-fish phase lets the tail quicken without jumping when
            // startled, and works identically at 30 and 120 Hz game cadence.
            const double strokes=(f.amber?2.35:3.5)+1.7*f.alarm+length(f.velocity)*.4;
            f.tailPhase=std::fmod(f.tailPhase+2.*Pi*strokes*Step,2.*Pi);
        }
        if(redraw)++s.revision;
    }
}
}
