#include "../src/leviathan-fragment-checkpoint.hpp"
#include "../src/vr-entity-residency.hpp"
#include "../src/leviathan-clock.hpp"
#include <iostream>
#include <iomanip>
#include <limits>
using namespace leviathan;
using namespace leviathan::structure;
using namespace scalevr;
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static bool same(const FragmentRecord& a,const FragmentRecord& b){
    const auto& f=a.fragment;const auto& g=b.fragment;
    const auto& x=f.rigid;const auto& y=g.rigid;
    return a.id==b.id&&f.source==g.source&&f.material==g.material&&f.matter==g.matter&&
        x.body.mass==y.body.mass&&x.body.volume==y.body.volume&&x.body.area==y.body.area&&x.body.drag==y.body.drag&&
        x.body.position==y.body.position&&x.body.velocity==y.body.velocity&&x.inertia==y.inertia&&
        x.angularMomentum==y.angularMomentum&&x.orientation.x==y.orientation.x&&x.orientation.y==y.orientation.y&&
        x.orientation.z==y.orientation.z&&x.orientation.w==y.orientation.w;
}
static bool sameRoster(const std::vector<FragmentRecord>& a,const std::vector<FragmentRecord>& b){
    if(a.size()!=b.size())return false;
    for(std::size_t i=0;i<a.size();++i)if(!same(a[i],b[i]))return false;
    return true;
}
struct Outcome{
    std::vector<FragmentRecord> roster;
    unsigned seams{},hiddenSeams{},rejections{};
    std::uint64_t ticks{};
};
static Outcome run(int hz,bool restoreMid){
    // Desktop World is the canonical source journal. Finite Quest LabWorld
    // region metadata below is only a horizontal identity/interest witness;
    // it is NOT a collision representation for desktop terrain.
    World w([](Cell){return Air;});
    const std::array<Cell,2> source{{{-9,10,0},{-9,10,3}}};
    require(w.apply({0,source[0],Timber,{},true})==FullVolume,"author timber");
    require(w.apply({0,source[1],Stone,{},true})==FullVolume,"author stone");
    const auto ready=[](Cell){return true;};
    std::vector<Fragment> fragments;
    for(unsigned i=0;i<2;++i)
        require(detachOne(w,{{-11,8,-2},{-6,13,6}},{},ready,fragments),"actual material release");
    Outcome out;
    for(unsigned i=0;i<2;++i){
        auto f=fragments[i];f.rigid.body.velocity={1,0,0};
        f.rigid.angularMomentum={0,0,.2*f.rigid.inertia.z};
        out.roster.push_back({41+i,f}); // caller-owned stable fixture IDs
    }
    require(validateFragmentCheckpoint(w,out.roster,ready)==CheckpointStatus::Accepted,"canonical source journal");
    const auto saved=w.saveChunks();
    World reloaded([](Cell){return Air;});
    for(const auto& [tile,edits]:saved)for(const auto& e:edits)reloaded.restoreEdit(e);
    const auto revision=reloaded.revision();
    std::vector<FragmentRecord> trial=out.roster;
    auto bad=out.roster;
    auto reject=[&](CheckpointStatus expected,const World& world,auto readiness){
        require(restoreFragmentCheckpoint(world,bad,trial,readiness)==expected,"reject inconsistent checkpoint");
        require(sameRoster(trial,out.roster),"rejected restore leaves previous roster exact");
        ++out.rejections;
    };
    bad[1].id=bad[0].id;reject(CheckpointStatus::Identity,reloaded,ready);
    bad=out.roster;bad[1].fragment.source=bad[0].fragment.source;reject(CheckpointStatus::Identity,reloaded,ready);
    bad=out.roster;bad[0].id=0;reject(CheckpointStatus::Identity,reloaded,ready);
    bad=out.roster;bad[0].fragment.matter=0;reject(CheckpointStatus::Material,reloaded,ready);
    bad=out.roster;bad[0].fragment.rigid.body.mass*=2;reject(CheckpointStatus::PhysicalState,reloaded,ready);
    bad=out.roster;bad[0].fragment.rigid.orientation.w=2;reject(CheckpointStatus::PhysicalState,reloaded,ready);
    bad=out.roster;bad[0].fragment.rigid.body.velocity.x=1e300;reject(CheckpointStatus::PhysicalState,reloaded,ready);
    bad=out.roster;bad[0].fragment.rigid.angularMomentum.x=std::numeric_limits<double>::quiet_NaN();
    reject(CheckpointStatus::PhysicalState,reloaded,ready);
    bad=out.roster;reject(CheckpointStatus::SourceUnavailable,reloaded,[](Cell){return false;});
    World missing([](Cell){return Air;});
    reject(CheckpointStatus::SourceConflict,missing,ready);
    World conflicting([](Cell){return Air;});
    for(const auto& [tile,edits]:saved)for(const auto& e:edits)conflicting.restoreEdit(e);
    conflicting.apply({0,bad[0].fragment.source,Stone,{},true});
    reject(CheckpointStatus::SourceConflict,conflicting,ready);
    bad.resize(MaxFragments+1);reject(CheckpointStatus::Capacity,reloaded,ready);
    require(reloaded.revision()==revision,"validation cannot rewrite terrain");
    OceanClock clock;PhysicalResidency physical;EntityRegions<MaxFragments> owners;StreamPlan render;
    auto publish=[&](const std::vector<FragmentRecord>& next,std::uint64_t tick,bool initial){
        std::array<PhysicalInterest,2> interests{};
        std::array<EntityRegionUpdate,2> updates{};
        for(unsigned i=0;i<2;++i){
            // Straight force-free COM segment; circumradius bounds all cube rotations.
            const auto center=next[i].fragment.rigid.body.position;
            interests[i]=sweptInterest(out.roster[i].fragment.rigid.body.position,center,std::sqrt(.75),PhysicalReason::Actor);
            updates[i]={next[i].id,center,interests[i].swept};
        }
        physical.update(interests,Step);
        if(initial){
            require(owners.initialize(tick,updates,physical)==EntityRegionStatus::Accepted,"initialize region metadata");return;
        }
        std::array<int,2> prior{{owners.find(next[0].id)->owner,owners.find(next[1].id)->owner}};
        std::swap(updates[0],updates[1]); // roster ordering cannot alter identity
        require(owners.commit(tick,updates,physical)==EntityRegionStatus::Accepted,"accepted seam transaction");
        require(owners.commit(tick,updates,physical)==EntityRegionStatus::WrongTick,"duplicate tick rejected");
        for(unsigned i=0;i<2;++i){
            const auto* record=owners.find(next[i].id);
            require(record&&physical.requested(record->owner,PhysicalReason::Actor),"actor physical interest retained");
            if(record->owner!=prior[i]){++out.seams;if(!render.resident[record->owner])++out.hiddenSeams;}
        }
    };
    publish(out.roster,0,true);
    std::uint64_t last=0;bool restored=false;
    for(int frame=1;frame<=2*hz;++frame){
        render.update(restoreMid?Vec{29,0,29}:out.roster[0].fragment.rigid.body.position,1,false,[](int){},[](int){});
        const std::uint64_t now=std::uint64_t(frame)*1000000000ULL/hz;
        auto step=clock.advance(std::chrono::nanoseconds(now-last),[&](std::uint64_t tick,double dt){
            auto next=out.roster;
            for(auto& f:next)require(f.fragment.rigid.advance(dt),"shared force-free rigid advance");
            publish(next,tick+1,false);out.roster=next;
            if(restoreMid&&tick+1==60){
                // Rebuild from semantic records while moving, with the
                // actual terrain journal already restored. Existing clock
                // continues; clock serialization is not claimed.
                std::vector<FragmentRecord> checkpoint=out.roster,loaded;
                require(restoreFragmentCheckpoint(reloaded,checkpoint,loaded,ready)==CheckpointStatus::Accepted&&
                        sameRoster(loaded,checkpoint),"moving semantic round trip");
                out.roster=loaded;
                owners=EntityRegions<MaxFragments>{};publish(out.roster,tick+1,true);
                restored=true;
            }
            require(validateFragmentCheckpoint(restoreMid&&restored?reloaded:w,out.roster,ready)==CheckpointStatus::Accepted,"one source owner");
            return OceanClock::TickDecision::Commit;
        });
        require(!step.rejected&&!step.discarded,"one accepted clock");last=now;
    }
    require(!restoreMid||restored,"checkpoint exercised");
    require(clock.ticks()==240&&owners.tick()==240&&owners.size()==2&&out.seams>=2,"continuous entity identity");
    require(reloaded.revision()==revision,"no save mutation");
    out.ticks=clock.ticks();return out;
}
int main(){
    const auto a=run(72,false),b=run(72,true),c=run(90,true),d=run(120,true);
    for(const auto* x:{&b,&c,&d})
        require(sameRoster(a.roster,x->roster)&&a.seams==x->seams&&x->hiddenSeams>=1,"exact state across checkpoint, visibility and schedules");
    std::cout<<std::setprecision(12)<<"PASS moving fragment semantic checkpoint, source journal and Horizon stable region metadata\n"
        <<"ticks="<<b.ticks<<" stable_ids="<<b.roster.size()<<" seam_crossings="<<b.seams
        <<" hidden_seams="<<b.hiddenSeams<<" rejected_cases="<<b.rejections
        <<" exact_material_units="<<2*FullVolume<<" mass_kg="<<3150<<"\n";
}
