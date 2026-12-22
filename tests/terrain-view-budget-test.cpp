#include "../src/terrain-view-budget.hpp"
#include <cassert>
#include <array>
#include <iostream>
int main(){
    using terrain_view_budget::proxyBuild;
    assert(proxyBuild(true,0,1,true,true,false));
    assert(!proxyBuild(false,0,10000,false,false,false));
    assert(!proxyBuild(false,6,18*18,false,false,false));
    assert(proxyBuild(false,6,19*19,false,false,false));
    assert(proxyBuild(false,8,19*19,false,true,true));
    assert(!proxyBuild(false,8,17*17,false,true,true));
    assert(!proxyBuild(false,8,30*30,true,true,true));
    assert(!proxyBuild(false,8,30*30,false,true,false));
    using terrain_view_budget::preferNearFirst;
    assert(!preferNearFirst(false,true));
    assert(!preferNearFirst(false,false));
    assert(!preferNearFirst(true,false));
    assert(preferNearFirst(true,true));
    struct Tile{double distanceSquared;int id;};
    std::array<Tile,7> tiles{{{0,0},{24,1},{3,2},{24,3},{1,4},{8,5},{-1,6}}};
    terrain_view_budget::nearestFirst(tiles.data(),6);
    constexpr std::array<int,7> order{0,4,2,5,1,3,6};
    for(std::size_t i=0;i<order.size();++i)assert(tiles[i].id==order[i]);
    terrain_view_budget::nearestFirst(tiles.data(),0);
    terrain_view_budget::nearestFirst(tiles.data(),1);
    std::cout<<"PASS stable near-first submission and exact nearby and edited terrain with bounded far proxy reuse\n";
}
