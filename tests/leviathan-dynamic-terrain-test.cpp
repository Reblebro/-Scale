#include "../src/leviathan-terrain-scene-guard.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace std::chrono_literals;
static LivingWaterScene fixture(const WaterArea& area){
    LivingWaterScene s(area);
    s.human.rigid.body.position={-2.25,-2.3,-5.3};
    s.animal.rigid.body.position={2.5,-2.2,-7.5};
    s.hull.rigid.body.position={0,-3,-5.9};
    assert(s.selectDynamicAnimal(true));return s;
}
static LivingWaterInputs input(){
    LivingWaterInputs i;i.hands={TrackedPalm{{-.3,.25,0},{0,0,1},{-.3,.25,0}},
        TrackedPalm{{.3,.25,0},{0,0,1},{.3,.25,0}}};
    i.sweep={Vec{0,0,.5},Vec{0,0,.5}};i.animal={.3,0};i.pilot.surge=.05;return i;
}
static void same(const LivingWaterScene& a,const LivingWaterScene& b){
    assert(a.clock.ticks()==b.clock.ticks()&&a.ledger.committed==b.ledger.committed&&
           a.water.velocity==b.water.velocity&&a.flow.pressureImpulse==b.flow.pressureImpulse);
    assert(a.dynamicAnimal&&b.dynamicAnimal&&a.dynamicAnimal->phase==b.dynamicAnimal->phase);
    for(auto pair:{std::pair{a.dynamicAnimal->torso,b.dynamicAnimal->torso},std::pair{a.dynamicAnimal->tail,b.dynamicAnimal->tail},
        std::pair{a.human.rigid,b.human.rigid},std::pair{a.hull.rigid,b.hull.rigid}}){
        const auto& x=pair.first;const auto& y=pair.second;
        assert(x.body.position==y.body.position&&x.body.velocity==y.body.velocity&&x.angularMomentum==y.angularMomentum);
        assert(x.orientation.x==y.orientation.x&&x.orientation.y==y.orientation.y&&x.orientation.z==y.orientation.z&&x.orientation.w==y.orientation.w);
    }
    assert(a.ledger.humanWork==b.ledger.humanWork&&a.ledger.animalWork==b.ledger.animalWork&&a.ledger.pilotWork==b.ledger.pilotWork);
}
static LivingWaterScene replay(const scalevr::LabWorld& world,const WaterArea& area,unsigned hz){
    auto s=fixture(area),control=s;TerrainSceneGuard guard{world,area};
    for(unsigned i=0;i<hz;++i){
        auto ns=std::chrono::nanoseconds((i+1)*1000000000LL/hz-i*1000000000LL/hz);
        const auto r=s.advanceGuarded(ns,[](auto){return input();},guard);
        const auto c=control.advance(ns,[](auto){return input();});
        assert(!r.rejected&&!r.discarded&&!c.rejected&&!c.discarded);
    }
    assert(s.clock.ticks()==120&&s.ledger.committed==120);same(s,control);return s;
}
int main(){
    scalevr::LabWorld flat(true);flat.base.fill(-7.);
    WaterArea area(flat);area.surface=0.;
    const auto a=replay(flat,area,72),b=replay(flat,area,90),c=replay(flat,area,120);
    same(a,b);same(a,c);
    auto s=fixture(area);TerrainSceneGuard guard{flat,area};
    // Move the inactive placeholder into invalid terrain, but keep both
    // physical segments valid. Actual active body geometry controls admission.
    s.animal.rigid.body.position.y=-8.;
    assert(s.advanceGuarded(8333334ns,[](auto){return input();},guard).stepped==1);
    // Raise the four canonical roof vertices under the real animal only.
    // A single corner at -2 m in the initial test did not intersect the
    // interpolated swept proxy; use a known intersecting flat roof cell.
    s=fixture(area);const auto before=s;
    const int x=scalevr::TerrainRadius+2,z=scalevr::TerrainRadius-8;
    for(int dz=0;dz<=1;++dz)for(int dx=0;dx<=1;++dx)
        flat.base[(z+dz)*scalevr::GridStride+x+dx]=-1.;
    auto r=s.advanceGuarded(8333334ns,[](auto){return input();},guard);
    if(!(r.rejected&&s.lastReject==LivingWaterReject::Geometry&&guard.rejectedActor==2&&!guard.last.aboveBed))
        std::cerr<<"EDIT_GATE rejected="<<r.rejected<<" actor="<<guard.rejectedActor<<" bed="<<guard.last.bedClearance<<" reason="<<int(s.lastReject)<<std::endl;
    assert(r.rejected&&s.lastReject==LivingWaterReject::Geometry&&guard.rejectedActor==2&&!guard.last.aboveBed);
    same(s,before);
    flat.base.fill(-7.);
    s=fixture(area);const auto original=s;
    auto pointOnly=[](const Swim3D&,const PointTail&,const PilotedSub&,const Swim3D&,const PointTail&,const PilotedSub&){return true;};
    r=s.advanceGuarded(8333334ns,[](auto){return input();},pointOnly);
    assert(r.rejected&&s.lastReject==LivingWaterReject::Geometry);same(s,original);
    // A guard that can inspect dynamic actors may still reject the staged
    // post-load state. This must discard pressure/body/phase/work together.
    int calls=0;
    auto late=[&](const Swim3D&,const DynamicTail&,const PilotedSub&,const Swim3D&,const DynamicTail&,const PilotedSub&){return ++calls==1;};
    r=s.advanceGuarded(8333334ns,[](auto){return input();},late);
    assert(calls==2&&r.rejected&&s.lastReject==LivingWaterReject::Geometry);same(s,original);
    std::cout<<std::setprecision(12)<<"PASS dynamic canonical guard, 120 exact ticks at 72/90/120, inactive proxy ignored, real bed edit and late rollback; center "<<a.dynamicAnimal->center().z<<" gap "<<a.dynamicAnimal->anchorGap()<<'\n';
}
