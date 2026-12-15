#include "../src/vr-chunk-worker.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace scalevr;
static ChunkResult wait(ChunkWorker& worker){
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(std::chrono::steady_clock::now()<end){
        if(auto result=worker.poll())return std::move(*result);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    throw std::runtime_error("chunk worker timed out");
}
int main(){
    LabWorld world(true);StreamPlan plan;Vec head{};
    int id=plan.nearestMissing(head);assert(id>=0&&chunkDistance(id,head)==0);
    assert(!plan.readyAround(head,2)&&plan.drawableRadius(head)==0);
    ChunkWorker worker;
    assert(!worker.request(-1,world));
    while(!worker.request(id,world))std::this_thread::yield();
    assert(!worker.request(id,world));
    assert(world.edit({5,0,5},-1,head));
    auto old=wait(worker);assert(old.valid()&&!old.current(world,plan,head));
    while(!worker.request(id,world))std::this_thread::yield();
    auto fresh=wait(worker);assert(fresh.current(world,plan,head));
    auto expected=chunkTerrain(world,id);
    assert(fresh.terrain.size()==expected.size());
    for(size_t i=0;i<expected.size();++i)assert(fresh.terrain[i].y==expected[i].y);
    assert(!fresh.current(world,plan,{30,0,30}));
    plan.resident[id]=true;assert(!fresh.current(world,plan,head));
    for(int i=0;i<ChunkCount;++i)if(chunkDistance(i,head)<=4)plan.resident[i]=true;
    assert(plan.readyAround(head,2)&&plan.drawableRadius(head)>=4);
    assert(plan.nearestMissing(head)>=0&&chunkDistance(plan.nearestMissing(head),head)>4);
    int next=plan.nearestMissing(head);
    while(!worker.request(next,world))std::this_thread::yield();
    auto ready=wait(worker);assert(ready.current(world,plan,head));
    assert(world.terrain.empty()&&world.resources==1&&world.valid());
    std::cout<<"PASS bounded asynchronous chunk generation, stale/remote result rejection, readiness and saved edits\n";
}
