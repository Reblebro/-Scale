#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static TrackedPalms palms(double z){
    return {TrackedPalm{{-.30,-.10,z},{0,0,1},{-.30,-.10,z}},
            TrackedPalm{{.30,-.10,z},{0,0,1},{.30,-.10,z}}};
}
static std::optional<double> noFloor(Vec){return {};}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    LabWorld world(true);world.base.fill(-2.);WaterArea area(world);
    TrackedSwimmer swimmer;
    assert(swimmer.enableSharedTerrainWater(world,area));
    assert(swimmer.sharedTerrainRequired&&swimmer.sharedTerrainReady&&!swimmer.sharedTerrainInvalid);
    assert(swimmer.sharedAdmittedCells==400&&swimmer.water.cellSize==.3);
    SwimTerrainContact contact{world};
    Vec center{};bool found=false;double best=std::numeric_limits<double>::infinity();
    for(double z=-9.5;z<=-2.5;z+=.25)for(double x=-3.5;x<=3.5;x+=.25){
        const auto bed=world.height({x,0,z});if(!bed)continue;
        Vec candidate{x,*bed+.90,z};
        if(!area.immersed(candidate,false)||!canonicalWaterColumn(world,candidate,area.surface)||contact(candidate))continue;
        const double score=x*x+(z+6.)*(z+6.);
        if(score<best){best=score;center=candidate;found=true;}
    }
    assert(found);
    const Vec initial=center;
    assert(swimmer.frame(area,center,{},palms(-.35),0,true,noFloor,contact,&world)==Vec{});
    for(int i=1;i<=120;++i){
        const auto delta=swimmer.frame(area,center,{},palms(-.35+.005*i),
            std::int64_t(i)*1000000000/120,true,noFloor,contact,&world);
        assert(leviathan::finite(delta)&&!contact(center+delta));
        center+=delta;
    }
    assert(swimmer.wet&&swimmer.clock.ticks()==120&&swimmer.terrainTicks==120&&
           swimmer.sharedDomainTicks==120&&swimmer.work>0&&swimmer.wetFraction>0);
    assert(center.z<initial.z&&swimmer.sharedDomainMilliseconds>0);
    assert(swimmer.sharedMomentumResidual<1e-8&&swimmer.sharedLedgerResidual<1e-8&&swimmer.sharedTotalWork>0);
    assert(swimmer.sharedDomain.cacheCounters().hits>=360&&swimmer.sharedDomain.cacheCounters().rebuilds==1);
    assert(swimmer.sharedDomain.watchedPageCount()>0&&swimmer.sharedDomain.watchedPageCount()<=4);
    const double meanMs=swimmer.sharedDomainMilliseconds/swimmer.sharedDomainTicks;
    assert(meanMs<10.);
    const auto fieldBeforeLoss=swimmer.water.velocity;
    const Vec trackingBefore=swimmer.sharedTrackingImpulse;
    const Vec momentumBeforeLoss=swimmer.swimmer.rigid.body.momentum();
    auto lost=palms(-.35+.005*120);lost[0].reset();
    assert(swimmer.frame(area,center,{},lost,1008333334,true,noFloor,contact,&world)==Vec{});
    assert(!swimmer.lastTime&&swimmer.swimmer.rigid.body.velocity==Vec{}&&
           swimmer.water.velocity==fieldBeforeLoss);
    assert(length(swimmer.sharedTrackingImpulse-trackingBefore+momentumBeforeLoss)<1e-8);
    assert(swimmer.sharedLedgerResidual<1e-8);
    assert(swimmer.frame(area,center,{},palms(.25),1016666668,true,noFloor,contact,&world)==Vec{});
    assert(swimmer.clock.ticks()==120&&swimmer.lastTime);
    // Raise a distant pool bed. The player's column remains wet, but the
    // active fluid mask changes; the next tick must roll back and invalidate
    // the shared field rather than reinitialize or discard momentum.
    const WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const auto maskBefore=terrainWaterMask(world,footprint,swimmer.water,{0,area.surface,0});
    assert(maskBefore);
    Vec editPosition{};bool editFound=false;
    for(int z=-9;z<=-3&&!editFound;++z)for(int x=-3;x<=3&&!editFound;++x){
        if(std::hypot(double(x)-center.x,double(z)-center.z)<1.5)continue;
        LabWorld probe=world;probe.resources=100;bool applied=true;
        for(int i=0;i<4;++i)applied=probe.edit({double(x),0,double(z)},1,{18,0,18})&&applied;
        if(!applied)continue;
        const auto changed=terrainWaterMask(probe,footprint,swimmer.water,{0,area.surface,0});
        if(changed&&changed->solid!=maskBefore->solid){editPosition={double(x),0,double(z)};editFound=true;}
    }
    assert(editFound);
    world.resources=100;
    for(int i=0;i<4;++i)assert(world.edit(editPosition,1,{18,0,18}));
    const auto maskAfter=terrainWaterMask(world,footprint,swimmer.water,{0,area.surface,0});
    assert(maskAfter&&maskAfter->solid!=maskBefore->solid);
    const auto fieldBeforeEdit=swimmer.water.velocity;
    const auto bodyBeforeEdit=swimmer.swimmer.rigid.body;
    const auto delta=swimmer.frame(area,center,{},palms(.25),1025000002,true,noFloor,contact,&world);
    assert(delta==Vec{}&&swimmer.sharedTerrainInvalid&&!swimmer.lastTime);
    assert(swimmer.sharedLedgerResidual<1e-8);
    assert(swimmer.water.velocity==fieldBeforeEdit&&
           swimmer.swimmer.rigid.body.position==bodyBeforeEdit.position&&
           swimmer.swimmer.rigid.body.velocity==bodyBeforeEdit.velocity);
    std::cout<<"QUEST_SHARED_SWIM admitted_cells="<<swimmer.sharedAdmittedCells
        <<" accepted_ticks="<<swimmer.sharedDomainTicks<<" displacement_m="
        <<length(center-initial)<<" cumulative_stroke_work_J="<<swimmer.sharedTotalWork
        <<" mean_domain_ms="<<meanMs<<" P_residual_Ns="<<swimmer.sharedMomentumResidual
        <<" P_ledger_Ns="<<swimmer.sharedLedgerResidual
        <<" contact_impulse_Ns="<<length(swimmer.sharedContactImpulse)
        <<" tracking_impulse_Ns="<<length(swimmer.sharedTrackingImpulse)
        <<" drag_loss_J="<<swimmer.sharedDissipation
        <<" mask_cache_hits="<<swimmer.sharedDomain.cacheCounters().hits
        <<" mask_cache_rebuilds="<<swimmer.sharedDomain.cacheCounters().rebuilds
        <<" mask_cache_rejections="<<swimmer.sharedDomain.cacheCounters().rejections
        <<" mask_cache_watched_pages="<<swimmer.sharedDomain.watchedPageCount()
        <<" tracking_loss_reset=1 terrain_edit_rollback=1\n"
        <<"PASS actual TrackedSwimmer uses canonical terrain mask, W07 face impulses and W10 pressure/transport on every accepted tick\n";
}
