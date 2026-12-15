#include "../src/vr-stream.hpp"
#include <cassert>
#include <iostream>
using namespace scalevr;
int main(){
    LabWorld full,lazy(true);
    assert(lazy.terrain.empty()&&lazy.structures.empty());
    for(int id=0;id<ChunkCount;++id){
        auto mesh=chunkTerrain(lazy,id);auto b=chunkBounds(id);std::size_t n=0;
        for(int z=b.z0;z<b.z1;++z)for(int x=b.x0;x<b.x1;++x)
            for(int k=0;k<6;++k){
                auto a=mesh[n++],v=full.terrain[(z*GridSide+x)*6+k];
                assert(a.x==v.x&&a.y==v.y&&a.z==v.z&&a.r==v.r&&a.g==v.g&&a.b==v.b);
            }
    }
    auto a=full.terrainRay({5.25,0,5.25},{0,-1,0},8),b=lazy.terrainRay({5.25,0,5.25},{0,-1,0},8);
    assert(a&&b&&a->triangle==b->triangle&&a->distance==b->distance);
    StreamPlan plan;unsigned loads=0,evictions=0;
    auto load=[&](int){++loads;};auto evict=[&](int){++evictions;};
    plan.update({0,0,0},1,false,load,evict);auto initial=plan.count();
    assert(initial>0&&initial<ChunkCount&&loads==initial);
    plan.update({0,0,0},1,false,load,evict);assert(loads==initial&&evictions==0);
    const Vec edit{-18,0,-18},head{0,0,0};
    for(int i=0;i<4;++i)assert(lazy.edit(edit,-1,head));
    const int cell=(TerrainRadius-18)*GridSide+(TerrainRadius-18),id=chunkForCell(cell);
    assert(lazy.build((TerrainRadius-16)*GridSide+TerrainRadius-16,1,head));
    auto snapshot=lazy.encode();auto before=chunkTerrain(lazy,id);
    plan.update({-24,0,-24},1,false,load,evict);assert(plan.resident[id]);
    plan.update({24,0,24},1,false,load,evict);assert(!plan.resident[id]&&evictions>0);
    plan.update({-24,0,-24},1,false,load,evict);assert(plan.resident[id]);
    auto after=chunkTerrain(lazy,id);assert(before.size()==after.size());
    for(size_t i=0;i<before.size();++i)assert(before[i].y==after[i].y);
    assert(lazy.encode()==snapshot&&lazy.valid()&&lazy.terrain.empty());
    LabWorld restored(true);assert(restored.decode(snapshot)&&restored.encode()==snapshot&&restored.terrain.empty());
    std::size_t structures=0;for(int c=0;c<ChunkCount;++c)structures+=chunkStructures(restored,c).size();assert(structures==36);
    plan.update({0,0,0},4,true,load,evict);assert(plan.count()==ChunkCount);
    std::cout<<"PASS lazy terrain, exact ray parity, eviction/reload, edit and construction preservation; initial resident "<<initial<<"/"<<ChunkCount<<"\n";
}
