#include "../src/leviathan-quest-swim.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static TrackedPalms pairHands(){
    return {TrackedPalm{{-.35,-.05,0},{0,0,1},{-.35,-.05,0}},
            TrackedPalm{{.65,-.25,0},{0,0,1},{.65,-.25,0}}};
}
static bool sameBody(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&
           a.angularMomentum==b.angularMomentum&&a.orientation.x==b.orientation.x&&
           a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
int main(){
    LabWorld world(true);world.base.fill(-2.);world.resources=100;
    const int obstruction=(TerrainRadius-6)*GridSide+TerrainRadius;
    assert(world.build(obstruction,1,{10,0,10}));
    const WaterArea area(world);
    TrackedSwimmer actual,expected;
    assert(actual.enableSharedTerrainWater(world,area));
    assert(expected.enableSharedTerrainWater(world,area));
    const Vec center{-.5,-.45,-5.5};
    actual.swimmer.rigid.body.position=center;
    expected.swimmer.rigid.body.position=center;
    const auto hands=pairHands();
    const std::array<Vec,2> sweep{Vec{0,0,.2},Vec{0,0,.2}};
    actual.previous=hands;expected.previous=hands;
    const auto before=actual.swimmer.rigid;
    assert(nativeHumanFaceSupport(before,before,actual.water,area,world,actual.sharedDomain.excluded()).supported);
    PalmWetAdmission admission(world,actual.sharedFootprint,actual.water,actual.sharedDomain,
                               actual.sharedDomain.maskCache(),actual.sharedWorldOffset);
    const Vec left=area.world(center+hands[0]->offset);
    const Vec right=area.world(center+hands[1]->offset);
    const auto clear=admission.inspect(left-sweep[0]*Step,left);
    const auto blocked=admission.inspect(right-sweep[1]*Step,right);
    assert(clear.accepted()&&clear.wetFraction>.999999);
    assert(blocked.status==PalmWetAdmission::Status::Geometry&&!blocked.geometryClear);
    auto onlyLeft=hands;onlyLeft[1].reset();
    assert(actual.tick(area,hands,sweep,&world));
    assert(expected.tick(area,onlyLeft,sweep,&world));
    assert(sameBody(actual.swimmer.rigid,expected.swimmer.rigid));
    assert(actual.water.velocity==expected.water.velocity);
    assert(std::abs(actual.work-expected.work)<1e-15&&actual.work>0);
    assert(actual.sharedPalmAdmitted==1&&actual.sharedPalmGeometryBlocked==1);
    assert(actual.sharedPalmStencilRejects==0&&actual.sharedPalmGeometryChanged==0);
    assert(actual.previous[1]&&actual.previous[1]->trackingPosition==hands[1]->trackingPosition);
    const auto fitted=fitArm(actual.swimmer.dimensions,1,
        inverseRotate(actual.swimmer.rigid.orientation,hands[1]->offset),
        inverseRotate(actual.swimmer.rigid.orientation,hands[1]->normal));
    assert(std::abs(actual.swimmer.joints[1].swing-fitted.swing)<1e-12);
    assert(std::abs(actual.swimmer.joints[1].bend-fitted.bend)<1e-12);

    // Any canonical edit invalidates the admitted mask. The next native
    // tick must reject before actor, field or clock state can be committed.
    const auto acceptedBody=actual.swimmer.rigid;
    const auto acceptedField=actual.water;
    const auto acceptedTicks=actual.sharedDomainTicks;
    // Pick a distant, currently admitted water cell whose 0.3m volume
    // actually intersects a future 1m construction block. A remote terrain
    // edit outside the active fluid mask would not be a valid stale-mask test.
    int remote=-1;double farthest=-1.;const double h=actual.water.cellSize;
    const auto& solid=actual.sharedDomain.excluded();
    for(int i=0;i<LocalWater::Count;++i)if(!solid[i]){
        const int x=i%LocalWater::Side,y=i/LocalWater::Side%LocalWater::Side,z=i/(LocalWater::Side*LocalWater::Side);
        const Vec lo=actual.water.origin+actual.sharedWorldOffset+Vec{x*h,y*h,z*h};
        const Vec hi=lo+Vec{h,h,h};
        const Vec c=(lo+hi)*.5;
        const int tx=int(std::floor(c.x))+TerrainRadius,tz=int(std::floor(c.z))+TerrainRadius;
        if(tx<1||tz<1||tx>=GridSide-1||tz>=GridSide-1)continue;
        const double tileX=tx-TerrainRadius,tileZ=tz-TerrainRadius;
        if(c.x<tileX+.1||c.x>tileX+.9||c.z<tileZ+.1||c.z>tileZ+.9)continue;
        const double bed=world.roof(tx,tz).high();
        if(hi.y<=bed||lo.y>=bed+.65)continue;
        const double distance=length(c-area.world(center));
        if(distance>farthest){farthest=distance;remote=tz*GridSide+tx;}
    }
    assert(remote>=0&&farthest>2.);
    assert(world.build(remote,1,{10,0,10}));
    const bool staleAccepted=actual.tick(area,hands,sweep,&world);
    std::cout<<"STALE_DIAG accepted="<<staleAccepted<<" invalid="<<actual.sharedTerrainInvalid<<" stale="<<actual.sharedPalmGeometryChanged<<" stencil="<<actual.sharedPalmStencilRejects<<" geometry="<<actual.sharedPalmGeometryBlocked<<" invalid_palm="<<actual.sharedPalmInvalidRejects<<" cache_rebuilds="<<actual.sharedDomain.maskCache().counters().rebuilds<<" cache_rejects="<<actual.sharedDomain.maskCache().counters().rejections<<"\\n";
    assert(!staleAccepted&&actual.sharedTerrainInvalid&&actual.sharedPalmGeometryChanged==1);
    assert(actual.sharedDomainTicks==acceptedTicks&&sameBody(actual.swimmer.rigid,acceptedBody));
    assert(actual.water.velocity==acceptedField.velocity);
    std::cout<<"PASS production swept palm admission: clear hand propels, solid-occluded hand contributes zero, tracked pose retained, stale terrain mask rejects atomically\n";
    std::cout<<"NATIVE_PALM admitted="<<actual.sharedPalmAdmitted<<" geometry_blocked="<<actual.sharedPalmGeometryBlocked
             <<" stale_mask_rejects="<<actual.sharedPalmGeometryChanged<<" positive_work_J="<<actual.work<<"\n";
}
