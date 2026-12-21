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
    // A dry gap cannot alert fish. Make a thin dry pocket around the
    // observer without changing the space any fish can occupy.
    coastfish::Shoal calm, dryNearby;
    const auto wide=[](Vec p){return p.y>0 && p.y<4 && std::abs(p.x)<8 && std::abs(p.z)<8;};
    coastfish::advance(calm,reef,observer,1./30.,key,wide);
    dryNearby=calm;
    Vec dryBank=calm.fish[0].position+Vec{0,1.25,0};
    const auto bank=[&](Vec p){return wide(p)&&length(p-dryBank)>.05;};
    assert(!bank(dryBank)&&bank(calm.fish[0].position));
    coastfish::advance(calm,reef,observer,1./30.,key,bank);
    coastfish::advance(dryNearby,reef,dryBank,1./30.,key,bank);
    for(std::size_t i=0;i<calm.fish.size();++i)
        assert(calm.fish[i].position==dryNearby.fish[i].position);

    // Temporarily lose exactly one fish to a dry pocket. It must return to
    // safe water without reseeding all of the survivors.
    coastfish::Shoal recovering, uncut;
    coastfish::advance(recovering,reef,observer,1./30.,key,wide);
    uncut=recovering;
    const Vec hole=recovering.fish[0].position;
    const auto edit=[&](Vec p){return wide(p)&&length(p-hole)>.001;};
    coastfish::advance(recovering,reef,observer,1./30.,key,edit);
    assert(!recovering.fish[0].live&&recovering.fish[1].live);
    coastfish::advance(uncut,reef,observer,1./30.,key,wide);
    for(int i=0;i<90;++i){
        coastfish::advance(recovering,reef,observer,1./30.,key,wide);
        coastfish::advance(uncut,reef,observer,1./30.,key,wide);
    }
    assert(recovering.fish[0].live&&wide(recovering.fish[0].position));
    assert(recovering.phaseTick==uncut.phaseTick);
    for(const auto& f:recovering.fish)
        if(f.live)assert(coastfish::clear(f.position,f.heading,f.length,wide));

    // Every pose drawn from a moving school must fit, including its lagged
    // heading when it turns sharply around the chamber barrier.
    coastfish::Shoal turns;
    for(int i=0;i<360;++i){
        coastfish::advance(turns,reef,{0,2,-.6},1./30.,key,wet);
        for(const auto& f:turns.fish)
            if(f.live)assert(coastfish::clear(f.position,f.heading,f.length,wet));
    }
    // A terrain edit at the flank can invalidate the hull while its center
    // remains wet. Don't keep part of a fish lodged in solid terrain.
    coastfish::Shoal flank;
    coastfish::advance(flank,reef,observer,1./30.,key,wide);
    const auto f=flank.fish[0];
    const Vec nose=f.position+f.heading*(f.length*.50);
    const auto cut=[&](Vec p){return wide(p)&&length(p-nose)>.00001;};
    assert(cut(f.position)&&!coastfish::clear(f.position,f.heading,f.length,cut));
    coastfish::advance(flank,reef,observer,1./30.,key,cut);
    assert(!flank.fish[0].live);
    // If every probe is dry, retries are staggered and don't invalidate the
    // rendered mesh repeatedly; reloaded water can repopulate it.
    const auto revision=none.revision;
    for(int i=0;i<100;++i)coastfish::advance(none,reef,observer,1./30.,key,dry);
    assert(none.revision==revision);
    for(int i=0;i<90;++i)coastfish::advance(none,reef,observer,1./30.,key,wide);
    for(const auto& f:none.fish)assert(f.live&&wide(f.position));
    // A returning fish may have a legal wet anchor and still be blocked
    // by a fish already there. Wait rather than spawn the hulls intersecting.
    coastfish::Shoal occupied;
    const Vec anchor=reef+Vec{.9,.55,0};
    occupied.fish[0].length=occupied.fish[1].length=.26;
    occupied.fish[1].position=anchor;
    occupied.fish[1].live=true;
    const auto smallPocket=[&](Vec p){return length(p-anchor)<.22;};
    assert(!coastfish::findHabitat(occupied,0,reef,smallPocket));
    assert(!occupied.fish[0].live&&occupied.fish[1].position==anchor);
    occupied.fish[1].live=false;
    assert(coastfish::findHabitat(occupied,0,reef,smallPocket));
    assert(occupied.fish[0].position==anchor);
    // The rendered tail and crest both extend past the old probe hull.
    // A narrow crevice can hide either of them while the old center and
    // short probes are still completely in water.
    const Vec body{0,2,0},heading{1,0,0}, flankDir{0,0,1};
    const Vec tip=body-heading*.67+flankDir*.17+Vec{0,.18,0};
    const auto noTail=[&](Vec p){return length(p-tip)>.003;};
    assert(!coastfish::clear(body,heading,1.,noTail));
    const Vec crest=body-heading*.11+Vec{0,.26,0};
    const auto noCrest=[&](Vec p){return length(p-crest)>.003;};
    assert(!coastfish::clear(body,heading,1.,noCrest));
    // Both observer and fish are submerged, but a solid underwater
    // divider blocks the scare response. Opening the divider restores it.
    coastfish::Shoal premove;
    premove.initialized=true;
    premove.phaseTick=4;
    auto& sentinel=premove.fish[0];
    sentinel.position={-.75,2,0};sentinel.heading={0,0,1};
    sentinel.length=.26;sentinel.live=true;
    auto occluded=premove, sensed=premove, calmSide=premove;
    const auto chamber=[](Vec p){return p.y>1&&p.y<4&&std::abs(p.x)<8&&std::abs(p.z)<8;};
    const auto divider=[&](Vec p){return chamber(p)&&(p.x<-.22||p.x>.22);};
    const Vec swimmerBehind{.75,2,.5};
    assert(divider(sentinel.position)&&divider(swimmerBehind));
    assert(!coastfish::directWater(sentinel.position,swimmerBehind,divider));
    assert(coastfish::directWater(sentinel.position,swimmerBehind,chamber));
    coastfish::advance(occluded,reef,swimmerBehind,1./30.,key,divider);
    coastfish::advance(sensed,reef,swimmerBehind,1./30.,key,chamber);
    coastfish::advance(calmSide,reef,{-5,2,0},1./30.,key,divider);
    assert(occluded.fish[0].position==calmSide.fish[0].position);
    assert(length(sensed.fish[0].position-occluded.fish[0].position)>1.e-4);
    // Narrow stern pressure, no disturbance from a stopped scout or
    // a source blocked by the real wet-domain sampler. Fixed-step response
    // and tail pose must not depend on the renderer/frame cadence.
    using coastfish::Wake;
    const Vec source{3.2,2,0},motion{3.,0,0};
    assert(coastfish::wakeStrength({0,2,0},source,motion)>.8);
    assert(coastfish::wakeStrength({6.4,2,0},source,motion)==0.);
    assert(coastfish::wakeStrength({0,2,0},source,{.1,0,0})==0.);
    assert(coastfish::wakeStrength({0,2,0},source,{0,0,0})==0.);
    coastfish::Shoal group;
    group.initialized=true;
    group.fish[0]=sentinel;group.fish[0].position={0,2,0};
    group.fish[1]=group.fish[0];group.fish[1].position={-.3,2,1.2};
    auto still=group,engine=group,fast=group,dammed=group;
    const auto wall=[&](Vec p){return chamber(p)&&(p.x<1.3||p.x>1.8);};
    coastfish::advance(dammed,reef,source,coastfish::Step,key,wall,Wake{source,motion});
    coastfish::advance(still,reef,source,coastfish::Step,key,chamber,Wake{source,{}});
    coastfish::advance(engine,reef,source,coastfish::Step,key,chamber,Wake{source,motion});
    assert(dammed.fish[0].alarm==0.&&still.fish[0].alarm==0.);
    assert(engine.fish[0].alarm>.8&&engine.fish[0].tailPhase!=still.fish[0].tailPhase);
    for(int i=0;i<4;++i)
        coastfish::advance(fast,reef,source,1./120.,key,chamber,Wake{source,motion});
    assert(fast.fish[0].position==engine.fish[0].position&&fast.fish[0].tailPhase==engine.fish[0].tailPhase);
    const auto before=engine.fish[1].alarm;
    coastfish::advance(engine,reef,source,coastfish::Step,key,chamber,Wake{source,{}});
    assert(engine.fish[1].alarm>before);
    for(int i=0;i<55;++i)
        coastfish::advance(engine,reef,source,coastfish::Step,key,chamber,Wake{source,{}});
    assert(engine.fish[0].alarm==0.&&engine.fish[1].alarm==0.);
    std::cout<<"PASS scout wake: stern, idle, terrain shadow, shoal ripple, quiet recovery, 30/120 Hz pose\n";
    std::cout<<"PASS two shoals, 30/120 Hz equivalence, wet boundaries, wet-only swimmer avoidance, staggered recovery, and distance budget\n";
}
