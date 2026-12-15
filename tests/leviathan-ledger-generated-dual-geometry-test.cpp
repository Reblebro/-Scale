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
    std::cout<<"PASS independent generated LabWorld six-patch, first-moment, reciprocal and aperture audit"<<std::endl;
}
