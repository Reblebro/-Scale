#include "../src/world.hpp"
#include "../src/settlement.hpp"
#include <cassert>
#include <iostream>
int main(){
    constexpr int n=subdivisions(FineDepth);
    World w([](Cell){return int(Air);});
    w.sculptedTerrain=true;
    const Cell p{10,2*n+10,10};
    const auto old=w.meshVersion({0,0,0}),tree=w.treeVersion({0,0,0});
    w.apply({FineDepth,p,Stone,{},true},false);
    assert(w.meshVersion({0,0,0})>old);
    assert(w.treeVersion({0,0,0})==tree);
    assert(w.architectural({p,FineDepth,Stone}));
    assert(!w.shapedPiece({p,FineDepth,Stone}));
    assert(w.edits().empty());
    const Cell natural=p+Cell{5,0,0};
    w.apply({FineDepth,natural,Stone},false);
    assert(!w.architectural({natural,FineDepth,Stone}));
    assert(w.shapedPiece({natural,FineDepth,Stone}));
    int villages=0,roads=0;
    for(int stage=0;stage<20;++stage){
        assert(settlement::Territories::completedVillages(stage)==villages);
        const int v=settlement::Territories::stageVillage(stage);
        if(settlement::Territories::roadStage(stage)){assert(v<villages);++roads;}
        else {assert(v==villages);++villages;}
    }
    assert(villages==12 && roads==8);
    assert(settlement::Territories::completedVillages(20)==12);
    assert(settlement::Territories::villageMaterial(1,0,0,0)<=Bedrock);
    std::cout<<"PASS: fine cache invalidation, architectural cube shape, connected road scheduling, terrain-valid floors\n";
}
