#include "../src/vr-entity-residency.hpp"
#include "../src/leviathan-point-tail.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iostream>
#include <iomanip>
using namespace leviathan;
using namespace scalevr;
struct Outcome {
    PointTail a{ReefFish,{-8.05,-12,-7.1}},b{ReefFish,{7.95,-12,7.1}};
    LocalWater water{4.,{-24,-24,-24}};
    EntityRegions<4> owner;
    unsigned seams{},hiddenSeams{};
    double residual{};
};
static Outcome run(bool hide){
    Outcome r;OceanClock clock;PhysicalResidency physical;StreamPlan render;
    LabWorld world(true);const auto saved=world.encode();
    r.a.rigid.body.velocity={1,0,0};r.b.rigid.body.velocity={1,0,0};
    const auto startP=r.water.momentum()+r.a.rigid.body.momentum()+r.b.rigid.body.momentum();
    auto publish=[&](auto& a,auto& b,Vec oldA,Vec oldB,std::uint64_t tick,bool initialize){
        const std::array<PhysicalInterest,2> interest{
            sweptInterest(oldA,a.rigid.body.position,2.,PhysicalReason::Actor),
            sweptInterest(oldB,b.rigid.body.position,2.,PhysicalReason::Actor)};
        physical.update(interest,Step);
        std::array<EntityRegionUpdate,2> u{{
            {11,a.rigid.body.position,interest[0].swept},
            {22,b.rigid.body.position,interest[1].swept}}};
        if(initialize){assert(r.owner.initialize(tick,u,physical)==EntityRegionStatus::Accepted);return;}
        // Deliberately reorder actors and reject late partial batches without
        // advancing the metadata or changing the first valid entry.
        std::swap(u[0],u[1]);
        const auto old=*r.owner.find(11);
        if(tick==1){
            auto bad=u;bad[1].id=bad[0].id;
            assert(r.owner.commit(tick,bad,physical)==EntityRegionStatus::Roster);
            assert(r.owner.commit(tick,std::span<const EntityRegionUpdate>(u).first(1),physical)==EntityRegionStatus::Roster);
            bad=u;bad[1].id=33;assert(r.owner.commit(tick,bad,physical)==EntityRegionStatus::Roster);
            bad=u;bad[1].swept.hi.x=32.1;assert(r.owner.commit(tick,bad,physical)==EntityRegionStatus::InvalidBounds);
            PhysicalResidency empty;assert(r.owner.commit(tick,u,empty)==EntityRegionStatus::MissingInterest);
            assert(r.owner.tick()==0&&r.owner.find(11)->center==old.center);
        }
        const int oldBPage=r.owner.find(22)->owner;
        assert(r.owner.commit(tick,u,physical)==EntityRegionStatus::Accepted);
        assert(r.owner.commit(tick,u,physical)==EntityRegionStatus::WrongTick);
        for(const auto& [id,prior]:std::array<std::pair<std::uint64_t,int>,2>{{{11,old.owner},{22,oldBPage}}}){
            const auto* p=r.owner.find(id);assert(p&&physical.requested(p->owner,PhysicalReason::Actor));
            if(p->owner!=prior){++r.seams;if(!render.resident[p->owner])++r.hiddenSeams;}
        }
    };
    publish(r.a,r.b,r.a.rigid.body.position,r.b.rigid.body.position,0,true);
    for(int frame=0;frame<180;++frame){
        render.update(hide?Vec{29,0,29}:r.a.rigid.body.position,1,false,[](int){},[](int){});
        const auto ns=std::int64_t(frame+1)*1000000000/90-std::int64_t(frame)*1000000000/90;
        auto t=clock.advance(std::chrono::nanoseconds(ns),[&](std::uint64_t tick,double dt){
            auto a=r.a,b=r.b;auto w=r.water;
            assert(a.step(w,{0,0},dt).advanced&&b.step(w,{0,0},dt).advanced);
            publish(a,b,r.a.rigid.body.position,r.b.rigid.body.position,tick+1,false);
            r.a=a;r.b=b;r.water=w;
            r.residual=std::max(r.residual,length(w.momentum()+a.rigid.body.momentum()+b.rigid.body.momentum()-startP));
            return OceanClock::TickDecision::Commit;
        });
        assert(!t.rejected&&!t.discarded);
    }
    assert(clock.ticks()==240&&r.owner.tick()==240&&r.owner.size()==2&&r.seams>=2);
    assert(world.encode()==saved&&r.residual<1e-7);
    return r;
}
int main(){
    const auto visible=run(false),hidden=run(true);
    assert(hidden.hiddenSeams>=1&&hidden.seams==visible.seams);
    assert(visible.a.rigid.body.position==hidden.a.rigid.body.position&&visible.b.rigid.body.position==hidden.b.rigid.body.position);
    assert(visible.a.rigid.body.velocity==hidden.a.rigid.body.velocity&&visible.b.rigid.body.velocity==hidden.b.rigid.body.velocity);
    assert(visible.water.velocity==hidden.water.velocity);
    std::cout<<std::setprecision(12)<<"PASS entity region ownership ticks="<<hidden.owner.tick()<<" stable_ids="<<hidden.owner.size()
        <<" seams="<<hidden.seams<<" hidden_seams="<<hidden.hiddenSeams<<" P_residual_Ns="<<hidden.residual
        <<" registry_bytes="<<sizeof(hidden.owner)<<"\n";
}
