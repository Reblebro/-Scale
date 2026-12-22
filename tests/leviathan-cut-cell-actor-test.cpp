#include "../src/leviathan-cut-cell-flow.hpp"
#include "../src/leviathan-quest-swim.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace leviathan::cutcell;
int main(){
    scalevr::LabWorld world(true);WaterArea area(world);TrackedSwimmer swimmer;
    assert(swimmer.enableSharedTerrainWater(world,area));
    const scalevr::WetFootprint wet{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const auto geo=measure(world,wet,swimmer.water,swimmer.sharedWorldOffset);
    const auto p=Pressure::build(geo);assert(p);
    unsigned accepted=0,incomplete=0,failures=0;
    double maxLinear=0.,maxAngular=0.;
    Vec first{};
    // Fixed deterministic grid of upright native-section poses, not the
    // unavailable W06 baseline pose list. Exercise 400 actually supported ticks.
    for(int iz=4;iz<68&&accepted<400;++iz)for(int ix=4;ix<68&&accepted<400;++ix)
        for(int iy=0;iy<5&&accepted<400;++iy){
            RigidSwimBody human;
            human.body.position={geo.origin.x+ix*.05,wet.surface-.45-iy*.0075,geo.origin.z+iz*.05};
            human.body.velocity={.12,-.02,.045};
            const auto loads=ActorTick::human(geo,world,human,0);
            incomplete+=loads.excluded>0;
            if(loads.count!=4||loads.wet!=4)continue;
            ActorTick::State tick(*p);tick.activeActors=1;tick.actors[0]=human;
            const auto r=ActorTick::advance(*p,tick,std::span(loads.loads.data(),loads.count),&world);
            if(!r.accepted){
                if(!failures)std::cerr<<"first supported failure="<<unsigned(r.failure)<<" linear="<<r.linearResidual
                    <<" angular="<<r.angularResidual<<" energy="<<r.before.kinetic<<" -> "<<r.after.kinetic<<"\n";
                ++failures;continue;
            }
            assert(r.loads[0]==4&&r.excluded[0]==0&&tick.ticks==1&&tick.water.velocity!=Pressure::Field{});
            assert(r.after.kinetic<=r.before.kinetic);
            maxLinear=std::max(maxLinear,r.linearResidual);maxAngular=std::max(maxAngular,r.angularResidual);
            if(!accepted)first=human.body.position;
            ++accepted;
        }
    std::cout<<"four_section_accepted="<<accepted<<" incomplete_candidates="<<incomplete
             <<" failures="<<failures<<" max_linear="<<maxLinear<<" max_angular="<<maxAngular<<std::endl;
    assert(accepted==400&&incomplete>0&&failures==0);
    RigidSwimBody human;human.body.position=first;human.body.velocity={.11,0.,.06};
    auto sections=ActorTick::human(geo,world,human,0);assert(sections.count==4);
    Vec near{};bool found=false;
    for(int a=0;a<4&&!found;++a)for(int iz=-4;iz<=4&&!found;++iz)for(int ix=-4;ix<=4&&!found;++ix){
        const Vec test=sections.loads[a].to+Vec{.025*ix,0.,.025*iz};
        if(ActorTick::swept(geo,test-Vec{.01,0.,0.},test+Vec{.01,0.,0.},&world,true)){near=test;found=true;}
    }
    assert(found);
    ActorTick::State tick(*p);tick.activeActors=4;
    for(unsigned i=0;i<4;++i){tick.actors[i]=human;tick.actors[i].body.mass=30.+15.*i;}
    std::array<ActorTick::Load,8> all{};
    std::copy_n(sections.loads.begin(),4,all.begin());
    all[4]={1,ActorTick::Kind::Palm,near+Vec{-.01,0.,0.},near+Vec{.01,0.,0.},.08};
    all[5]={2,ActorTick::Kind::Fish,near,near,.06};
    all[6]={3,ActorTick::Kind::Hull,near,near,.09};
    all[7]={1,ActorTick::Kind::Palm,near,{near.x,wet.surface,near.z},.08};
    const auto before=tick.water;
    const auto rejected=ActorTick::advance(*p,tick,all,&world,128,1);
    assert(!rejected.accepted&&rejected.failure==ActorTick::Failure::Pressure&&tick.ticks==0&&tick.water==before);
    assert(tick.actors[0].body.velocity==human.body.velocity);
    const auto mixed=ActorTick::advance(*p,tick,all,&world);
    assert(mixed.accepted&&tick.ticks==1);
    const std::array<unsigned,4> expected{4,1,1,1};assert(mixed.loads==expected&&mixed.excluded[1]==1);
    assert(mixed.linearResidual<1e-9&&mixed.angularResidual<1e-9&&mixed.after.kinetic<=mixed.before.kinetic);
    const auto saved=tick.water;
    // No filesystem saves: a real identical-byte decode invalidates a
    // previous geometry snapshot and the transaction's actor/field state.
    assert(world.decode(world.encode()));
    const auto stale=ActorTick::advance(*p,tick,all,&world);
    assert(!stale.accepted&&stale.failure==ActorTick::Failure::GeometryChanged&&tick.ticks==1&&tick.water==saved);
    const auto rebuilt=measure(world,wet,swimmer.water,swimmer.sharedWorldOffset);
    assert(rebuilt.valid&&rebuilt.loadGeneration!=geo.loadGeneration&&rebuilt.cellVolume==geo.cellVolume);
    auto higher=swimmer.water;higher.density*=2.;higher.cellMass*=2.;
    const auto densityChanged=measure(world,wet,higher,swimmer.sharedWorldOffset);
    assert(densityChanged.valid&&densityChanged.density!=geo.density&&densityChanged.cellMass!=geo.cellMass);
    assert(measure(world,wet,swimmer.water,swimmer.sharedWorldOffset+Vec{.001,0,0}).origin!=geo.origin);
    std::cout<<"mixed actors accepted with unsupported swept palm excluded; atomic budget and stale geometry rejection\n";
}
