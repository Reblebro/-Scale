#include "../src/leviathan-terrain-water-mask-cache.hpp"
#include <chrono>
#include <iostream>
#include <iomanip>
using namespace leviathan;
using namespace scalevr;
static void need(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static bool sameMask(const TerrainWaterMask& a,const TerrainWaterMask& b){
    return a.solid==b.solid&&a.fieldOrigin==b.fieldOrigin&&a.waterToWorld==b.waterToWorld&&
        a.cellSize==b.cellSize&&a.density==b.density&&a.cellMass==b.cellMass&&
        a.fluid==b.fluid&&a.shell==b.shell&&a.geometryBlocked==b.geometryBlocked&&
        a.admittedVolume==b.admittedVolume&&a.excludedInteriorVolume==b.excludedInteriorVolume;
}
int main(){try{
    LabWorld world(true);world.base.fill(-2.75);
    for(int i=0;i<4;++i)need(world.edit({-18,0,-18},-1,{}),"prepare canonical construction inventory");
    const WetFootprint wet{-3,3,-3,3,0};
    LocalWater water(.5,{-3,-3,-3});
    TerrainWaterMaskCache cache;
    const auto* first=cache.get(world,wet,water,{});
    need(first&&first->fluid==400,"initial exact terrain mask");
    need(cache.watchedPageCount()==4,"compact watch covers exactly the local 2x2 terrain pages");
    const TerrainWaterMask baseline=*first;
    const auto before=cache.counters();
    const auto* second=cache.get(world,wet,water,{});
    need(second&&sameMask(*first,*second),"same geometry cache hit");
    need(cache.counters().hits==before.hits+1&&cache.counters().rebuilds==before.rebuilds,
         "unchanged tick must not rebuild geometry");

    // A canonical edit in a distant terrain page increments the global
    // save epoch but cannot change this local field's occupancy. Only pages
    // touched by the wet grid need to invalidate the cached mask.
    const auto beforeDistant=cache.counters();
    bool distantEditHit=false;
    need(world.edit({18,0,18},-1,{0,0,0}),"unrelated distant terrain edit");
    const auto* distant=cache.get(world,wet,water,{});
    distantEditHit=distant&&sameMask(*distant,baseline)&&
         cache.counters().rebuilds==beforeDistant.rebuilds&&
         cache.counters().hits==beforeDistant.hits+1;
    need(distantEditHit,"distant page edit must preserve local mask cache hit");

    // Cache hit is not permission to reuse a different lattice, transform,
    // density, cell mass or wet footprint.
    auto moved=water;moved.origin.x+=.25;
    const auto* shifted=cache.get(world,wet,moved,{});
    need(shifted&&cache.counters().rebuilds==2,"shifted local lattice rebuild");
    LocalWater denser(.5,water.origin,1000.);
    const auto* density=cache.get(world,wet,denser,{});
    need(density&&density->solid==baseline.solid&&cache.counters().rebuilds==3,
         "density changes rebuild even when occupancy bits match");
    const auto* translated=cache.get(world,wet,water,{0,.1,0});
    need(translated&&cache.counters().rebuilds==4,"world transform rebuild");
    const WetFootprint higher{wet.minX,wet.maxX,wet.minZ,wet.maxZ,.1};
    const auto* raised=cache.get(world,higher,water,{});
    need(raised&&cache.counters().rebuilds==5,"surface footprint rebuild");

    // Restore the original key, then use the actual LabWorld build API.
    const auto* restored=cache.get(world,wet,water,{});
    need(restored&&sameMask(*restored,baseline),"original key restored");
    const int cell=TerrainRadius*GridSide+TerrainRadius;
    const auto saved=world.encode();
    need(world.build(cell,1,{20,0,20}),"canonical construction build");
    const auto* built=cache.get(world,wet,water,{});
    const auto freshBuilt=terrainWaterMask(world,wet,water,{});
    need(built&&freshBuilt&&sameMask(*built,*freshBuilt)&&built->fluid<baseline.fluid,
         "build generation invalidates cached occupancy");
    need(world.build(cell,-1,{20,0,20}),"canonical construction removal");
    const auto* removed=cache.get(world,wet,water,{});
    need(removed&&sameMask(*removed,baseline),"removal generation restores occupancy");

    // Canonical bed edits and decode invalidate independently of identical
    // saved bytes; cache must never preserve an old terrain revision.
    need(world.edit({-18,0,-18},-1,{}),"prepare one terrain resource");
    need(world.edit({0,0,0},1,{20,0,20}),"canonical bed raise");
    const auto* raisedBed=cache.get(world,wet,water,{});
    const auto freshRaised=terrainWaterMask(world,wet,water,{});
    need(raisedBed&&freshRaised&&sameMask(*raisedBed,*freshRaised)&&!sameMask(*raisedBed,baseline),
         "bed edit invalidates and changes wet occupancy");
    need(world.decode(saved),"canonical save reload");
    const auto* reloaded=cache.get(world,wet,water,{});
    const auto freshReload=terrainWaterMask(world,wet,water,{});
    need(reloaded&&freshReload&&sameMask(*reloaded,*freshReload)&&sameMask(*reloaded,baseline),
         "load generation invalidates and restores exact occupancy");

    auto invalid=water;invalid.origin.x=std::numeric_limits<double>::quiet_NaN();
    need(!cache.get(world,wet,invalid,{})&&!cache.ready(),"invalid field cannot return stale cache");
    const auto* afterInvalid=cache.get(world,wet,water,{});
    need(afterInvalid&&sameMask(*afterInvalid,baseline),"valid request rebuilds after invalidation");

    // A different LabWorld can have identical epoch arrays but different
    // immutable base terrain. Pointer identity must prevent cross-world reuse.
    LabWorld other(true);other.base.fill(-1.75);
    const auto* otherMask=cache.get(other,wet,water,{});
    const auto freshOther=terrainWaterMask(other,wet,water,{});
    need(otherMask&&freshOther&&sameMask(*otherMask,*freshOther)&&
         !sameMask(*otherMask,baseline),"different world identity forces exact rebuild");

    // No geometry cache hit or miss may mutate the live fluid state or save.
    const auto velocity=water.velocity;const auto bytes=world.encode();
    for(int i=0;i<200;++i)need(cache.get(world,wet,water,{}),"repeat cache hit");
    need(water.velocity==velocity&&world.encode()==bytes,"cache is read-only");

    // Compare exact fresh geometry construction against a cache-hit loop.
    constexpr int repeats=120;
    auto t0=std::chrono::steady_clock::now();
    for(int i=0;i<repeats;++i)need(cache.get(world,wet,water,{}),"benchmark cache hit");
    auto t1=std::chrono::steady_clock::now();
    for(int i=0;i<repeats;++i)need(bool(terrainWaterMask(world,wet,water,{})),"benchmark fresh mask");
    auto t2=std::chrono::steady_clock::now();
    const double cachedMs=std::chrono::duration<double,std::milli>(t1-t0).count()/repeats;
    const double freshMs=std::chrono::duration<double,std::milli>(t2-t1).count()/repeats;
    const auto stats=cache.counters();
    need(stats.hits>=320&&stats.rebuilds>=10,"cache counters");
    std::cout<<std::setprecision(12)<<"MASK_CACHE hits="<<stats.hits<<" rebuilds="<<stats.rebuilds
        <<" rejections="<<stats.rejections<<" wet_cells="<<baseline.fluid
        <<" cached_mean_ms="<<cachedMs<<" fresh_mean_ms="<<freshMs
        <<" speedup="<<(cachedMs>0?freshMs/cachedMs:0)<<"\n"
        <<"PASS exact no-edit reuse, distant_edit_hit="<<distantEditHit<<", lattice/transform/mass/surface identity, build/remove/edit/decode invalidation, cross-world rejection and state preservation\n";
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
