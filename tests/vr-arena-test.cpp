#include "../src/vr-arena.hpp"
#include "../src/vr-rig.hpp"
#include <cassert>
#include <iostream>
using namespace scalevr;
int main(){
    LabWorld world;
    Arena a;
    auto base=[&]{Vec p=a.walker();p.y=world.height(p).value();return p;};
    assert(world.landing({0,0,0}));
    assert(a.room(base(),.125)&&!a.room(base(),2.));
    assert(!a.room(base()+Vec{1.15,0,0},.125));
    assert(a.room({0,0,0},4.));
    const Vec from{0,0,0};
    auto aim=[&]{return a.core(base())-from;};
    assert(a.shoot(from,aim(),1.,base(),35.)==Arena::Shot::wrongSize);
    assert(a.shoot(from,aim(),.5,base(),1.)==Arena::Shot::blocked);
    assert(a.shoot(from,{0,1,0},.5,base(),35.)==Arena::Shot::miss);
    assert(a.seals==4);
    for(int i=0;i<2;++i)assert(a.shoot(from,aim(),.5,base(),35.)==Arena::Shot::hit);
    assert(!a.lowSeal()&&a.seals==2);
    assert(a.shoot(from,aim(),1.,base(),35.)==Arena::Shot::wrongSize);
    assert(a.shoot(from,aim(),4.,base(),35.)==Arena::Shot::hit);
    assert(a.shoot(from,aim(),2.,base(),35.)==Arena::Shot::cleared);
    for(int i=0;i<120;++i)a.step(.02,from);
    assert(a.seals==4&&a.wave==2&&!a.beam);
    const auto before=a.time;a.step(30.,from);assert(a.time-before<=.041);
    for(int i=0;i<300&&!a.danger;++i)a.step(.02,from);
    assert(a.danger&&a.integrity==3);
    for(int i=0;i<100;++i)a.step(.02,{2,0,0});
    assert(!a.danger&&a.integrity==3);
    for(int i=0;i<1000&&a.integrity;++i)a.step(.02,{2,0,0});
    assert(a.integrity==0&&!a.active());
    assert(a.shoot(from,aim(),.5,base(),35.)==Arena::Shot::miss);
    a=Arena{};assert(a.integrity==3&&a.wave==1);
    TrackingRig rig;const Vec head{.2,.05,.2};
    assert(rig.rescale(4.,head,-1.65));
    assert(std::abs(rig.toWorld({head,{}}).position.x-head.x)<1e-9);
    assert(rig.rescale(.125,head,-1.65)&&!rig.rescale(8.,head,-1.65));
    std::vector<TerrainVertex> sky,live;arenaScenery(sky);
    for(double size:{.125,.5,1.,2.,4.}){
        arenaLive(live,a,base(),size,Pose{from,{}},world);
        assert(live.size()>=400&&live.size()<=2048&&live.size()%3==0);
        for(auto v:live)assert(finite(Vec{v.x,v.y,v.z}));
    }
    a.danger=Vec{0,0,0};arenaLive(live,a,base(),2.,Pose{from,{}},world);
    assert(live.size()<=2048);
    for(auto v:live)assert(finite(Vec{v.x,v.y,v.z}));
    assert(sky.size()>=600&&sky.size()%3==0);
    std::cout<<"PASS arena sizes, target phases, occlusion, dodging, failure/restart, bounded animation and scenery\n";
}
