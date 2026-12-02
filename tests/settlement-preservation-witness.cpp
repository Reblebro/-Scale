#include "../src/settlement.hpp"
#include <iostream>
#include <stdexcept>
#include <string_view>

using settlement::Territories;
static constexpr std::uint64_t Seed=62108432;
static constexpr int N=subdivisions(FineDepth);
static void require(bool pass,const char* reason){if(!pass)throw std::runtime_error(reason);}
static World fixture(){return World([](Cell){return int(Air);});}
static void restore(const World& source,World& dest){
    // Same ordered chunks and World::restoreEdit entry point now used by campaign load.
    // This isolates terrain intent; does not claim to exercise the save parser.
    for(const auto& [chunk,entries]:source.saveChunks()){
        (void)chunk;
        for(const auto& edit:entries)dest.restoreEdit(edit);
    }
}
static void village(World& w,std::size_t budget){
    std::size_t cursor=0;
    while(!Territories::installVillageSlice(w,Seed,0,Territories::NoFocus,cursor,budget)){}
}
static void road(World& w,std::size_t budget){
    std::size_t cursor=0;
    while(!Territories::installRoadSlice(w,Seed,1,Territories::NoFocus,cursor,budget)){}
}
int main(int argc,char** argv){
    const bool historical=argc==2 && std::string_view(argv[1])=="--expect-known-loss";
    const Cell start=floorCell(Territories::origin(0,Seed)*N);
    const Cell cut=start+Cell{0,4,7};
    const Cell built=start+Cell{40,4,17};
    require(Territories::villageMaterial(0,0,4,7)!=Air,"fixture wall");
    require(Territories::villageMaterial(0,40,4,17)==Air,"fixture clearance");
    int failures=0;
    const auto witness=[&](bool preserved,const char* label){
        std::cout<<(preserved?"PRESERVED ":"LOST ")<<label<<"\n";
        failures+=!preserved;
    };
    {
        auto original=fixture();village(original,256);
        require(original.sample(FineDepth,cut).solid(),"generated wall control");
        require(original.apply({FineDepth,cut,Air})<0,"actual player mining");
        require(original.sample(FineDepth,cut).id==Air,"mined wall absent");
        auto loaded=fixture();restore(original,loaded);
        bool intent=false;
        for(const auto& e:loaded.edits())if(e.level==FineDepth&&e.position==cut&&e.id==Air)intent=true;
        witness(intent,"explicit Air remains in journal after restore onto empty world");
        village(loaded,113);
        witness(loaded.sample(FineDepth,cut).id==Air,"mined wall survives streamed district regeneration");
    }
    {
        auto original=fixture();village(original,256);
        require(original.sample(FineDepth,built).id==Air,"open courtyard control");
        require(original.apply({FineDepth,built,Timber,{},true})>0,"actual player construction");
        auto loaded=fixture();restore(original,loaded);
        require(loaded.sample(FineDepth,built).id==Timber,"construction restored before generation");
        Territories::installVillage(loaded,Seed,0);
        witness(loaded.sample(FineDepth,built).id==Timber,"player timber survives immediate district clearance");
        village(loaded,64);
        witness(loaded.sample(FineDepth,built).id==Timber,"player timber survives repeated sliced clearance");
    }
    {
        auto original=fixture();village(original,256);
        const Cell parentCell=parent(built);
        original.apply({FineDepth-1,parentCell,Clay,{},true});
        original.apply({FineDepth,built,Air});
        auto loaded=fixture();restore(original,loaded);
        require(loaded.sample(FineDepth,built).id==Air,"mixed-tier child Air restores");
        Cell neighbor{};bool found=false;
        for(int x=0;x<4&&!found;++x)for(int y=0;y<4&&!found;++y)for(int z=0;z<4&&!found;++z){
            const Cell q=parentCell*4+Cell{x,y,z};
            const Cell local=q-start;
            if(q!=built && Territories::villageMaterial(0,local.x,local.y,local.z)==Air){neighbor=q;found=true;}
        }
        require(found && loaded.sample(FineDepth,neighbor).id==Clay,"mixed-tier solid neighbor control");
        village(loaded,256);
        witness(loaded.sample(FineDepth,built).id==Air && loaded.sample(FineDepth,neighbor).id==Clay,
                "coarse player volume and later fine Air both survive district generation");
    }
    {
        auto original=fixture();road(original,256);
        const Vec p=Territories::roadPoint(1,.5,Seed);
        const Cell paving=floorCell((p+Vec{0,.1*settlement::Fortress::cell,0})*N);
        require(original.sample(FineDepth,paving).solid(),"road paving control");
        require(original.apply({FineDepth,paving,Air})<0,"actual road mining");
        auto loaded=fixture();restore(original,loaded);road(loaded,173);
        witness(loaded.sample(FineDepth,paving).id==Air,"mined road survives road regeneration");
    }
    std::cout<<"PRESERVATION scenarios=6 failures="<<failures<<"\n";
    if(historical)return failures==6?0:1;
    return failures==0?0:1;
}
