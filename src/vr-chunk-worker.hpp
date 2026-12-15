#pragma once
#include "vr-stream.hpp"
#include <condition_variable>
#include <chrono>
#include <mutex>
#include <thread>

namespace scalevr {
// Keep one immutable local patch (including the shared height on the border).
// A change in another chunk cannot invalidate this result.
struct ChunkPage {
    std::array<double,(ChunkSide+1)*(ChunkSide+1)> heights{};
    std::array<int,ChunkSide*ChunkSide> blocks{};
    bool operator==(const ChunkPage&)const=default;
    static ChunkPage capture(const LabWorld& world,int id){
        ChunkPage p;
        const auto bounds=chunkBounds(id);
        for(int z=0;z<=ChunkSide;++z)for(int x=0;x<=ChunkSide;++x)
            p.heights[z*(ChunkSide+1)+x]=world.elevation(bounds.x0+x,bounds.z0+z);
        for(int z=0;z<ChunkSide;++z)for(int x=0;x<ChunkSide;++x)
            p.blocks[z*ChunkSide+x]=world.blocks[(bounds.z0+z)*GridSide+bounds.x0+x];
        return p;
    }
    TerrainRoof roof(ChunkBounds b,int x,int z)const{
        constexpr int stride=ChunkSide+1;
        const int i=z*stride+x;
        return {{heights[i],heights[i+1],heights[i+stride+1],heights[i+stride]},
                double(b.x0+x-TerrainRadius),double(b.z0+z-TerrainRadius),1.};
    }
};
struct ChunkResult {
    int id=-1;
    std::uint64_t pageGeneration{},requestEpoch{};
    std::uint64_t queueNs{},generationNs{};
    ChunkPage source;
    std::vector<TerrainVertex> terrain,blocks;
    bool valid()const{return id>=0&&id<ChunkCount&&terrain.size()==ChunkSide*ChunkSide*6;}
    bool matchesWorld(const LabWorld& world)const{
        return valid()&&pageGeneration==world.pageGeneration[id]&&source==ChunkPage::capture(world,id);
    }
    bool currentDemand(const LabWorld& world,const StreamPlan& plan)const{
        return valid()&&plan.demand[id]&&!plan.resident[id]&&
            requestEpoch==plan.requestEpoch[id]&&matchesWorld(world);
    }
    bool current(const LabWorld& world,const StreamPlan& plan,Vec head)const{
        return valid()&&!plan.resident[id]&&chunkDistance(id,head)<=plan.radius&&matchesWorld(world);
    }
};
class ChunkWorker {
    using Clock=std::chrono::steady_clock;
    struct Job{int id;ChunkPage source;std::uint64_t pageGeneration,requestEpoch;Clock::time_point queued;};
    static std::uint64_t ns(Clock::duration d){
        return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(d).count());
    }
    std::mutex mutex;
    std::condition_variable signal;
    bool stopping=false,busy=false;
    std::optional<Job> pending;
    std::optional<ChunkResult> completed;
    std::thread worker;
    void run(){
        std::unique_lock lock(mutex);
        for(;;){
            signal.wait(lock,[&]{return stopping||pending.has_value();});
            if(stopping)return;
            auto job=*pending;pending.reset();
            lock.unlock();
            const auto started=Clock::now();
            ChunkResult result;result.id=job.id;result.source=job.source;
            result.pageGeneration=job.pageGeneration;result.requestEpoch=job.requestEpoch;
            result.queueNs=ns(started-job.queued);
            try{
                const auto bounds=chunkBounds(job.id);
                result.terrain.reserve(ChunkSide*ChunkSide*6);
                for(int z=0;z<ChunkSide;++z)for(int x=0;x<ChunkSide;++x){
                    const auto roof=job.source.roof(bounds,x,z);
                    const auto vertices=LabWorld::meshForRoof(roof,bounds.x0+x,bounds.z0+z);
                    result.terrain.insert(result.terrain.end(),vertices.begin(),vertices.end());
                    if(const int count=job.source.blocks[z*ChunkSide+x])
                        LabWorld::appendStack(result.blocks,bounds.x0+x,bounds.z0+z,count,roof.high());
                }
            }catch(const std::exception&){result.terrain.clear();result.blocks.clear();}
            result.generationNs=ns(Clock::now()-started);
            lock.lock();
            if(stopping)return;
            completed=std::move(result);busy=false;
        }
    }
public:
    ChunkWorker():worker([this]{run();}){}
    ~ChunkWorker(){
        {std::lock_guard lock(mutex);stopping=true;}
        signal.notify_one();worker.join();
    }
    bool request(int id,const LabWorld& world,std::uint64_t requestEpoch=0){
        if(id<0||id>=ChunkCount||!world.streamed||!world.terrain.empty()||!world.structures.empty())return false;
        std::unique_lock lock(mutex,std::try_to_lock);
        if(!lock||busy||completed)return false;
        pending=Job{id,ChunkPage::capture(world,id),world.pageGeneration[id],requestEpoch,Clock::now()};
        busy=true;signal.notify_one();return true;
    }
    std::optional<ChunkResult> poll(){
        std::unique_lock lock(mutex,std::try_to_lock);
        if(!lock||!completed)return {};
        auto result=std::move(completed);completed.reset();return result;
    }
};
}
