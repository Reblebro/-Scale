#include "../src/vr-selection.hpp"
#include <cassert>
#include <iostream>
using namespace scalevr;
int main(){
    const auto mesh=terrainPatch();
    auto hit=selectTerrain(mesh,{0,0,0},{0,-1,0});
    assert(hit&&std::abs(hit->point.y+1.65)<1e-5&&std::abs(hit->distance-1.65)<1e-5);
    assert(!selectTerrain(mesh,{0,0,0},{0,1,0}));
    assert(!selectTerrain(mesh,{0,0,0},{0,-1,0},1));
    assert(!selectTerrain(mesh,{40,0,40},{0,-1,0}));
    assert(!selectTerrain(mesh,{0,0,0},{}));
    auto edge=selectTerrain(mesh,{.25,0,.25},{0,-2,0});
    assert(edge&&std::abs(edge->point.x-.25)<1e-9);
    const std::vector<TerrainVertex> triangles={
        {-1,-2,-1,0,0,0},{1,-2,-1,0,0,0},{0,-2,1,0,0,0},
        {-1,-1,-1,0,0,0},{1,-1,-1,0,0,0},{0,-1,1,0,0,0}};
    auto nearest=selectTerrain(triangles,{0,0,0},{0,-1,0});
    assert(nearest&&nearest->triangle==1&&std::abs(nearest->distance-1)<1e-9);
    SelectionTrigger trigger;
    assert(!trigger.press(1,true));assert(!trigger.press(0,true));
    assert(trigger.press(.9,true));assert(!trigger.press(1,true));
    assert(!trigger.press(0,false));assert(!trigger.press(.9,true));
    assert(!trigger.press(.1,true));assert(trigger.press(.8,true));
    std::cout<<"PASS exact rendered-terrain hit, nearest triangle, bounded reach and tracking-safe trigger\n";
}
