#include "../src/vr-chunk-worker.hpp"
#include "../src/vr-visibility.hpp"
#include "../src/vr-residency.hpp"
#include <cassert>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <thread>
#include <unistd.h>
using namespace scalevr;
using Clock=std::chrono::steady_clock;
static double ms(Clock::duration d){return std::chrono::duration<double,std::milli>(d).count();}
static std::size_t rss(){
    std::ifstream in("/proc/self/statm");std::size_t total=0,resident=0;
    if(!(in>>total>>resident))throw std::runtime_error("RSS unavailable");
    const auto size=sysconf(_SC_PAGESIZE);if(size<=0)throw std::runtime_error("page size unavailable");
    return resident*std::size_t(size);
}
static bool same(const std::vector<TerrainVertex>& a,const std::vector<TerrainVertex>& b){
    return a.size()==b.size()&&(a.empty()||std::memcmp(a.data(),b.data(),a.size()*sizeof(TerrainVertex))==0);
}
static double p99(std::vector<double> samples){
    assert(!samples.empty());std::sort(samples.begin(),samples.end());
    return samples[std::size_t(std::ceil(.99*samples.size()))-1];
}
struct HostMesh {
    std::vector<TerrainVertex> terrain,blocks;
    std::size_t bytes()const{return (terrain.capacity()+blocks.capacity())*sizeof(TerrainVertex);}
};
int main(){
    LabWorld world(true);ChunkWorker worker;StreamPlan stream;VisibilityCache cache;
    VisibilityPlan visibility;PhysicalResidency physical;
    std::array<HostMesh,ChunkCount> meshes{};
    // Real canonical edit and construction, using the established fixture.
    for(int n=0;n<4;++n)assert(world.edit({-18,0,-18},-1,{}));
    const int blockCell=(TerrainRadius-16)*GridSide+TerrainRadius-16;
    assert(world.build(blockCell,1,{}));
    const Vec terrainRay{-17.5,10,-17.5},blockRay{-15.5,10,-15.5};
    const auto terrainHit=world.terrainRay(terrainRay,{0,-1,0},30);
    const auto blockHit=world.hitBlock(blockRay,{0,-1,0},30);
    assert(terrainHit&&blockHit);
    const auto saved=world.encode();
    const int authoredPage=chunkForCell(blockCell);
    std::size_t byteCap=0;
    for(int id=0;id<ChunkCount;++id){
        // The entire finite map is a conservative allocation ceiling; block
        // vector growth can reserve up to twice the exact vertex count.
        byteCap+=(ChunkSide*ChunkSide*6+2*chunkStructures(world,id).size())*sizeof(TerrainVertex);
    }
    std::size_t maxBytes=0,maxRss=0;unsigned maxRender=0,maxPhysical=0;
    unsigned jobs=0,accepted=0,stale=0,evictions=0,urgent=0,hiddenCollision=0,collisionMiss=0;
    unsigned completedLaps=0;bool pending=false;Clock::time_point submitted{};
    std::vector<double> turnaround,commitCpu,syncCpu,frameCpu;
    std::vector<std::size_t> lapRss,lapBytes;
    auto verifyCollision=[&](){
        auto t=world.terrainRay(terrainRay,{0,-1,0},30);
        auto b=world.hitBlock(blockRay,{0,-1,0},30);
        if(!t||t->triangle!=terrainHit->triangle||t->distance!=terrainHit->distance||b!=blockHit)++collisionMiss;
        if(!stream.resident[authoredPage])++hiddenCollision;
    };
    auto install=[&](int id,std::vector<TerrainVertex> terrain,std::vector<TerrainVertex> blocks){
        // Host ownership surrogate for the GL buffers; no GPU timing claim.
        const auto start=Clock::now();
        meshes[id]={std::move(terrain),std::move(blocks)};stream.resident[id]=true;
        commitCpu.push_back(ms(Clock::now()-start));
    };
    auto synchronous=[&](int id){
        const auto start=Clock::now();
        auto t=chunkTerrain(world,id),b=chunkStructures(world,id);
        syncCpu.push_back(ms(Clock::now()-start));
        install(id,std::move(t),std::move(b));++urgent;
    };
    auto frame=[&](Vec head,double yaw){
        const auto start=Clock::now();
        cache.refresh(world);stream.radius=streamRadius(1,false);
        const Quaternion q{0,std::sin(yaw*.5),0,std::cos(yaw*.5)};
        std::array<EyeInterest,2> eyes{{{{head+rotate(q,{-.032,0,0}),q},{-.7,.7,-.7,.7}},
                                      {{head+rotate(q,{.032,0,0}),q},{-.7,.7,-.7,.7}}}};
        const std::array<PhysicalInterest,1> requests{
            sweptInterest(head,head,2,PhysicalReason::Player)};
        physical.update(requests,1./72);
        visibility.classify(cache,world,stream,head,eyes,{},std::nullopt,1./72);
        stream.observeDemand(visibility.wanted);
        for(int id=0;id<ChunkCount;++id)if(stream.resident[id]&&visibility.evict(id,stream,head)){
            meshes[id]=HostMesh{};stream.resident[id]=false;stream.invalidateRender(id);++evictions;
        }
        // Same dirty-page ordering as the native streamWorld path.
        std::array<bool,ChunkCount> dirty{},blockDirty{};
        for(int id:world.dirtyCells)dirty[chunkForCell(id)]=true;
        for(int id:world.dirtyBlocks)blockDirty[chunkForCell(id)]=true;
        for(int id=0;id<ChunkCount;++id)if(stream.resident[id]){
            if(dirty[id])meshes[id].terrain=chunkTerrain(world,id);
            if(blockDirty[id])meshes[id].blocks=chunkStructures(world,id);
        }
        world.dirtyCells.clear();world.dirtyBlocks.clear();world.structuresDirty=false;
        for(int id=0;id<ChunkCount;++id)if(!stream.resident[id]&&chunkDistance(id,head)<=2.)synchronous(id);
        if(auto result=worker.poll()){
            assert(pending);pending=false;turnaround.push_back(ms(Clock::now()-submitted));
            if(result->currentDemand(world,stream)){
                assert(same(result->terrain,chunkTerrain(world,result->id)));
                assert(same(result->blocks,chunkStructures(world,result->id)));
                install(result->id,std::move(result->terrain),std::move(result->blocks));++accepted;
            }else ++stale;
        }
        const int next=visibility.next(stream,head);
        if(next>=0&&worker.request(next,world,stream.requestEpoch[next])){
            assert(!pending);pending=true;submitted=Clock::now();++jobs;
        }
        assert(physical.collisionReady(head)&&stream.readyAround(head,2));
        verifyCollision();
        std::size_t bytes=0;
        for(int id=0;id<ChunkCount;++id){
            if(!stream.resident[id])assert(meshes[id].bytes()==0);
            bytes+=meshes[id].bytes();
        }
        assert(bytes<=byteCap);
        maxBytes=std::max(maxBytes,bytes);maxRender=std::max(maxRender,stream.count());
        maxPhysical=std::max(maxPhysical,physical.requestCount());
        frameCpu.push_back(ms(Clock::now()-start));
        // Deliberate host scheduling allowance, outside frame CPU metric.
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    };
    const std::array<Vec,4> route{{{-24,0,-24},{24,0,-24},{24,0,24},{-24,0,24}}};
    constexpr unsigned Laps=16,FramesPerStop=72;
    for(unsigned lap=0;lap<Laps;++lap){
        for(unsigned stop=0;stop<route.size();++stop){
            Vec head=route[stop];head.y=*world.height(head)+1.65;
            for(unsigned tick=0;tick<FramesPerStop;++tick)frame(head,stop*1.5707963267948966+(tick>=36?3.141592653589793:0));
            assert(world.encode()==saved);
        }
        // Real reload after captured page work. Same bytes, new lifetime.
        if(pending){assert(world.decode(saved));}
        else{
            // Ensure deterministic in-flight lifetime coverage even when all
            // requested pages completed during the previous pose.
            const auto deadline=Clock::now()+std::chrono::seconds(5);
            while(!worker.request(authoredPage,world,stream.requestEpoch[authoredPage])){
                assert(Clock::now()<deadline);std::this_thread::yield();
            }
            ++jobs;pending=true;submitted=Clock::now();assert(world.decode(saved));
        }
        const auto deadline=Clock::now()+std::chrono::seconds(5);
        for(;;){
            if(auto result=worker.poll()){
                assert(!result->matchesWorld(world));++stale;pending=false;break;
            }
            assert(Clock::now()<deadline);std::this_thread::yield();
        }
        assert(world.encode()==saved&&world.valid()&&world.terrain.empty()&&world.structures.empty());
        std::size_t bytes=0;for(const auto& m:meshes)bytes+=m.bytes();
        lapBytes.push_back(bytes);lapRss.push_back(rss());maxRss=std::max(maxRss,lapRss.back());++completedLaps;
    }
    assert(!pending&&jobs==accepted+stale&&stale>=Laps&&accepted>0&&evictions>0&&hiddenCollision>0&&collisionMiss==0);
    assert(completedLaps==Laps&&maxRender<ChunkCount&&maxPhysical<=ChunkCount);
    const auto [lo,hi]=std::minmax_element(lapRss.begin()+4,lapRss.end());
    // Bounded host RSS after four warm-up laps. 8 MiB permits allocator
    // variation, but catches cumulative retention of repeated full meshes.
    constexpr std::size_t RssEnvelope=8*1024*1024;
    assert(*hi-*lo<=RssEnvelope);
    const auto [bl,bh]=std::minmax_element(lapBytes.begin()+4,lapBytes.end());
    std::cout<<std::fixed<<std::setprecision(6)
        <<"PASS H4 finite lab traversal laps="<<completedLaps<<" host_frames="<<frameCpu.size()
        <<" jobs="<<jobs<<" accepted="<<accepted<<" stale="<<stale<<" evictions="<<evictions
        <<" urgent="<<urgent<<" collision_misses="<<collisionMiss<<" hidden_collision="<<hiddenCollision
        <<" max_render="<<maxRender<<" max_physical_interest="<<maxPhysical
        <<" persistent="<<physical.persistentCount()<<" collision="<<physical.collisionCount()
        <<" peak_host_mesh_bytes="<<maxBytes<<" mesh_ceiling_bytes="<<byteCap
        <<" steady_mesh_min="<<*bl<<" steady_mesh_max="<<*bh
        <<" sampled_peak_rss_bytes="<<maxRss<<" steady_rss_min="<<*lo<<" steady_rss_max="<<*hi
        <<" host_frame_cpu_p99_ms="<<p99(frameCpu)<<" async_turnaround_p99_ms="<<p99(turnaround)
        <<" sync_generation_p99_ms="<<p99(syncCpu)<<" host_commit_p99_ms="<<p99(commitCpu)<<"\n";
}
