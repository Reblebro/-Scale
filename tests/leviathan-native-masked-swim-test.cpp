#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static std::optional<double> noFloor(Vec){return {};}
static TrackedPalms hands(double z){
    return {TrackedPalm{{-.30,-.40,-.25},{0,0,1},{-.30,-.40,z}},
            TrackedPalm{{ .30,-.40,-.25},{0,0,1},{ .30,-.40,z}}};
}
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&
        a.angularMomentum==b.angularMomentum&&a.orientation.x==b.orientation.x&&
        a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
int main(){
    LabWorld world(true);WaterArea area(world);
    // This is the verified W12 seeded-pool neighbourhood, not a flattened
    // test tank. The field finder must choose a wholly-wet stationary patch.
    Vec center{-1.25,area.surface-.35,-7.25};
    TrackedSwimmer swimmer;
    assert(swimmer.syncRegion(area,center,{},true,&world));
    assert(swimmer.maskedField.active);
    assert(swimmer.maskedField.admittedCells>=32);
    assert(swimmer.maskedField.cellSize>0&&swimmer.maskedField.cellSize<=.25);
    const auto legacyBefore=swimmer.water.velocity;
    const auto start=center;
    const auto first=hands(0.);
    assert(swimmer.frame(area,center,{},first,0,true,noFloor,SwimTerrainContact{world},&world)==Vec{});
    for(int i=1;i<=24;++i){
        const auto h=hands(.005*i);
        center+=swimmer.frame(area,center,{},h,std::int64_t(i)*1'000'000'000/120,
            true,noFloor,SwimTerrainContact{world},&world);
    }
    assert(swimmer.maskedField.active&&swimmer.maskedField.ticks==24);
    assert(swimmer.ticks==24&&swimmer.terrainTicks==24);
    assert(swimmer.maskedField.totalWork>0&&swimmer.work>0);
    assert(length(swimmer.swimmer.rigid.body.position-area.local(start))>1e-5);
    assert(swimmer.maskedField.maxMomentumResidual<1e-8);
    assert(swimmer.maskedField.peakDivergence<1e-8);
    // The legacy collocated field was not secretly advanced or diffused.
    assert(swimmer.water.velocity==legacyBefore);
    bool faceMotion=false;
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a){
        if(!MaskedTransport::freeFace(swimmer.maskedField.domain.excluded(),i,a))
            assert(swimmer.maskedField.water.velocity[i][a]==0.);
        else if(swimmer.maskedField.water.velocity[i][a]!=0.)faceMotion=true;
    }
    assert(faceMotion);
    const auto fieldBefore=swimmer.maskedField.water.velocity;
    const auto bodyBefore=swimmer.swimmer.rigid;
    const auto ticksBefore=swimmer.maskedField.ticks;
    auto edited=world;edited.base.fill(area.surface+1.);
    auto trial=swimmer.swimmer.rigid;
    const auto rejected=swimmer.maskedField.advance(edited,area,trial,hands(.125),{Vec{0,0,.6},Vec{0,0,.6}});
    assert(rejected==NativeMaskedSwimReject::Geometry);
    assert(same(trial,bodyBefore)&&swimmer.maskedField.water.velocity==fieldBefore&&
        swimmer.maskedField.ticks==ticksBefore);
    // Tracking loss freezes the body, clears its sample history, and records
    // the external tracking impulse rather than silently losing momentum.
    const Vec priorTrackingImpulse=swimmer.maskedField.trackingImpulse;
    TrackedPalms lost=hands(.125);lost[0].reset();
    const auto pBeforeLoss=swimmer.swimmer.rigid.body.momentum();
    const auto beforeLossTicks=swimmer.maskedField.ticks;
    swimmer.frame(area,center,{},lost,250'000'000,true,noFloor,SwimTerrainContact{world},&world);
    assert(!swimmer.lastTime&&swimmer.swimmer.rigid.body.velocity==Vec{});
    assert(swimmer.maskedField.ticks==beforeLossTicks);
    assert(length(swimmer.maskedField.trackingImpulse-priorTrackingImpulse+pBeforeLoss)<1e-8);
    // The old partial-immersion route remains available when no canonical
    // whole-wet field can be admitted; it is not falsely labelled masked.
    TrackedSwimmer fallback;
    Vec edge{-3.8,area.surface-.35,-9.8};
    assert(fallback.syncRegion(area,edge,{},true,&world));
    assert(!fallback.maskedField.active);
    assert(fallback.maskedField.attempted);
    std::cout<<std::setprecision(12)
      <<"NATIVE_MASKED_SWIM cell_m="<<swimmer.maskedField.cellSize
      <<" admitted="<<swimmer.maskedField.admittedCells
      <<" ticks="<<swimmer.maskedField.ticks
      <<" work_J="<<swimmer.maskedField.totalWork
      <<" dissipation_J="<<swimmer.maskedField.dissipation
      <<" pressure_loss_J="<<swimmer.maskedField.pressureLoss
      <<" divergence_s_inv="<<swimmer.maskedField.peakDivergence
      <<" P_residual_Ns="<<swimmer.maskedField.maxMomentumResidual
      <<" travel_m="<<length(swimmer.swimmer.rigid.body.position-area.local(start))
      <<" unsupported_palms="<<swimmer.maskedField.unsupportedPalmSamples
      <<" handoffs="<<swimmer.maskedField.handoffs<<"\\n";
    std::cout<<"PASS native tracked hands, canonical masked face loads, stationary pressure/transport, no legacy diffusion, geometry rollback, tracking impulse ledger and explicit fallback\\n";
}
