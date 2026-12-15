#include "../src/vr-water-cells.hpp"
#include "../src/leviathan-living-water.hpp"
#include <cassert>
#include <iostream>
using namespace scalevr;
using namespace leviathan;
using K=WaterCellKind;
static void counts(const char* label,const WaterCellGeometry& g){
    assert(g.valid);
    unsigned total=0;for(auto k:{K::Unavailable,K::Solid,K::Dry,K::Wet,K::Mixed})total+=g.count(k);
    assert(total==LocalWater::Count);
    std::cout<<label<<" wet="<<g.count(K::Wet)<<" solid="<<g.count(K::Solid)<<" dry="<<g.count(K::Dry)
        <<" mixed="<<g.count(K::Mixed)<<" unavailable="<<g.count(K::Unavailable)<<"\n";
}
int main(){
    std::cout<<std::unitbuf;
    LabWorld world(true);world.base.fill(-2.);
    const WetFootprint wet{-3,3,-3,3,0};
    LocalWater grid(.5,{-3,-3,-3});
    auto flat=classifyWaterCells(world,wet,grid,{});
    counts("FLAT",flat);
    assert(flat.count(K::Solid)==288&&flat.count(K::Wet)==576&&flat.count(K::Dry)==864&&flat.count(K::Mixed)==0);
    auto cut=classifyWaterCells(world,{-2.75,3,-3,3,.25},grid,{});
    counts("CUT",cut);assert(cut.count(K::Mixed)>0);
    const auto old=world.encode();
    // Real canonical edit crosses a page seam. Same-content restoration
    // changes no classifications; temporary edits do change them.
    assert(world.edit({-2,0,-2},-1,{20,0,20}));
    auto edited=classifyWaterCells(world,wet,grid,{});
    assert(edited.valid&&edited.cells!=flat.cells);
    assert(world.decode(old)&&classifyWaterCells(world,wet,grid,{}).cells==flat.cells);
    for(int i=0;i<4;++i)assert(world.edit({-18,0,-18},-1,{}));
    const int block=(TerrainRadius+1)*GridSide+TerrainRadius+1;
    assert(world.build(block,1,{20,0,20}));
    auto built=classifyWaterCells(world,wet,grid,{});
    assert(built.valid&&built.count(K::Mixed)>flat.count(K::Mixed));
    const auto saved=world.encode();
    assert(world.build(block,-1,{20,0,20})&&world.decode(saved));
    assert(classifyWaterCells(world,wet,grid,{}).cells==built.cells);
    // An integer-cell patch shift must preserve geometry classification
    // for every shared cell (including construction and cut cells).
    LocalWater shifted(.5,{-2.5,-3,-3.5});
    const auto moved=classifyWaterCells(world,wet,shifted,{});
    unsigned shared=0;
    for(int z=1;z<12;++z)for(int y=0;y<12;++y)for(int x=0;x<11;++x){
        assert(moved.cells[LocalWater::index(x,y,z)]==built.cells[LocalWater::index(x+1,y,z-1)]);++shared;
    }
    LabWorld actual(true);WaterArea area(actual);LivingWaterScene scene(area);
    const auto original=actual.encode();const auto field=scene.water.velocity;
    const WetFootprint pool{WaterArea::MinX,WaterArea::MaxX,WaterArea::MinZ,WaterArea::MaxZ,area.surface};
    const auto canonical=classifyWaterCells(actual,pool,scene.water,{0,area.surface,0});
    counts("SEEDED_SCENE",canonical);
    // The production 1.5 m lattice can be coarser than pool depth.
    // Do not require a wholly wet cell if the canonical geometry has none.
    assert(canonical.count(K::Mixed)>0);
    LocalWater fine(.75,{-4.5,-5.25,-10.5});
    const auto refined=classifyWaterCells(actual,pool,fine,{0,area.surface,0});
    counts("SEEDED_REFINED",refined);
    assert(refined.count(K::Wet)>0&&refined.count(K::Mixed)>0);
    assert(actual.encode()==original&&scene.water.velocity==field);
    auto invalid=scene.water;invalid.origin.x=std::numeric_limits<double>::infinity();
    assert(!classifyWaterCells(actual,pool,invalid,{0,area.surface,0}).valid);
    LocalWater remote(.5,{30,-3,-3});
    assert(classifyWaterCells(actual,pool,remote,{}).count(K::Unavailable)>0);
    std::cout<<"PASS canonical geometry-only classification and "<<shared<<" exact shifted overlap cells; no water/body mutations\n";
}
