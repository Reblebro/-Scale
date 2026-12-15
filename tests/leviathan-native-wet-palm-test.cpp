#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-cut-face-geometry.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static WetFootprint footprint(const WaterArea& a){return {WaterArea::MinX,WaterArea::MaxX,WaterArea::MinZ,WaterArea::MaxZ,a.surface};}
static TrackedPalms hands(double dz=0,double y=.10){
    return {TrackedPalm{{-.30,y,.30},{0,0,1},{-.30,y,.30+dz}},
            TrackedPalm{{.30,y,.30},{0,0,1},{.30,y,.30+dz}}};
}
static void shallowNoSupport(){
    LabWorld world(true);world.base.fill(-2.);
    WaterArea area(world);const Vec offset{0,area.surface,0};
    LocalWater water(2./3.,{-4.,-2.01,-10.});
    NativeWetPalmField field;
    const auto g=field.prepare(world,footprint(area),water,offset);
    assert(g.status==NativeWetPalmField::Status::NoWetSupport);
    assert(!field.ready()&&!field.admitSweep(world,{0,area.surface-.5,-6},{0,area.surface-.5,-6},water));
}
static void flatReference(){
    LabWorld world(true);world.base.fill(-2.);
    // Positive control is a deliberately deeper, surface-aligned tank.
    // The seeded-pool test below remains the real terrain acceptance case.
    WaterArea area(world);area.surface=1.;
    const Vec offset{0,area.surface,0};
    LocalWater water(2./3.,{-4.,-3.,-10.});
    NativeWetPalmField field;
    const auto g=field.prepare(world,footprint(area),water,offset);
    std::cerr<<"FLAT_ADMISSION status="<<int(g.status)<<" whole="<<g.wholeWet<<" partial="<<g.partial
        <<" free="<<g.freeFacesX<<","<<g.freeFacesY<<","<<g.freeFacesZ<<" samples="<<g.samplePoints
        <<" wet_volume="<<g.admittedVolume<<"\\n";
    assert(g.status==NativeWetPalmField::Status::Ready);
    assert(g.wholeWet>0&&g.freeFacesX>0&&g.freeFacesY>0&&g.freeFacesZ>0&&g.samplePoints>0);
    Vec p{};bool supported=false;
    for(int z=1;z<LocalWater::Side-1&&!supported;++z)
        for(int y=1;y<LocalWater::Side-1&&!supported;++y)
            for(int x=1;x<LocalWater::Side-1&&!supported;++x){
                const Vec local=water.origin+Vec{x+.5,y+.5,z+.5}*water.cellSize;
                if(!FaceCoupling::sample(water,local,field.mask()))continue;
                const Vec candidate=local+offset;
                const Box palm{candidate-Vec{.05,.05,.05},candidate+Vec{.05,.05,.05}};
                const auto wet=measureWetBox(world,footprint(area),palm);
                if(!wet.valid||wet.volume<=1e-12)continue;
                if(field.admitSweep(world,candidate,candidate,water)){p=candidate;supported=true;}
            }
    assert(supported);
    assert(field.admitSweep(world,p,p,water));
    assert(!field.admitSweep(world,p,{p.x,area.surface+.2,p.z},water));
    assert(!field.admitSweep(world,p,{p.x,p.y,-5.5},water)); // overlong swept path
    const Vec local=p-offset;
    auto sample=FaceCoupling::sample(water,local,field.mask());assert(sample);
    RigidSwimBody body;body.body.position=local;
    const auto impulse=FaceCoupling::point(body,water,{},Vec{0,0,1},.01,.1,field.mask());
    assert(impulse.accepted&&impulse.work>0);
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(!MaskedTransport::freeFace(field.mask(),i,a))assert(water.velocity[i][a]==0.);
    const auto before=field.domainAccount(water).momentum+body.body.momentum();
    const auto step=field.advance(world,water);
    assert(step.status==CanonicalWetDomain::Status::Accepted&&step.advancedSeconds==Step);
    const auto after=field.domainAccount(water).momentum+body.body.momentum();
    assert(length(after-before-step.wallImpulse)<1e-8);
    assert(step.after.after<=1e-8);
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(!MaskedTransport::freeFace(field.mask(),i,a))assert(water.velocity[i][a]==0.);
    std::cout<<"FLAT_WET_PALM whole="<<g.wholeWet<<" free_faces="<<g.freeFacesX<<","<<g.freeFacesY<<","<<g.freeFacesZ
        <<" samples="<<g.samplePoints<<" pressure_div="<<step.after.after<<" wall_Ns="<<length(step.wallImpulse)<<"\n";
}
static void nativeFrame(){
    LabWorld world(true);world.base.fill(-2.);
    WaterArea area(world);area.surface=1.;SwimTerrainContact contact{world};
    TrackedSwimmer swimmer;swimmer.water.origin.y=-3.;
    const auto ready=swimmer.nativeWetPalm.prepare(world,footprint(area),swimmer.water,{0,area.surface,0});
    assert(ready.status==NativeWetPalmField::Status::Ready);
    const auto control=hands();Vec center{};bool found=false;
    for(int z=1;z<LocalWater::Side-1&&!found;++z)
        for(int y=1;y<LocalWater::Side-1&&!found;++y)
            for(int x=1;x<LocalWater::Side-1&&!found;++x){
                const Vec palmLocal=swimmer.water.origin+Vec{x+.5,y+.5,z+.5}*swimmer.water.cellSize;
                if(!FaceCoupling::sample(swimmer.water,palmLocal,swimmer.nativeWetPalm.mask()))continue;
                const Vec centerLocal=palmLocal-control[0]->offset;
                if(!FaceCoupling::sample(swimmer.water,centerLocal,swimmer.nativeWetPalm.mask()))continue;
                const Vec candidate=area.world(centerLocal);
                if(!area.inside(candidate)||!area.immersed(candidate,false)||contact(candidate))continue;
                if(!swimmer.nativeWetPalm.admitSweep(world,candidate+control[0]->offset,
                                                      candidate+control[0]->offset,swimmer.water))continue;
                center=candidate;found=true;
            }
    assert(found);
    swimmer.frame(area,center,{},control,0,true,[](Vec)->std::optional<double>{return {};},contact);
    const Vec moved=swimmer.frame(area,center,{},hands(.01),8'333'334,true,
        [](Vec)->std::optional<double>{return {};},contact);
    assert(swimmer.nativeWetPalm.ready());
    assert(swimmer.ticks==1&&swimmer.work>0&&length(moved)>0);
    const auto mask=swimmer.nativeWetPalm.mask();
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(!MaskedTransport::freeFace(mask,i,a))assert(swimmer.water.velocity[i][a]==0.);
    // A hand trajectory that crosses the waterline is rejected; neither
    // hand force nor its water-face stencil receives a delayed impulse.
    auto dryHands=hands(.02,1.0);
    // Keep tracking-space motion continuous while the fitted palm pose rises
    // through the waterline; this tests wet admission, not tracking-loss reset.
    for(auto& h:dryHands)if(h)h->trackingPosition.y=.1;
    const auto blocked=swimmer.frame(area,center,{},dryHands,16'666'668,true,
        [](Vec)->std::optional<double>{return {};},contact);
    std::cerr<<std::setprecision(12)<<"BLOCKED_FRAME ticks="<<swimmer.ticks<<" work_J="<<swimmer.work<<" delta_m="<<length(blocked)<<" field_reject="<<swimmer.nativeWetPalm.invalidated()<<"\\n";
    assert(swimmer.ticks==2&&swimmer.work==0);
    std::cout<<"NATIVE_FRAME ticks="<<swimmer.ticks<<" work_J="<<swimmer.work
        <<" displacement_m="<<length(moved)<<"\n";
}
static void crossWorldIdentity(){
    LabWorld world(true);world.base.fill(-2.);
    WaterArea area(world);area.surface=1.;TrackedSwimmer swimmer;
    swimmer.water.origin.y=-3.;
    const auto g=swimmer.nativeWetPalm.prepare(world,footprint(area),swimmer.water,{0,area.surface,0});
    assert(g.status==NativeWetPalmField::Status::Ready&&swimmer.nativeWetPalm.ready());
    // New immutable terrain object deliberately has identical save/load
    // epochs but a different bed. Pointer identity must defeat the fast path.
    LabWorld other(true);other.base.fill(area.surface+1.);
    const auto rejected=swimmer.nativeWetPalm.prepare(other,footprint(area),swimmer.water,{0,area.surface,0});
    assert(rejected.status==NativeWetPalmField::Status::GeometryChanged);
    assert(!swimmer.nativeWetPalm.ready()&&swimmer.nativeWetPalm.invalidated());
    assert(!swimmer.nativeWetPalm.admitSweep(other,{0,area.surface-.5,-6},{0,area.surface-.5,-6},swimmer.water));
}
static void seededPool(){
    LabWorld world(true);WaterArea area(world);const Vec offset{0,area.surface,0};
    // The shipped 2/3m whole-cell field has no complete staggered samples
    // on this seeded terrain. It must reject rather than invent a load.
    TrackedSwimmer coarse;
    const auto coarseReport=coarse.nativeWetPalm.prepare(world,footprint(area),coarse.water,offset);
    assert((coarseReport.status==NativeWetPalmField::Status::NoWetSupport||
            coarseReport.status==NativeWetPalmField::Status::MaskMismatch)&&!coarse.nativeWetPalm.ready());
    // W02's 0.75m compatibility lattice exposes cut-face stencils, but the
    // W08 whole-cell pressure domain cannot admit the 188 partial cells.
    LocalWater refined(.75,{-4.5,-5.25,-10.5});
    NativeWetPalmField wholeCell;
    const auto g=wholeCell.prepare(world,footprint(area),refined,offset);
    std::cout<<"SEEDED_WET_PALM status="<<int(g.status)<<" whole="<<g.wholeWet<<" partial="<<g.partial
        <<" free_faces="<<g.freeFacesX<<","<<g.freeFacesY<<","<<g.freeFacesZ
        <<" samples="<<g.samplePoints<<" volume_m3="<<g.admittedVolume<<"\n";
    assert(g.status==NativeWetPalmField::Status::MaskMismatch&&!wholeCell.ready());
    const auto cut=measureCutFaceGeometry(world,footprint(area),refined,offset);
    assert(cut.valid);
    unsigned cutSamples=0;
    for(double y=-4.5;y<0.;y+=.125)for(double z=-9.75;z<-2.;z+=.25)for(double x=-4.25;x<4.;x+=.25){
        const auto sample=FaceCoupling::sample(refined,{x,y,z},FaceMask{});
        if(sample&&cut.inverseMass(*sample))++cutSamples;
    }
    assert(cutSamples>0);
    std::cout<<"SEEDED_CUT_FACE stencils="<<cutSamples
             <<" whole_cell_open_faces=0 native_admission=FAIL_CLOSED\\n";
    assert(!wholeCell.admitSweep(world,{0,area.surface-.5,-6},{0,area.surface-.5,-6},refined));
}
int main(){
    std::cout<<std::unitbuf;
    shallowNoSupport();flatReference();nativeFrame();seededPool();crossWorldIdentity();
    std::cout<<"PASS W02 cut-volume mask agreement, W10 face stencil, W07 pressure/transport, swept palm and terrain invalidation\n";
}
