#include "../src/vr-residency.hpp"
#include "../src/vr-arena.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace scalevr;
int main(){
    LabWorld world(true);StreamPlan render;PhysicalResidency physics;
    const Vec player{24,0,24};
    const int offscreen=chunkForCell((TerrainRadius-10)*GridSide+TerrainRadius);
    Arena actor;const auto initial=actor.walker();
    std::array<PhysicalInterest,2> requests{
        sweptInterest(player,player,2,PhysicalReason::Player),
        sweptInterest(initial,initial,8,PhysicalReason::Actor)};
    physics.update(requests,.01);
    assert(physics.requested(offscreen,PhysicalReason::Actor));
    render.update(player,1,false,[](int){},[](int){});
    assert(!render.resident[offscreen]&&physics.collisionReady(initial));
    assert(!render.readyAround(initial,0));
    const auto saved=world.encode();
    const auto begin=std::chrono::steady_clock::now();
    for(int tick=0;tick<240;++tick){
        actor.step(1./120,player);
        requests[1]=sweptInterest(initial,actor.walker(),8,PhysicalReason::Actor);
        physics.update(requests,1./120);
        assert(physics.requested(offscreen,PhysicalReason::Actor)&&!render.resident[offscreen]);
        assert(world.height(actor.walker()).has_value());
    }
    assert(length(actor.walker()-initial)>1.);
    assert(world.encode()==saved);
    physics.update(std::span<const PhysicalInterest>(requests).first(1),.5);
    assert(physics.requested(offscreen,PhysicalReason::Actor));
    physics.update(std::span<const PhysicalInterest>(requests).first(1),.26);
    assert(!physics.requested(offscreen,PhysicalReason::Actor));
    assert(physics.requested(chunkForCell((TerrainRadius+24)*GridSide+TerrainRadius+24),PhysicalReason::Player));
    auto wide=sweptInterest({-20,0,0},{20,0,0},10,PhysicalReason::Motion);
    physics.update(std::span<const PhysicalInterest>(&wide,1),0);
    for(int x=-20;x<=20;++x){
        int id=chunkForCell(TerrainRadius*GridSide+x+TerrainRadius);
        assert(physics.requested(id,PhysicalReason::Motion));
    }
    auto invalid=sweptInterest({}, {}, -1,PhysicalReason::Landing);
    physics.update(std::span<const PhysicalInterest>(&invalid,1),0);
    for(int id=0;id<ChunkCount;++id)assert(!physics.requested(id,PhysicalReason::Landing));
    assert(!physics.collisionReady({32,0,0})&&physics.collisionCount()==64&&physics.persistentCount()==64);
    const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    std::cout<<"PASS offscreen arena behavior, canonical collision, swept interests and independent expiry; persistent="
        <<physics.persistentCount()<<" collision="<<physics.collisionCount()<<" render="<<render.count()
        <<" physical_interest="<<physics.requestCount()<<" planner_bytes="<<sizeof(physics)
        <<" host_witness_ms="<<elapsed<<"\n";
}
