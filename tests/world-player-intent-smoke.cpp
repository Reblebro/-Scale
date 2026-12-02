#include "../src/world.hpp"
#include <iostream>
#include <stdexcept>

static void check(bool pass,const char* why){if(!pass)throw std::runtime_error(why);}
int main(){
    const auto base=[](Cell){return int(Air);};
    World before(base);
    const Cell root{-3,40,4},hole=root*subdivisions(2)+Cell{1,2,3};
    const Cell sibling=hole+Cell{1,0,0},other=root+Cell{1,0,0};
    check(before.apply({2,hole,Stone,{},true},false)==volume(2),"procedural wall fixture");
    check(before.apply({2,hole,Air})==-volume(2),"player mines generated wall");
    check(before.apply({0,other,Timber,{},true})==volume(0),"player builds timber");
    const auto chunks=before.saveChunks();
    World loaded(base);
    const auto initialRevision=loaded.revision();
    for(const auto& [chunk,edits]:chunks)for(const auto& edit:edits)loaded.restore(edit);
    check(loaded.edits().size()==2,"saved Air survives no-op replay");
    check(loaded.revision()==initialRevision+1,"intent-only replay does not dirty mesh");
    check(loaded.playerEditIntersects(2,hole)&&loaded.playerEditIntersects(0,root),"owned descendant overlaps ancestor");
    check(!loaded.playerEditIntersects(2,sibling),"unowned sibling remains free");
    check(loaded.apply({2,hole,Stone,{},true},false)==0&&loaded.sample(2,hole).id==Air,"generation cannot refill saved hole");
    check(loaded.apply({1,parent(hole),Stone,{},true},false)==0,"coarse generator cannot erase fine hole");
    check(loaded.apply({0,root,Stone,{},true},false)==0,"root generator cannot erase fine hole");
    check(loaded.apply({2,sibling,Stone,{},true},false)==volume(2),"generator still fills unowned sibling");
    const Cell fine=other*subdivisions(FineDepth)+Cell{3,4,5};
    check(loaded.apply({FineDepth,fine,Air},false)==0&&loaded.sample(FineDepth,fine).id==Timber,"generated child cannot erase authored parent");
    check(loaded.architectural({other,0,Timber}),"authored shape remains architectural");
    check(loaded.apply({2,hole,Quartz,{},true})==volume(2),"player can replace their own edit");
    World again(base);
    for(const auto& [chunk,edits]:loaded.saveChunks())for(const auto& edit:edits)again.restore(edit);
    check(again.sample(2,hole).id==Quartz&&again.apply({2,hole,Air},false)==0,"latest authored replacement survives second reload");
    check(again.sample(2,sibling).id==Air,"generated sibling not leaked to save");
    check(again.apply({2,sibling,Air})==0&&!again.playerEditIntersects(2,sibling),"normal no-op does not invent ownership");
    again.restore({0,other+Cell{1,0,0},Air});
    check(again.playerEditIntersects(FineDepth,(other+Cell{1,0,0})*subdivisions(FineDepth)),"explicit coarse Air protects descendants");
    again.clearEdits();
    check(again.edits().empty()&&!again.playerEditIntersects(0,root),"clearing world resets ownership");
    check(again.apply({2,hole,Stone},false)==volume(2),"new generation works after reset");
    std::cout<<"PASS world intent: no-op Air, mixed-scale ancestry, negative coordinates, unowned siblings, repeated reload, reset\n";
}
