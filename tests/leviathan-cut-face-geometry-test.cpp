#include "../src/leviathan-cut-face-geometry.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <algorithm>
#include <cassert>
#include <limits>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <source_location>
using namespace scalevr;
using namespace leviathan;
static Vec cutMomentum(const LocalWater& w,const CutFaceGeometry& g){
    Vec p{};for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)p[a]+=g.dualMass[a][i]*w.velocity[i][a];return p;
}
static double cutEnergy(const LocalWater& w,const CutFaceGeometry& g){
    double e=0.;for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)e+=.5*g.dualMass[a][i]*w.velocity[i][a]*w.velocity[i][a];return e;
}
static Vec cutAngularMomentum(const LocalWater& w,const CutFaceGeometry& g,Vec about={}){
    Vec L{};
    for(int z=0;z<LocalWater::Side;++z)
        for(int y=0;y<LocalWater::Side;++y)
            for(int x=0;x<LocalWater::Side;++x){
                const int i=LocalWater::index(x,y,z);
                for(int a=0;a<3;++a){
                    if(!g.faceOpen(a,i))continue;
                    Vec p{};p[a]=g.faceMass(a,i)*w.velocity[i][a];
                    L+=cross(g.dualVolumeCentroid[a][i]-g.waterToWorld-about,p);
                }
            }
    return L;
}
static Vec bodyAngularMomentum(const RigidSwimBody& body,Vec about={}){
    return body.angularMomentum+cross(body.body.position-about,body.body.momentum());
}
static void eq(double a,double b,double tol=1e-10,std::source_location where=std::source_location::current()){
    if(!(std::abs(a-b)<=tol)){
        std::cerr<<"EQ_FAIL line="<<where.line()<<" actual="<<a<<" expected="<<b<<" tol="<<tol<<std::endl;
        std::abort();
    }
}
static void watchedPages(){
    LabWorld world(true);world.base.fill(-2.0);
    for(int i=0;i<4;++i)assert(world.edit({-18,0,-18},-1,{}));
    const WetFootprint wet{-4,4,-10,-2,0};
    LocalWater water(.75,{-4.5,-5.25,-10.5});
    const auto geometry=measureCutFaceGeometry(world,wet,water);
    assert(geometry.valid&&geometry.matches(world,wet,water,{}));
    assert(world.edit({18,0,18},1,{})); // distant page, outside the local wet grid
    assert(geometry.matches(world,wet,water,{}));
    assert(world.edit({0,0,0},1,{10,0,10})); // terrain page intersecting the wet grid
    assert(!geometry.matches(world,wet,water,{}));
}
static void worldIdentity(){
    LabWorld first(true),second(true);
    first.base.fill(-2.0);
    second.base.fill(-1.75); // equal generation counters, different physical terrain
    assert(first.loadGeneration==second.loadGeneration);
    assert(first.pageGeneration==second.pageGeneration);
    const WetFootprint wet{-3,3,-3,3,0};
    LocalWater water(1.,{-2,-2.5,-2});
    const auto geometry=measureCutFaceGeometry(first,wet,water);
    assert(geometry.valid&&geometry.matches(first,wet,water,{}));
    assert(!geometry.matches(second,wet,water,{}));
    const auto other=measureCutFaceGeometry(second,wet,water);
    assert(other.valid&&other.matches(second,wet,water,{}));
    assert(!other.matches(first,wet,water,{}));
}
static void flatAnalytic(){
    LabWorld world(true);world.base.fill(-2.);
    const WetFootprint wet{-3,3,-3,3,0};
    LocalWater water(1.,{-2,-2.5,-2});
    std::cout<<"FLAT_ANALYTIC"<<std::endl;
    const Box probe{{-.5,-1.,-.5},{.5,0.,.5}};
    const auto complete=measureWetBox(world,wet,probe);
    const auto volumeOnly=measureWetBoxVolume(world,wet,probe);
    assert(complete.valid&&volumeOnly.valid);eq(complete.volume,volumeOnly.volume);
    eq(complete.volumeMoment.x,0.);
    eq(complete.volumeMoment.y,-.5);
    eq(complete.volumeMoment.z,0.);
    eq(volumeOnly.volumeMoment.x,complete.volumeMoment.x);
    eq(volumeOnly.volumeMoment.y,complete.volumeMoment.y);
    eq(volumeOnly.volumeMoment.z,complete.volumeMoment.z);
    const std::array<Vec,6> expectedFaceMoments{{
        {-.5,-.5,0.},{.5,-.5,0.},{0.,-1.,0.},{0.,0.,0.},{0.,-.5,-.5},{0.,-.5,.5}
    }};
    for(int k=0;k<6;++k){
        assert(length(complete.faceMoment[k]-expectedFaceMoments[k])<1e-10);
        assert(length(volumeOnly.faceMoment[k])==0.);
    }
    eq(complete.freeSurfaceArea,1.);
    eq(complete.freeSurfaceCentroid.x,0.);
    eq(complete.freeSurfaceCentroid.y,0.);
    eq(complete.freeSurfaceCentroid.z,0.);
    eq(volumeOnly.freeSurfaceArea,0.);
    for(double face:volumeOnly.face)eq(face,0.);
    const auto g=measureCutFaceGeometry(world,wet,water);
    assert(g.valid&&g.matches(world,wet,water,{}));
    const int full=LocalWater::index(1,1,1),surface=LocalWater::index(1,2,1);
    eq(g.dualVolume[0][full],1.);eq(g.dualMass[0][full],water.density);
    eq(g.apertureArea[0][full],1.);eq(g.apertureFraction[0][full],1.);
    assert(length(g.dualVolumeCentroid[0][full]-Vec{0.,-1.,-.5})<1e-10);
    assert(length(g.apertureCentroid[0][full]-Vec{0.,-1.,-.5})<1e-10);
    eq(g.dualBoundaryArea[0][0][0][full],1.);
    eq(g.dualBoundaryArea[0][0][1][full],1.);
    assert(length(g.dualBoundaryCentroid[0][0][0][full]-Vec{-.5,-1.,-.5})<1e-10);
    assert(length(g.dualBoundaryCentroid[0][0][1][full]-Vec{.5,-1.,-.5})<1e-10);
    eq(g.dualBoundaryArea[0][1][0][full],1.);
    assert(length(g.dualBoundaryCentroid[0][1][0][full]-Vec{0.,-1.5,-.5})<1e-10);
    eq(g.dualBoundaryArea[0][2][1][full],1.);
    assert(length(g.dualBoundaryCentroid[0][2][1][full]-Vec{0.,-1.,0.})<1e-10);
    eq(g.dualVolume[0][surface],.5);eq(g.dualMass[0][surface],water.density*.5);
    eq(g.apertureArea[0][surface],.5);eq(g.apertureFraction[0][surface],.5);
    eq(g.freeSurfaceArea[full],0.);
    eq(g.freeSurfaceArea[surface],1.);
    eq(g.freeSurfaceCentroid[surface].x,-.5);
    eq(g.freeSurfaceCentroid[surface].y,0.);
    eq(g.freeSurfaceCentroid[surface].z,-.5);
    assert(g.freeSurfaceCells>0);
    LocalWater surfaceWater(1.,{-2,-2,-2});
    const auto surfaceGeometry=measureCutFaceGeometry(world,wet,surfaceWater);assert(surfaceGeometry.valid);
    const int freeSurface=LocalWater::index(1,1,1); // y=0 face
    eq(surfaceGeometry.dualVolume[1][freeSurface],.5);
    eq(surfaceGeometry.apertureArea[1][freeSurface],1.);
    eq(surfaceGeometry.freeSurfaceArea[freeSurface],1.);
    // The free surface at y=0 is internal to this y-staggered dual
    // volume, not one of its two outer boundary patches.
    eq(surfaceGeometry.dualBoundaryArea[1][1][0][freeSurface],1.);
    assert(length(surfaceGeometry.dualBoundaryCentroid[1][1][0][freeSurface]-Vec{-.5,-.5,-.5})<1e-10);
    eq(surfaceGeometry.dualBoundaryArea[1][1][1][freeSurface],0.);
    assert(length(surfaceGeometry.dualBoundaryCentroid[1][1][1][freeSurface])==0.);
    assert(surfaceGeometry.faceOpen(1,freeSurface)); // atmospheric boundary, not a wall
    LocalWater bedWater(1.,{-2,-3,-2});
    const auto bed=measureCutFaceGeometry(world,wet,bedWater);assert(bed.valid);
    const int bedFace=LocalWater::index(1,0,1);
    eq(bed.dualVolume[1][bedFace],.5);eq(bed.apertureArea[1][bedFace],0.);
    eq(bed.apertureFraction[1][bedFace],0.);
    assert(length(bed.apertureCentroid[1][bedFace])==0.);
    eq(bed.dualBoundaryArea[1][1][0][bedFace],0.);
    assert(length(bed.dualBoundaryCentroid[1][1][0][bedFace])==0.);
    assert(length(bed.dualVolumeCentroid[1][bedFace]-Vec{-.5,-1.75,-.5})<1e-10);
    assert(!bed.faceOpen(1,bedFace));
    const int airFace=LocalWater::index(1,3,1);
    eq(bed.dualMass[1][airFace],0.);eq(bed.apertureArea[1][airFace],0.);
    assert(!bed.faceOpen(1,airFace));
    const int edge=LocalWater::index(4,1,1); // x-positive face lies on x=3
    assert(g.lateralBoundary[0][edge]&&g.apertureArea[0][edge]>0.);
    assert(!g.faceOpen(0,edge));
    // W10 owns interpolation weights. W02 replaces only the geometric
    // diagonal inverse mass using those exact ids/weights.
    std::cout<<"FACE_SAMPLE"<<std::endl;
    const auto sample=FaceCoupling::sample(water,Vec{0,-.5,-.5},FaceMask{});
    assert(sample);
    const auto inverse=g.inverseMass(*sample);assert(inverse);
    eq(inverse->y,sample->inverseMass.y);
    assert(inverse->x>sample->inverseMass.x&&inverse->z>sample->inverseMass.z);
    // Exercise W10's actual point-impulse kernel with W02's cut dual masses.
    // Momentum and kinetic work are measured using the same face masses.
    LocalWater exchanged=water;
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(g.faceOpen(a,i))
            exchanged.velocity[i][a]=.01*(a+1)+.0003*(i%19)-.0002*(i%7);
    RigidSwimBody body;body.body.position={0,-.5,-.5};
    body.body.velocity={.03,-.02,.01};body.angularMomentum={.01,.02,-.01};
    const FaceMask noCellMask{};
    const Vec momentumBefore=body.body.momentum()+cutMomentum(exchanged,g);
    const double energyBefore=body.energy()+cutEnergy(exchanged,g);
    const Vec angularBefore=bodyAngularMomentum(body)+cutAngularMomentum(exchanged,g);
    const auto legacyBefore=bodyAngularMomentum(body)+FaceCoupling::angularMomentum(exchanged,{},noCellMask);
    const auto measuredBefore=FaceCoupling::angularMomentum(exchanged,{},noCellMask,g);
    assert(measuredBefore);
    assert(length(*measuredBefore-cutAngularMomentum(exchanged,g))<1e-12);
    assert(length(legacyBefore-(bodyAngularMomentum(body)+*measuredBefore))>1e-5);
    const auto exchange=FaceCoupling::point(body,exchanged,{},Vec{1,0,0},.05,.1,noCellMask,g);
    assert(exchange.accepted&&exchange.work>0.&&exchange.energyResidual<1e-10);
    const Vec momentumAfter=body.body.momentum()+cutMomentum(exchanged,g);
    const double energyAfter=body.energy()+cutEnergy(exchanged,g);
    const Vec angularAfter=bodyAngularMomentum(body)+cutAngularMomentum(exchanged,g);
    const auto measuredAfter=FaceCoupling::angularMomentum(exchanged,{},noCellMask,g);
    assert(measuredAfter);
    assert(length(*measuredAfter-cutAngularMomentum(exchanged,g))<1e-12);
    assert(length(angularAfter-angularBefore)<1e-9);
    const auto legacyAfter=bodyAngularMomentum(body)+FaceCoupling::angularMomentum(exchanged,{},noCellMask);
    assert(length(legacyAfter-legacyBefore)>1e-6);
    assert(length(momentumAfter-momentumBefore)<1e-10);
    eq(energyAfter-energyBefore,exchange.work-exchange.dissipated,1e-10);
    auto stale=exchanged;stale.origin.x+=.01;
    assert(!FaceCoupling::angularMomentum(stale,{},noCellMask,g));
    assert(!FaceCoupling::sample(stale,Vec{0,-.5,-.5},FaceMask{},g));
    for(int a=0;a<3;++a){
        double expected=0.;
        for(int k=0;k<8;++k){
            const int i=sample->id[a][k];const double w=sample->weight[a][k];
            if(w==0.)continue;
            assert(g.faceOpen(a,i));expected+=w*w/g.dualMass[a][i];
        }
        eq((*inverse)[a],expected);
    }
    // A fully submerged, uniform patch reduces exactly to W10's original
    // rho*h^3 face mass and inverse-mass result.
    LocalWater fullWater(1.,{-2,-3,-2});
    const auto fullGeometry=measureCutFaceGeometry(world,wet,fullWater);assert(fullGeometry.valid);
    const auto fullSample=FaceCoupling::sample(fullWater,Vec{0,-1,-.5},FaceMask{});
    assert(fullSample);const auto fullInverse=fullGeometry.inverseMass(*fullSample);assert(fullInverse);
    eq(fullInverse->x,fullSample->inverseMass.x);eq(fullInverse->y,fullSample->inverseMass.y);
    eq(fullInverse->z,fullSample->inverseMass.z);
}
struct SurfaceMoments {
    double area{};
    Vec first{};
};
static SurfaceMoments tileSurfaceMoments(const CutFaceGeometry& geometry){
    SurfaceMoments result;
    // The test field begins at world x/z = 1 and uses h=.5, so these four
    // cells exactly partition the authored [1,2] x [1,2] terrain tile.
    for(int z=0;z<2;++z)for(int x=0;x<2;++x){
        const int i=LocalWater::index(x,0,z);
        const double area=geometry.freeSurfaceArea[i];
        assert(std::isfinite(area)&&area>=0.);
        if(area>0.){
            const Vec centroid=geometry.freeSurfaceCentroid[i];
            assert(std::isfinite(centroid.x)&&std::isfinite(centroid.y)&&std::isfinite(centroid.z));
        }
        result.area+=area;
        result.first+=geometry.freeSurfaceCentroid[i]*area;
    }
    return result;
}
static void waterlineBlockEndpoints(){
    std::cout<<"WATERLINE_BLOCK_ENDPOINTS"<<std::endl;
    LabWorld unbuilt(true);unbuilt.base.fill(-2.);
    // Four distant edits fund the block; three local vertex edits make the
    // same roof tile genuinely sloped while keeping its high corner at -2m.
    for(int i=0;i<4;++i)assert(unbuilt.edit({-18,0,-18},-1,{}));
    for(const Vec p:std::array<Vec,3>{{{1,0,1},{2,0,1},{1,0,2}}})
        assert(unbuilt.edit(p,-1,{20,0,20}));
    LabWorld built=unbuilt;
    const int x=TerrainRadius+1,z=TerrainRadius+1,id=z*GridSide+x;
    assert(built.build(id,1,{20,0,20}));
    const Box block=built.blockBox(x,z);
    assert(block.hi.y>block.lo.y);
    assert(wetmeasure::waterlineOccludesBlock(
        std::nextafter(block.lo.y,std::numeric_limits<double>::infinity()),block.lo.y,block.hi.y));
    assert(!wetmeasure::waterlineOccludesBlock(
        std::nextafter(block.hi.y,std::numeric_limits<double>::infinity()),block.lo.y,block.hi.y));
    // The free surface is always the top of the sampled vertical cell.
    // Area and first moments are summed across the four half-metre cells.
    const auto measure=[&](const LabWorld& candidate,double surface){
        const WetFootprint wet{-3,3,-3,3,surface};
        LocalWater water(.5,{1.,surface-.5,1.});
        const auto geometry=measureCutFaceGeometry(candidate,wet,water);
        assert(geometry.valid);
        return tileSurfaceMoments(geometry);
    };

    // Bottom-touch: the block starts exactly at the waterline and is dry.
    // Its footprint must not punch a false hole in the sloped-roof interface.
    const auto bottomOpen=measure(unbuilt,block.lo.y);
    const auto bottomBuilt=measure(built,block.lo.y);
    eq(bottomOpen.area,1.,1e-10);
    eq(bottomBuilt.area,bottomOpen.area,1e-10);
    eq(bottomBuilt.first.x,bottomOpen.first.x,1e-10);
    eq(bottomBuilt.first.y,bottomOpen.first.y,1e-10);
    eq(bottomBuilt.first.z,bottomOpen.first.z,1e-10);

    // Interior and top-touch: the same .8m x .8m block is submerged at the
    // interface, so its .64m² footprint and exact first moments are removed.
    for(double surface:std::array<double,2>{{(block.lo.y+block.hi.y)*.5,block.hi.y}}){
        const auto open=measure(unbuilt,surface);
        const auto occluded=measure(built,surface);
        eq(open.area,1.,1e-10);
        eq(open.area-occluded.area,.64,1e-10);
        eq(open.first.x-occluded.first.x,.64*1.5,1e-10);
        eq(open.first.y-occluded.first.y,.64*surface,1e-10);
        eq(open.first.z-occluded.first.z,.64*1.5,1e-10);
    }
}
static void construction(){
    std::cout<<"CONSTRUCTION"<<std::endl;
    LabWorld world(true);world.base.fill(-2.);
    for(int i=0;i<4;++i)assert(world.edit({-18,0,-18},-1,{}));
    const int id=(TerrainRadius+1)*GridSide+TerrainRadius+1;
    assert(world.build(id,1,{20,0,20}));
    const WetFootprint wet{-3,3,-3,3,0};
    LocalWater water(.5,{.75,-2,1});
    const auto g=measureCutFaceGeometry(world,wet,water);assert(g.valid);
    const int face=LocalWater::index(0,0,0); // x=1.25, through the authored block
    eq(g.dualVolume[0][face],.045);
    eq(g.dualMass[0][face],water.density*.045);
    eq(g.apertureArea[0][face],.05);
    assert(g.faceOpen(0,face));
    // A free surface crossing a built block is reduced by the exact
    // horizontal block footprint, with a first-moment centroid per cell.
    const WetFootprint submerged{-3,3,-3,3,-1.5};
    LocalWater surfaceField(.5,{1,-2,1});
    const auto surfaceGeometry=measureCutFaceGeometry(world,submerged,surfaceField);
    assert(surfaceGeometry.valid);
    double exposedArea=0.;
    for(int z=0;z<2;++z)for(int x=0;x<2;++x){
        const int cell=LocalWater::index(x,0,z);
        eq(surfaceGeometry.freeSurfaceArea[cell],.09,1e-10);
        exposedArea+=surfaceGeometry.freeSurfaceArea[cell];
    }
    eq(exposedArea,.36,1e-10);
    const int lowerLeft=LocalWater::index(0,0,0),upperRight=LocalWater::index(1,0,1);
    eq(surfaceGeometry.freeSurfaceCentroid[lowerLeft].x,1.1611111111111111,1e-10);
    eq(surfaceGeometry.freeSurfaceCentroid[lowerLeft].y,-1.5,1e-10);
    eq(surfaceGeometry.freeSurfaceCentroid[lowerLeft].z,1.1611111111111111,1e-10);
    eq(surfaceGeometry.freeSurfaceCentroid[upperRight].x,1.8388888888888888,1e-10);
    eq(surfaceGeometry.freeSurfaceCentroid[upperRight].z,1.8388888888888888,1e-10);
    const auto saved=world.encode();
    assert(world.build(id,-1,{20,0,20}));
    assert(!g.matches(world,wet,water,{}));
    assert(world.decode(saved)&&!g.matches(world,wet,water,{})); // reload invalidates cached geometry even when bytes match
}
static void positiveSubToleranceDualVolume(){
    std::cout<<"POSITIVE_SUBTOLERANCE_SLAB"<<std::endl;
    LabWorld world(true);world.base.fill(-1.);
    constexpr double plane=1.0,delta=5e-15;
    const double surface=plane+delta;
    const WetFootprint wet{-4,4,-10,-2,surface};
    LocalWater water(.25,{-3.,-1.,-9.});
    const Vec offset{0.,1.,0.};
    const double h=water.cellSize;
    const double lower=waterLatticeCoordinate(water.origin.y,offset.y,4.,h);
    const double thickness=surface-lower;
    const double oldPlaneTolerance=32.*std::numeric_limits<double>::epsilon()*
        std::max({1.,std::abs(lower),std::abs(surface),std::abs(lower+h)});
    assert(lower==plane&&thickness>0.&&thickness<oldPlaneTolerance);
    const int id=LocalWater::index(4,4,4);
    const Vec cellLo=waterLatticePoint(water.origin,offset,4.,4.,4.,h);
    const Vec cellHi=waterLatticePoint(water.origin,offset,5.,5.,5.,h);
    const auto cell=measureWetBox(world,wet,{cellLo,cellHi},false,true,false,false);
    const double expectedVolume=h*h*thickness;
    const double machineVolumeBound=64.*std::numeric_limits<double>::epsilon()*h*h*h;
    assert(cell.valid&&cell.volume>machineVolumeBound);
    assert(std::abs(cell.volume-expectedVolume)<expectedVolume*.1);
    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));
    assert(geometry.cellVolume[id]>0.);
    assert(std::abs(geometry.cellVolume[id]-expectedVolume)<expectedVolume*.1);
    assert(geometry.freeSurfaceArea[id]>0.);
    eq(geometry.freeSurfaceArea[id],h*h,1e-10);
    assert(geometry.dualVolume[0][id]>machineVolumeBound);
    assert(geometry.dualMass[0][id]>0.);
    const double expectedAperture=h*thickness;
    assert(geometry.apertureArea[0][id]>0.);
    assert(std::abs(geometry.apertureArea[0][id]-expectedAperture)<expectedAperture*.1);
    assert(geometry.faceOpen(0,id));
    const Vec expectedApertureCentroid{
        waterLatticeCoordinate(water.origin.x,offset.x,5.,h),
        lower+thickness*.5,
        waterLatticeCoordinate(water.origin.z,offset.z,4.5,h)};
    assert(length(geometry.apertureCentroid[0][id]-expectedApertureCentroid)<1e-12);
    const Vec dualLo=waterLatticePoint(water.origin,offset,4.5,4.,4.,h);
    const Vec dualHi=waterLatticePoint(water.origin,offset,5.5,5.,5.,h);
    const auto wholeDual=measureWetBox(world,wet,{dualLo,dualHi},false,true,false,false);
    assert(wholeDual.valid&&wholeDual.volume>0.);
    const Vec expectedCentroid=wholeDual.volumeMoment*(1./wholeDual.volume);
    const Vec actualCentroid=geometry.dualVolumeCentroid[0][id];
    assert(std::isfinite(actualCentroid.x)&&std::isfinite(actualCentroid.y)&&
           std::isfinite(actualCentroid.z));
    assert(length(actualCentroid-expectedCentroid)<1e-15);
    assert(geometry.dualBoundaryArea[0][1][0][id]>0.);
    std::cout<<"positive_slab_m="<<thickness<<" dual_volume_m3="
        <<geometry.dualVolume[0][id]<<" machine_bound_m3="<<machineVolumeBound
        <<" face_open="<<(geometry.faceOpen(0,id)?1:0)<<" retained=1"<<std::endl;
}
static void machineScaleSliverNormalizes(){
    std::cout<<"MACHINE_SCALE_SLAB"<<std::endl;
    LabWorld world(true);world.base.fill(-1.);
    constexpr double plane=1.0;
    const double surface=std::nextafter(plane,2.0);
    const WetFootprint wet{-4,4,-10,-2,surface};
    LocalWater water(.25,{-3.,-1.,-9.});
    const Vec offset{0.,1.,0.};
    const double h=water.cellSize;
    const double lower=waterLatticeCoordinate(water.origin.y,offset.y,4.,h);
    const double thickness=surface-lower;
    const double machineVolumeBound=64.*std::numeric_limits<double>::epsilon()*h*h*h;
    assert(lower==plane&&thickness>0.);
    const int id=LocalWater::index(4,4,4);
    const Vec cellLo=waterLatticePoint(water.origin,offset,4.,4.,4.,h);
    const Vec cellHi=waterLatticePoint(water.origin,offset,5.,5.,5.,h);
    const auto cell=measureWetBox(world,wet,{cellLo,cellHi},false,true,false,false);
    assert(cell.valid&&cell.volume>0.&&cell.volume<machineVolumeBound);
    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));
    assert(geometry.dualVolume[0][id]==0.&&geometry.dualMass[0][id]==0.);
    assert(length(geometry.dualVolumeCentroid[0][id])==0.);
    assert(geometry.apertureArea[0][id]==0.&&!geometry.faceOpen(0,id));
    assert(geometry.dualBoundaryArea[0][1][0][id]>0.);
    eq(geometry.dualBoundaryArea[0][1][0][id],h*h,1e-10);
    std::cout<<"machine_slab_m="<<thickness<<" raw_volume_m3="<<cell.volume
        <<" machine_bound_m3="<<machineVolumeBound
        <<" normalized_volume_m3="<<geometry.dualVolume[0][id]
        <<" retained_boundary_m2="<<geometry.dualBoundaryArea[0][1][0][id]<<std::endl;
}
static void partialBlockSubToleranceSliver(){
    std::cout<<"PARTIAL_BLOCK_SUBTOLERANCE_SLIVER"<<std::endl;
    LabWorld world(true);world.base.fill(-3.);world.resources=100;
    const int block=(TerrainRadius-6)*GridSide+(TerrainRadius-5);
    assert(world.build(block,1,{10,0,10}));
    constexpr double h=.95,faceX=-4.90000000003;
    const WetFootprint wet{-4.90000000005,-4.89999999995,-5.8,-5.2,0.};
    LocalWater water(h,{faceX-h,-3.,-5.9});
    const Vec offset{};
    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));
    const int face=LocalWater::index(0,0,0);
    const Vec dualLo=waterLatticePoint(water.origin,offset,.5,0.,0.,h);
    const Vec dualHi=waterLatticePoint(water.origin,offset,1.5,1.,1.,h);
    const auto whole=measureWetBox(world,wet,{dualLo,dualHi},false,true,false,false);
    const double oldVolumeTolerance=1e-10*h*h*h;
    assert(whole.valid&&whole.volume>0.&&whole.volume<oldVolumeTolerance);
    assert(geometry.dualVolume[0][face]>0.&&geometry.dualVolume[0][face]<oldVolumeTolerance);
    assert(std::abs(geometry.dualVolume[0][face]-whole.volume)<1e-18);
    assert(geometry.dualMass[0][face]>0.);
    assert(geometry.apertureArea[0][face]>.5);
    assert(geometry.faceOpen(0,face));
    const Vec expectedCentroid=whole.volumeMoment*(1./whole.volume);
    const Vec actualCentroid=geometry.dualVolumeCentroid[0][face];
    assert(std::isfinite(actualCentroid.x)&&std::isfinite(actualCentroid.y)&&
           std::isfinite(actualCentroid.z));
    assert(length(actualCentroid-expectedCentroid)<1e-8);
    const double sharedFaceX=waterLatticeCoordinate(water.origin.x,offset.x,1.,h);
    assert(length(geometry.apertureCentroid[0][face]-Vec{sharedFaceX,-2.525,-5.5})<1e-8);
    std::cout<<"partial_block_volume_m3="<<geometry.dualVolume[0][face]
        <<" old_volume_tolerance_m3="<<oldVolumeTolerance
        <<" aperture_m2="<<geometry.apertureArea[0][face]<<" face_open=1"<<std::endl;
}
static void blockCoveredDualVolume(){
    std::cout<<"BLOCK_COVERED_DUAL_VOLUME"<<std::endl;
    LabWorld world(true);world.base.fill(-2.);world.resources=100;
    const int block=(TerrainRadius-6)*GridSide+TerrainRadius;
    assert(world.build(block,1,{10,0,10}));
    const WetFootprint wet{-4,4,-10,-2,0.};
    LocalWater water(.3,{-1.8,-4.1,-7.8});
    const auto geometry=measureCutFaceGeometry(world,wet,water);
    assert(geometry.valid&&geometry.matches(world,wet,water,{}));
    const int face=LocalWater::index(8,8,6);
    const Box dualBox{{.6,-1.7,-5.85},{.9,-1.4,-5.55}};
    const auto independent=measureWetBox(world,wet,dualBox);
    assert(independent.valid&&independent.volume==0.);
    assert(length(independent.volumeMoment)==0.);
    assert(geometry.dualVolume[2][face]==0.);
    assert(geometry.dualMass[2][face]==0.);
    assert(length(geometry.dualVolumeCentroid[2][face])==0.);
    assert(geometry.apertureArea[2][face]==0.);
    assert(!geometry.faceOpen(2,face));
    std::cout<<"covered_dual_volume_m3=0 residual_normalized=1 face_open=0"<<std::endl;
}
static void surfacePlaneNoSliver(){
    std::cout<<"SURFACE_PLANE_NO_SLIVER"<<std::endl;
    LabWorld world(true);world.base.fill(-1.);
    const WetFootprint wet{-4,4,-10,-2,.1};
    LocalWater water(1.5,{-9,-15,-15});
    const Vec offset{0.,.1,0.};
    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));
    // Canonical fma lattice coordinates make this lower face bit-identical
    // to the free surface without deleting any representable positive slab.
    const int face=LocalWater::index(3,10,2);
    assert(geometry.dualVolume[2][face]==0.);
    assert(geometry.dualMass[2][face]==0.);
    assert(geometry.apertureArea[2][face]==0.);
    assert(length(geometry.dualVolumeCentroid[2][face])==0.);
    assert(!geometry.faceOpen(2,face));
    // Its free-surface boundary trace is still real geometry and is retained.
    const double surfacePatch=geometry.dualBoundaryArea[2][1][0][face];
    assert(surfacePatch>0.);
    const Vec surfaceCentroid=geometry.dualBoundaryCentroid[2][1][0][face];
    assert(std::isfinite(surfaceCentroid.x)&&std::isfinite(surfaceCentroid.y)&&
           std::isfinite(surfaceCentroid.z));
    std::cout<<"surface_patch_area_m2="<<surfacePatch<<" dual_volume_m3=0 face_open=0"<<std::endl;
}
static void thinDualVolumeCentroid(){
    std::cout<<"THIN_DUAL_VOLUME_CENTROID"<<std::endl;
    constexpr double epsilon=5e-6;
    LabWorld world(true);
    // A unit-slope V valley has depth epsilon at x=0 and rises above
    // the free surface one epsilon away on either side.
    for(int z=0;z<GridStride;++z)for(int x=0;x<GridStride;++x)
        world.base[z*GridStride+x]=7.25+std::abs(double(x-TerrainRadius))-epsilon;
    const WetFootprint wet{-2,2,-2,2,7.25};
    LocalWater water(1.,{-1.25,-.625,-.75});
    const Vec offset{.25,7.375,-.25};
    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));

    const int faceIndex=LocalWater::index(0,0,0); // x-staggered face at world x=0
    const double volumeTolerance=1e-10*std::pow(water.cellSize,3);
    const double areaTolerance=1e-10*water.cellSize*water.cellSize;
    const double volume=geometry.dualVolume[0][faceIndex];
    const double area=geometry.apertureArea[0][faceIndex];
    assert(volume>0.&&volume<=volumeTolerance);
    assert(area>areaTolerance);
    assert(geometry.dualMass[0][faceIndex]>0.);
    assert(geometry.faceOpen(0,faceIndex));

    // Independently measure the complete staggered dual box rather than
    // deriving the expected centroid from the same two half-cell outputs.
    const Box dualBox{
        waterLatticePoint(water.origin,offset,.5,0.,0.,water.cellSize),
        waterLatticePoint(water.origin,offset,1.5,1.,1.,water.cellSize)};
    const auto whole=measureWetBox(world,wet,dualBox);
    assert(whole.valid&&whole.volume>0.);
    const double expectedVolume=epsilon*epsilon;
    assert(std::abs(whole.volume-expectedVolume)<=expectedVolume*1e-6);
    assert(std::abs(volume-whole.volume)<=expectedVolume*1e-6);

    const Vec expectedCentroid=whole.volumeMoment*(1./whole.volume);
    const Vec actualCentroid=geometry.dualVolumeCentroid[0][faceIndex];
    assert(std::isfinite(actualCentroid.x)&&std::isfinite(actualCentroid.y)&&
           std::isfinite(actualCentroid.z));
    assert(length(actualCentroid-expectedCentroid)<1e-9);
    assert(length(expectedCentroid-Vec{0.,7.25-epsilon/3.,-.5})<1e-9);
    std::cout<<"thin_dual_volume_m3="<<volume<<" volume_tolerance_m3="<<volumeTolerance
        <<" aperture_m2="<<area<<" centroid="<<actualCentroid.x<<","
        <<actualCentroid.y<<","<<actualCentroid.z<<" face_open=1"<<std::endl;
}
static void seededDualBoundaryPatches(){
    std::cout<<"SEEDED_DUAL_BOUNDARY_PATCHES"<<std::endl;
    LabWorld world(true);
    double surface=-1e30;
    for(int z=-10;z<=-2;++z)for(int x=-4;x<=4;++x)
        surface=std::max(surface,world.base[(z+TerrainRadius)*GridStride+x+TerrainRadius]);
    surface+=1.35;
    const WetFootprint wet{-4,4,-10,-2,surface};
    LabWorld withoutBlock=world;
    world.resources=1000000;
    int blockX=0,blockZ=0,blockId=-1;
    double bestRoof=-1e30;
    for(int z=-10;z<=-3;++z)for(int x=-4;x<=3;++x){
        const int wx=x+TerrainRadius,wz=z+TerrainRadius;
        const auto roof=world.roof(wx,wz);
        if(roof.high()-roof.low()>.5||roof.high()<=bestRoof)continue;
        bestRoof=roof.high();blockX=x;blockZ=z;blockId=wz*GridSide+wx;
    }
    assert(blockId>=0&&world.build(blockId,1,{20,0,20}));
    const Box block=world.blockBox(blockX+TerrainRadius,blockZ+TerrainRadius);
    assert(block.hi.y<surface); // submerged construction occluder
    LocalWater water(.75,{-4.5,-5.25,-10.5});
    const Vec offset{.25,surface,-.25}; // all three world axes are transformed
    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));
    assert(geometry.partialCells>0&&geometry.freeSurfaceCells>0);
    assert(length(geometry.waterToWorld)>0.);

    const double areaTolerance=1e-10*water.cellSize*water.cellSize;
    const double volumeTolerance=1e-10*std::pow(water.cellSize,3);

    unsigned reciprocalPatches=0,zeroPatches=0;
    for(int a=0;a<3;++a)for(int z=0;z<LocalWater::Side;++z)
        for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x){
            const int p[3]={x,y,z},id=LocalWater::index(x,y,z);
            if(p[a]>=LocalWater::Side-1)continue;
            const double dualVolume=geometry.dualVolume[a][id];
            const Vec dualCentroid=geometry.dualVolumeCentroid[a][id];
            if(dualVolume==0.)assert(length(dualCentroid)==0.);
            else{
                assert(std::isfinite(dualCentroid.x)&&std::isfinite(dualCentroid.y)&&
                       std::isfinite(dualCentroid.z));
                Vec loIndex{x*1.,y*1.,z*1.},hiIndex{x+1.,y+1.,z+1.};
                loIndex[a]+=.5;hiIndex[a]+=.5;
                const Vec dualLo=waterLatticePoint(water.origin,offset,
                    loIndex.x,loIndex.y,loIndex.z,water.cellSize);
                const Vec dualHi=waterLatticePoint(water.origin,offset,
                    hiIndex.x,hiIndex.y,hiIndex.z,water.cellSize);
                const double centroidTolerance=1e-9*std::max({1.,std::abs(dualLo.x),std::abs(dualHi.x),
                    std::abs(dualLo.y),std::abs(dualHi.y),std::abs(dualLo.z),std::abs(dualHi.z)});
                for(int b=0;b<3;++b)
                    assert(dualCentroid[b]>=dualLo[b]-centroidTolerance&&
                           dualCentroid[b]<=dualHi[b]+centroidTolerance);
            }
            for(int b=0;b<3;++b)for(int side=0;side<2;++side){
                const double area=geometry.dualBoundaryArea[a][b][side][id];
                const Vec centroid=geometry.dualBoundaryCentroid[a][b][side][id];
                assert(std::isfinite(area)&&area>=0.&&area<=water.cellSize*water.cellSize+areaTolerance);
                if(area<=areaTolerance){
                    ++zeroPatches;
                    assert(length(centroid)==0.);
                }else assert(std::isfinite(centroid.x)&&std::isfinite(centroid.y)&&std::isfinite(centroid.z));
            }
            for(int b=0;b<3;++b){
                int q[3]={x,y,z};++q[b];
                if(q[a]>=LocalWater::Side-1||q[b]>=LocalWater::Side)continue;
                const int neighbor=LocalWater::index(q[0],q[1],q[2]);
                const double positive=geometry.dualBoundaryArea[a][b][1][id];
                const double negative=geometry.dualBoundaryArea[a][b][0][neighbor];
                eq(positive,negative,1e-9);
                if(positive>areaTolerance){
                    assert(length(geometry.dualBoundaryCentroid[a][b][1][id]-
                                  geometry.dualBoundaryCentroid[a][b][0][neighbor])<1e-8);
                }else{
                    assert(length(geometry.dualBoundaryCentroid[a][b][1][id])==0.);
                    assert(length(geometry.dualBoundaryCentroid[a][b][0][neighbor])==0.);
                }
                ++reciprocalPatches;
            }
        }
    assert(reciprocalPatches>0&&zeroPatches>0);

    // Find a dual volume whose clipped boundary actually crosses the built
    // block, then independently measure the whole box from canonical LabWorld.
    int selectedAxis=-1,selectedId=-1;
    Vec selectedLo{},selectedHi{};
    for(int a=0;a<3&&selectedAxis<0;++a)for(int z=0;z<LocalWater::Side&&selectedAxis<0;++z)
        for(int y=0;y<LocalWater::Side&&selectedAxis<0;++y)for(int x=0;x<LocalWater::Side&&selectedAxis<0;++x){
            const int p[3]={x,y,z},id=LocalWater::index(x,y,z);
            if(p[a]>=LocalWater::Side-1||geometry.dualVolume[a][id]<=volumeTolerance)continue;
            Vec loIndex{x*1.,y*1.,z*1.},hiIndex{x+1.,y+1.,z+1.};
            loIndex[a]+=.5;hiIndex[a]+=.5;
            const Vec lo=waterLatticePoint(water.origin,offset,
                loIndex.x,loIndex.y,loIndex.z,water.cellSize);
            const Vec hi=waterLatticePoint(water.origin,offset,
                hiIndex.x,hiIndex.y,hiIndex.z,water.cellSize);
            bool overlapsBlock=true;
            for(int b=0;b<3;++b)overlapsBlock=overlapsBlock&&
                std::min(hi[b],block.hi[b])>std::max(lo[b],block.lo[b]);
            if(!overlapsBlock)continue;
            bool boundaryOccluded=false;
            for(int b=0;b<3;++b)for(int side=0;side<2;++side){
                const double plane=side?hi[b]:lo[b];
                if(plane<block.lo[b]||plane>block.hi[b])continue;
                bool otherOverlap=true;
                for(int q=0;q<3;++q)if(q!=b)
                    otherOverlap=otherOverlap&&std::min(hi[q],block.hi[q])>std::max(lo[q],block.lo[q]);
                boundaryOccluded=boundaryOccluded||otherOverlap;
            }
            if(boundaryOccluded){
                selectedAxis=a;selectedId=id;selectedLo=lo;selectedHi=hi;
            }
        }
    assert(selectedAxis>=0&&selectedId>=0);
    const auto blocked=measureWetBox(world,wet,{selectedLo,selectedHi});
    const auto clear=measureWetBox(withoutBlock,wet,{selectedLo,selectedHi});
    assert(blocked.valid&&clear.valid&&blocked.volume<clear.volume);
    eq(geometry.dualVolume[selectedAxis][selectedId],blocked.volume,1e-8);
    const Vec dualCentroid=blocked.volumeMoment*(1./blocked.volume);
    assert(length(geometry.dualVolumeCentroid[selectedAxis][selectedId]-dualCentroid)<1e-8);
    bool patchOcclusionObserved=false;
    for(int b=0;b<3;++b)for(int side=0;side<2;++side){
        const int k=2*b+side;
        const double area=blocked.face[k];
        eq(geometry.dualBoundaryArea[selectedAxis][b][side][selectedId],area,1e-8);
        if(area>areaTolerance){
            const Vec centroid=blocked.faceMoment[k]*(1./area);
            assert(length(geometry.dualBoundaryCentroid[selectedAxis][b][side][selectedId]-centroid)<1e-8);
        }else assert(length(geometry.dualBoundaryCentroid[selectedAxis][b][side][selectedId])==0.);
        patchOcclusionObserved=patchOcclusionObserved||clear.face[k]-blocked.face[k]>areaTolerance;
    }
    assert(patchOcclusionObserved);

    bool apertureFound=false;
    for(int a=0;a<3&&!apertureFound;++a)for(int i=0;i<LocalWater::Count&&!apertureFound;++i)
        if(geometry.apertureArea[a][i]>areaTolerance){
            const Vec centroid=geometry.apertureCentroid[a][i];
            assert(std::isfinite(centroid.x)&&std::isfinite(centroid.y)&&std::isfinite(centroid.z));
            apertureFound=true;
        }
    assert(apertureFound);

    bool edited=false;
    for(int z=-9;z<=-3&&!edited;++z)for(int x=-3;x<=3&&!edited;++x){
        if(std::abs(x-blockX)<=2&&std::abs(z-blockZ)<=2)continue;
        edited=world.edit({double(x),0.,double(z)},-1,{20,0,20});
    }
    assert(edited&&!geometry.matches(world,wet,water,offset));
}
static void seededQuestPool(){
    std::cout<<"SEEDED_POOL"<<std::endl;
    LabWorld world(true);
    const double surface=[&]{
        double high=-1e30;
        for(int z=-10;z<=-2;++z)for(int x=-4;x<=4;++x)
            high=std::max(high,world.base[(z+TerrainRadius)*GridStride+x+TerrainRadius]);
        return high+1.35;
    }();
    const WetFootprint wet{-4,4,-10,-2,surface};
    LocalWater water(1.5,{-9,-15,-15});
    const Vec offset{0,surface,0};
    const auto unchanged=world.encode();
    const auto g=measureCutFaceGeometry(world,wet,water);assert(g.valid);
    assert(!g.matches(world,wet,water,offset)); // offset is part of the cache key
    const auto gw=measureCutFaceGeometry(world,wet,water,offset);assert(gw.valid&&gw.matches(world,wet,water,offset));
    double volume=0;unsigned positiveCells=0,partialCells=0;
    std::array<unsigned,3> open{},partialArea{},partialMass{};
    std::array<double,3> dualVolumeSum{};
    std::array<Vec,3> dualVolumeMomentSum{};
    const auto zeroVolume=gw.zeroVolumeCells();
    double freeSurfaceArea=0.;Vec freeSurfaceMoment{};
    for(int i=0;i<LocalWater::Count;++i){
        const double v=gw.cellVolume[i];volume+=v;
        freeSurfaceArea+=gw.freeSurfaceArea[i];
        freeSurfaceMoment+=gw.freeSurfaceCentroid[i]*gw.freeSurfaceArea[i];
        assert(zeroVolume[i]==!(v>0.));
        if(v>1e-10)++positiveCells;
        if(v>1e-10&&v<water.cellSize*water.cellSize*water.cellSize-1e-10)++partialCells;
        for(int a=0;a<3;++a){
            const double m=gw.dualMass[a][i],area=gw.apertureArea[a][i];
            dualVolumeSum[a]+=gw.dualVolume[a][i];
            dualVolumeMomentSum[a]+=gw.dualVolumeCentroid[a][i]*gw.dualVolume[a][i];
            assert(std::isfinite(m)&&m>=0&&m<=water.density*std::pow(water.cellSize,3)*(1+1e-10));
            assert(std::isfinite(area)&&area>=0&&area<=water.cellSize*water.cellSize*(1+1e-10));
            if(gw.faceOpen(a,i))++open[a];
            if(area>1e-10&&area<water.cellSize*water.cellSize-1e-10)++partialArea[a];
            if(m>1e-10&&m<water.density*std::pow(water.cellSize,3)-1e-10)++partialMass[a];
        }
    }
    assert(volume>0&&positiveCells>0&&partialCells>0);
    const Vec fieldOrigin=waterLatticePoint(water.origin,offset,0.,0.,0.,water.cellSize);
    const Vec fieldEnd=waterLatticePoint(water.origin,offset,
        LocalWater::Side,LocalWater::Side,LocalWater::Side,water.cellSize);
    const auto wholeField=measureWetBox(world,wet,{fieldOrigin,fieldEnd});
    assert(wholeField.valid&&freeSurfaceArea>0.);
    eq(freeSurfaceArea,wholeField.freeSurfaceArea,1e-8);
    const Vec partitionCentroid=freeSurfaceMoment*(1./freeSurfaceArea);
    eq(partitionCentroid.x,wholeField.freeSurfaceCentroid.x,1e-8);
    eq(partitionCentroid.y,wholeField.freeSurfaceCentroid.y,1e-8);
    eq(partitionCentroid.z,wholeField.freeSurfaceCentroid.z,1e-8);
    for(int a=0;a<3;++a){
        assert(open[a]>0&&partialArea[a]>0&&partialMass[a]>0);
        eq(dualVolumeSum[a],wholeField.volume,1e-8); // each MAC axis partitions the same wet volume
        assert(length(dualVolumeMomentSum[a]-wholeField.volumeMoment)<1e-8);
    }
    const FaceMask noCellMask{};
    unsigned supported=0;
    for(double y=-3.;y<0.;y+=.25)for(double z=-9.;z<-2.;z+=.5)for(double x=-3.5;x<4.;x+=.5){
        const auto s=FaceCoupling::sample(water,{x,y,z},noCellMask);
        if(s&&gw.inverseMass(*s))++supported;
    }
    std::cout<<"SEEDED_QUEST_CUT volume_m3="<<volume<<" positive_cells="<<positiveCells
        <<" partial_cells="<<partialCells<<std::endl;
    for(int a=0;a<3;++a)std::cout<<"component="<<a<<" open_faces="<<open[a]
        <<" partial_area="<<partialArea[a]<<" partial_dual_mass="<<partialMass[a]<<std::endl;
    std::cout<<"W10_staggered_supported_samples_h1.5="<<supported<<std::endl;
    // Same world and water footprint, refined native-compatible 0.75m patch.
    // This is a compatibility experiment, not a production resolution change.
    LocalWater refined(.75,{-4.5,-5.25,-10.5});
    std::array<double,9> geometryTimes{};
    CutFaceGeometry fine{};
    for(double& sample:geometryTimes){
        const auto geometryStart=std::chrono::steady_clock::now();
        fine=measureCutFaceGeometry(world,wet,refined,offset);assert(fine.valid);
        sample=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-geometryStart).count();
    }
    std::sort(geometryTimes.begin(),geometryTimes.end());
    const double geometryP50=geometryTimes[4],geometryP95=geometryTimes[8];
    double fineVolume=0.;unsigned finePositive=0,finePartial=0;
    std::array<unsigned,3> fineOpen{},finePartialArea{},finePartialMass{};
    std::array<double,3> fineDualVolumeSum{};
    for(int i=0;i<LocalWater::Count;++i){
        const double v=fine.cellVolume[i];fineVolume+=v;
        if(v>1e-10)++finePositive;
        if(v>1e-10&&v<refined.cellSize*refined.cellSize*refined.cellSize-1e-10)++finePartial;
        for(int a=0;a<3;++a){
            const double m=fine.dualMass[a][i],area=fine.apertureArea[a][i];
            fineDualVolumeSum[a]+=fine.dualVolume[a][i];
            if(fine.faceOpen(a,i))++fineOpen[a];
            if(area>1e-10&&area<refined.cellSize*refined.cellSize-1e-10)++finePartialArea[a];
            if(m>1e-10&&m<refined.density*std::pow(refined.cellSize,3)-1e-10)++finePartialMass[a];
        }
    }
    unsigned fineSupported=0,clearPalmStencils=0;
    std::optional<Vec> firstClearPalm;
    const SwimTerrainContact contact{world};
    for(double y=-4.5;y<0.;y+=.125)for(double z=-9.75;z<-2.;z+=.25)for(double x=-4.25;x<4.;x+=.25){
        const Vec p{x,y,z};
        const auto sample=FaceCoupling::sample(refined,p,FaceMask{},fine);
        if(sample&&fine.inverseMass(*sample)){
            ++fineSupported;
            const Vec wp=p+offset;
            const Vec r{.05,.05,.05};
            const auto clearance=wetClearance(world,wet,{wp-r,wp+r});
            if(palmImmersion(p,-4,4,-10,-2)>0.&&clearance.valid&&clearance.insideFootprint&&
               contact.admitPalm(wp)){
                ++clearPalmStencils;if(!firstClearPalm)firstClearPalm=p;
            }
        }
    }
    const std::array<Vec,2> candidatePalms{{{-.75,-.85,-5.7},{.2,-.85,-5.7}}};
    unsigned supportedHands=0;
    for(Vec p:candidatePalms){const auto sample=FaceCoupling::sample(refined,p,FaceMask{},fine);if(sample&&fine.inverseMass(*sample))++supportedHands;}
    unsigned dualHandPoses=0;std::optional<Vec> firstDualHandPose;
    const std::array<Vec,2> offsets{{{-.30,.10,.30},{.65,.10,.30}}};
    for(double cy=-4.5;cy<-.5;cy+=.25)for(double cz=-9.5;cz<-2.5;cz+=.25)
        for(double cx=-3.5;cx<3.;cx+=.25){
            bool both=true;
            for(Vec handOffset:offsets){
                const Vec p{cx+handOffset.x,cy+handOffset.y,cz+handOffset.z};
                const Vec wp=p+offset;
                const auto sample=FaceCoupling::sample(refined,p,FaceMask{},fine);
                const auto clearance=wetClearance(world,wet,{wp-Vec{.05,.05,.05},wp+Vec{.05,.05,.05}});
                if(!sample||!fine.inverseMass(*sample)||palmImmersion(p,-4,4,-10,-2)<=0.||
                   !clearance.valid||!clearance.insideFootprint||!contact.admitPalm(wp)){both=false;break;}
            }
            if(both){++dualHandPoses;if(!firstDualHandPose)firstDualHandPose=Vec{cx,cy,cz};}
        }
    std::cout<<"SEEDED_QUEST_FINE volume_m3="<<fineVolume<<" positive_cells="<<finePositive
        <<" partial_cells="<<finePartial<<" open_faces_xyz="<<fineOpen[0]<<","<<fineOpen[1]<<","<<fineOpen[2]
        <<" partial_area_xyz="<<finePartialArea[0]<<","<<finePartialArea[1]<<","<<finePartialArea[2]
        <<" partial_mass_xyz="<<finePartialMass[0]<<","<<finePartialMass[1]<<","<<finePartialMass[2]
        <<" W10_supported_stencils="<<fineSupported<<" clear_palm_stencils="<<clearPalmStencils
        <<" first_clear_palm="<<(firstClearPalm?firstClearPalm->x:999.)<<","<<(firstClearPalm?firstClearPalm->y:999.)<<","<<(firstClearPalm?firstClearPalm->z:999.)
        <<" geometry_build_p50_ms="<<geometryP50<<" geometry_build_p95_ms="<<geometryP95
        <<" samples=9 candidate_hands="<<supportedHands<<" dual_hand_poses="<<dualHandPoses
        <<" first_dual_pose="<<(firstDualHandPose?firstDualHandPose->x:999.)<<","<<(firstDualHandPose?firstDualHandPose->y:999.)<<","<<(firstDualHandPose?firstDualHandPose->z:999.)
        <<std::endl;
    assert(std::abs(fineVolume-volume)<1e-8&&finePositive>0&&finePartial>0&&fineSupported>0&&clearPalmStencils>0&&dualHandPoses>0);
    for(int a=0;a<3;++a)eq(fineDualVolumeSum[a],fineVolume,1e-8);

    // A general 3D affine velocity field must be reproduced at a supported
    // contact on the actual clipped terrain, including the component-axis term.
    LocalWater affineField=refined;
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)if(fine.faceOpen(a,i)){
        const Vec r=fine.dualVolumeCentroid[a][i]-fine.waterToWorld;
        affineField.velocity[i][a]=.2+.07*r.x-.03*r.y+.05*r.z;
    }
    const Vec affineContact=*firstDualHandPose+offsets[0];
    const auto affineSample=FaceCoupling::sample(affineField,affineContact,FaceMask{},fine);
    assert(affineSample);

    // A geometry snapshot can match the water-field identity while containing
    // a corrupted active centroid. The consumer must reject it before solving
    // or mutating an actor/water exchange.
    auto nexusNonFiniteCentroid=fine;
    int nexusCorruptedId=-1;
    for(int k=0;k<8;++k)if(affineSample->weight[0][k]>0.){
        nexusCorruptedId=affineSample->id[0][k];break;
    }
    assert(nexusCorruptedId>=0);
    for(int k=0;k<8;++k){
        const int id=affineSample->id[0][k];
        if(id==nexusCorruptedId)continue;
        nexusNonFiniteCentroid.dualVolume[0][id]=0.;
        nexusNonFiniteCentroid.dualMass[0][id]=0.;
        nexusNonFiniteCentroid.apertureArea[0][id]=0.;
    }
    nexusNonFiniteCentroid.dualVolumeCentroid[0][nexusCorruptedId].x=
        std::numeric_limits<double>::quiet_NaN();
    assert(nexusNonFiniteCentroid.valid&&nexusNonFiniteCentroid.matchesField(affineField));
    assert(nexusNonFiniteCentroid.faceOpen(0,nexusCorruptedId));
    assert(!FaceCoupling::sample(affineField,affineContact,FaceMask{},nexusNonFiniteCentroid));
    LocalWater nexusRejectedWater=affineField;
    RigidSwimBody nexusRejectedBody;
    nexusRejectedBody.body.position=affineContact;
    nexusRejectedBody.body.velocity={.03,-.02,.5};
    nexusRejectedBody.angularMomentum={.01,.02,-.01};
    const auto nexusRejectedBodyBefore=nexusRejectedBody;
    const auto nexusRejectedWaterBefore=nexusRejectedWater.velocity;
    const auto nexusRejectedExchange=FaceCoupling::point(
        nexusRejectedBody,nexusRejectedWater,Vec{},Vec{0,0,-1},.01,.05,FaceMask{},nexusNonFiniteCentroid);
    assert(!nexusRejectedExchange.accepted);
    assert(nexusRejectedBody.body.position==nexusRejectedBodyBefore.body.position);
    assert(nexusRejectedBody.body.velocity==nexusRejectedBodyBefore.body.velocity);
    assert(nexusRejectedBody.angularMomentum==nexusRejectedBodyBefore.angularMomentum);
    assert(nexusRejectedWater.velocity==nexusRejectedWaterBefore);
    std::cout<<"NONFINITE_CENTROID rejected=1 no_partial_mutation=1"<<std::endl;

    double generatedAffineError=0.;
    const double affineExpected=.2+.07*affineContact.x-.03*affineContact.y+.05*affineContact.z;
    for(int a=0;a<3;++a){
        const double error=std::abs(affineSample->velocity[a]-affineExpected);
        generatedAffineError=std::max(generatedAffineError,error);
        assert(error<1e-9);
    }
    std::cout<<"GENERATED_CUT_AFFINE max_error="<<generatedAffineError
        <<" all_three_first_moments=1"<<std::endl;

    // Find a supported pair that straddles an actual clipped-stencil boundary.
    std::optional<std::array<Vec,2>> cutBoundaryPair;
    int cutBoundaryComponent=-1;
    const double crossingDelta=1e-6;
    for(int a=0;a<3&&!cutBoundaryPair;++a)
        for(int b=0;b<3&&!cutBoundaryPair;++b)
            for(int iz=1;iz<10&&!cutBoundaryPair;++iz)
                for(int iy=1;iy<10&&!cutBoundaryPair;++iy)
                    for(int ix=1;ix<10&&!cutBoundaryPair;++ix){
                        const int cell[3]={ix,iy,iz};
                        Vec minus=refined.origin+Vec{ix+.5,iy+.5,iz+.5}*refined.cellSize;
                        Vec plus=minus;
                        const double boundary=cell[b]+.5;
                        minus[b]=refined.origin[b]+(boundary-crossingDelta)*refined.cellSize;
                        plus[b]=refined.origin[b]+(boundary+crossingDelta)*refined.cellSize;
                        const auto sm=FaceCoupling::sample(affineField,minus,FaceMask{},fine);
                        const auto sp=FaceCoupling::sample(affineField,plus,FaceMask{},fine);
                        const auto legacyMinus=sampleFaces(affineField,FaceMask{},minus);
                        const auto legacyPlus=sampleFaces(affineField,FaceMask{},plus);
                        if(!sm||!sp||!legacyMinus||!legacyPlus)continue;
                        bool changed=false,clipped=false,corrected=false;
                        for(int k=0;k<8;++k){
                            changed=changed||sm->id[a][k]!=sp->id[a][k];
                            corrected=corrected||
                                std::abs(sm->weight[a][k]-legacyMinus->weight[a][k])>1e-12||
                                std::abs(sp->weight[a][k]-legacyPlus->weight[a][k])>1e-12;
                            if(sm->weight[a][k]==0.&&sp->weight[a][k]==0.)continue;
                            const int id=sm->id[a][k];
                            const int x=id%LocalWater::Side,y=id/LocalWater::Side%LocalWater::Side,
                                      z=id/(LocalWater::Side*LocalWater::Side);
                            const Vec nominal=FaceHandoff::faceCenter(refined.origin,refined.cellSize,x,y,z,a);
                            const Vec actual=fine.dualVolumeCentroid[a][id]-fine.waterToWorld;
                            clipped=clipped||length(actual-nominal)>1e-7;
                        }
                        if(changed&&clipped&&corrected){cutBoundaryPair=std::array<Vec,2>{minus,plus};cutBoundaryComponent=a;}
                    }
    assert(cutBoundaryPair&&cutBoundaryComponent>=0);
    const auto cutMinus=FaceCoupling::sample(affineField,(*cutBoundaryPair)[0],FaceMask{},fine);
    const auto cutPlus=FaceCoupling::sample(affineField,(*cutBoundaryPair)[1],FaceMask{},fine);
    assert(cutMinus&&cutPlus);
    const auto affineValue=[](Vec p){return .2+.07*p.x-.03*p.y+.05*p.z;};
    for(int a=0;a<3;++a){
        assert(std::abs(cutMinus->velocity[a]-affineValue((*cutBoundaryPair)[0]))<1e-9);
        assert(std::abs(cutPlus->velocity[a]-affineValue((*cutBoundaryPair)[1]))<1e-9);
    }
    std::cout<<"GENERATED_CUT_BOUNDARY component="<<cutBoundaryComponent
        <<" affine_jump_error="<<std::abs((cutPlus->velocity[cutBoundaryComponent]-
        cutMinus->velocity[cutBoundaryComponent])-(affineValue((*cutBoundaryPair)[1])-
        affineValue((*cutBoundaryPair)[0])))<<std::endl;
    const auto legacyCutMinus=sampleFaces(affineField,FaceMask{},(*cutBoundaryPair)[0]);
    const auto legacyCutPlus=sampleFaces(affineField,FaceMask{},(*cutBoundaryPair)[1]);
    assert(legacyCutMinus&&legacyCutPlus);
    bool momentCorrected=false;
    for(int a=0;a<3;++a)for(int k=0;k<8;++k)
        momentCorrected=momentCorrected||
            std::abs(cutMinus->weight[a][k]-legacyCutMinus->weight[a][k])>1e-12||
            std::abs(cutPlus->weight[a][k]-legacyCutPlus->weight[a][k])>1e-12;
    assert(momentCorrected);

    // Host-side microbenchmark of the actual clipped contact. This measures
    // sample preparation, not a Quest frame or a full physics tick.
    for(int i=0;i<8;++i){
        assert(sampleFaces(affineField,FaceMask{},(*cutBoundaryPair)[0]));
        assert(FaceCoupling::sample(affineField,(*cutBoundaryPair)[0],FaceMask{},fine));
    }
    std::array<double,64> legacyMicros{},preparedMicros{};
    for(int i=0;i<64;++i){
        auto start=std::chrono::steady_clock::now();
        const auto legacy=sampleFaces(affineField,FaceMask{},(*cutBoundaryPair)[0]);
        const auto legacyEnd=std::chrono::steady_clock::now();
        const auto prepared=FaceCoupling::sample(affineField,(*cutBoundaryPair)[0],FaceMask{},fine);
        const auto preparedEnd=std::chrono::steady_clock::now();
        assert(legacy&&prepared);
        legacyMicros[i]=std::chrono::duration<double,std::micro>(legacyEnd-start).count();
        preparedMicros[i]=std::chrono::duration<double,std::micro>(preparedEnd-legacyEnd).count();
    }
    std::sort(legacyMicros.begin(),legacyMicros.end());
    std::sort(preparedMicros.begin(),preparedMicros.end());
    std::cout<<"CUT_MOMENT_SAMPLE_BENCH legacy_p50_us="<<legacyMicros[32]
        <<" legacy_p95_us="<<legacyMicros[60]
        <<" prepared_p50_us="<<preparedMicros[32]
        <<" prepared_p95_us="<<preparedMicros[60]
        <<" p50_ratio="<<(preparedMicros[32]/std::max(1e-12,legacyMicros[32]))
        <<" actual_weights_corrected=1 samples=64"<<std::endl;

    // Two real palm offsets from one admitted body pose exchange momentum
    // with the same seeded cut-face field in one shared trial.
    assert(firstDualHandPose&&fine.matches(world,wet,refined,offset));
    LocalWater handField=refined;RigidSwimBody handBody;handBody.body.position=*firstDualHandPose;
    handBody.body.velocity={.03,-.02,.5};handBody.angularMomentum={.01,.02,-.01};
    const Vec handMomentumBefore=handBody.body.momentum()+cutMomentum(handField,fine);
    const Vec handAngularBefore=bodyAngularMomentum(handBody)+cutAngularMomentum(handField,fine);
    const double handEnergyBefore=handBody.energy()+cutEnergy(handField,fine);
    double handWork=0.,handDissipation=0.;std::array<double,2> handImpulses{};
    for(int i=0;i<2;++i){
        const Vec contact=handBody.body.position+offsets[i];
        const auto sample=FaceCoupling::sample(handField,contact,FaceMask{},fine);
        assert(sample);
        for(int a=0;a<3;++a){
            Vec centroid{};double weightSum=0.;
            for(int k=0;k<8;++k)if(sample->weight[a][k]!=0.){
                const int id=sample->id[a][k];
                centroid+=(fine.dualVolumeCentroid[a][id]-fine.waterToWorld)*sample->weight[a][k];
                weightSum+=sample->weight[a][k];
                assert(sample->weight[a][k]>=0.);
            }
            eq(weightSum,1.,1e-12);
            eq(centroid.x,contact.x,1e-10);
            eq(centroid.y,contact.y,1e-10);
            eq(centroid.z,contact.z,1e-10);
        }
        const auto exchange=FaceCoupling::point(handBody,handField,offsets[i],Vec{0,0,-1},.01,.05,FaceMask{},fine);
        assert(exchange.accepted);handImpulses[i]=length(exchange.impulse);assert(handImpulses[i]>0.);
        handWork+=exchange.work;handDissipation+=exchange.dissipated;
    }
    const Vec handMomentumAfter=handBody.body.momentum()+cutMomentum(handField,fine);
    const Vec handAngularAfter=bodyAngularMomentum(handBody)+cutAngularMomentum(handField,fine);
    const double handEnergyAfter=handBody.energy()+cutEnergy(handField,fine);
    const double handAngularResidual=length(handAngularAfter-handAngularBefore);
    assert(length(handMomentumAfter-handMomentumBefore)<1e-10);
    assert(handAngularResidual<1e-9);
    eq(handEnergyAfter-handEnergyBefore,handWork-handDissipation,1e-10);
    std::cout<<"DUAL_PALM_EXCHANGE impulses_Ns="<<handImpulses[0]<<","<<handImpulses[1]
        <<" work_J="<<handWork<<" momentum_residual_Ns="<<length(handMomentumAfter-handMomentumBefore)
        <<" angular_residual_Nms="<<handAngularResidual
        <<" energy_residual_J="<<(handEnergyAfter-handEnergyBefore-handWork+handDissipation)<<std::endl;
    assert(world.encode()==unchanged);

    // Unsupported moment stencils reject before any actor or water mutation.
    std::optional<Vec> unsupportedPoint;
    for(double y=-4.5;y<-1.&&!unsupportedPoint;y+=.25)
        for(double z=-9.5;z<-2.5&&!unsupportedPoint;z+=.25)
            for(double x=-4.;x<3.5&&!unsupportedPoint;x+=.25){
                const Vec p{x,y,z};
                if(faceStencil(handField,p)&&!FaceCoupling::sample(handField,p,FaceMask{},fine))
                    unsupportedPoint=p;
            }
    assert(unsupportedPoint);
    RigidSwimBody rejectedBody=handBody;
    rejectedBody.body.position=*unsupportedPoint;
    rejectedBody.body.velocity={0.,0.,.1};
    LocalWater rejectedField=handField;
    const auto rejectedBodyBefore=rejectedBody;
    const auto rejectedFieldBefore=rejectedField.velocity;
    const auto rejectedExchange=FaceCoupling::point(rejectedBody,rejectedField,{},Vec{0,0,-1},
        .01,.05,FaceMask{},fine);
    assert(!rejectedExchange.accepted);
    assert(rejectedBody.body.position==rejectedBodyBefore.body.position&&
           rejectedBody.body.velocity==rejectedBodyBefore.body.velocity&&
           rejectedBody.angularMomentum==rejectedBodyBefore.angularMomentum);
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        assert(rejectedField.velocity[i][a]==rejectedFieldBefore[i][a]);
    std::cout<<"MOMENT_STENCIL unsupported_rejected=1 no_partial_mutation=1"<<std::endl;
}
static void momentStencilContinuity(){
    std::cout<<"MOMENT_STENCIL_CONTINUITY"<<std::endl;
    LabWorld world(true);world.base.fill(-10.);
    const WetFootprint wet{-10,10,-10,10,1.};
    LocalWater water(.75,{-4.5,-5.25,-10.5});
    const auto geometry=measureCutFaceGeometry(world,wet,water);
    assert(geometry.valid&&geometry.matches(world,wet,water,{}));
    LocalWater field=water;const FaceMask clear{};
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)if(geometry.faceOpen(a,i)){
        const Vec r=geometry.dualVolumeCentroid[a][i]-geometry.waterToWorld;
        field.velocity[i][a]=.2+.07*r.x-.03*r.y+.05*r.z;
    }
    const Vec contact=water.origin+Vec{5.5,4.5,5.5}*water.cellSize;
    double maxError=0.;unsigned crossings=0;
    for(int a=0;a<3;++a){
        const int b1=(a+1)%3;
        const double q=(contact[b1]-water.origin[b1])/water.cellSize;
        const double boundary=std::round(q-.5)+.5,delta=1e-6;
        Vec minus=contact,plus=contact;
        minus[b1]=water.origin[b1]+(boundary-delta)*water.cellSize;
        plus[b1]=water.origin[b1]+(boundary+delta)*water.cellSize;
        const auto legacyMinus=sampleFaces(field,clear,minus);
        const auto legacyPlus=sampleFaces(field,clear,plus);
        const auto sm=FaceCoupling::sample(field,minus,clear,geometry);
        const auto sp=FaceCoupling::sample(field,plus,clear,geometry);
        assert(legacyMinus&&legacyPlus&&sm&&sp);
        for(int k=0;k<8;++k){
            eq(sm->weight[a][k],legacyMinus->weight[a][k],1e-14);
            eq(sp->weight[a][k],legacyPlus->weight[a][k],1e-14);
        }
        const auto affine=[](Vec p){return .2+.07*p.x-.03*p.y+.05*p.z;};
        const double expectedM=affine(minus);
        const double expectedP=affine(plus);
        const double errorM=std::abs(sm->velocity[a]-expectedM);
        const double errorP=std::abs(sp->velocity[a]-expectedP);
        maxError=std::max({maxError,errorM,errorP});
        assert(errorM<1e-10&&errorP<1e-10);
        assert(std::abs((sp->velocity[a]-sm->velocity[a])-(expectedP-expectedM))<1e-10);
        ++crossings;
    }
    assert(crossings==3);
    std::cout<<"full_cell_crossings="<<crossings<<" max_linear_field_error="<<maxError
        <<" original_trilinear_weights_preserved=1"<<std::endl;
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    worldIdentity();watchedPages();flatAnalytic();construction();waterlineBlockEndpoints();
    positiveSubToleranceDualVolume();machineScaleSliverNormalizes();
    blockCoveredDualVolume();partialBlockSubToleranceSliver();
    surfacePlaneNoSliver();thinDualVolumeCentroid();seededDualBoundaryPatches();seededQuestPool();momentStencilContinuity();
    std::cout<<"PASS cut-face dual volumes, aperture continuity, W10 stencil inverse mass, terrain construction, actual Quest pool"<<std::endl;
}
