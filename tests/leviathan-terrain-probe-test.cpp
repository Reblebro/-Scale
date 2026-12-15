#include "../src/leviathan-terrain-probe.hpp"
#include <iostream>
#include <iomanip>
using namespace leviathan;
using namespace std::chrono_literals;
static void need(bool b,const char* why){if(!b)throw std::runtime_error(why);}
int main(){try{
    scalevr::LabWorld world(true);const auto saved=world.encode();
    auto start=TerrainWaterProbe::seeded(world);need(bool(start),"seeded patch has no supported probe");
    auto a=*start,off=a,grouped=a;
    const auto p=a.probe.body.position;
    const auto initial=MaskedTransport::account(a.water,a.blocked(),{}).momentum+a.probe.body.momentum();
    for(int n=0;n<8;++n){
        auto r=a.advance(world,25ms,{1,0,0});
        if(r.rejected)std::cerr<<"REJECT tick="<<a.clock.ticks()<<" reason="<<static_cast<int>(a.lastReject)<<"\n";
        need(r.stepped==3&&!r.rejected&&!r.discarded,"terrain powered tick");
        need(off.advance(world,25ms,{}).stepped==3,"idle");
    }
    for(int n=0;n<4;++n)need(grouped.advance(world,50ms,{1,0,0}).stepped==6,"grouped cadence");
    need(a.probe.body.position==grouped.probe.body.position&&a.water.velocity==grouped.water.velocity&&a.work==grouped.work&&a.anchorReaction==grouped.anchorReaction,"grouped replay mismatch");
    need(a.clock.ticks()==24&&off.clock.ticks()==24&&off.probe.body.position==p&&a.probe.body.position.x>p.x&&a.work>0,"powered contrast");
    const auto final=MaskedTransport::account(a.water,a.blocked(),{}).momentum+a.probe.body.momentum()+a.anchorReaction;
    need(length(final-initial)<1e-7&&a.peakDivergence<=1e-8,"anchor accounting");
    for(int i=0;i<LocalWater::Count;++i)for(int c=0;c<3;++c)
        if(!MaskedTransport::freeFace(a.blocked(),i,c))need(a.water.velocity[i][c]==0.,"boundary leak");
    auto before=a;auto invalid=a.advance(world,25ms,{2,0,0});
    need(invalid.rejected&&!invalid.stepped&&a.water.velocity==before.water.velocity&&a.probe.body.position==before.probe.body.position&&a.work==before.work&&a.anchorReaction==before.anchorReaction,"invalid command rollback");
    // Raise canonical terrain in the test copy to guarantee an occupancy change.
    // No mutation of the actual seeded world or its persisted bytes.
    auto changed=world;changed.base.fill(a.footprint.surface+1.);
    auto blocked=a.advance(changed,25ms,{1,0,0});
    need(blocked.rejected&&(a.lastReject==TerrainWaterProbe::Reject::Geometry||a.lastReject==TerrainWaterProbe::Reject::Support)&&a.water.velocity==before.water.velocity&&a.probe.body.position==before.probe.body.position&&a.work==before.work,"changed geometry rollback");
    need(world.encode()==saved,"world modified");
    std::cout<<std::setprecision(12)<<"TERRAIN_TEST wet_cells="<<a.wetCells<<" ticks="<<a.clock.ticks()<<" displacement_m="<<length(a.probe.body.position-p)
       <<" work_J="<<a.work<<" anchor_residual_Ns="<<length(final-initial)<<" divergence_s_inv="<<a.peakDivergence<<"\n";
    std::cout<<"PASS seeded terrain, sealed mask, powered and idle control, exact cadence, rollback and world preservation\n";
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
