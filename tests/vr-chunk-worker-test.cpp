#include "../src/vr-chunk-worker.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <cstring>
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
    const auto timingStart=std::chrono::steady_clock::now();
    while(!worker.request(id,world))std::this_thread::yield();
    assert(!worker.request(id,world));
    assert(world.edit({20,0,-20},-1,head));
    auto unrelated=wait(worker);assert(unrelated.valid()&&unrelated.current(world,plan,head));
    const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-timingStart).count();
    assert(unrelated.queueNs+unrelated.generationNs<=static_cast<std::uint64_t>(elapsed));
    std::cout<<"PASS worker timing queue_ns="<<unrelated.queueNs<<" generation_ns="<<unrelated.generationNs<<" caller_elapsed_ns="<<elapsed<<"\n";
    const auto bounds=chunkBounds(id);
    const Vec seam{double(bounds.x1-TerrainRadius),0.,double(bounds.z0+4-TerrainRadius)};
    const auto adjacentBefore=ChunkPage::capture(world,id+1);
    while(!worker.request(id,world))std::this_thread::yield();
    assert(world.edit(seam,-1,head));
    auto old=wait(worker);assert(old.valid()&&!old.current(world,plan,head));
    assert(adjacentBefore!=ChunkPage::capture(world,id+1));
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
    assert(world.terrain.empty()&&world.resources==2&&world.valid());
    assert(sizeof(ChunkPage)<=1024&&sizeof(LabWorld)>60000);
    for(int i=0;i<4;++i)assert(world.edit({5,0,5},-1,head));
    const int cell=(32+8)*64+32+8, withBlock=chunkForCell(cell);
    while(!worker.request(withBlock,world))std::this_thread::yield();
    assert(world.build(cell,1,head));
    auto beforeBlock=wait(worker);
    assert(beforeBlock.source!=ChunkPage::capture(world,withBlock));
    while(!worker.request(withBlock,world))std::this_thread::yield();
    auto afterBlock=wait(worker);
    auto expectedBlocks=chunkStructures(world,withBlock);
    auto expectedTerrain=chunkTerrain(world,withBlock);
    assert(afterBlock.blocks.size()==36&&afterBlock.blocks.size()==expectedBlocks.size());
    assert(std::memcmp(afterBlock.blocks.data(),expectedBlocks.data(),expectedBlocks.size()*sizeof(TerrainVertex))==0);
    assert(std::memcmp(afterBlock.terrain.data(),expectedTerrain.data(),expectedTerrain.size()*sizeof(TerrainVertex))==0);
    // An edit followed by its inverse restores the same bytes but not the
    // same authoritative lifetime. A same-content reload also invalidates.
    LabWorld epochs(true);StreamPlan render;std::array<bool,ChunkCount> demand{};
    const int editId=chunkForCell((TerrainRadius+8)*GridSide+TerrainRadius+8);
    demand[editId]=true;render.observeDemand(demand);
    const Vec editPoint{9,0,9};
    while(!worker.request(editId,epochs,render.requestEpoch[editId]))std::this_thread::yield();
    assert(epochs.edit(editPoint,-1,head)&&epochs.edit(editPoint,1,head));
    auto aba=wait(worker);
    assert(aba.source==ChunkPage::capture(epochs,editId)&&!aba.currentDemand(epochs,render));
    while(!worker.request(editId,epochs,render.requestEpoch[editId]))std::this_thread::yield();
    const auto saved=epochs.encode();assert(epochs.decode(saved));
    auto reloaded=wait(worker);
    assert(reloaded.source==ChunkPage::capture(epochs,editId)&&!reloaded.currentDemand(epochs,render));
    assert(epochs.dirtyBlocks.size()==epochs.blocks.size());
    while(!worker.request(editId,epochs,render.requestEpoch[editId]))std::this_thread::yield();
    demand[editId]=false;render.observeDemand(demand);
    demand[editId]=true;render.observeDemand(demand);
    auto cancelled=wait(worker);
    assert(cancelled.matchesWorld(epochs)&&!cancelled.currentDemand(epochs,render));
    while(!worker.request(editId,epochs,render.requestEpoch[editId]))std::this_thread::yield();
    auto renewed=wait(worker);assert(renewed.currentDemand(epochs,render));
    render.invalidateRender(editId);assert(!renewed.currentDemand(epochs,render));
    assert(epochs.encode()==saved&&epochs.valid());
    std::cout<<"PASS page edit/undo ABA, same-state reload, render cancellation and eviction epochs\n";
    std::cout<<"PASS one-page jobs, shared border invalidation, unrelated edit isolation, byte-exact mesh and block snapshots\n";
}
