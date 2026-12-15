#include "../src/leviathan-canonical-reef.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace std::chrono_literals;
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum&&
      a.orientation.x==b.orientation.x&&a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
static CanonicalReef replay(const scalevr::LabWorld& world,int hz){
    auto s=CanonicalReef::create(world);assert(s);
    const auto start=s->animal.center();
    const auto p0=s->animal.momentum()+s->domain.account(s->water).momentum;
    // .5 s of active controls, exact elapsed time, no dropped ticks.
    for(int i=0;i<hz/2;++i){
        const auto ns=std::int64_t(i+1)*1000000000/hz-std::int64_t(i)*1000000000/hz;
        auto r=s->advance(world,std::chrono::nanoseconds(ns),{.8,.5});
        if(r.rejected)std::cerr<<"W8_REEF_REJECT hz="<<hz<<" frame="<<i<<" reason="<<int(s->rejection)<<std::endl;
        assert(!r.rejected&&r.discarded==0);
    }
    assert(s->clock.ticks()==60&&s->totalWork>0&&length(s->anchorReaction)>0);
    assert(s->admission.solid>0&&s->admission.admitted>0&&s->maxMomentumResidual<1e-8);
    assert(length(s->animal.center()-start)>1e-4);
    // The sealed boundary is anchored to terrain, so account for its measured reaction.
    assert(length(s->animal.momentum()+s->domain.account(s->water).momentum+s->anchorReaction-p0)<1e-8);
    assert(s->geometryCurrent(world));
    const auto cache=s->domain.cacheCounters();
    assert(cache.rebuilds==1&&cache.hits>=120&&cache.rejections==0);
    return *s;
}
int main(){
    scalevr::LabWorld world(true);
    auto s=replay(world,72);
    for(int hz:{90,120}){
        auto other=replay(world,hz);
        assert(same(s.animal.torso,other.animal.torso)&&same(s.animal.tail,other.animal.tail)&&s.water.velocity==other.water.velocity&&s.totalWork==other.totalWork);
    }
    // A real edit in a distant terrain page changes the global save epoch
    // but not this field's watched pages. The same live domain must remain
    // admissible without rebuilding its local occupancy mask.
    assert(world.edit({-18,0,-18},-1,{20,0,20}));
    const auto cacheBefore=s.domain.cacheCounters();
    assert(world.edit({18,0,18},1,{20,0,20}));
    const auto saved=world.encode();
    assert(s.geometryCurrent(world));
    const auto cacheAfter=s.domain.cacheCounters();
    assert(cacheAfter.rebuilds==cacheBefore.rebuilds&&cacheAfter.hits==cacheBefore.hits+1);
    const auto distantTick=s.advance(world,8333334ns,{.2,0});
    assert(!distantTick.rejected&&distantTick.discarded==0);
    const auto start=CanonicalReef::create(world);assert(start);
    // A changed field lattice is not permitted to inherit the admitted mask.
    auto shifted=s;const auto shiftedBefore=shifted;
    shifted.water.origin.x+=.25;
    const auto invalidLattice=shifted.advance(world,8333334ns,{.8,.5});
    assert(invalidLattice.rejected&&shifted.rejection==ReefReject::Geometry&&
           shifted.clock.ticks()==shiftedBefore.clock.ticks());
    assert(same(shifted.animal.torso,shiftedBefore.animal.torso)&&
           same(shifted.animal.tail,shiftedBefore.animal.tail)&&
           shifted.water.velocity==shiftedBefore.water.velocity);
    const auto before=s;
    auto r=s.advance(world,8333334ns,{.8,.5},0);
    assert(r.rejected&&s.rejection==ReefReject::Field&&s.clock.ticks()==before.clock.ticks());
    assert(same(s.animal.torso,before.animal.torso)&&same(s.animal.tail,before.animal.tail)&&s.water.velocity==before.water.velocity&&s.domain.excluded()==before.domain.excluded()&&s.anchorReaction==before.anchorReaction);
    // Canonical edit in an isolated copy raises terrain into admitted patch.
    auto edited=world;auto p=s.worldCenter();
    p.x=std::round(p.x);p.z=std::round(p.z);
    // Obtain material via the original inventory contract, far outside the pool.
    for(int i=0;i<8;++i)assert(edited.edit({-18,0,-18},-1,{20,0,20}));
    bool invalid=false;unsigned edits=0;
    for(int i=0;i<8&&!invalid;++i){
        assert(edited.edit(p,1,{20,0,20}));++edits;
        invalid=!s.geometryCurrent(edited);
    }
    assert(invalid);
    auto blocked=s;auto q=blocked.advance(edited,8333334ns,{.8,.5});
    assert(q.rejected&&blocked.rejection==ReefReject::Geometry&&blocked.clock.ticks()==s.clock.ticks());
    assert(same(blocked.animal.torso,s.animal.torso)&&same(blocked.animal.tail,s.animal.tail)&&blocked.water.velocity==s.water.velocity);
    assert(edited.decode(saved)&&s.geometryCurrent(edited));
    assert(world.encode()==saved);
    const auto w=s.worldCenter();
    std::cout<<std::setprecision(12)<<"W8_CANONICAL_REEF h_m="<<s.water.cellSize<<" admitted_wet="<<s.admission.admitted<<" actual_solid="<<s.admission.solid<<" mixed="<<s.admission.mixed<<" dry="<<s.admission.dry<<" shell_wet="<<s.admission.shellWet
        <<" world_center="<<w.x<<","<<w.y<<","<<w.z<<" travel_m="<<length(s.animal.center()-start->animal.center())
        <<" ticks="<<s.clock.ticks()<<" work_J="<<s.totalWork<<" divergence_per_s="<<s.last.divergence
        <<" anchor_Ns="<<length(s.anchorReaction)<<" P_residual_Ns="<<s.maxMomentumResidual
        <<" field_loss_J="<<s.pressureLoss<<" terrain_edits_to_reject="<<edits<<" rollback=1 saved_world_unchanged=1\n";
}
