#include "../src/leviathan-behavior-residency.hpp"
#include "../src/leviathan-clock.hpp"
#include "../src/vr-entity-residency.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>
using namespace leviathan;
using namespace leviathan::behavior;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static int page(Vec p){
    const int x=int(std::floor(p.x))+scalevr::TerrainRadius,z=int(std::floor(p.z))+scalevr::TerrainRadius;
    check(scalevr::LabWorld::cellValid(x,z),"actor left finite witness");
    return scalevr::chunkForCell(z*scalevr::GridSide+x);
}
struct Result{
    PointTail fish{ReefFish,{-12,-12,-7.1}};
    Memory mind{96.};
    scalevr::EntityRegions<1> owner;
    std::array<Vec,LocalWater::Count> field{};
    double work{},reserve{},residual{};
    unsigned hidden{},crossings{},hiddenCrossings{},evictions{},returned{},duplicateRejected{};
};
static Result replay(bool hide){
    // LabWorld provides horizontal residency and canonical occupancy only;
    // this is not an actual underwater terrain/collision scene.
    scalevr::LabWorld world(true);scalevr::StreamPlan render;
    scalevr::PhysicalResidency physical;
    LocalWater water(3.,{-30,-30,-30});OceanClock clock;
    Result r;r.fish.rigid.body.velocity={0,0,-1.};
    const Vec goal{-12,-12,-22};
    const Vec initialP=water.momentum()+r.fish.rigid.body.momentum();
    const auto saved=world.encode();
    constexpr std::uint64_t StableId=71;
    const auto initial=actorInterest(r.fish,Reef,1.,2.);
    check(bool(initial),"initial actor interest");
    physical.update(std::span<const scalevr::PhysicalInterest>(&*initial,1),0);
    const scalevr::EntityRegionUpdate initialOwner{StableId,r.fish.rigid.body.position,initial->swept};
    check(r.owner.initialize(0,std::span<const scalevr::EntityRegionUpdate>(&initialOwner,1),physical)==scalevr::EntityRegionStatus::Accepted,"initial owner");
    int previousPage=page(r.fish.rigid.body.position);
    std::uint64_t calls=0;
    const auto clear=[](Vec,Vec,double range,double)->std::optional<double>{return range;};
    for(int frame=0;frame<360;++frame){
        const Vec viewer=(hide&&frame>=24&&frame<300)?Vec{24,0,24}:r.fish.rigid.body.position;
        render.update(viewer,1,false,[](int){},[&](int){++r.evictions;});
        const auto ns=std::int64_t(frame+1)*1000000000/90-std::int64_t(frame)*1000000000/90;
        const auto timing=clock.advance(std::chrono::nanoseconds(ns),[&](std::uint64_t tick,double dt){
            check(tick==calls++,"duplicate physics tick");
            auto next=actorInterest(r.fish,Reef,1.,2.);
            check(bool(next),"invalid actor interest");
            physical.update(std::span<const scalevr::PhysicalInterest>(&*next,1),dt);
            const int before=page(r.fish.rigid.body.position);
            check(r.owner.find(StableId)&&r.owner.find(StableId)->owner==before&&r.owner.tick()==tick,"owner not aligned to physics tick");
            check(physical.requested(before,scalevr::PhysicalReason::Actor),"actor page not requested");
            check(physical.collisionReady(r.fish.rigid.body.position,Reef.envelopeRadius),"finite occupancy unavailable");
            check(world.height(r.fish.rigid.body.position).has_value(),"canonical height unavailable");
            const bool invisible=!render.resident[before];if(invisible)++r.hidden;
            if(tick==240){
                // Metadata has a single owner; the authoritative body and
                // behavior memory stay in the same roster throughout transfer.
                const auto prior=r.mind.remainingJoules;
                const auto duplicate=decideTail(r.mind,Reef,ReefRequestRate,r.fish,water,tick-1,goal,clear);
                check(!duplicate.behavior.accepted&&r.mind.remainingJoules==prior,"handoff repeated work");
                ++r.duplicateRejected;
            }
            // Stage the actual behavior, body and field together. A late
            // ownership rejection discards these trials instead of duplicating
            // decisions, actuation or body advancement.
            auto mind=r.mind;auto fish=r.fish;auto trialWater=water;auto owner=r.owner;
            const auto q=decideTail(mind,Reef,ReefRequestRate,fish,trialWater,tick,goal,clear);
            check(q.behavior.accepted,"behavior rejected current tick");
            const auto report=fish.step(trialWater,q.actuator,dt);
            check(report.advanced,"physical step rejected");
            const double radius=std::max(Reef.envelopeRadius,.5*fish.species.length)+2.;
            const auto swept=scalevr::sweptInterest(r.fish.rigid.body.position,fish.rigid.body.position,radius,scalevr::PhysicalReason::Actor);
            physical.update(std::span<const scalevr::PhysicalInterest>(&swept,1),0);
            const scalevr::EntityRegionUpdate update{StableId,fish.rigid.body.position,swept.swept};
            if(tick==240){
                auto bad=update;bad.id=StableId+1;
                check(owner.commit(tick+1,std::span<const scalevr::EntityRegionUpdate>(&bad,1),physical)==scalevr::EntityRegionStatus::Roster,"unknown owner accepted");
                check(owner.tick()==tick&&r.mind.remainingJoules>=mind.remainingJoules,"failed trial mutated accepted state");
            }
            check(owner.commit(tick+1,std::span<const scalevr::EntityRegionUpdate>(&update,1),physical)==scalevr::EntityRegionStatus::Accepted,"owner commit failed");
            r.mind=mind;r.fish=fish;water=trialWater;r.owner=owner;
            r.work+=report.positiveWork;r.reserve+=q.behavior.reservedWork;
            check(report.positiveWork<=q.behavior.reservedWork+1e-8,"exceeded reserved work");
            r.residual=std::max(r.residual,length(water.momentum()+r.fish.rigid.body.momentum()-initialP));
            const int after=page(r.fish.rigid.body.position);
            check(r.owner.find(StableId)->owner==after&&r.owner.size()==1,"duplicate or incorrect owner");
            if(after!=previousPage){
                ++r.crossings;if(invisible&&!render.resident[after])++r.hiddenCrossings;
                check(physical.requested(after,scalevr::PhysicalReason::Actor),"swept interest missed destination");
                previousPage=after;
            }
            if(hide&&frame>=300&&render.resident[after])++r.returned;
        });
        check(timing.discarded==0,"unexpected dropped time");
    }
    check(clock.ticks()==480&&calls==480,"wrong tick count");
    check(world.encode()==saved,"changed saved terrain");
    check(r.reserve<=96.+1e-8&&r.work<=r.reserve+1e-8&&r.residual<1e-7,"work or momentum contract");
    check(r.crossings>0&&r.duplicateRejected==1,"seam or handoff not exercised");
    r.field=water.velocity;
    check(r.owner.tick()==480,"owner tick count");
    return r;
}
int main(){
    const auto visible=replay(false),hidden=replay(true);
    check(hidden.hidden>0&&hidden.hiddenCrossings>0&&hidden.returned>0&&hidden.evictions>0,"offscreen seam/return absent");
    check(visible.fish.rigid.body.position==hidden.fish.rigid.body.position&&
          visible.fish.rigid.body.velocity==hidden.fish.rigid.body.velocity&&
          visible.fish.rigid.angularMomentum==hidden.fish.rigid.angularMomentum&&
          visible.fish.phase==hidden.fish.phase&&visible.fish.angle==hidden.fish.angle&&
          visible.mind.remainingJoules==hidden.mind.remainingJoules&&visible.mind.decisions==hidden.mind.decisions&&
          visible.field==hidden.field&&visible.owner.find(71)->owner==hidden.owner.find(71)->owner,
          "render residency changed physical or behavior state");
    PointTail giant(Leviathan,{0,-12,0});giant.rigid.body.velocity={2,0,0};
    const auto wide=actorInterest(giant,Giant,2.,3.);
    check(wide&&wide->swept.lo.x==-23.&&wide->swept.hi.x==27.,"giant extent or motion omitted");
    check(!actorInterest(giant,Giant,-1.,0.)&&!actorInterest(giant,Giant,2.1,0.)&&
          !actorInterest(giant,Giant,1.,-1.),"invalid interest accepted");
    std::cout<<"PASS W04 behavior with stable region ownership, transactional handoff, exact visible/hidden field\n";
    std::cout<<"W04_RESIDENCY ticks=480 hidden_ticks="<<hidden.hidden<<" crossings="<<hidden.crossings
        <<" hidden_crossings="<<hidden.hiddenCrossings<<" render_evictions="<<hidden.evictions
        <<" returned_ticks="<<hidden.returned<<" duplicate_rejected="<<hidden.duplicateRejected
        <<" travel_m="<<length(hidden.fish.rigid.body.position-Vec{-12,-12,-7.1})
        <<" work_J="<<hidden.work<<" reserved_J="<<hidden.reserve<<" P_residual_Ns="<<hidden.residual
        <<" decisions="<<hidden.mind.decisions<<"\n";
}
