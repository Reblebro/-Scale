#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static std::optional<double> noFloor(Vec){assert(false&&"duplicate floor callback");return {};}
static TrackedPalms hands(){
    return {TrackedPalm{{-.30,.25,-.25},{0,0,1},{-.30,.25,-.25}},
            TrackedPalm{{.30,.25,-.25},{0,0,1},{.30,.25,-.25}}};
}
int main(){
    LabWorld world(true);world.base.fill(-2.);
    const int x=TerrainRadius,z=TerrainRadius-6;
    world.base[z*GridStride+x]=0.;
    const SwimTerrainContact contact{world};
    const Vec start{-.5,.7,-6},end{.5,.7,-6};
    assert(!contact(start)&&!contact(end)&&contact({0,.7,-6}));
    Vec oldV{1,0,0};
    assert(clipSwimMotion(start,end,oldV,SwimConstructionContact{world})==end);
    Vec v{1,0,0};
    const Vec hit=clipSwimMotion(start,end,v,contact);
    assert(hit.x>start.x&&hit.x<0&&v.x==0&&!contact(hit));
    assert(!contact.clearPrefix(start,0,end.x));
    assert(contact.clearPrefix(start,0,hit.x));
    assert(contact({hit.x+1e-7,hit.y,hit.z}));
    for(int i=0;i<1000;++i){
        Vec normal{1,0,0};
        const auto next=clipSwimMotion(hit,hit+Vec{.01,0,0},normal,contact);
        assert(!contact(next)&&normal.x==0&&length(next-hit)<1e-8);
    }
    // A real physical overlap must not result in an artificial camera pop.
    const Vec crouched{0,.3,-6};v={1,0,0};
    assert(contact(crouched)&&clipSwimMotion(crouched,crouched+Vec{.2,.6,0},v,contact)==crouched&&v==Vec{});
    // Flat bottom: vertical contact and horizontal sliding.
    world.base.fill(-2.);
    const Vec above{0,-1.1,-6};v={.1,-1,.2};
    const auto floor=clipSwimMotion(above,above+Vec{.1,-.2,.2},v,contact);
    assert(std::abs(floor.y+1.2)<1e-9&&!contact(floor)&&v.y==0&&v.x==.1&&v.z==.2);
    // Canonical edit is immediately visible to the same callback.
    world.base[z*GridStride+x]=0.;
    assert(contact({0,.7,-6}));world.base[z*GridStride+x]=-2.;
    assert(!contact({0,.7,-6}));
    // Native actual fixed-tick frame, with the exact native obstacle callback.
    world.base[z*GridStride+x]=0.;
    WaterArea area(world);TrackedSwimmer swimmer;
    Vec p{-.35,.7,-6};
    assert(area.immersed(p,false)&&!contact(p));
    assert(swimmer.frame(area,p,{},hands(),0,true,noFloor,contact,&world)==Vec{});
    swimmer.swimmer.rigid.body.velocity={2,0,0};
    for(int i=1;i<=24;++i){
        p+=swimmer.frame(area,p,{},hands(),std::int64_t(i)*1'000'000'000/120,true,noFloor,contact,&world);
        assert(!contact(p)&&swimmer.work==0);
    }
    assert(swimmer.terrainTicks==24&&swimmer.ticks==24&&swimmer.contacts>0&&p.x<0);
    // Find a legal partial-immersion pose in the original seeded pool.
    LabWorld seeded(true);WaterArea real(seeded);SwimTerrainContact canonical{seeded};
    Vec entry{};bool found=false;
    for(int z2=-9;z2<=-3&&!found;++z2)for(int x2=-3;x2<=3&&!found;++x2){
        Vec trial{double(x2),real.surface-.08,double(z2)};
        if(real.immersed(trial,false)&&!canonical(trial)){entry=trial;found=true;}
    }
    assert(found);
    TrackedSwimmer native;native.frame(real,entry,{},hands(),0,true,noFloor,canonical,&seeded);
    assert(native.wet);Vec initial=entry;
    native.swimmer.rigid.body.velocity={0,-.25,0};
    for(int i=1;i<=120;++i){
        entry+=native.frame(real,entry,{},hands(),std::int64_t(i)*1'000'000'000/120,true,noFloor,canonical,&seeded);
        assert(!canonical(entry));
    }
    assert(native.clock.ticks()==120&&native.terrainTicks==120);
    std::cout<<std::setprecision(12)<<"SWIM_BED ridge_stop_x="<<hit.x<<" legacy_end_x="<<end.x
             <<" resting_floor_y="<<floor.y<<" actual_contacts="<<swimmer.contacts
             <<" seeded_ticks="<<native.clock.ticks()<<" seeded_displacement_m="<<length(entry-initial)<<'\n';
    std::cout<<"PASS combined native wet admission and full swept terrain footprint, ridge tunnelling prevention, native frame, physical crouch, flat bed and canonical edit\n";
}
