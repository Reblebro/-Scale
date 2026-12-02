#include "../src/world.hpp"
#include "../src/settlement.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
int main(){
    auto ground=[](Cell p){return p.y<27?Stone:Air;};
    World w(ground);
    const Cell root{-2,30,-3},fine=root*subdivisions(FineDepth)+Cell{12,14,16};
    const Cell other=fine+Cell{1,0,0};
    check(w.restoreEdit({FineDepth,fine,Air})==0,"explicit empty replay");
    check(w.edits().size()==1 && w.playerOwned(FineDepth,fine),"empty intent retained");
    check(w.apply({FineDepth,fine,Stone,{},true},false)==0,"procedural fill rejected");
    check(w.sample(FineDepth,fine).id==Air,"explicit hole persists");
    w.apply({0,root,Timber,{},true},false);
    check(w.sample(FineDepth,fine).id==Air,"coarse procedural fill retains hole");
    check(w.sample(FineDepth,other).id==Timber,"unowned sibling generated");
    check(w.architectural({other,FineDepth,Timber}),"sibling architecture retained");
    w.apply({0,root,Stone,{},true});
    check(w.playerOwned(FineDepth,other),"coarse authored owner");
    w.apply({FineDepth,other,Air},false);
    check(w.sample(FineDepth,other).id==Stone,"finer procedural clear rejected");
    w.apply({FineDepth,other,Air});
    check(w.sample(FineDepth,other).id==Air,"player can override own footprint");
    World replay(ground);
    for(const auto& [tile,edits]:w.saveChunks()){
        (void)tile;
        for(const auto& edit:edits)replay.restoreEdit(edit);
    }
    check(replay.sample(FineDepth,other).id==Air,"mixed-scale replay order");
    replay.apply({0,root,Dirt,{},true},false);
    check(replay.sample(FineDepth,other).id==Air &&
        replay.sample(FineDepth,fine).id==Stone,"ancestor and child survive generation");
    replay.clearEdits();replay.apply({0,root,Clay,{},true},false);
    check(replay.sample(FineDepth,fine).id==Clay,"reset clears intent index");
    World fresh(ground);
    using T=settlement::Territories;
    constexpr std::uint64_t seed=62108432;
    const Vec focus{.5,0,-.75};
    const auto start=floorCell(T::origin(1,seed,focus)*subdivisions(FineDepth));
    const Cell wall=start+Cell{0,2,0},custom=start+Cell{12,3,11},unowned=start+Cell{1,2,0};
    fresh.restoreEdit({FineDepth,wall,Air});
    fresh.restoreEdit({FineDepth,custom,Timber,{},true});
    std::size_t cursor=0;
    while(!T::installVillageSlice(fresh,seed,1,focus,cursor,128)){}
    check(fresh.sample(FineDepth,wall).id==Air,"real village leaves player wall hole");
    check(fresh.sample(FineDepth,custom).id==Timber,"real village retains custom timber");
    check(fresh.sample(FineDepth,unowned).id==T::villageMaterial(1,1,2,0),"unowned city built");
    World again(ground);
    for(const auto& [tile,edits]:fresh.saveChunks()){
        (void)tile;
        for(const auto& edit:edits)again.restoreEdit(edit);
    }
    T::installVillage(again,seed,1,focus);
    check(again.sample(FineDepth,wall).id==Air && again.sample(FineDepth,custom).id==Timber,"saved village regenerates safely");
    std::cout<<"PASS explicit Air, negative coordinates, mixed-scale overlap, sibling generation, reset, real sliced and full village regeneration\n";
}
