#include "../src/vr-stream.hpp"
#include <cassert>
#include <chrono>
#include <cstring>
#include <iostream>
#include <map>
#include <set>

int main(){
    using namespace scalevr;
    static_assert(StreamMax==25);
    assert((chunkKey({-0.01,0,-16})==ChunkKey{-1,-1}));
    assert((chunkKey({16,0,0})==ChunkKey{1,0}));
    assert(!chunkKey({1e20,0,0}));
    LabWorld w;
    const ChunkKey patch{0,0};
    std::map<ChunkKey,std::array<TerrainVertex,CoreChunkVertices>> resident;
    const auto old=snapshotChunk(w,patch);
    assert(w.edit({10,0,10},-1,{0,0,0}));
    auto edited=snapshotChunk(w,patch);
    assert(std::memcmp(old.data(),edited.data(),sizeof(edited))!=0);
    // Evict the edited tile the same way the native render window does,
    // then reopen from disk and rebuild without retaining the old mesh.
    auto move=[&](ChunkKey center){
        for(auto it=resident.begin();it!=resident.end();){
            if(!inWindow(it->first,center))it=resident.erase(it);else ++it;
        }
        const auto order=chunkOrder(center);
        assert(order.front()==center);
        const std::set<ChunkKey> unique(order.begin(),order.end());
        assert(unique.size()==StreamMax);
        for(auto key:order)if(coreChunk(key)&&!resident.contains(key))resident.emplace(key,snapshotChunk(w,key));
        assert(resident.size()<=StreamMax);
    };
    move(patch);assert(resident.contains(patch));
    move({4,-4});assert(resident.empty());
    const auto saved=std::filesystem::temp_directory_path()/("scale-quest-stream-"+std::to_string(getpid()));
    assert(w.save(saved));
    w=LabWorld{};
    assert(w.load(saved));std::filesystem::remove(saved);
    move(patch);assert(std::memcmp(resident.at(patch).data(),edited.data(),sizeof(edited))==0);
    for(std::size_t i=0;i<GridSide*GridSide;++i){
        const auto [k,c]=chunkCell(i);assert(coreChunk(k)&&c<CoreChunkVertices/6);
        if(k!=patch)continue;
        for(int corner=0;corner<6;++corner){
            const auto a=edited[c*6+corner],b=w.terrain[i*6+corner];
            assert(a.x==b.x&&a.y==b.y&&a.z==b.z);
        }
    }
    auto a=generateBackdrop({2,0}),b=generateBackdrop({3,0});
    auto edge=[](const auto& vertices,int x){
        std::map<float,float> result;
        for(auto v:vertices)if(v.x==x)result.emplace(v.z,v.y);
        return result;
    };
    assert(a.size()==336&&b.size()==336);
    assert(edge(a,48)==edge(b,48)&&edge(a,48).size()==17);
    const auto inner=snapshotChunk(w,{1,0});
    assert(edge(a,32)==edge(inner,32));
    auto again=generateBackdrop({2,0});
    assert(std::memcmp(a.data(),again.data(),a.size()*sizeof(TerrainVertex))==0);
    BackdropWorker worker;
    assert(!worker.request({0,0}));
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!worker.request({2,0})){
        assert(std::chrono::steady_clock::now()<deadline);std::this_thread::yield();
    }
    assert(!worker.request({3,0}));
    std::optional<BackdropResult> result;
    while(!(result=worker.poll())){
        assert(std::chrono::steady_clock::now()<deadline);std::this_thread::yield();
    }
    assert((result->key==ChunkKey{2,0}&&edge(result->mesh,32)==edge(a,32)));
    std::cout<<"PASS chunk window, negative boundaries, edited mesh unload/save/reload, exact seams, bounded worker\n";
}
