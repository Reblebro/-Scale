#include "../src/leviathan-terrain-water-mask.hpp"
#include "../src/leviathan-quest-swim.hpp"
#include <iostream>
#include <iomanip>
using namespace leviathan;
using namespace scalevr;
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main(){
    // Actual canonical terrain/build/save operations, isolated flat basin.
    LabWorld world(true);world.base.fill(-2.);
    const WetFootprint wet{-10,10,-10,10,2};
    LocalWater field(.25,{4,-2.5,-1});
    auto baseline=terrainWaterMask(world,wet,field,{});
    require(baseline&&baseline->fluid>0&&baseline->geometryBlocked>0,"bed excludes cells");
    require(baseline->fluid+baseline->shell+baseline->geometryBlocked==LocalWater::Count,"complete geometry partition");
    for(int i=0;i<4;++i)require(world.edit({-18,0,-18},-1,{}),"gather construction material");
    const int cell=TerrainRadius*GridSide+TerrainRadius+5;
    require(world.build(cell,1,{}),"canonical underwater construction");
    auto blocked=terrainWaterMask(world,wet,field,{});
    require(blocked&&blocked->fluid<baseline->fluid&&!terrainMaskUnchanged(*baseline,*blocked),"construction closes real fluid cells");
    require(FaceCoupling::sample(field,{5.5,-1.5,.5},baseline->solid).has_value(),"original free stencil");
    require(!FaceCoupling::sample(field,{5.5,-1.5,.5},blocked->solid),"construction blocks actual face support");
    const auto saved=world.encode();
    // Evolve the newly initialized fixed domain; wall-normal values are
    // exactly zero and only free DOFs carry the test's initial current.
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(MaskedTransport::freeFace(blocked->solid,i,a))
            field.velocity[i][a]=a==0?.1:0.;
    const auto initial=MaskedTransport::account(field,blocked->solid,{});
    double maxResidual=0,maxGraph=0;
    for(int tick=0;tick<4;++tick){
        const auto report=MaskedTransport::advance(field,blocked->solid,{},Step,.000001,16,256);
        require(report.accepted&&report.advancedSeconds==Step,"accepted existing masked transport");
        maxResidual=std::max(maxResidual,length(report.momentumResidual));
        maxGraph=std::max(maxGraph,report.graphDivergence);
        require(MaskedTransport::wallCompatible(field,blocked->solid,{}),"zero normal flow through geometry or shell");
    }
    const auto final=MaskedTransport::account(field,blocked->solid,{});
    require(length(final.momentum-initial.momentum)<1e-7&&final.energy<=initial.energy+1e-8,"bounded fixed-mask transport accounting");
    const auto before=field.velocity;
    require(world.build(cell,-1,{}),"canonical removal");
    auto opened=terrainWaterMask(world,wet,field,{});
    require(opened&&terrainMaskUnchanged(*baseline,*opened)&&!terrainMaskUnchanged(*blocked,*opened),"removal invalidates old domain");
    require(field.velocity==before,"geometry queries never remap live field");
    require(world.decode(saved),"actual construction save reload");
    auto restored=terrainWaterMask(world,wet,field,{});
    require(restored&&terrainMaskUnchanged(*blocked,*restored),"saved construction reproduces same occupancy");
    require(world.build(cell,-1,{}),"remove before excavation");
    require(world.edit({5,0,0},-1,{}),"canonical bed excavation");
    auto excavated=terrainWaterMask(world,wet,field,{});
    require(excavated&&excavated->fluid>baseline->fluid,"excavation opens conservative fluid cells");
    require(!terrainMaskUnchanged(*baseline,*excavated)&&field.velocity==before,"excavation requires explicit remap");
    // The actual seeded pool, existing authorized footprint and local
    // water coordinate conversion; do not enlarge or flatten this pool.
    LabWorld seeded(true);WaterArea pool(seeded);
    const WetFootprint authorized{WaterArea::MinX,WaterArea::MaxX,WaterArea::MinZ,WaterArea::MaxZ,pool.surface};
    LocalWater local(.25,{-1.5,-2,-7.5});
    const auto actual=terrainWaterMask(seeded,authorized,local,{0,pool.surface,0});
    require(actual&&actual->fluid>0&&actual->geometryBlocked>0,"actual seeded pool wet mask");
    auto invalid=local;invalid.origin.x=std::numeric_limits<double>::quiet_NaN();
    require(!terrainWaterMask(seeded,authorized,invalid,{0,pool.surface,0}),"invalid metadata rejected");
    std::cout<<std::setprecision(12)<<"PASS canonical construction, removal, excavation, save replay and existing masked transport\n"
        <<"baseline_fluid="<<baseline->fluid<<" construction_fluid="<<blocked->fluid<<" excavated_fluid="<<excavated->fluid
        <<" seeded_pool_fluid="<<actual->fluid<<" seeded_geometry_blocked="<<actual->geometryBlocked<<" shell="<<actual->shell
        <<" max_transport_momentum_residual_Ns="<<maxResidual<<" max_graph_divergence_per_s="<<maxGraph<<" energy_change_J="<<final.energy-initial.energy<<"\n";
}
