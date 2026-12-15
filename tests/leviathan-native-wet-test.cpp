#include "../src/leviathan-quest-swim.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static TrackedPalms hands(double z){
    return {TrackedPalm{{-.30,.25,z},{0,0,1},{-.30,.25,z}},
            TrackedPalm{{.30,.25,z},{0,0,1},{.30,.25,z}}};
}
static void reference(){
    LabWorld world(true);const WaterArea area(world);
    world.base.fill(area.surface-3.);
    const Vec at{0,area.surface-1,-6};
    assert(std::abs(canonicalSectionWet(world,at,.2,area.surface)-1.)<1e-12);
    assert(canonicalSectionWet(world,{0,area.surface+.3,-6},.2,area.surface)==0.);
    world.base.fill(area.surface-1.);
    assert(std::abs(canonicalSectionWet(world,at,.2,area.surface)-.5)<1e-12);
    world.base.fill(area.surface-.6);
    assert(canonicalSectionWet(world,at,.2,area.surface)==0.);
    // Same force path, only canonical solid admission differs. Both
    // measured hands are under this raised bed, so no active water work.
    Swim3D human;human.rigid.body.position={0,-1.1,-6};
    LocalWater water(1.5,{-9,-15,-15});
    auto open=human,blocked=human;auto wo=water,wb=water;
    const std::array<Vec,2> sweep{Vec{0,0,1.2},Vec{0,0,1.2}};
    double openWork{},openWet{},blockedWork{},blockedWet{};
    assert(trackedPhysicalTick(open,wo,area,hands(-.3),sweep,openWork,openWet));
    assert(trackedPhysicalTick(blocked,wb,area,hands(-.3),sweep,blockedWork,blockedWet,&world));
    assert(openWork>0&&blockedWork==0&&blockedWet<openWet&&wb.velocity==water.velocity);
    // A real construction edit occludes a palm; removal restores it.
    world.base.fill(area.surface-1.1);
    for(int n=0;n<4;++n)assert(world.edit({-18,0,-18},-1,{}));
    const int cell=(TerrainRadius-7)*GridSide+TerrainRadius;
    assert(world.build(cell,1,{}));
    const Vec palm{.3,area.surface-.85,-6.3};
    assert(swimSectionBlocked(world,palm,.05)&&canonicalSectionWet(world,palm,.05,area.surface)==0.);
    assert(world.build(cell,-1,{}));
    assert(canonicalSectionWet(world,palm,.05,area.surface)>.99);
    // Maximum of the actual roof diagonal, not only the centre column.
    world.base.fill(-2.);
    world.base[TerrainRadius*GridStride+TerrainRadius]=0.;
    world.base[(TerrainRadius+1)*GridStride+TerrainRadius+1]=0.;
    const Vec center{.25,1,.65};
    auto bed=canonicalSwimBed(world,center,center);
    assert(bed&&std::abs(*bed)<1e-12&&world.height(center).value()<0.);
    std::cout<<"PASS canonical sphere bed clipping, actual construction occlusion and roof diagonal; open_work="
             <<openWork<<" blocked_work="<<blockedWork<<" blocked_immersion="<<blockedWet<<"\n";
}
static void membership(){
    LabWorld world(true);const WaterArea area(world);world.base.fill(area.surface-3.);
    TrackedSwimmer s;const Vec p{0,area.surface-.7,-6};
    auto floor=[&](Vec v){return world.height(v);};
    auto frame=[&](std::int64_t t,double z){return s.frame(area,p,{},hands(z),t,true,
        floor,SwimConstructionContact{world},&world);};
    assert(frame(0,-.3)==Vec{}&&s.wet);
    // The same centre becomes dry or buried after an authoritative terrain
    // change. No delayed stroke is accumulated while unavailable.
    world.base.fill(area.surface-.5);
    assert(frame(8333334,-.2)==Vec{}&&!s.wet&&!s.lastTime);
    assert(frame(16666668,.3)==Vec{}&&s.terrainTicks==0);
    world.base.fill(area.surface-3.);
    assert(frame(25000002,.3)==Vec{}&&s.wet&&s.terrainTicks==0);
    const auto resumed=frame(33333336,.3);
    assert(std::hypot(resumed.x,resumed.z)<1e-9&&std::abs(resumed.y)<.001&&s.terrainTicks==1&&s.work==0);
    std::cout<<"PASS terrain change leaves wet state and re-entry reseeds tracking without false stroke\n";
}
static Vec replay(int hz){
    LabWorld world(true);const WaterArea area(world);world.base.fill(area.surface-3.);
    const auto saved=world.encode();
    TrackedSwimmer s;Vec p{0,area.surface-1.1,-6};
    for(int i=0;i<=hz;++i){
        const auto t=double(i)/hz;
        p+=s.frame(area,p,{},hands(-.35+.60*t),std::int64_t(i)*1000000000/hz,true,
            [&](Vec v){return world.height(v);},SwimConstructionContact{world},&world);
    }
    assert(s.wet&&s.terrainTicks==120&&s.clock.ticks()==120&&s.clock.discardedTicks()==0);
    assert(p.z<-6&&s.swimmer.rigid.body.velocity.z<0&&world.encode()==saved);
    const auto prior=p;auto lost=hands(.3);lost[0].reset();
    p+=s.frame(area,p,{},lost,1008333334,true,[&](Vec v){return world.height(v);},SwimConstructionContact{world},&world);
    assert(p==prior&&!s.lastTime&&s.swimmer.rigid.body.velocity==Vec{});
    p+=s.frame(area,p,{},hands(.3),1016666668,true,[&](Vec v){return world.height(v);},SwimConstructionContact{world},&world);
    assert(p==prior&&s.terrainTicks==120);
    return p;
}
static void seeded(){
    LabWorld world(true);const WaterArea area(world);
    TrackingRig rig;Vec trackedHead{};
    Vec wetLanding{0,0,-6};wetLanding.y=world.height(wetLanding).value();
    assert(rig.teleport(wetLanding,trackedHead,-1.65));
    Vec body=rig.toWorld({trackedHead,{}}).position-Vec{0,WaterArea::EyeOffset,0};
    TrackedSwimmer s;
    auto floor=[&](Vec p){return world.height(p);};
    const auto camera=rig.orientation();
    assert(area.immersed(body,false));
    s.frame(area,body,camera,hands(-.25),0,true,floor,SwimConstructionContact{world},&world);
    for(int i=1;i<=24;++i){
        const auto delta=s.frame(area,body,camera,hands(-.25+.01*i),std::int64_t(i)*1000000000/120,true,
            floor,SwimConstructionContact{world},&world);
        assert(leviathan::finite(delta)&&std::abs(delta.y)<.05);rig.origin+=delta;body+=delta;
    }
    assert(s.wet&&s.terrainTicks==24&&s.clock.ticks()==24&&s.wetFraction>0);
    s.suspend();body.y=wetLanding.y+.40;
    s.frame(area,body,camera,hands(-.25),1000000000,true,floor,SwimConstructionContact{world},&world);
    const auto correction=s.frame(area,body,camera,hands(-.25),1008333334,true,floor,SwimConstructionContact{world},&world);
    assert(std::abs(correction.y)<.01);
    Vec dry{0,area.surface+.2,0};
    assert(s.frame(area,dry,camera,hands(.1),1016666667,true,floor,SwimConstructionContact{world},&world)==Vec{}&&!s.wet);
    std::cout<<"PASS actual seeded terrain entry, tracked swimming, crouch and dry exit; ticks="<<s.terrainTicks<<"\n";
}
int main(){
    reference();membership();auto a=replay(72),b=replay(90),c=replay(120);
    assert(length(a-c)<.015&&length(b-c)<.015);
    std::cout<<std::setprecision(12)<<"PASS native terrain-aware caller 72/90/120, displacement_m="<<-6-c.z
             <<" cadence_delta_m="<<std::max(length(a-c),length(b-c))<<"\n";
    seeded();
}
