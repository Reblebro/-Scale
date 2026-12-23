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
    using terrain_view_budget::frontierDistance;
    using terrain_view_budget::frontierFog;
    const auto all=[](int,int){return true;};
    const auto missingEast=[](int x,int){return x<1;};
    const auto missingWest=[](int x,int){return x>=0;};
    const auto diagonal=[](int x,int z){return x==0&&z==0;};
    assert(frontierDistance(31.5,8.,1.,0.,120.,missingEast)==.5);
    assert(frontierDistance(.25,8.,-1.,0.,120.,missingWest)==.25);
    assert(frontierDistance(1.,1.,1.,1.,120.,all)==120.);
    assert(std::abs(frontierDistance(30.,30.,1.,1.,120.,diagonal)-std::sqrt(8.))<1.e-10);
    assert(frontierDistance(-1.,1.,1.,0.,120.,missingWest)==0.);
    assert(frontierDistance(1.e20,1.,1.,0.,120.,all)==120.);
    assert(frontierFog(120.,.034,120.)==120.);
    assert(std::abs(frontierFog(120.,.034,.5)-.46)<1.e-10);
    assert(std::abs(frontierFog(120.,.034,0.)-.102)<1.e-10);
    std::cout<<"PASS transient streaming fog: exact grid crossings, bounded known-mesh frontier, unchanged mature view\n";
    std::cout<<"PASS stable near-first submission and exact nearby and edited terrain with bounded far proxy reuse\n";
}
