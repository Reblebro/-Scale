#pragma once
#include "vr-stream.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <memory>

namespace scalevr {
// One immutable value snapshot and one completed result at most. The worker
// never accesses the live world or GLES. The small current lab's canonical
// height/edit arrays are copied; a larger world should snapshot chunk pages.
struct ChunkResult {
    int id=-1;
    std::uint64_t generation{};
    std::vector<TerrainVertex> terrain,blocks;
    bool valid()const{return id>=0&&id<ChunkCount&&terrain.size()==ChunkSide*ChunkSide*6;}
    bool current(const LabWorld& world,const StreamPlan& plan,Vec head)const{
        return valid()&&generation==world.saveGeneration&&!plan.resident[id]&&chunkDistance(id,head)<=plan.radius;
    }
};
class ChunkWorker {
    struct Job {int id;std::unique_ptr<const LabWorld> snapshot;};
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
            auto job=std::move(*pending);pending.reset();
            lock.unlock();
            ChunkResult result;result.id=job.id;result.generation=job.snapshot->saveGeneration;
            try{
                result.terrain=chunkTerrain(*job.snapshot,job.id);
                result.blocks=chunkStructures(*job.snapshot,job.id);
            }catch(const std::exception&){result.terrain.clear();result.blocks.clear();}
            job.snapshot.reset();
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
    bool request(int id,const LabWorld& world){
        if(id<0||id>=ChunkCount||!world.streamed||!world.terrain.empty()||!world.structures.empty())return false;
        std::unique_lock lock(mutex,std::try_to_lock);
        if(!lock||busy||completed)return false;
        pending=Job{id,std::make_unique<const LabWorld>(world)};
        busy=true;signal.notify_one();return true;
    }
    std::optional<ChunkResult> poll(){
        std::unique_lock lock(mutex,std::try_to_lock);
        if(!lock||!completed)return {};
        auto result=std::move(completed);completed.reset();return result;
    }
};
}
