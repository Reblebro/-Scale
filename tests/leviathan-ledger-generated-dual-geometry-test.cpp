#include "../src/leviathan-cut-face-geometry.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <source_location>

using namespace scalevr;
using namespace leviathan;

static void eq(double actual,double expected,double tolerance=1e-9,
               std::source_location where=std::source_location::current()){
    if(!(std::isfinite(actual)&&std::isfinite(expected)&&std::abs(actual-expected)<=tolerance)){
        std::cerr<<"EQ_FAIL line="<<where.line()<<" actual="<<actual
                 <<" expected="<<expected<<" tolerance="<<tolerance<<std::endl;
        std::abort();
    }
}
static void eqVec(Vec actual,Vec expected,double tolerance=1e-8,
                  std::source_location where=std::source_location::current()){
    const double residual=length(actual-expected);
    if(!(std::isfinite(residual)&&residual<=tolerance)){
        std::cerr<<"VEC_FAIL line="<<where.line()<<" actual=("
                 <<actual.x<<","<<actual.y<<","<<actual.z<<") expected=("
                 <<expected.x<<","<<expected.y<<","<<expected.z
                 <<") residual="<<residual<<" tolerance="<<tolerance<<std::endl;
        std::abort();
    }
}
static void thinDualVolumeCentroid(){
    std::cout<<"LEDGER_THIN_SLIVER"<<std::endl;
    constexpr double epsilon=5e-6;
    LabWorld world(true);
    for(int z=0;z<GridStride;++z)for(int x=0;x<GridStride;++x)
        world.base[z*GridStride+x]=std::abs(double(x-TerrainRadius))-epsilon;
    const WetFootprint wet{-2,2,-2,2,0.};
    LocalWater water(1.,{-1.25,-.625,-.75});
    const Vec offset{.25,.125,-.25};
    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));
    const int id=LocalWater::index(0,0,0);
    const double volumeTolerance=1e-10*std::pow(water.cellSize,3);
    const double areaTolerance=1e-10*water.cellSize*water.cellSize;
    const double volume=geometry.dualVolume[0][id];
    const double aperture=geometry.apertureArea[0][id];
    assert(volume>0.&&volume<=volumeTolerance);
    assert(aperture>areaTolerance&&geometry.dualMass[0][id]>0.);
    assert(geometry.faceOpen(0,id));

    // Independent whole-box first moment, not the production half-cell sum.
    const Vec fieldOrigin=water.origin+offset;
    Vec center=fieldOrigin+Vec{.5,.5,.5}*water.cellSize;
    center.x+=.5*water.cellSize;
    const Vec half{.5*water.cellSize,.5*water.cellSize,.5*water.cellSize};
    const auto whole=measureWetBox(world,wet,{center-half,center+half});
    assert(whole.valid&&whole.volume>0.);
    eq(whole.volume,epsilon*epsilon,1e-16);
    eq(volume,whole.volume,1e-16);
    const Vec expected=whole.volumeMoment*(1./whole.volume);
    const Vec actual=geometry.dualVolumeCentroid[0][id];
    eqVec(actual,expected,1e-9);
    eqVec(expected,{0.,-epsilon/3.,-.5},1e-9);
    std::cout<<"LEDGER_THIN_SLIVER volume_m3="<<volume
        <<" threshold_m3="<<volumeTolerance
        <<" aperture_m2="<<aperture
        <<" centroid="<<actual.x<<","<<actual.y<<","<<actual.z
        <<" face_open=1 positive_mass=1"<<std::endl;
}
static void alignedWaterlineNoGhost(){
    std::cout<<"LEDGER_ALIGNED_WATERLINE"<<std::endl;
    LabWorld world(true);
    double surface=-1e30;
    for(int z=-10;z<=-2;++z)for(int x=-4;x<=4;++x)
        surface=std::max(surface,world.base[(z+TerrainRadius)*GridStride+x+TerrainRadius]);
    surface+=1.35;
    const WetFootprint wet{-4,4,-10,-2,surface};
    LocalWater water(1.5,{-9,-15,-15});
    const Vec offset{0,surface,0};
    constexpr int axis=2,id=411;
    const int y=(id/LocalWater::Side)%LocalWater::Side;
    assert(y==10);
    const double h=water.cellSize;
    // The mathematical y=10 lower plane is (-15 + 10*1.5) + surface,
    // exactly the free surface. The old (origin+offset)+index*h ordering
    // rounded the plane 8.3e-16 m below the surface and invented a ghost slab.
    const double oldLower=(water.origin.y+offset.y)+double(y)*h;
    const double canonicalLower=(water.origin.y+double(y)*h)+offset.y;
    assert(canonicalLower==surface);
    assert(oldLower<surface&&surface-oldLower<1e-15);
    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));
    assert(geometry.dualVolume[axis][id]==0.);
    assert(geometry.dualMass[axis][id]==0.);
    assert(!geometry.faceOpen(axis,id));
    eqVec(geometry.dualVolumeCentroid[axis][id],{},0.);
    // The zero-volume upper dual still owns a real reciprocal trace at the
    // waterline. Geometry and momentum-DOF admission are separate contracts.
    const double trace=geometry.dualBoundaryArea[axis][1][0][id];
    assert(trace>0.);
    const Vec traceCentroid=geometry.dualBoundaryCentroid[axis][1][0][id];
    assert(std::isfinite(traceCentroid.x)&&std::isfinite(traceCentroid.y)&&
           std::isfinite(traceCentroid.z));
    std::cout<<"aligned_surface_m="<<surface
        <<" old_lower_m="<<oldLower
        <<" coordinate_gap_m="<<(surface-oldLower)
        <<" dual_volume_m3=0"
        <<" preserved_surface_trace_m2="<<trace
        <<" fail_closed_zero_mass=1"<<std::endl;
}
static void diagnoseFirstDualHalf(const LabWorld& world,const WetFootprint& wet,
        const LocalWater& water,Vec offset){
    const auto cells=scalevr::measureWetGrid(world,wet,water,offset);
    std::cout<<"LEDGER_SLAB_GRID_VALID valid="<<(cells.valid?1:0)<<std::endl;
    if(!cells.valid)return;
    const double h=water.cellSize;
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
        for(int x=0;x<LocalWater::Side;++x){
            const int p[3]={x,y,z},id=LocalWater::index(x,y,z);
            for(int a=0;a<3;++a){
                if(p[a]==LocalWater::Side-1)continue;
                Vec faceIndex{x+.5,y+.5,z+.5};faceIndex[a]+=.5;
                Vec loIndex{x*1.,y*1.,z*1.},hiIndex{x+1.,y+1.,z+1.};
                loIndex[a]+=.5;hiIndex[a]+=.5;
                const Vec face=scalevr::waterLatticePoint(water.origin,offset,
                    faceIndex.x,faceIndex.y,faceIndex.z,h);
                const Vec lo=scalevr::waterLatticePoint(water.origin,offset,
                    loIndex.x,loIndex.y,loIndex.z,h);
                const Vec hi=scalevr::waterLatticePoint(water.origin,offset,
                    hiIndex.x,hiIndex.y,hiIndex.z,h);
                Vec leftHi=hi,rightLo=lo;leftHi[a]=face[a];rightLo[a]=face[a];
                const auto left=scalevr::measureWetBox(world,wet,{lo,leftHi},true,true,false,true);
                const auto right=scalevr::measureWetBox(world,wet,{rightLo,hi},true,true,false,true);
                if(!left.valid||!right.valid){
                    const auto leftLite=scalevr::measureWetBox(world,wet,{lo,leftHi},true,false,false,false);
                    const auto rightLite=scalevr::measureWetBox(world,wet,{rightLo,hi},true,false,false,false);
                    const auto leftVolume=scalevr::measureWetBox(world,wet,{lo,leftHi},false,false,false,false);
                    const auto rightVolume=scalevr::measureWetBox(world,wet,{rightLo,hi},false,false,false,false);
                    const auto rightNoVolumeMoment=scalevr::measureWetBox(world,wet,{rightLo,hi},true,false,false,true);
                    const auto rightNoFaceMoment=scalevr::measureWetBox(world,wet,{rightLo,hi},true,true,false,false);
                    const auto rightNoFaces=scalevr::measureWetBox(world,wet,{rightLo,hi},false,true,false,false);
                    const double rlx=std::max(rightLo.x,wet.minX),rhx=std::min(hi.x,wet.maxX);
                    const double rlz=std::max(rightLo.z,wet.minZ),rhz=std::min(hi.z,wet.maxZ);
                    const int tileX0=int(std::floor(rlx))+TerrainRadius;
                    const int tileX1=int(std::ceil(rhx))+TerrainRadius-1;
                    const int tileZ0=int(std::floor(rlz))+TerrainRadius;
                    const int tileZ1=int(std::ceil(rhz))+TerrainRadius-1;
                    scalevr::wetmeasure::VolumeMoment roofMeasure{};
                    int blockCount=0;
                    for(int tz=tileZ0;tz<=tileZ1;++tz)for(int tx=tileX0;tx<=tileX1;++tx){
                        const auto roof=world.roof(tx,tz);
                        const double rx0=std::max(rlx,roof.x0),rx1=std::min(rhx,roof.x0+1.);
                        const double rz0=std::max(rlz,roof.z0),rz1=std::min(rhz,roof.z0+1.);
                        const auto part=scalevr::wetmeasure::roofVolume(
                            roof,rx0,rx1,rz0,rz1,rightLo.y,std::min(hi.y,wet.surface),true);
                        roofMeasure.volume+=part.volume;
                        roofMeasure.firstMoment+=part.firstMoment;
                        blockCount+=world.blocks[tz*GridSide+tx];
                    }
                    bool verticalFacesInside=true;
                    for(int faceAxis:{0,2})for(int side=0;side<2;++side){
                        const double at=side?hi[faceAxis]:rightLo[faceAxis];
                        const double q0=faceAxis==0?rightLo.z:rightLo.x;
                        const double q1=faceAxis==0?hi.z:hi.x;
                        const auto faceFull=scalevr::wetmeasure::vertical(world,faceAxis,at,q0,q1,
                            rightLo.y,std::min(hi.y,wet.surface),true);
                        const auto faceLite=scalevr::wetmeasure::vertical(world,faceAxis,at,q0,q1,
                            rightLo.y,std::min(hi.y,wet.surface),false);
                        if(!faceFull){
                            std::cout<<"LEDGER_INVALID_VERTICAL_FACE axis="<<faceAxis
                                <<" side="<<side<<" area_lite="<<(faceLite?faceLite->area:-1.)
                                <<" at="<<at<<" q0="<<q0<<" q1="<<q1
                                <<" ly="<<rightLo.y<<" hy="<<std::min(hi.y,wet.surface)<<std::endl;
                        }else if(faceFull->area>0.){
                            const Vec c=faceFull->firstMoment*(1./faceFull->area);
                            const double tol=1e-9*std::max({1.,std::abs(rightLo.x),std::abs(hi.x),
                                std::abs(rightLo.y),std::abs(hi.y),std::abs(rightLo.z),std::abs(hi.z)});
                            if(std::abs(c[faceAxis]-at)>tol)verticalFacesInside=false;
                            for(int b=0;b<3;++b)if(b!=faceAxis&&
                                (c[b]<rightLo[b]-tol||c[b]>hi[b]+tol))verticalFacesInside=false;
                            std::cout<<"LEDGER_VERTICAL_FACE axis="<<faceAxis<<" side="<<side
                                <<" area="<<faceFull->area<<" centroid="
                                <<c.x<<","<<c.y<<","<<c.z<<std::endl;
                        }
                    }
                    assert(verticalFacesInside);
                    const Vec roofCentroid=roofMeasure.volume>0.?
                        roofMeasure.firstMoment*(1./roofMeasure.volume):Vec{};
                    std::cout<<"LEDGER_FIRST_INVALID_DUAL_HALF axis="<<a<<" id="<<id
                        <<" left_valid="<<(left.valid?1:0)<<" right_valid="<<(right.valid?1:0)
                        <<" left_lite_valid="<<(leftLite.valid?1:0)<<" right_lite_valid="<<(rightLite.valid?1:0)
                        <<" left_volume_valid="<<(leftVolume.valid?1:0)
                        <<" right_volume_valid="<<(rightVolume.valid?1:0)
                        <<" right_face_moments_valid="<<(rightNoVolumeMoment.valid?1:0)
                        <<" right_volume_moment_valid="<<(rightNoFaceMoment.valid?1:0)
                        <<" right_no_faces_valid="<<(rightNoFaces.valid?1:0)
                        <<" left_volume="<<leftVolume.volume<<" right_volume="<<rightVolume.volume
                        <<" roof_volume="<<roofMeasure.volume
                        <<" roof_moment="<<roofMeasure.firstMoment.x<<","<<roofMeasure.firstMoment.y<<","<<roofMeasure.firstMoment.z
                        <<" roof_centroid="<<roofCentroid.x<<","<<roofCentroid.y<<","<<roofCentroid.z
                        <<" block_count="<<blockCount
                        <<" lo="<<lo.x<<","<<lo.y<<","<<lo.z
                        <<" hi="<<hi.x<<","<<hi.y<<","<<hi.z<<std::endl;
                    return;
                }
            }
        }
    std::cout<<"LEDGER_FIRST_INVALID_DUAL_HALF none=1"<<std::endl;
}
static void positiveSubToleranceDualVolume(){
    std::cout<<"LEDGER_POSITIVE_SUBTOLERANCE_SLAB"<<std::endl;
    LabWorld world(true);world.base.fill(-1.);
    constexpr double plane=1.0,delta=5e-15;
    const double surface=plane+delta;
    const WetFootprint wet{-4,4,-10,-2,surface};
    // Binary-exact lattice: (-1 + 4*0.25) + 1.0 == 1.0.
    // The real slab is representable, but smaller than the 32-epsilon
    // vertical plane snap currently applied by Terrain.
    LocalWater water(.25,{-3.,-1.,-9.});
    const Vec offset{0.,1.,0.};
    const double h=water.cellSize;
    const double lower=scalevr::waterLatticeCoordinate(water.origin.y,offset.y,4.,h);
    const double thickness=surface-lower;
    const double verticalTolerance=32.*std::numeric_limits<double>::epsilon()*
        std::max({1.,std::abs(lower),std::abs(surface),std::abs(lower+h)});
    assert(lower==plane&&thickness>0.&&thickness<verticalTolerance);
    const int id=LocalWater::index(4,4,4);
    const Vec cellLo=scalevr::waterLatticePoint(water.origin,offset,4.,4.,4.,h);
    const Vec cellHi=scalevr::waterLatticePoint(water.origin,offset,5.,5.,5.,h);
    const auto cell=measureWetBox(world,wet,{cellLo,cellHi},false,false,false,false);
    assert(cell.valid);
    const double expectedCellVolume=h*h*thickness;
    const double machineVolumeBound=64.*std::numeric_limits<double>::epsilon()*h*h*h;
    const double halfMachineBound=64.*std::numeric_limits<double>::epsilon()*.5*h*h*h;
    assert(expectedCellVolume>machineVolumeBound);
    assert(expectedCellVolume*.5>halfMachineBound);
    std::cout<<"positive_subtolerance_expected_volume_m3="<<expectedCellVolume
        <<" measured_volume_m3="<<cell.volume
        <<" thickness_m="<<thickness
        <<" vertical_snap_tolerance_m="<<verticalTolerance
        <<" cell_machine_bound_m3="<<machineVolumeBound
        <<" half_machine_bound_m3="<<halfMachineBound<<std::endl;
    assert(cell.volume>0.);
    assert(std::abs(cell.volume-expectedCellVolume)<expectedCellVolume*.1);

    diagnoseFirstDualHalf(world,wet,water,offset);
    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));
    assert(geometry.cellVolume[id]>0.);
    assert(std::abs(geometry.cellVolume[id]-expectedCellVolume)<expectedCellVolume*.1);
    assert(geometry.freeSurfaceArea[id]>0.);
    eq(geometry.freeSurfaceArea[id],h*h,1e-10);
    assert(geometry.dualVolume[0][id]>0.&&geometry.dualMass[0][id]>0.);
    assert(geometry.dualVolume[0][id]>machineVolumeBound);
    const Vec centroid=geometry.dualVolumeCentroid[0][id];
    Vec expectedCentroid=scalevr::waterLatticePoint(water.origin,offset,5.,4.5,4.5,h);
    expectedCentroid.y=lower+thickness*.5;
    assert(std::isfinite(centroid.x)&&std::isfinite(centroid.y)&&std::isfinite(centroid.z));
    assert(length(centroid-expectedCentroid)<1e-15);
    const double trace=geometry.dualBoundaryArea[0][1][0][id];
    assert(trace>0.);
    std::cout<<"positive_slab_m="<<thickness
        <<" expected_dual_volume_m3="<<expectedCellVolume
        <<" actual_dual_volume_m3="<<geometry.dualVolume[0][id]
        <<" centroid_y_m="<<centroid.y
        <<" face_open="<<(geometry.faceOpen(0,id)?1:0)
        <<" positive_mass_retained=1"<<std::endl;
}
static bool solveMoment3(double a[3][4],double out[3]){
    for(int c=0;c<3;++c){
        int pivot=c;
        for(int r=c+1;r<3;++r)if(std::abs(a[r][c])>std::abs(a[pivot][c]))pivot=r;
        if(std::abs(a[pivot][c])<1e-13)return false;
        if(pivot!=c)for(int k=c;k<4;++k)std::swap(a[pivot][k],a[c][k]);
        const double d=a[c][c];
        for(int k=c;k<4;++k)a[c][k]/=d;
        for(int r=0;r<3;++r)if(r!=c){
            const double f=a[r][c];
            for(int k=c;k<4;++k)a[r][k]-=f*a[c][k];
        }
    }
    for(int i=0;i<3;++i){out[i]=a[i][3];if(!std::isfinite(out[i]))return false;}
    return true;
}
template<class Sample>
static bool centroidMomentWeights(const Sample& sample,const CutFaceGeometry& geometry,
        Vec contact,int component,std::array<double,8>& result){
    std::array<int,8> available{};int count=0;
    for(int k=0;k<8;++k){
        const int id=sample.id[component][k];
        if(id<0||id>=LocalWater::Count||!geometry.faceOpen(component,id)||
           geometry.faceMass(component,id)<=0.)continue;
        available[count++]=k;
    }
    if(count<3)return false;
    const int b1=(component+1)%3,b2=(component+2)%3;
    double bestCost=std::numeric_limits<double>::infinity();
    bool found=false;
    result.fill(0.);
    for(int ia=0;ia<count;++ia)for(int ib=ia+1;ib<count;++ib)for(int ic=ib+1;ic<count;++ic){
        const int k[3]={available[ia],available[ib],available[ic]};
        double matrix[3][4]{};
        for(int n=0;n<3;++n){
            const int id=sample.id[component][k[n]];
            const Vec r=geometry.dualVolumeCentroid[component][id]-geometry.waterToWorld;
            matrix[0][n]=1.;
            matrix[1][n]=r[b1];
            matrix[2][n]=r[b2];
        }
        matrix[0][3]=1.;matrix[1][3]=contact[b1];matrix[2][3]=contact[b2];
        double w[3]{};
        if(!solveMoment3(matrix,w))continue;
        bool nonnegative=true;
        for(double& value:w){
            if(value< -1e-10||value>1.+1e-10){nonnegative=false;break;}
            if(value<0.)value=0.;
        }
        if(!nonnegative)continue;
        std::array<double,8> candidate{};
        for(int n=0;n<3;++n)candidate[k[n]]=w[n];
        double sum=0.,m1=0.,m2=0.,cost=0.;
        for(int q=0;q<8;++q){
            sum+=candidate[q];
            const int id=sample.id[component][q];
            if(id<0||id>=LocalWater::Count)continue;
            const Vec r=geometry.dualVolumeCentroid[component][id]-geometry.waterToWorld;
            m1+=candidate[q]*r[b1];m2+=candidate[q]*r[b2];
            const double delta=candidate[q]-sample.weight[component][q];
            cost+=delta*delta;
        }
        if(std::abs(sum-1.)>1e-8||std::abs(m1-contact[b1])>1e-8||
           std::abs(m2-contact[b2])>1e-8)continue;
        if(cost<bestCost){bestCost=cost;result=candidate;found=true;}
    }
    return found;
}
static void generatedWholeDualAudit(){
    std::cout<<"LEDGER_GENERATED_DUAL_GEOMETRY"<<std::endl;
    LabWorld world(true);
    double surface=-1e30;
    for(int z=-10;z<=-2;++z)for(int x=-4;x<=4;++x)
        surface=std::max(surface,world.base[(z+TerrainRadius)*GridStride+x+TerrainRadius]);
    surface+=1.35;
    const WetFootprint wet{-4,4,-10,-2,surface};

    // Reproduce the deterministic submerged construction fixture, but use
    // independent whole-box measurements as the audit oracle.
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
    assert(block.hi.y<surface);

    LocalWater water(.75,{-4.5,-5.25,-10.5});
    const Vec offset{.25,surface,-.25};
    const Vec origin=water.origin+offset;
    const Vec half{water.cellSize*.5,water.cellSize*.5,water.cellSize*.5};
    const double h=water.cellSize,h2=h*h,h3=h2*h;
    const double areaTolerance=1e-10*h2,volumeTolerance=1e-10*h3;
    const auto originalWorld=world.encode();
    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));
    assert(geometry.partialCells>0&&geometry.freeSurfaceCells>0);
    assert(length(offset)>0.);

    unsigned dualVolumes=0,boundaryPatches=0,positivePatches=0,zeroPatches=0;
    unsigned zeroVolumePositiveBoundaryPatches=0,reciprocalPairs=0,apertures=0;
    unsigned distinctCentroidWitnesses=0;
    double maxVolumePartitionResidual=0.,maxVolumeMomentResidual=0.;
    double maxPatchAreaResidual=0.,maxPatchMomentResidual=0.;
    double maxReciprocalAreaResidual=0.,maxReciprocalMomentResidual=0.;
    double maxApertureAreaResidual=0.,maxApertureMomentResidual=0.;

    for(int a=0;a<3;++a)
        for(int z=0;z<LocalWater::Side;++z)
            for(int y=0;y<LocalWater::Side;++y)
                for(int x=0;x<LocalWater::Side;++x){
                    const int p[3]={x,y,z};
                    if(p[a]>=LocalWater::Side-1)continue;
                    const int id=LocalWater::index(x,y,z);
                    ++dualVolumes;

                    Vec face=origin+Vec{x+.5,y+.5,z+.5}*h;
                    face[a]+=.5*h;
                    const Vec lo=face-half,hi=face+half;
                    const Box wholeBox{lo,hi};
                    const auto whole=measureWetBox(world,wet,wholeBox,true,true,false,true);
                    assert(whole.valid);

                    Vec leftHi=hi,rightLo=lo;
                    leftHi[a]=face[a];rightLo[a]=face[a];
                    const auto left=measureWetBox(world,wet,{lo,leftHi},true,true,false,true);
                    const auto right=measureWetBox(world,wet,{rightLo,hi},true,true,false,true);
                    assert(left.valid&&right.valid);

                    const double volumeResidual=std::abs(whole.volume-left.volume-right.volume);
                    maxVolumePartitionResidual=std::max(maxVolumePartitionResidual,volumeResidual);
                    eq(whole.volume,left.volume+right.volume,1e-8);
                    const double volumeMomentResidual=length(whole.volumeMoment-left.volumeMoment-right.volumeMoment);
                    maxVolumeMomentResidual=std::max(maxVolumeMomentResidual,volumeMomentResidual);
                    eqVec(whole.volumeMoment,left.volumeMoment+right.volumeMoment,1e-8);
                    eq(geometry.dualVolume[a][id],whole.volume,1e-8);

                    if(whole.volume>volumeTolerance){
                        const Vec centroid=whole.volumeMoment*(1./whole.volume);
                        eqVec(geometry.dualVolumeCentroid[a][id],centroid,1e-8);
                    }else{
                        eqVec(geometry.dualVolumeCentroid[a][id],{},0.);
                    }

                    for(int b=0;b<3;++b)for(int side=0;side<2;++side){
                        const int k=2*b+side;
                        const double wholeArea=whole.face[k];
                        const Vec wholeMoment=whole.faceMoment[k];
                        const auto& halfSource=(b==a?(side==0?left:right):left);
                        double halfArea=halfSource.face[k];
                        Vec halfMoment=halfSource.faceMoment[k];
                        if(b!=a){
                            halfArea+=right.face[k];
                            halfMoment+=right.faceMoment[k];
                        }
                        eq(wholeArea,halfArea,1e-8);
                        eqVec(wholeMoment,halfMoment,1e-8);

                        const double expectedArea=wholeArea<=areaTolerance?0.:wholeArea;
                        const double actualArea=geometry.dualBoundaryArea[a][b][side][id];
                        const Vec actualCentroid=geometry.dualBoundaryCentroid[a][b][side][id];
                        const double areaResidual=std::abs(actualArea-expectedArea);
                        maxPatchAreaResidual=std::max(maxPatchAreaResidual,areaResidual);
                        eq(actualArea,expectedArea,1e-8);
                        ++boundaryPatches;
                        if(expectedArea==0.){
                            ++zeroPatches;
                            eqVec(actualCentroid,{},0.);
                        }else{
                            ++positivePatches;
                            const Vec actualMoment=actualCentroid*actualArea;
                            const double momentResidual=length(actualMoment-wholeMoment);
                            maxPatchMomentResidual=std::max(maxPatchMomentResidual,momentResidual);
                            eqVec(actualMoment,wholeMoment,1e-8);
                            if(whole.volume<=volumeTolerance)
                                ++zeroVolumePositiveBoundaryPatches;
                        }
                    }

                    // Reciprocal transverse boundaries are the same physical
                    // patch with opposite ownership, including zero-volume neighbours.
                    for(int b=0;b<3;++b){
                        int q[3]={x,y,z};++q[b];
                        if(q[a]>=LocalWater::Side-1||q[b]>=LocalWater::Side)continue;
                        const int neighbor=LocalWater::index(q[0],q[1],q[2]);
                        const double positive=geometry.dualBoundaryArea[a][b][1][id];
                        const double negative=geometry.dualBoundaryArea[a][b][0][neighbor];
                        const double areaResidual=std::abs(positive-negative);
                        maxReciprocalAreaResidual=std::max(maxReciprocalAreaResidual,areaResidual);
                        eq(positive,negative,1e-9);
                        if(positive>areaTolerance){
                            const Vec pm=geometry.dualBoundaryCentroid[a][b][1][id]*positive;
                            const Vec nm=geometry.dualBoundaryCentroid[a][b][0][neighbor]*negative;
                            const double momentResidual=length(pm-nm);
                            maxReciprocalMomentResidual=std::max(maxReciprocalMomentResidual,momentResidual);
                            eqVec(pm,nm,1e-8);
                        }else{
                            eqVec(geometry.dualBoundaryCentroid[a][b][1][id],{},0.);
                            eqVec(geometry.dualBoundaryCentroid[a][b][0][neighbor],{},0.);
                        }
                        ++reciprocalPairs;
                    }

                    // Audit the primal pressure aperture independently from
                    // the dual-volume centroid and the six transport patches.
                    const Vec cellLo=origin+Vec{double(x),double(y),double(z)}*h;
                    const Vec cellHi=cellLo+Vec{h,h,h};
                    int neighborCell[3]={x,y,z};++neighborCell[a];
                    const Vec neighborLo=origin+Vec{double(neighborCell[0]),double(neighborCell[1]),double(neighborCell[2])}*h;
                    const auto primalLeft=measureWetBox(world,wet,{cellLo,cellHi},true,true,false,true);
                    const auto primalRight=measureWetBox(world,wet,{neighborLo,neighborLo+Vec{h,h,h}},true,true,false,true);
                    assert(primalLeft.valid&&primalRight.valid);
                    const double leftArea=primalLeft.face[2*a+1];
                    const double rightArea=primalRight.face[2*a];
                    const Vec leftMoment=primalLeft.faceMoment[2*a+1];
                    const Vec rightMoment=primalRight.faceMoment[2*a];
                    eq(leftArea,rightArea,1e-9);
                    eqVec(leftMoment,rightMoment,1e-8);
                    const double apertureArea=.5*(leftArea+rightArea);
                    const Vec apertureMoment=(leftMoment+rightMoment)*.5;
                    const double expectedAperture=apertureArea<=areaTolerance?0.:apertureArea;
                    const double apertureResidual=std::abs(geometry.apertureArea[a][id]-expectedAperture);
                    maxApertureAreaResidual=std::max(maxApertureAreaResidual,apertureResidual);
                    eq(geometry.apertureArea[a][id],expectedAperture,1e-8);
                    if(expectedAperture>0.){
                        const double apertureMomentResidual=length(
                            geometry.apertureCentroid[a][id]*geometry.apertureArea[a][id]-apertureMoment);
                        maxApertureMomentResidual=std::max(maxApertureMomentResidual,apertureMomentResidual);
                        eqVec(geometry.apertureCentroid[a][id]*geometry.apertureArea[a][id],
                              apertureMoment,1e-8);
                        if(geometry.dualVolume[a][id]>volumeTolerance&&
                           length(geometry.dualVolumeCentroid[a][id]-geometry.apertureCentroid[a][id])>1e-4)
                            ++distinctCentroidWitnesses;
                    }else eqVec(geometry.apertureCentroid[a][id],{},0.);
                    ++apertures;
                }

    assert(dualVolumes>0&&boundaryPatches==dualVolumes*6&&reciprocalPairs>0&&apertures==dualVolumes);
    assert(positivePatches>0&&zeroPatches>0);
    assert(zeroVolumePositiveBoundaryPatches>0);
    assert(distinctCentroidWitnesses>0);
    assert(world.encode()==originalWorld);

    // Ledger torque diagnostic: the stored MAC momentum's physical first
    // moment is the cut dual-volume centroid, not the geometric face centre.
    LocalWater probeWater=water;
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(geometry.faceOpen(a,i))
            probeWater.velocity[i][a]=.01*(a+1)+.0003*(i%19)-.0002*(i%7);
    const auto exactFluidAngular=[&](const LocalWater& field){
        Vec angular{};
        for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
            for(int x=0;x<LocalWater::Side;++x){
                const int i=LocalWater::index(x,y,z);
                for(int a=0;a<3;++a){
                    if(!geometry.faceOpen(a,i))continue;
                    Vec momentum{};momentum[a]=geometry.faceMass(a,i)*field.velocity[i][a];
                    const Vec centroidLocal=geometry.dualVolumeCentroid[a][i]-geometry.waterToWorld;
                    angular+=cross(centroidLocal,momentum);
                }
            }
        return angular;
    };
    const FaceMask noCellMask{};
    const auto helperAngular=FaceCoupling::angularMomentum(probeWater,{},noCellMask,geometry);
    assert(helperAngular);
    const Vec exactAngular=exactFluidAngular(probeWater);
    const double faceCenterProxyError=length(*helperAngular-exactAngular);
    assert(faceCenterProxyError>1e-5);

    std::optional<Vec> supportedBodyPosition;
    const Vec contactOffset{.05,.05,.05};
    for(double y=-4.5;y<0.&&!supportedBodyPosition;y+=.25)
        for(double z=-9.75;z<-2.25&&!supportedBodyPosition;z+=.25)
            for(double x=-4.25;x<3.75&&!supportedBodyPosition;x+=.25){
                const Vec p{x,y,z};
                if(FaceCoupling::sample(probeWater,p+contactOffset,noCellMask,geometry))
                    supportedBodyPosition=p;
            }
    assert(supportedBodyPosition);
    RigidSwimBody body;
    body.body.position=*supportedBodyPosition;
    body.body.velocity={.03,-.02,.01};
    body.angularMomentum={.01,.02,-.01};
    const auto totalMomentum=[&](const RigidSwimBody& actor,const LocalWater& field){
        Vec momentum=actor.body.momentum();
        for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
            momentum[a]+=geometry.faceMass(a,i)*field.velocity[i][a];
        return momentum;
    };
    const auto totalEnergy=[&](const RigidSwimBody& actor,const LocalWater& field){
        double energy=actor.energy();
        for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
            energy+=.5*geometry.faceMass(a,i)*field.velocity[i][a]*field.velocity[i][a];
        return energy;
    };
    const auto bodyAngular=[&](const RigidSwimBody& actor){
        return actor.angularMomentum+cross(actor.body.position,actor.body.momentum());
    };
    const Vec momentumBefore=totalMomentum(body,probeWater);
    const double energyBefore=totalEnergy(body,probeWater);
    const Vec angularBefore=bodyAngular(body)+exactFluidAngular(probeWater);
    const auto exchange=FaceCoupling::point(body,probeWater,contactOffset,Vec{0,0,-1},
                                             .01,.05,noCellMask,geometry);
    assert(exchange.accepted&&exchange.work>=0.&&exchange.dissipated>=0.);
    const Vec momentumAfter=totalMomentum(body,probeWater);
    const double energyAfter=totalEnergy(body,probeWater);
    const Vec angularAfter=bodyAngular(body)+exactFluidAngular(probeWater);
    const double angularResidual=length(angularAfter-angularBefore);
    assert(length(momentumAfter-momentumBefore)<1e-10);
    assert(std::abs(energyAfter-energyBefore-exchange.work+exchange.dissipated)<1e-10);
    // This is an expected diagnostic failure of the current coupling
    // functional, not a production acceptance claim: the force transpose is
    // located at face centres while cut mass is distributed about dual centroids.
    assert(angularResidual>1e-6);
    std::cout<<"LEDGER_TORQUE_GAP"
        <<" accepted=1 face_center_proxy_error_Nms="<<faceCenterProxyError
        <<" centroid_aware_exchange_residual_Nms="<<angularResidual
        <<" linear_momentum_residual_Ns="<<length(momentumAfter-momentumBefore)
        <<" energy_residual_J="<<(energyAfter-energyBefore-exchange.work+exchange.dissipated)
        <<" work_J="<<exchange.work<<" dissipation_J="<<exchange.dissipated
        <<" exact_dual_centroid_functional=1 expected_open_torque_gap=1"<<std::endl;

    // Reference-only constructive witness for Coupling: nonnegative
    // barycentric weights on the existing 8-DOF stencil reproduce the
    // contact point's two transverse dual-centroid coordinates. The same
    // weights drive interpolation and transpose deposition.
    LocalWater momentWater=water;
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(geometry.faceOpen(a,i))
            momentWater.velocity[i][a]=.01*(a+1)+.0003*(i%19)-.0002*(i%7);
    RigidSwimBody momentBody;
    momentBody.body.position=*supportedBodyPosition;
    momentBody.body.velocity={.02,-.01,.5};
    momentBody.angularMomentum={.01,.02,-.01};
    const Vec contact=momentBody.body.position+contactOffset;
    auto momentSample=FaceCoupling::sample(momentWater,contact,noCellMask,geometry);
    assert(momentSample);
    std::array<std::array<double,8>,3> momentWeights{};
    for(int a=0;a<3;++a)
        assert(centroidMomentWeights(*momentSample,geometry,contact,a,momentWeights[a]));
    const auto bodyBeforeMoment=momentBody;
    const auto waterBeforeMoment=momentWater;
    for(int a=0;a<3;++a){
        momentSample->velocity[a]=0.;
        momentSample->inverseMass[a]=0.;
        for(int k=0;k<8;++k){
            const double w=momentWeights[a][k];
            momentSample->weight[a][k]=w;
            if(w==0.)continue;
            const int id=momentSample->id[a][k];
            const double mass=geometry.faceMass(a,id);
            momentSample->velocity[a]+=w*momentWater.velocity[id][a];
            momentSample->inverseMass[a]+=w*w/mass;
        }
    }
    const Vec n{0,0,-1},torque=cross(contactOffset,n);
    const double effectiveInverse=1./momentBody.body.mass+
        dot(torque,momentBody.inverseInertia(torque))+momentSample->inverseMass.z;
    const double relative=dot(momentBody.pointVelocity(contactOffset)-momentSample->velocity,n);
    assert(std::isfinite(effectiveInverse)&&effectiveInverse>0.&&relative<0.);
    const double j=std::min(.01,-relative/effectiveInverse);
    assert(j>0.);
    const Vec momentImpulse=n*j;
    const double predictedEnergyChange=j*relative+.5*j*j*effectiveInverse;
    momentBody.body.velocity+=momentImpulse/momentBody.body.mass;
    momentBody.angularMomentum+=cross(contactOffset,momentImpulse);
    for(int a=0;a<3;++a)for(int k=0;k<8;++k){
        const double w=momentWeights[a][k];if(w==0.)continue;
        const int id=momentSample->id[a][k];
        momentWater.velocity[id][a]-=momentImpulse[a]*w/geometry.faceMass(a,id);
    }
    const auto exactTotalMomentum=[&](const RigidSwimBody& actor,const LocalWater& field){
        Vec p=actor.body.momentum();
        for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
            p[a]+=geometry.faceMass(a,i)*field.velocity[i][a];
        return p;
    };
    const auto exactTotalEnergy=[&](const RigidSwimBody& actor,const LocalWater& field){
        double e=actor.energy();
        for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
            e+=.5*geometry.faceMass(a,i)*field.velocity[i][a]*field.velocity[i][a];
        return e;
    };
    const auto exactTotalAngular=[&](const RigidSwimBody& actor,const LocalWater& field){
        Vec l=actor.angularMomentum+cross(actor.body.position,actor.body.momentum());
        for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
            for(int x=0;x<LocalWater::Side;++x){
                const int id=LocalWater::index(x,y,z);
                for(int a=0;a<3;++a)if(geometry.faceOpen(a,id)){
                    Vec p{};p[a]=geometry.faceMass(a,id)*field.velocity[id][a];
                    l+=cross(geometry.dualVolumeCentroid[a][id]-geometry.waterToWorld,p);
                }
            }
        return l;
    };
    const Vec referenceMomentumResidual=exactTotalMomentum(momentBody,momentWater)-
        exactTotalMomentum(bodyBeforeMoment,waterBeforeMoment);
    const Vec referenceAngularResidual=exactTotalAngular(momentBody,momentWater)-
        exactTotalAngular(bodyBeforeMoment,waterBeforeMoment);
    const double referenceEnergyChange=exactTotalEnergy(momentBody,momentWater)-
        exactTotalEnergy(bodyBeforeMoment,waterBeforeMoment);
    assert(length(referenceMomentumResidual)<1e-10);
    assert(length(referenceAngularResidual)<1e-9);
    assert(std::abs(referenceEnergyChange-predictedEnergyChange)<1e-9);
    assert(referenceEnergyChange<=1e-12);

    const auto bodyBeforeUnsupported=momentBody;
    const auto waterBeforeUnsupported=momentWater;
    std::array<double,8> unsupportedWeights{};
    const bool unsupported=centroidMomentWeights(*momentSample,geometry,
        contact+Vec{0.,10.,10.},0,unsupportedWeights);
    assert(!unsupported);
    eqVec(momentBody.body.position,bodyBeforeUnsupported.body.position,0.);
    eqVec(momentBody.body.velocity,bodyBeforeUnsupported.body.velocity,0.);
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        eq(momentWater.velocity[i][a],waterBeforeUnsupported.velocity[i][a],0.);
    std::cout<<"LEDGER_MOMENT_STENCIL"
        <<" accepted=1 component_stencils=3 nonnegative=1"
        <<" linear_momentum_residual_Ns="<<length(referenceMomentumResidual)
        <<" angular_momentum_residual_Nms="<<length(referenceAngularResidual)
        <<" energy_change_J="<<referenceEnergyChange
        <<" predicted_energy_change_J="<<predictedEnergyChange
        <<" unsupported_rejected=1 no_partial_mutation=1"<<std::endl;

    // Full-cell control: cross one transverse interpolation boundary for
    // each component and verify that the centroid-moment sample reproduces a
    // linear field continuously on both sides.
    LabWorld flatWorld(true);
    flatWorld.base.fill(-10.);
    const WetFootprint flatWet{-10,10,-10,10,1.};
    LocalWater flatWater(.75,{-4.5,-5.25,-10.5});
    const auto flatGeometry=measureCutFaceGeometry(flatWorld,flatWet,flatWater,{});
    assert(flatGeometry.valid&&flatGeometry.matches(flatWorld,flatWet,flatWater,{}));
    LocalWater continuityWater=flatWater;
    for(int id=0;id<LocalWater::Count;++id)for(int a=0;a<3;++a)
        if(flatGeometry.faceOpen(a,id)){
            const int b1=(a+1)%3,b2=(a+2)%3;
            const Vec r=flatGeometry.dualVolumeCentroid[a][id]-flatGeometry.waterToWorld;
            continuityWater.velocity[id][a]=.2+.07*r[b1]-.03*r[b2];
        }
    const Vec controlContact=flatWater.origin+Vec{5.5,4.5,5.5}*flatWater.cellSize;
    double maxContinuityError=0.;
    unsigned componentCrossings=0;
    for(int a=0;a<3;++a){
        const int b1=(a+1)%3,b2=(a+2)%3;
        const double q=(controlContact[b1]-flatWater.origin[b1])/flatWater.cellSize;
        const double boundary=std::round(q-.5)+.5;
        const double delta=1e-6;
        Vec minus=controlContact,plus=controlContact;
        minus[b1]=flatWater.origin[b1]+(boundary-delta)*flatWater.cellSize;
        plus[b1]=flatWater.origin[b1]+(boundary+delta)*flatWater.cellSize;
        const auto sm=FaceCoupling::sample(continuityWater,minus,noCellMask,flatGeometry);
        const auto sp=FaceCoupling::sample(continuityWater,plus,noCellMask,flatGeometry);
        assert(sm&&sp);
        std::array<double,8> wm{},wp{};
        assert(centroidMomentWeights(*sm,flatGeometry,minus,a,wm));
        assert(centroidMomentWeights(*sp,flatGeometry,plus,a,wp));
        std::array<int,8> idsM{},idsP{};
        for(int k=0;k<8;++k){idsM[k]=sm->id[a][k];idsP[k]=sp->id[a][k];}
        std::sort(idsM.begin(),idsM.end());std::sort(idsP.begin(),idsP.end());
        assert(idsM!=idsP);
        double um=0.,up=0.;
        for(int k=0;k<8;++k){
            um+=wm[k]*continuityWater.velocity[sm->id[a][k]][a];
            up+=wp[k]*continuityWater.velocity[sp->id[a][k]][a];
        }
        const double expectedM=.2+.07*minus[b1]-.03*minus[b2];
        const double expectedP=.2+.07*plus[b1]-.03*plus[b2];
        const double errorM=std::abs(um-expectedM),errorP=std::abs(up-expectedP);
        maxContinuityError=std::max({maxContinuityError,errorM,errorP});
        assert(errorM<1e-8&&errorP<1e-8);
        assert(std::abs((up-um)-(expectedP-expectedM))<1e-8);
        ++componentCrossings;
    }
    std::cout<<"LEDGER_MOMENT_CONTINUITY component_boundaries="<<componentCrossings
        <<" max_linear_field_error="<<maxContinuityError
        <<" stencil_indices_changed=1 interpolated_field_continuous=1"<<std::endl;

    // A local edit must invalidate the exact geometry snapshot.
    assert(world.edit({0,0,-6},1,{10,0,10}));
    assert(!geometry.matches(world,wet,water,offset));

    std::cout<<"LEDGER_GENERATED_DUAL_GEOMETRY"
        <<" dual_volumes="<<dualVolumes
        <<" boundary_patches="<<boundaryPatches
        <<" positive_patches="<<positivePatches
        <<" zero_patches="<<zeroPatches
        <<" zero_volume_positive_boundary_patches="<<zeroVolumePositiveBoundaryPatches
        <<" reciprocal_pairs="<<reciprocalPairs
        <<" apertures="<<apertures
        <<" distinct_centroid_witnesses="<<distinctCentroidWitnesses
        <<" volume_partition_residual_m3="<<maxVolumePartitionResidual
        <<" volume_moment_residual_m4="<<maxVolumeMomentResidual
        <<" patch_area_residual_m2="<<maxPatchAreaResidual
        <<" patch_first_moment_residual_m3="<<maxPatchMomentResidual
        <<" reciprocal_area_residual_m2="<<maxReciprocalAreaResidual
        <<" reciprocal_first_moment_residual_m3="<<maxReciprocalMomentResidual
        <<" aperture_area_residual_m2="<<maxApertureAreaResidual
        <<" aperture_first_moment_residual_m3="<<maxApertureMomentResidual
        <<" stale_page_rejected=1"<<std::endl;
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    generatedWholeDualAudit();
    thinDualVolumeCentroid();
    alignedWaterlineNoGhost();
    positiveSubToleranceDualVolume();
    std::cout<<"PASS independent generated LabWorld six-patch, first-moment, reciprocal, aperture, positive-sliver, aligned-waterline and sub-tolerance positive-mass audit"<<std::endl;
}
