#include "../src/leviathan-terrain-scene-guard.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace std::chrono_literals;
static LivingWaterInputs commands(){
    LivingWaterInputs i;
    i.hands={TrackedPalm{{-.3,.25,0},{0,0,1},{-.3,.25,0}},
             TrackedPalm{{.3,.25,0},{0,0,1},{.3,.25,0}}};
    i.sweep={Vec{0,0,.5},Vec{0,0,.5}};
    i.animal={.3,0};i.pilot.surge=.05;return i;
}
static void same(const LivingWaterScene& a,const LivingWaterScene& b){
    assert(a.water.velocity==b.water.velocity&&a.flow.pressureImpulse==b.flow.pressureImpulse);
    for(auto p:{std::pair{a.human.rigid,b.human.rigid},std::pair{a.animal.rigid,b.animal.rigid},std::pair{a.hull.rigid,b.hull.rigid}}){
        assert(p.first.body.position==p.second.body.position&&p.first.body.velocity==p.second.body.velocity);
        assert(p.first.angularMomentum==p.second.angularMomentum);
        const auto x=p.first.orientation,y=p.second.orientation;
        assert(x.x==y.x&&x.y==y.y&&x.z==y.z&&x.w==y.w);
    }
    assert(a.animal.phase==b.animal.phase&&a.animal.angle==b.animal.angle);
    assert(a.ledger.committed==b.ledger.committed&&a.ledger.humanWork==b.ledger.humanWork&&
           a.ledger.animalWork==b.ledger.animalWork&&a.ledger.pilotWork==b.ledger.pilotWork);
    assert(a.clock.ticks()==b.clock.ticks());
}
static LivingWaterScene fixture(const WaterArea& area){
    LivingWaterScene s(area);
    s.human.rigid.body.position={-2.25,-2.3,-5.3};
    s.animal.rigid.body.position={2.5,-2.2,-7.5};
    s.hull.rigid.body.position={0,-3,-5.9};
    return s;
}
static LivingWaterScene replay(const scalevr::LabWorld& world,const WaterArea& area,int hz){
    auto s=fixture(area),legacy=s;
    TerrainSceneGuard guard{world,area};
    for(int i=0;i<hz;++i){
        const auto ns=std::chrono::nanoseconds((i+1)*1'000'000'000LL/hz-i*1'000'000'000LL/hz);
        auto r=s.advanceGuarded(ns,[](auto){return commands();},guard);
        if(r.rejected)std::cerr<<"guard rejected actor "<<guard.rejectedActor<<" tick "<<s.clock.ticks()<<" bed "<<guard.last.bedClearance<<" surface "<<guard.last.surfaceClearance<<"\n";
        assert(!r.rejected&&!r.discarded);
        auto q=legacy.advance(ns,[](auto){return commands();});assert(!q.rejected);
    }
    assert(s.clock.ticks()==120&&s.ledger.committed==120);
    same(s,legacy);return s;
}
int main(){
    scalevr::LabWorld seeded(true);WaterArea original(seeded);
    LivingWaterScene invalid(original);auto old=invalid;
    TerrainSceneGuard seededGuard{seeded,original};
    auto r=invalid.advanceGuarded(25ms,[](auto){return commands();},seededGuard);
    assert(r.rejected&&r.stepped==0&&r.discarded==3&&invalid.lastReject==LivingWaterReject::Geometry);
    assert(seededGuard.rejectedActor!=0);same(invalid,old);
    // Separate deep flat test basin, not a change to the seeded terrain or a
    // claim that this collocated field satisfies the physical wall boundary.
    scalevr::LabWorld flat(true);flat.base.fill(-7.);
    WaterArea area(flat);area.surface=0.;
    const auto a=replay(flat,area,72),b=replay(flat,area,90),c=replay(flat,area,120);
    same(a,b);same(a,c);
    auto crossing=fixture(area);crossing.human.rigid.body.position.x=-2.52;
    crossing.human.rigid.body.velocity.x=-4.;
    TerrainSceneGuard guard{flat,area};
    assert(guard(crossing.human,crossing.animal,crossing.hull,crossing.human,crossing.animal,crossing.hull));
    old=crossing;
    auto unchecked=crossing;
    auto q=unchecked.advance(8333334ns,[](auto){return LivingWaterInputs{};});
    assert(q.stepped==1&&!q.rejected);
    r=crossing.advanceGuarded(8333334ns,[](auto){return LivingWaterInputs{};},guard);
    assert(r.rejected&&r.stepped==0&&r.discarded==1&&guard.rejectedActor==1&&!guard.last.insideFootprint);
    same(crossing,old);
    // Read-only guard exception is a rejected tick, never a partial commit.
    auto throwing=fixture(area);old=throwing;
    r=throwing.advanceGuarded(25ms,[](auto){return commands();},[](const auto&...)->bool{throw 1;});
    assert(r.rejected&&r.discarded==3&&throwing.lastReject==LivingWaterReject::Geometry);same(throwing,old);
    // A real canonical terrain edit is visible to the next admission query.
    auto edited=fixture(area);TerrainSceneGuard editGuard{flat,area};
    assert(editGuard(edited.human,edited.animal,edited.hull,edited.human,edited.animal,edited.hull));
    const int x=scalevr::TerrainRadius-2,z=scalevr::TerrainRadius-5;
    // Separate fixture: a raised bed point crossing the envelope.
    flat.base[z*scalevr::GridStride+x]=-1.;
    old=edited;
    r=edited.advanceGuarded(25ms,[](auto){return commands();},editGuard);
    assert(r.rejected&&editGuard.rejectedActor==1&&!editGuard.last.aboveBed);same(edited,old);
    std::cout<<"PASS seeded placement refusal, 120 identical guarded/legacy ticks at 72/90/120 Hz, late swept footprint rollback, guard exception and canonical bed change\n";
}
