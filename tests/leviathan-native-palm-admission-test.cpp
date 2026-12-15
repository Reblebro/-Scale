#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static std::optional<double> noFloor(Vec){return {};}
static TrackedPalms hands(double left=0,double right=0){
    return {TrackedPalm{{-.30,.10,.30},{0,0,1},{-.30,.10,.30+left}},
            TrackedPalm{{.65,.10,.30},{0,0,1},{.65,.10,.30+right}}};
}
int main(){
    LabWorld world(true);world.base.fill(-2.);
    const int x=TerrainRadius,z=TerrainRadius-6;
    world.blocks[z*GridSide+x]=2;
    WaterArea area(world);area.surface=1.;const SwimTerrainContact contact{world};
    const Vec center{-.45,area.surface-1.5,-6};
    assert(area.immersed(center,false)&&!contact(center));
    const auto initial=hands();
    const Vec left=center+boundedPalm(*initial[0],{},0).offset;
    const Vec right=center+boundedPalm(*initial[1],{},1).offset;
    assert(contact.admitPalm(left)&&!contact.admitPalm(right));
    assert(!contact.admitPalm({-1,-1.99,-6}));
    assert(contact.admitPalm({-1,-1.90,-6}));
    const auto box=world.blockBox(x,z);
    assert(!contact.admitPalm({box.lo.x-.025,right.y,right.z}));
    // No filter in the inherited construction-only callback: it will
    // generate a powered stroke even though the right palm is in the block.
    TrackedSwimmer old,guarded,validOther;
    old.water.origin.y=guarded.water.origin.y=validOther.water.origin.y=-3.;
    const SwimConstructionContact legacy{world};
    old.frame(area,center,{},initial,0,true,noFloor,legacy);
    guarded.frame(area,center,{},initial,0,true,noFloor,contact);
    validOther.frame(area,center,{},initial,0,true,noFloor,contact);
    old.frame(area,center,{},hands(0,.01),8'333'334,true,noFloor,legacy);
    const auto d=guarded.frame(area,center,{},hands(0,.01),8'333'334,true,noFloor,contact);
    validOther.frame(area,center,{},hands(.01,.01),8'333'334,true,noFloor,contact);
    assert(old.work>0&&guarded.work==0&&validOther.work>0);
    assert(guarded.ticks==1&&guarded.lastTime==8'333'334&&guarded.previous[1]);
    assert(guarded.previous[1]->trackingPosition==hands(0,.01)[1]->trackingPosition);
    // Verify exact expected force state against the original kernel with
    // the right load absent; body geometry and tracking remain unchanged.
    TrackedSwimmer expected;expected.water.origin.y=-3.;
    expected.frame(area,center,{},initial,0,true,noFloor,contact);
    auto sample=hands(0,.01);
    for(size_t i=0;i<2;++i)sample[i]=boundedPalm(*sample[i],{},i);
    assert(expected.tick(area,sample,{Vec{},Vec{0,0,.01/.008333334}},{true,false}));
    assert(guarded.water.velocity==expected.water.velocity);
    assert(guarded.swimmer.rigid.body.velocity==expected.swimmer.rigid.body.velocity);
    assert(length(d)>0&&guarded.swimmer.joints[1].swing==expected.swimmer.joints[1].swing);
    const double blockedWork=guarded.work;
    // Same tracked pose, real occupancy edit. Clearing the block must not
    // trigger tracking reacquisition or restore an old blocked stroke.
    world.blocks[z*GridSide+x]=0;
    assert(contact.admitPalm(right));
    Vec moved=center+d;
    guarded.frame(area,moved,{},hands(0,.01),16'666'668,true,noFloor,contact);
    assert(guarded.work==0&&guarded.ticks==2&&guarded.lastTime==16'666'668);
    std::cout<<std::setprecision(12)<<"PALM_ADMISSION legacy_solid_work_J="<<old.work
             <<" filtered_solid_work_J="<<blockedWork<<" valid_other_work_J="<<validOther.work
             <<" stationary_after_removal_work_J="<<guarded.work<<'\n';
    std::cout<<"PASS canonical palm clearance, actual fixed tick, independent clear hand and retained tracking across edit\n";
}
