#pragma once
#include "vr-world.hpp"

namespace scalevr {
constexpr int ChunkSide=WorldPageSide, ChunksPerSide=WorldPagesPerSide, ChunkCount=WorldPageCount;
static_assert(GridSide%ChunkSide==0);
struct ChunkBounds{int x0,z0,x1,z1;};
inline ChunkBounds chunkBounds(int id){
    int x=(id%ChunksPerSide)*ChunkSide,z=(id/ChunksPerSide)*ChunkSide;
    return {x,z,x+ChunkSide,z+ChunkSide};
}
inline int chunkForCell(int id){return worldPageForCell(id);}
inline double chunkDistance(int id,Vec head){
    auto b=chunkBounds(id);
    double dx=std::max({double(b.x0-TerrainRadius)-head.x,head.x-double(b.x1-TerrainRadius),0.});
    double dz=std::max({double(b.z0-TerrainRadius)-head.z,head.z-double(b.z1-TerrainRadius),0.});
    return std::hypot(dx,dz);
}
inline double streamRadius(double scale,bool arena){
    return std::clamp(std::max(arena?24.:16.,12*scale+4),16.,56.);
}
struct StreamPlan {
    std::array<bool,ChunkCount> resident{},demand{};
    std::array<std::uint64_t,ChunkCount> requestEpoch{};
    // A render request has its own lifetime, unrelated to physical occupancy.
    void observeDemand(const std::array<bool,ChunkCount>& wanted){
        for(int id=0;id<ChunkCount;++id)if(demand[id]!=wanted[id]){
            demand[id]=wanted[id];++requestEpoch[id];
        }
    }
    void invalidateRender(int id){++requestEpoch[id];}
    double radius=16;
    // Keep a warm ring beyond the loaded radius; never unload solely on head turn.
    template<class Load,class Evict>
    void update(Vec head,double scale,bool arena,Load&& load,Evict&& evict){
        if(!finite(head)||!std::isfinite(scale)||scale<=0)return;
        radius=streamRadius(scale,arena);
        for(int id=0;id<ChunkCount;++id)
            if(resident[id]&&chunkDistance(id,head)>radius+ChunkSide){evict(id);resident[id]=false;}
        for(int id=0;id<ChunkCount;++id)
            if(!resident[id]&&chunkDistance(id,head)<=radius){load(id);resident[id]=true;}
    }
    unsigned count()const{return static_cast<unsigned>(std::count(resident.begin(),resident.end(),true));}
    // Conservative readiness test also works at chunk corners.
    bool readyAround(Vec p,double margin)const{
        if(!LabWorld::interior(p)||!std::isfinite(margin)||margin<0)return false;
        for(int id=0;id<ChunkCount;++id)
            if(!resident[id]&&chunkDistance(id,p)<=margin)return false;
        return true;
    }
    int nearestMissing(Vec p)const{
        if(!finite(p))return -1;
        int best=-1;double distance=radius;
        for(int id=0;id<ChunkCount;++id)if(!resident[id]){
            double next=chunkDistance(id,p);
            if(next<=radius&&(best<0||next<distance)){best=id;distance=next;}
        }
        return best;
    }
    double drawableRadius(Vec p)const{
        double result=radius;
        for(int id=0;id<ChunkCount;++id)
            if(!resident[id])result=std::min(result,chunkDistance(id,p));
        return result;
    }
};
inline std::vector<TerrainVertex> chunkTerrain(const LabWorld& world,int id){
    auto b=chunkBounds(id);std::vector<TerrainVertex> v;v.reserve(ChunkSide*ChunkSide*6);
    for(int z=b.z0;z<b.z1;++z)for(int x=b.x0;x<b.x1;++x){
        auto cell=world.cellMesh(x,z);v.insert(v.end(),cell.begin(),cell.end());
    }
    return v;
}
inline std::vector<TerrainVertex> chunkStructures(const LabWorld& world,int id){
    auto b=chunkBounds(id);std::vector<TerrainVertex> v;
    world.appendStructures(v,b.x0,b.z0,b.x1,b.z1);return v;
}
}
