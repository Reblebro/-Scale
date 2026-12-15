#include "../src/leviathan-wet-perception.hpp"
#include "../src/vr-water-cells.hpp"
#include "../src/leviathan-quest-swim.hpp"
#include <iostream>
#include <iomanip>
#include <stdexcept>
using namespace leviathan;
using namespace leviathan::behavior;
using namespace scalevr;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static FaceMask maskFor(const LabWorld& world,const WetFootprint& wet,const LocalWater& water,Vec offset){
    const auto geometry=classifyWaterCells(world,wet,water,offset);
    check(geometry.valid,"terrain water classification");
    FaceMask mask{};
    for(int i=0;i<LocalWater::Count;++i)mask[i]=geometry.cells[i]!=WaterCellKind::Wet;
    return mask;
}
int main(){
    // Existing seeded pool: use the actual roof and surface without changing
    // any generated terrain or save. A valid conservative fish placement
    // is selected with the existing W02 geometry-only band query.
    LabWorld seeded(true);WaterArea area(seeded);
    const WetFootprint real{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const auto seedSave=seeded.encode();unsigned placements=0,limited=0;
    WetRouteSensor actual{seeded,real,{0,area.surface,0}};
    for(int z=-9;z<=-3;++z)for(int x=-3;x<=3;++x){
        const Vec pad{.4,.4,.4};
        const auto band=wetPlacementBand(seeded,real,{double(x),0,double(z)},{pad*(-1.),pad},.02);
        if(!band.available)continue;
        ++placements;
        const Vec p{double(x),(band.minY+band.maxY)*.5-area.surface,double(z)};
        const auto distance=actual(p,{0,0,-1},5.,.4);
        check(distance&&*distance>=0.&&*distance<=5.,"invalid seeded clearance");
        if(*distance<5.)++limited;
        const Vec start=p+actual.worldOffset,end=start+Vec{0,0,-*distance};
        check(wetClearance(seeded,real,{{start.x-.4,start.y-.4,end.z-.4},
              {start.x+.4,start.y+.4,start.z+.4}}).clear(),"reported seeded route penetrates solid");
    }
    check(placements>0&&limited>0&&seeded.encode()==seedSave,"seeded geometry witness absent");

    // Controlled flat bed with an explicit offset from water to world.
    // Unlike the seeded pool this fixture has room for a full body stencil.
    LabWorld world(true);world.base.fill(6.);
    const WetFootprint wet{-4,4,-10,-2,10};
    const Vec offset{0,10,0},start{.5,-1.65,-5.5},goal{.5,-1.65,-9};
    WetRouteSensor route{world,wet,offset};
    const auto open=route(start,{0,0,-1},5.,.4);
    check(open&&*open>4.&&*open<=4.1,"flat footprint clearance reference");
    check(!route(start,{0,0,-2},5.,.4)&&!route(start,{0,0,-1},129.,.4),"invalid query accepted");
    const auto before=world.encode();
    LocalWater water(.5,{-3,-3,-9});
    auto mask=maskFor(world,wet,water,offset);
    DynamicTail fish(ReefFish,start);Memory mind{24.};
    auto observation=observeFaceTail(fish,water,mask,0);
    check(observation.waterValid&&observation.current==Vec{},"valid face perception absent");
    auto request=decide(mind,Reef,ReefFish,observation,goal,route);
    check(request.accepted&&request.command.effort>0.&&std::abs(request.command.desiredYaw)<1e-12,
          "straight clear water did not request thrust");
    const auto p0=fish.momentum()+water.momentum();
    const auto first=fish.stepWithLoads(water,{request.command.effort,0.},FaceTailLoads{mask});
    check(first.accepted&&first.motorWork+first.thrustWork>0.&&
          first.motorWork+first.thrustWork<=request.reservedWork+1e-8,"real dynamic face actuation absent");
    check(world.encode()==before,"actuation changed canonical terrain");
    // Build through the real canonical edit interface. Reserve fixture
    // inventory is deliberately sourced from sixteen isolated excavation edits
    // (four resources per block, eight edits max at each vertex).
    for(double x:{-18.,-20.})for(int i=0;i<8;++i)
        check(world.edit({x,0,-18},-1,{}),"fixture excavation");
    const int cell=(TerrainRadius-8)*GridSide+TerrainRadius;
    for(int i=0;i<4;++i)check(world.build(cell,1,{}),"fixture construction");
    const auto edited=world.encode();mask=maskFor(world,wet,water,offset);
    const auto obstructed=route(fish.center(),{0,0,-1},5.,.4);
    check(obstructed&&*obstructed<1.3&&*obstructed>1.0,"new stack not sensed");
    observation=observeFaceTail(fish,water,mask,1);
    check(observation.waterValid,"construction incorrectly destroyed local stencil");
    const auto allowance=mind.remainingJoules;
    request=decide(mind,Reef,ReefFish,observation,goal,route);
    // Steering is not yet qualified on dynamic anatomy. This fixture has
    // an explicit conservative straight-corridor gate, not a steering policy.
    check(request.accepted&&request.mode==Mode::Avoid,"new construction not reflected in decision");
    const auto trial=fish;
    const auto coast=fish.stepWithLoads(water,{0.,0.},FaceTailLoads{mask});
    check(coast.accepted&&coast.motorWork==0.&&coast.thrustWork==0.,"blocked route cannot passively advance");
    check(world.encode()==edited&&mind.remainingJoules<=allowance,"world or allowance invalid");
    const double residual=length(fish.momentum()+water.momentum()-p0);
    check(residual<1e-7,"face momentum residual");
    // Missing or blocked face support is an unobserved state, not an
    // invitation to use the legacy collocated sampler.
    auto missing=mask;missing.fill(true);
    const auto unknown=observeFaceTail(fish,water,missing,2);
    check(!unknown.waterValid,"blocked face data incorrectly accepted");
    request=decide(mind,Reef,ReefFish,unknown,goal,route);
    check(request.accepted&&request.command.effort==0.&&request.reservedWork==0.,"missing face field actuated");
    std::cout<<std::setprecision(12)<<"W04_WET seeded_placements="<<placements<<" limited="<<limited
        <<" open_m="<<*open<<" edited_m="<<*obstructed<<" terrain_queries="<<route.queries
        <<" inspected_cells="<<route.cells<<" motor_J="<<first.motorWork<<" thrust_J="<<first.thrustWork
        <<" passive_travel_m="<<length(fish.center()-trial.center())<<" P_residual_Ns="<<residual<<"\n";
    std::cout<<"PASS canonical terrain clearance, live construction perception, staggered observation and actual dynamic tail loads\n";
}
