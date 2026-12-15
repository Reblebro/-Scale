#include "../src/vr-visibility.hpp"
#include <cassert>
#include <iostream>
using namespace scalevr;
int main(){
    Box target{{-.5,-.5,-8},{.5,.5,-7}},wall{{-2,-2,-4},{2,2,-3}};
    assert(fullyBehind({0,0,0},target,wall));
    assert(fullyBehind({3,0,0},target,wall));
    assert(!fullyBehind({5,0,0},target,wall));
    assert(!fullyBehind({0,0,0},target,{{-.05,-2,-4},{.05,2,-3}}));
    assert(!fullyBehind({0,0,0},target,{{-2,-2,-12},{2,2,-11}}));
    assert(!fullyBehind({0,0,0},target,target));
    EyeInterest eye{{{0,0,0},{}},{-.7,.7,-.7,.7}};
    assert(inEye(target,eye));assert(!inEye({{4,0,5},{5,1,6}},eye));
    LabWorld world(true);VisibilityCache cache;cache.refresh(world);
    StreamPlan stream;stream.radius=24;stream.resident.fill(true);
    int id=chunkForCell((TerrainRadius-16)*GridSide+TerrainRadius);
    cache.bounds[id]=target;
    cache.blockers.clear();
    int witness=chunkForCell((TerrainRadius-4)*GridSide+TerrainRadius);
    assert(witness!=id);cache.blockers.push_back({wall,witness,false});
    VisibilityPlan plan;
    std::array<EyeInterest,2> eyes{eye,eye};
    eyes[0].pose.position.x=-.032;eyes[1].pose.position.x=.032;
    plan.classify(cache,world,stream,{},eyes,{},std::nullopt,.02);
    assert(plan.occluded[id]&&!plan.wanted[id]&&plan.evict(id,stream,{}));
    assert(plan.support[witness]&&plan.wanted[witness]);
    std::array<EntityInterest,1> actor{{{{.5,0,-15.5},2}}};
    plan.classify(cache,world,stream,{},eyes,actor,std::nullopt,.02);
    assert(plan.entity[id]&&plan.wanted[id]&&!plan.evict(id,stream,{}));
    eyes[1].pose.position.x=4;
    plan.classify(cache,world,stream,{},eyes,{},std::nullopt,.02);
    assert(plan.visible[id]&&!plan.occluded[id]);
    eyes[1]=eye;
    cache.blockers.clear();
    plan.classify(cache,world,stream,{},eyes,{},std::nullopt,.02);
    assert(plan.visible[id]);
    stream.resident[id]=false;
    plan.classify(cache,world,stream,{},eyes,{},std::nullopt,.02);
    assert(plan.next(stream,{})==id);
    assert(world.edit({5,0,5},-1,{}));cache.refresh(world);assert(cache.generation==world.saveGeneration);
    std::cout<<"PASS conservative stereo obstruction, partial exposure, entity pin, reveal and edit invalidation\n";
}
