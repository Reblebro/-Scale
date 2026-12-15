#include "../src/vr-wet-clearance.hpp"
#include "../src/leviathan-living-water.hpp"
#include "../src/leviathan-water-interest.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static void analytic(){
    LabWorld fixture(true);
    // Isolated mathematical fixtures; never a user's saved world.
    fixture.base.fill(-2.);
    const WetFootprint region{-10,10,-10,10,2};
    const Box b{{.2,-.1,.4},{.8,.2,.6}};
    assert(wetClearance(fixture,region,b).clear());
    fixture.base[TerrainRadius*GridStride+TerrainRadius]=0.;
    fixture.base[(TerrainRadius+1)*GridStride+TerrainRadius+1]=0.;
    auto roof=fixture.roof(TerrainRadius,TerrainRadius);
    const auto corners=std::max({roof.height(.2,.4),roof.height(.2,.6),roof.height(.8,.4),roof.height(.8,.6)});
    assert(corners<-.1&&roofMaximum(roof,.2,.8,.4,.6)==0.);
    const auto ridge=wetClearance(fixture,region,b);
    assert(ridge.valid&&!ridge.aboveBed&&ridge.bedClearance==-.1);
    fixture.base.fill(-2.);
    for(int n=0;n<4;++n)assert(fixture.edit({-18,0,-18},-1,{}));
    const int cell=TerrainRadius*GridSide+TerrainRadius+5;
    assert(fixture.build(cell,1,{}));
    const Box blocked{{5.2,-1.9,.2},{5.8,-1.5,.8}};
    auto hit=wetClearance(fixture,region,blocked);
    assert(hit.valid&&hit.aboveBed&&hit.belowSurface&&!hit.clearConstruction&&hit.constructionCandidates==1);
    const auto save=fixture.encode();
    assert(fixture.build(cell,-1,{}));
    assert(wetClearance(fixture,region,blocked).clear());
    assert(fixture.decode(save)&&!wetClearance(fixture,region,blocked).clearConstruction);
    const auto outside=wetClearance(fixture,region,{{10.1,-1,0},{10.2,0,.1}});
    assert(outside.valid&&!outside.insideFootprint&&outside.aboveBed);
    assert(!wetClearance(fixture,region,{{30,-1,0},{31,0,.1}}).valid);
    assert(!wetClearance(fixture,region,{{0,0,0},{-1,1,1}}).valid);
    assert(!wetClearance(fixture,region,{{0,0,0},{1,std::numeric_limits<double>::infinity(),1}}).valid);
    const auto surface=wetClearance(fixture,region,{{0,1,0},{1,2,1}});
    assert(surface.valid&&!surface.belowSurface);
    const Box offsets{{-.2,-.2,-.2},{.2,.2,.2}};
    const auto band=wetPlacementBand(fixture,region,{5.5,0,.5},offsets,.05);
    assert(band.valid&&band.available&&std::abs(band.minY+1.1)<1e-12&&std::abs(band.maxY-1.75)<1e-12);
    const double mid=(band.minY+band.maxY)*.5;
    assert(wetClearance(fixture,region,{offsets.lo+Vec{5.5,mid,.5},offsets.hi+Vec{5.5,mid,.5}}).clear());
    assert(!wetPlacementBand(fixture,region,{9.9,0,.5},offsets,.05).valid);
    const auto impossible=wetPlacementBand(fixture,region,{0,0,0},{{-.2,-3,-.2},{.2,3,.2}});
    assert(impossible.valid&&!impossible.available);
    std::cout<<"PASS analytic diagonal maximum, bed/surface/footprint distinction, actual block edit and reload, placement interval\n";
}
static LivingWaterInputs commands(){
    LivingWaterInputs c;
    c.hands={TrackedPalm{{-.30,.25,-.25},{0,0,1},{-.30,.25,-.25}},TrackedPalm{{.30,.25,-.25},{0,0,1},{.30,.25,-.25}}};
    c.animal={1.,0.};return c;
}
static void boundary(){
    LabWorld world(true);WaterArea area(world);LivingWaterScene scene(area);
    scene.water=LocalWater(.75,{-4.5,-5.25,-10.5});
    scene.human.rigid.body.position={0,-1.1,-6};
    scene.animal.rigid.body.position={-2.5,-1.6,-6};
    scene.hull.rigid.body.position={2.5,-1.7,-6};
    const WetFootprint authorized{WaterArea::MinX,WaterArea::MaxX,WaterArea::MinZ,WaterArea::MaxZ,area.surface};
    // Hypothetical bounds are diagnostics only; not an authorized wet region.
    const WetFootprint expanded{-12,12,-15,0,area.surface};
    const auto envelope=[](const PointTail& actor){
        return std::max({.5*actor.species.length,actor.species.tailLever,actor.rigid.body.radius()});
    };
    const auto bounds=[&](Vec a,Vec b,double r){
        a=area.world(a);b=area.world(b);
        Box box{};
        for(int i=0;i<3;++i){box.lo[i]=std::min(a[i],b[i])-r;box.hi[i]=std::max(a[i],b[i])+r;}
        return box;
    };
    // Initial candidate poses: use the existing human contact proxy,
    // the conservative fish sphere, and the upright hull box. No pose edits.
    const auto placement=[&](const char* name,Vec local,Box offsets){
        const Vec center=area.world(local);
        const auto ground=world.height(center);assert(ground);
        const auto q=wetClearance(world,authorized,{center+offsets.lo,center+offsets.hi});
        const auto band=wetPlacementBand(world,authorized,center,offsets);
        if(band.available){
            const Vec mid{center.x,(band.minY+band.maxY)*.5,center.z};
            assert(wetClearance(world,authorized,{mid+offsets.lo,mid+offsets.hi}).clear());
        }
        std::cout<<std::setprecision(12)<<"PLACEMENT "<<name<<" center_bed_clearance_m="<<center.y-*ground
            <<" envelope_bed_clearance_m="<<q.bedClearance<<" inside_footprint="<<q.insideFootprint
            <<" band_valid="<<band.valid<<" band_available="<<band.available
            <<" min_center_world_y="<<band.minY<<" max_center_world_y="<<band.maxY<<" current_world_y="<<center.y<<"\n";
    };
    const auto reportScene=[&](const char* human,const char* fish,const char* hull,const LivingWaterScene& candidate){
        const double r=envelope(candidate.animal);
        placement(human,candidate.human.rigid.body.position,{SwimLower,SwimUpper});
        placement(fish,candidate.animal.rigid.body.position,{{-r,-r,-r},{r,r,r}});
        placement(hull,candidate.hull.rigid.body.position,{candidate.hull.halfExtent*(-1.),candidate.hull.halfExtent});
    };
    reportScene("legacy_human","legacy_fish","legacy_hull",scene);
    reportScene("current_human","current_fish","current_hull",LivingWaterScene(area));
    unsigned firstBed=960,firstFootprint=960,firstSurface=960;
    const auto saved=world.encode();
    for(unsigned tick=0;tick<960;++tick){
        const auto before=scene;
        const auto ns=(std::int64_t(tick+1)*1'000'000'000+119)/120-(std::int64_t(tick)*1'000'000'000+119)/120;
        const auto timing=scene.advance(std::chrono::nanoseconds(ns),[](auto){return commands();});
        Vec proposed=scene.animal.rigid.body.position;
        if(timing.rejected){
            assert(timing.stepped==0&&timing.discarded==1&&scene.clock.ticks()==before.clock.ticks());
            auto w=before.water;auto h=before.human;auto a=before.animal;auto v=before.hull;auto f=before.flow;
            auto input=commands();double work{},wet{};PilotReport pilot;
            assert(trackedPhysicalTick(h,w,area,input.hands,input.sweep,work,wet));
            assert(a.step(w,input.animal,Step).advanced&&v.applyForces(w,input.pilot,pilot,Step)&&v.rigid.advance(Step));
            const auto field=f.advance(w,Step,.04,16,64);
            assert(field.accepted&&!area.inside(a.rigid.body.position)&&w.sample(a.rigid.body.position));
            proposed=a.rigid.body.position;
            assert(scene.water.velocity==before.water.velocity&&scene.animal.rigid.body.position==before.animal.rigid.body.position);
        }
        const auto box=bounds(before.animal.rigid.body.position,proposed,envelope(before.animal));
        const auto q=wetClearance(world,authorized,box);
        assert(q.valid);
        if(!q.aboveBed)firstBed=std::min(firstBed,tick);
        if(!q.insideFootprint)firstFootprint=std::min(firstFootprint,tick);
        if(!q.belowSurface)firstSurface=std::min(firstSurface,tick);
        if(timing.rejected){
            const auto alternate=wetClearance(world,expanded,box);
            assert(alternate.valid&&alternate.insideFootprint&&!q.insideFootprint);
            assert(alternate.bedClearance==q.bedClearance&&alternate.surfaceClearance==q.surfaceClearance);
            const Vec offset{0,area.surface,0};
            const WaterInterestBounds interest{box.lo-offset,box.hi-offset};
            const auto plan=planWaterInterest(scene.water,std::span<const WaterInterestBounds>(&interest,1));
            assert(world.encode()==saved);
            const auto center=area.world(proposed);const auto ground=world.height(center);assert(ground);
            std::cout<<std::setprecision(12)<<"BOUNDARY_CENTER bed_clearance_m="<<center.y-*ground<<"\n";
            std::cout<<std::setprecision(12)<<"PASS exact existing boundary refusal tick="<<tick<<" proposed_x="<<proposed.x
                <<" proposed_z="<<proposed.z<<" proposed_local_y="<<proposed.y<<" surface_world_m="<<area.surface
                <<" conservative_radius_m="<<envelope(before.animal)<<" bed_clearance_m="<<q.bedClearance
                <<" surface_clearance_m="<<q.surfaceClearance<<" candidate_expansion_clear="<<alternate.clear()
                <<" first_bed_overlap_tick="<<firstBed<<" first_footprint_overlap_tick="<<firstFootprint
                <<" first_surface_overlap_tick="<<firstSurface<<" field_plan_status="<<int(plan.status)<<"\n";
            return;
        }
        assert(timing.stepped==1&&!timing.discarded);
    }
    assert(false&&"expected original finite-domain rejection");
}
int main(){analytic();boundary();}
