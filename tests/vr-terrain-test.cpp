#include "../src/vr-terrain.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace scalevr;
    auto mesh=terrainPatch();
    assert(mesh.size()==64u*64u*6u);
    assert(std::abs(ground(0,0)+1.65)<1e-9);
    for(const auto& v:mesh){
        assert(std::isfinite(v.y)&&std::abs(v.x)<=32&&std::abs(v.z)<=32);
        assert(std::abs(v.y-ground(v.x,v.z))<1e-5);
        assert(v.r>=0&&v.g>=0&&v.b>=0);
    }
    auto same=terrainPatch(),other=terrainPatch(123);
    bool different=false;
    for(size_t i=0;i<mesh.size();++i){
        assert(mesh[i].x==same[i].x&&mesh[i].y==same[i].y&&mesh[i].z==same[i].z);
        different|=mesh[i].y!=other[i].y;
    }
    assert(different);
    std::cout<<"PASS shared !Scale height field, deterministic bounded headset terrain and continuous roof vertices\n";
}
