#pragma once
#include "vr-world.hpp"
#include <condition_variable>
#include <mutex>
#include <compare>
#include <thread>

namespace scalevr {
inline constexpr int StreamCell=16, StreamRadius=2;
inline constexpr std::size_t StreamMax=(2*StreamRadius+1)*(2*StreamRadius+1);
struct ChunkKey {
    int x{},z{};
    auto operator<=>(const ChunkKey&)const=default;
};
inline std::optional<ChunkKey> chunkKey(Vec p){
    if(!finite(p)||std::abs(p.x)>1000000.||std::abs(p.z)>1000000.)return {};
    return ChunkKey{int(std::floor(p.x/StreamCell)),int(std::floor(p.z/StreamCell))};
}
inline bool coreChunk(ChunkKey k){
    constexpr int n=TerrainRadius/StreamCell;
    static_assert(TerrainRadius%StreamCell==0);
    return k.x>=-n&&k.x<n&&k.z>=-n&&k.z<n;
}
inline bool inWindow(ChunkKey a,ChunkKey b){
    return std::abs(a.x-b.x)<=StreamRadius&&std::abs(a.z-b.z)<=StreamRadius;
}
inline std::array<ChunkKey,StreamMax> chunkOrder(ChunkKey center){
    std::array<ChunkKey,StreamMax> keys{};
    std::size_t i=0;
    for(int range=0;range<=StreamRadius;++range)
        for(int z=-range;z<=range;++z)for(int x=-range;x<=range;++x)
            if(std::max(std::abs(x),std::abs(z))==range)keys[i++]={center.x+x,center.z+z};
    return keys;
}
inline constexpr std::size_t CoreChunkVertices=StreamCell*StreamCell*6;
inline std::array<TerrainVertex,CoreChunkVertices> snapshotChunk(const LabWorld& world,ChunkKey k){
    std::array<TerrainVertex,CoreChunkVertices> out{};
    if(!coreChunk(k))return out;
    const int x=k.x*StreamCell+TerrainRadius,z=k.z*StreamCell+TerrainRadius;
    for(int row=0;row<StreamCell;++row){
        const auto first=std::size_t(((z+row)*GridSide+x)*6);
        std::copy_n(world.terrain.begin()+first,StreamCell*6,out.begin()+row*StreamCell*6);
    }
    return out;
}
inline std::pair<ChunkKey,std::size_t> chunkCell(std::size_t i){
    const int x=int(i%GridSide),z=int(i/GridSide);
    return {{x/StreamCell-TerrainRadius/StreamCell,z/StreamCell-TerrainRadius/StreamCell},
            std::size_t(z%StreamCell*StreamCell+x%StreamCell)};
}
inline std::vector<TerrainVertex> generateBackdrop(ChunkKey key,std::uint64_t seed=LabSeed){
    // A coarse interior, with exact one-unit perimeter samples. Neighbors
    // share the same edge even when they use the full editable terrain mesh.
    constexpr int step=4;
    const int ox=key.x*StreamCell,oz=key.z*StreamCell,limitX=ox+StreamCell,limitZ=oz+StreamCell;
    std::array<double,(StreamCell+1)*(StreamCell+1)> heights{};
    std::array<bool,heights.size()> ready{};
    const double origin=natural::surfaceHeight(SpawnX,SpawnZ,seed);
    auto vertex=[&](int x,int z){
        const int i=(z-oz)*(StreamCell+1)+x-ox;
        if(!ready[i]){heights[i]=natural::surfaceHeight(x+SpawnX,z+SpawnZ,seed)-origin-1.65;ready[i]=true;}
        return Vec{double(x),heights[i],double(z)};
    };
    std::vector<TerrainVertex> out;
    out.reserve(384);
    for(int z=oz;z<limitZ;z+=step)for(int x=ox;x<limitX;x+=step){
        const Vec center=vertex(x+step/2,z+step/2);
        auto wedge=[&](Vec a,Vec b){
            const Vec n=unit(cross(b-center,a-center));
            const double shade=std::clamp(.55+.45*dot(n,unit({.4,1,.3})),.40,1.);
            const double wash=.90+.10*(natural::hash(x,z,seed,33)&255)/255.;
            for(Vec p:{center,b,a})out.push_back({float(p.x),float(p.y),float(p.z),
                float(.20*shade*wash),float(.32*shade*wash),float(.24*shade*wash)});
        };
        const int top=z==oz?1:step,bottom=z+step==limitZ?1:step;
        const int left=x==ox?1:step,right=x+step==limitX?1:step;
        for(int n=0;n<step;n+=top)wedge(vertex(x+n,z),vertex(x+n+top,z));
        for(int n=0;n<step;n+=right)wedge(vertex(x+step,z+n),vertex(x+step,z+n+right));
        for(int n=0;n<step;n+=bottom)wedge(vertex(x+step-n,z+step),vertex(x+step-n-bottom,z+step));
        for(int n=0;n<step;n+=left)wedge(vertex(x,z+step-n),vertex(x,z+step-n-left));
    }
    return out;
}

struct BackdropResult {ChunkKey key;std::vector<TerrainVertex> mesh;};
// At most one request and one result; the render thread never waits on the
// worker. Only the render thread owns GL objects or the editable LabWorld.
class BackdropWorker {
    std::mutex mutex;
    std::condition_variable signal;
    bool stopping=false,busy=false;
    std::optional<ChunkKey> task;
    std::optional<BackdropResult> result;
    std::thread worker;
    void run(){
        std::unique_lock lock(mutex);
        for(;;){
            signal.wait(lock,[&]{return stopping||task.has_value();});
            if(stopping)return;
            const auto key=*task;
            task.reset();
            lock.unlock();
            std::vector<TerrainVertex> mesh;
            try{mesh=generateBackdrop(key);}catch(const std::exception&){}
            lock.lock();
            if(stopping)return;
            result=BackdropResult{key,std::move(mesh)};busy=false;
        }
    }
public:
    BackdropWorker():worker([this]{run();}){}
    ~BackdropWorker(){
        {std::lock_guard lock(mutex);stopping=true;}
        signal.notify_one();
        worker.join();
    }
    bool request(ChunkKey k){
        std::unique_lock lock(mutex,std::try_to_lock);
        if(!lock||busy||result||coreChunk(k))return false;
        task=k;busy=true;signal.notify_one();return true;
    }
    std::optional<BackdropResult> poll(){
        std::unique_lock lock(mutex,std::try_to_lock);
        if(!lock||!result)return {};
        auto out=std::move(result);result.reset();return out;
    }
};
}
