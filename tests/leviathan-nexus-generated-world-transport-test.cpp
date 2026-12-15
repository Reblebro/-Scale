#include "../src/leviathan-cut-cell-transport.hpp"
#include "../src/leviathan-cut-face-geometry.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <optional>
using namespace leviathan;
using namespace scalevr;

struct Target {
    int component{},axis{},side{},face{};
    Vec localPoint{};
};
static bool supported(const CutFaceGeometry& geometry,const LocalWater& water,
                      int component,int axis,int side,int face,Vec& localPoint,
                      bool requireAllSupport=true){
    const Vec worldPoint=geometry.dualBoundaryCentroid[component][axis][side][face];
    if(!leviathan::finite(worldPoint)||!leviathan::finite(geometry.waterToWorld))return false;
    localPoint=worldPoint-geometry.waterToWorld;
    const Vec q=(localPoint-water.origin)/water.cellSize;
    int lo[3];double fraction[3];
    for(int a=0;a<3;++a){
        const double g=q[a]-(a==axis?1.:.5);
        if(!std::isfinite(g)||std::abs(g)>100000.)return false;
        lo[a]=int(std::floor(g));fraction[a]=g-lo[a];
    }
    bool anySupport=false;
    for(int mask=0;mask<8;++mask){
        const double weight=((mask&1)?fraction[0]:1.-fraction[0])*
            ((mask&2)?fraction[1]:1.-fraction[1])*
            ((mask&4)?fraction[2]:1.-fraction[2]);
        if(weight<=0.)continue;
        const int x=lo[0]+(mask&1),y=lo[1]+((mask>>1)&1),z=lo[2]+((mask>>2)&1);
        if(x<0||x>=LocalWater::Side||y<0||y>=LocalWater::Side||z<0||z>=LocalWater::Side){
            if(requireAllSupport)return false;
            continue;
        }
        if(!geometry.faceOpen(axis,LocalWater::index(x,y,z))){
            if(requireAllSupport)return false;
            continue;
        }
        anySupport=true;
    }
    return anySupport;
}
static std::optional<Target> findTarget(const CutFaceGeometry& geometry,const LocalWater& water,
                                        int axis,bool requireBoundary,bool requireAllSupport=true){
    const double areaTolerance=1e-10*water.cellSize*water.cellSize;
    const int stride[3]={1,LocalWater::Side,LocalWater::Side*LocalWater::Side};
    for(int component=0;component<3;++component)
        for(int face=0;face<LocalWater::Count;++face){
            if(!geometry.faceOpen(component,face))continue;
            const int x=face%LocalWater::Side;
            const int y=face/LocalWater::Side%LocalWater::Side;
            const int z=face/(LocalWater::Side*LocalWater::Side);
            const int p[3]={x,y,z};
            for(int side=0;side<2;++side){
                if(geometry.dualBoundaryArea[component][axis][side][face]<=areaTolerance)continue;
                if(requireBoundary){
                    const int n=p[axis]+(side?1:-1);
                    if(n>=0&&n<LocalWater::Side){
                        const int neighbor=face+(side?stride[axis]:-stride[axis]);
                        if(geometry.faceOpen(component,neighbor))continue;
                    }
                }
                Vec local{};
                if(supported(geometry,water,component,axis,side,face,local,requireAllSupport))
                    return Target{component,axis,side,face,local};
            }
        }
    return {};
}
static void near(double a,double b,double tolerance,const char* label){
    if(std::abs(a-b)>tolerance){
        std::cerr<<label<<" actual="<<a<<" expected="<<b<<" tolerance="<<tolerance<<std::endl;
        std::abort();
    }
}

// Test-only H(div)-compatible RT0 reference sampler. Each canonical primal
// half-cell contributes its exact clipped boundary area and its RT0 normal
// velocity. This is a diagnostic candidate, not production Flow code.
struct Rt0HalfPatchSampler {
    using FaceArray=std::array<double,LocalWater::Count>;
    using SideArray=std::array<FaceArray,2>;
    using AxisArray=std::array<SideArray,3>;
    using HalfArray=std::array<AxisArray,2>;
    std::array<HalfArray,3> area{};
    const LocalWater& water;
    const CutFaceGeometry& geometry;
    bool valid=true;

    Rt0HalfPatchSampler(const LabWorld& world,const WetFootprint& wet,const LocalWater& w,
                        Vec offset,const CutFaceGeometry& g):water(w),geometry(g){
        for(int component=0;component<3;++component)
            for(int z=0;z<LocalWater::Side;++z)
                for(int y=0;y<LocalWater::Side;++y)
                    for(int x=0;x<LocalWater::Side;++x){
                        const int p[3]={x,y,z};
                        const int face=LocalWater::index(x,y,z);
                        if(p[component]==LocalWater::Side-1)continue;
                        Vec loIndex{x*1.,y*1.,z*1.},hiIndex{x+1.,y+1.,z+1.};
                        loIndex[component]+=.5;hiIndex[component]+=.5;
                        Vec leftHi=hiIndex,rightLo=loIndex;
                        leftHi[component]-=.5;rightLo[component]+=.5;
                        const Box leftBox{
                            waterLatticePoint(w.origin,offset,loIndex.x,loIndex.y,loIndex.z,w.cellSize),
                            waterLatticePoint(w.origin,offset,leftHi.x,leftHi.y,leftHi.z,w.cellSize)};
                        const Box rightBox{
                            waterLatticePoint(w.origin,offset,rightLo.x,rightLo.y,rightLo.z,w.cellSize),
                            waterLatticePoint(w.origin,offset,hiIndex.x,hiIndex.y,hiIndex.z,w.cellSize)};
                        const auto left=measureWetBox(world,wet,leftBox,true,false,false,false);
                        const auto right=measureWetBox(world,wet,rightBox,true,false,false,false);
                        if(!left.valid||!right.valid){valid=false;return;}
                        for(int axis=0;axis<3;++axis)for(int side=0;side<2;++side){
                            area[component][0][axis][side][face]=left.face[2*axis+side];
                            area[component][1][axis][side][face]=right.face[2*axis+side];
                            const double expected=axis==component?
                                (side==0?left.face[2*axis+side]:right.face[2*axis+side]):
                                left.face[2*axis+side]+right.face[2*axis+side];
                            if(std::abs(expected-g.dualBoundaryArea[component][axis][side][face])>
                               1e-9*std::max(1.,w.cellSize*w.cellSize)){valid=false;return;}
                        }
                    }
    }
    std::optional<double> operator()(int component,int axis,int side,int face)const{
        if(!valid||component<0||component>=3||axis<0||axis>=3||side<0||side>=2||
           face<0||face>=LocalWater::Count)return {};
        const int p[3]={face%LocalWater::Side,face/LocalWater::Side%LocalWater::Side,
                        face/(LocalWater::Side*LocalWater::Side)};
        auto velocity=[&](int q[3]){
            if(q[0]<0||q[0]>=LocalWater::Side||q[1]<0||q[1]>=LocalWater::Side||
               q[2]<0||q[2]>=LocalWater::Side)return 0.;
            const int id=LocalWater::index(q[0],q[1],q[2]);
            return geometry.faceOpen(axis,id)?water.velocity[id][axis]:0.;
        };
        if(axis==component){
            int q[3]={p[0],p[1],p[2]};
            if(side==1)++q[component];
            int lower[3]={q[0],q[1],q[2]},upper[3]={q[0],q[1],q[2]};
            --lower[component];
            return .5*(velocity(lower)+velocity(upper));
        }
        const double leftArea=area[component][0][axis][side][face];
        const double rightArea=area[component][1][axis][side][face];
        const double total=leftArea+rightArea;
        if(!std::isfinite(total)||total<0.)return {};
        if(total==0.)return 0.;
        int left[3]={p[0],p[1],p[2]},right[3]={p[0],p[1],p[2]};
        ++right[component];
        if(side==0){--left[axis];--right[axis];}
        const double leftVelocity=velocity(left),rightVelocity=velocity(right);
        const double value=(leftArea*leftVelocity+rightArea*rightVelocity)/total;
        if(!std::isfinite(value))return {};
        return value;
    }
};
int main(){
    LabWorld world(true);
    double surface=-1e30;
    for(int z=-10;z<=-2;++z)for(int x=-4;x<=4;++x)
        surface=std::max(surface,world.base[(z+TerrainRadius)*GridStride+x+TerrainRadius]);
    surface+=1.35;
    const WetFootprint wet{-4,4,-10,-2,surface};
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
    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));
    assert(geometry.partialCells>0&&geometry.freeSurfaceCells>0&&length(geometry.waterToWorld)>0.);
    MacDualBoundarySampler<CutFaceGeometry> sampler{water,geometry};
    Rt0HalfPatchSampler partialRt0{world,wet,water,offset,geometry};
    assert(partialRt0.valid);

    // Exercise the production MAC sampler at generated dual-patch centroids.
    // A general 3D affine field must reproduce after world-to-local conversion.
    unsigned sampledAxes=0;
    double affineSamplerMaxError=0.;
    const Vec affineGradient{.125,-.0625,.03125};
    constexpr double affineIntercept=.375;
    for(int axis=0;axis<3;++axis){
        const auto target=findTarget(geometry,water,axis,false);
        assert(target);
        for(int face=0;face<LocalWater::Count;++face){
            water.velocity[face][axis]=0.;
            if(!geometry.faceOpen(axis,face))continue;
            const int x=face%LocalWater::Side;
            const int y=face/LocalWater::Side%LocalWater::Side;
            const int z=face/(LocalWater::Side*LocalWater::Side);
            Vec dofPoint=water.origin+Vec{x+.5,y+.5,z+.5}*water.cellSize;
            dofPoint[axis]+=.5*water.cellSize;
            water.velocity[face][axis]=affineIntercept+dot(affineGradient,dofPoint);
        }
        const auto sampled=sampler(target->component,axis,target->side,target->face);
        assert(sampled);
        const double expected=affineIntercept+dot(affineGradient,target->localPoint);
        const double error=std::abs(*sampled-expected);
        affineSamplerMaxError=std::max(affineSamplerMaxError,error);
        near(*sampled,expected,2e-12,"generated-world MAC 3D affine interpolation");
        ++sampledAxes;
        for(auto& velocity:water.velocity)velocity[axis]=0.;
    }
    assert(sampledAxes==3);

    // The production transport operator must accept the real generated
    // geometry and sampler for a zero-flow field, including all reciprocal
    // dual patches and the current geometry identity.
    const auto zero=CutCellTransport{}.advance(water,geometry,sampler,world,wet,offset,Step,.45,1e-8);
    assert(zero.accepted&&zero.activeDofs>0&&zero.internalEdges>0);
    near(zero.maxMassDivergence,0.,0.,"zero-flow mass divergence");
    near(zero.maxCourant,0.,0.,"zero-flow CFL");
    near(zero.energyBefore,0.,0.,"zero-flow initial energy");
    near(zero.energyAfter,0.,0.,"zero-flow final energy");
    const auto rt0Zero=CutCellTransport{}.advance(
        water,geometry,partialRt0,world,wet,offset,Step,.45,1e-8);
    assert(rt0Zero.accepted&&rt0Zero.activeDofs==zero.activeDofs&&
           rt0Zero.internalEdges==zero.internalEdges);
    near(rt0Zero.maxMassDivergence,0.,0.,"RT0 zero-flow mass divergence");

    // A constant nonzero normal field must not leak through a positive
    // boundary patch whose neighboring dual DOF is inactive.
    const auto boundary=findTarget(geometry,water,0,true,false);
    assert(boundary);
    for(int face=0;face<LocalWater::Count;++face)
        water.velocity[face].x=geometry.faceOpen(0,face)?.05:0.;
    const auto boundarySample=sampler(boundary->component,0,boundary->side,boundary->face);
    assert(boundarySample&&*boundarySample>1e-12);
    const auto beforeBoundary=water.velocity;
    const auto blocked=CutCellTransport{}.advance(water,geometry,sampler,world,wet,offset,Step,.45,1e-8);
    assert(!blocked.accepted&&blocked.failure==CutCellTransport::Failure::BoundaryFlux);
    assert(water.velocity==beforeBoundary);

    // Locate a positive RT0 boundary flux using the same constant field and
    // verify the half-patch sampler also rejects it without mutation.
    std::optional<Target> rt0Boundary;
    double rt0BoundarySample=0.;
    const double areaTolerance=1e-10*water.cellSize*water.cellSize;
    const int stride[3]={1,LocalWater::Side,LocalWater::Side*LocalWater::Side};
    for(int component=0;component<3&&!rt0Boundary;++component)
        for(int face=0;face<LocalWater::Count&&!rt0Boundary;++face){
            if(!geometry.faceOpen(component,face))continue;
            const int p[3]={face%LocalWater::Side,face/LocalWater::Side%LocalWater::Side,
                            face/(LocalWater::Side*LocalWater::Side)};
            for(int side=0;side<2&&!rt0Boundary;++side){
                if(geometry.dualBoundaryArea[component][0][side][face]<=areaTolerance)continue;
                const int n=p[0]+(side?1:-1);
                if(n>=0&&n<LocalWater::Side){
                    const int neighbor=face+(side?stride[0]:-stride[0]);
                    if(geometry.faceOpen(component,neighbor))continue;
                }
                const auto sampled=partialRt0(component,0,side,face);
                if(sampled&&*sampled>1e-12){
                    rt0Boundary=Target{component,0,side,face,{}};
                    rt0BoundarySample=*sampled;
                }
            }
        }
    assert(rt0Boundary);
    const auto beforeRt0Boundary=water.velocity;
    const auto rt0Blocked=CutCellTransport{}.advance(
        water,geometry,partialRt0,world,wet,offset,Step,.45,1e-8);
    assert(!rt0Blocked.accepted&&rt0Blocked.failure==CutCellTransport::Failure::BoundaryFlux);
    assert(water.velocity==beforeRt0Boundary);
    water.velocity.fill(Vec{});

    // Probe a nonzero discrete streamfunction loop using the real MAC field.
    // This is deliberately exploratory: either the generated dual geometry
    // accepts the closed circulation with conservative transport, or it
    // rejects at a named closed-boundary / dual-divergence gate with rollback.
    struct Vortex {int axisA{},axisB{},ab{},a{},b{},x{},y{},z{};};
    std::optional<Vortex> vortex;
    const double fullVolume=water.cellSize*water.cellSize*water.cellSize;
    const double fullArea=water.cellSize*water.cellSize;
    const double vortexAreaTolerance=1e-10*fullArea;
    // Search all three coordinate planes for a four-face streamfunction loop
    // that actually touches partial terrain geometry, not just the first XY cell.
    for(int axisA=0;axisA<3&&!vortex;++axisA)
        for(int axisB=axisA+1;axisB<3&&!vortex;++axisB)
            for(int z=2;z<LocalWater::Side-2&&!vortex;++z)
                for(int y=2;y<LocalWater::Side-2&&!vortex;++y)
                    for(int x=2;x<LocalWater::Side-2&&!vortex;++x){
                        int pAB[3]={x,y,z},pA[3]={x,y,z},pB[3]={x,y,z};
                        --pAB[axisA];--pAB[axisB];--pA[axisA];--pB[axisB];
                        const int ab=LocalWater::index(pAB[0],pAB[1],pAB[2]);
                        const int a=LocalWater::index(pA[0],pA[1],pA[2]);
                        const int b=LocalWater::index(pB[0],pB[1],pB[2]);
                        if(!geometry.faceOpen(axisA,ab)||!geometry.faceOpen(axisA,a)||
                           !geometry.faceOpen(axisB,ab)||!geometry.faceOpen(axisB,b))continue;
                        const double areas[4]={
                            geometry.apertureArea[axisA][ab],geometry.apertureArea[axisA][a],
                            geometry.apertureArea[axisB][ab],geometry.apertureArea[axisB][b]};
                        if(std::min({areas[0],areas[1],areas[2],areas[3]})<=vortexAreaTolerance)continue;
                        const double volumes[4]={
                            geometry.dualVolume[axisA][ab],geometry.dualVolume[axisA][a],
                            geometry.dualVolume[axisB][ab],geometry.dualVolume[axisB][b]};
                        bool partial=false;
                        for(double volume:volumes)
                            partial=partial||(volume>0.&&volume<fullVolume*(1.-1e-9));
                        for(double area:areas)partial=partial||(area<fullArea*(1.-1e-9));
                        if(!partial)continue;
                        vortex=Vortex{axisA,axisB,ab,a,b,x,y,z};
                    }
    int vortexFailure=-1;double vortexDivergence=0.,vortexCourant=0.;
    bool vortexAccepted=false,vortexRollback=false;
    int partialRt0Failure=-1;double partialRt0Divergence=0.,partialRt0Courant=0.;
    bool partialRt0Accepted=false,partialRt0Rollback=false;
    double vortexPrimalDivergence=0.;
    if(vortex){
        const double areas[4]={
            geometry.apertureArea[vortex->axisA][vortex->ab],
            geometry.apertureArea[vortex->axisA][vortex->a],
            geometry.apertureArea[vortex->axisB][vortex->ab],
            geometry.apertureArea[vortex->axisB][vortex->b]};
        const double flux=.05*std::min({areas[0],areas[1],areas[2],areas[3]});
        water.velocity[vortex->ab][vortex->axisA]=flux/areas[0];
        water.velocity[vortex->a][vortex->axisA]=-flux/areas[1];
        water.velocity[vortex->ab][vortex->axisB]=-flux/areas[2];
        water.velocity[vortex->b][vortex->axisB]=flux/areas[3];
        // Use aperture-integrated streamfunction fluxes, so the input field is
        // genuinely divergence-free on the clipped primal MAC mesh.
        for(int z=0;z<LocalWater::Side;++z)
            for(int y=0;y<LocalWater::Side;++y)
                for(int x=0;x<LocalWater::Side;++x){
                    const int p[3]={x,y,z},id=LocalWater::index(x,y,z);
                    const double volume=geometry.cellVolume[id];
                    if(volume<=0.)continue;
                    double net=0.;
                    for(int axis=0;axis<3;++axis){
                        net+=geometry.apertureArea[axis][id]*water.velocity[id][axis];
                        if(p[axis]>0){
                            int q[3]={x,y,z};--q[axis];
                            const int neighbor=LocalWater::index(q[0],q[1],q[2]);
                            net-=geometry.apertureArea[axis][neighbor]*water.velocity[neighbor][axis];
                        }
                    }
                    vortexPrimalDivergence=std::max(vortexPrimalDivergence,std::abs(net/volume));
                }
        assert(vortexPrimalDivergence<1e-10);
        const auto beforeVortex=water.velocity;
        const auto report=CutCellTransport{}.advance(water,geometry,sampler,world,wet,offset,Step,.45,1e-8);
        vortexAccepted=report.accepted;
        vortexFailure=static_cast<int>(report.failure);
        vortexDivergence=report.maxMassDivergence;
        vortexCourant=report.maxCourant;
        if(report.accepted){
            for(int axis=0;axis<3;++axis)
                near(report.momentumAfter[axis],report.momentumBefore[axis],
                     1e-10*std::max(1.,std::abs(report.momentumBefore[axis])),
                     "generated-world vortex momentum conservation");
            assert(report.energyAfter<=report.energyBefore+1e-10*std::max(1.,report.energyBefore));
        }else{
            assert(report.failure==CutCellTransport::Failure::BoundaryFlux||
                   report.failure==CutCellTransport::Failure::AdvectingFieldDivergence);
            vortexRollback=water.velocity==beforeVortex;
            assert(vortexRollback);
        }
        water.velocity=beforeVortex;
        const auto beforePartialRt0=water.velocity;
        const auto partialRt0Report=CutCellTransport{}.advance(
            water,geometry,partialRt0,world,wet,offset,Step,.45,1e-8);
        partialRt0Accepted=partialRt0Report.accepted;
        partialRt0Failure=static_cast<int>(partialRt0Report.failure);
        partialRt0Divergence=partialRt0Report.maxMassDivergence;
        partialRt0Courant=partialRt0Report.maxCourant;
        if(partialRt0Report.accepted){
            for(int axis=0;axis<3;++axis)
                near(partialRt0Report.momentumAfter[axis],partialRt0Report.momentumBefore[axis],
                     1e-10*std::max(1.,std::abs(partialRt0Report.momentumBefore[axis])),
                     "partial RT0 vortex momentum conservation");
            assert(partialRt0Report.energyAfter<=partialRt0Report.energyBefore+
                   1e-10*std::max(1.,partialRt0Report.energyBefore));
        }else{
            assert(partialRt0Report.failure==CutCellTransport::Failure::BoundaryFlux||
                   partialRt0Report.failure==CutCellTransport::Failure::AdvectingFieldDivergence);
            partialRt0Rollback=water.velocity==beforePartialRt0;
            assert(partialRt0Rollback);
        }
        water.velocity=beforePartialRt0;
    }

    // Full-cell control: the same production sampler and transport
    // operator must also carry a nonzero closed MAC circulation in a flat,
    // fully submerged interior patch. This separates generic dual-grid
    // compatibility from the partial-terrain boundary gate above.
    bool flatVortexCandidate=false,flatVortexAccepted=false,flatVortexRollback=false;
    int flatVortexFailure=-1,flatVortexX=-1,flatVortexY=-1,flatVortexZ=-1;
    int pointVortexFailure=-1;
    double flatVortexDivergence=0.,flatVortexCourant=0.,flatPrimalDivergence=0.;
    double pointVortexDivergence=0.,pointVortexCourant=0.;
    bool pointVortexRollback=false,pointVortexAccepted=false;
    int flatActiveDofs=0,flatInternalEdges=0;
    {
        LabWorld flatWorld(true);flatWorld.base.fill(-100.);flatWorld.resources=1000000;
        const WetFootprint flatWet{-5,5,-11,-1,110.};
        LocalWater flatWater(.75,{-4.5,-5.25,-10.5});
        const Vec flatOffset{.25,100.,-.25};
        const auto flatGeometry=measureCutFaceGeometry(flatWorld,flatWet,flatWater,flatOffset);
        assert(flatGeometry.valid&&flatGeometry.matches(flatWorld,flatWet,flatWater,flatOffset));
        MacDualBoundarySampler<CutFaceGeometry> flatSampler{flatWater,flatGeometry};
        const double fullVolume=flatWater.cellSize*flatWater.cellSize*flatWater.cellSize;
        const double fullArea=flatWater.cellSize*flatWater.cellSize;
        assert(flatGeometry.wetCells==LocalWater::Count&&flatGeometry.partialCells==0&&
               flatGeometry.partialFaces==0&&flatGeometry.freeSurfaceCells==0);
        const int x=5,y=3,z=5;
        const int a=LocalWater::index(x-1,y-1,z);
        const int b=LocalWater::index(x,y-1,z);
        const int d=LocalWater::index(x-1,y,z);
        assert(flatGeometry.faceOpen(0,a)&&flatGeometry.faceOpen(0,d)&&
               flatGeometry.faceOpen(1,a)&&flatGeometry.faceOpen(1,b));
        for(const auto& [component,id]:std::array<std::pair<int,int>,4>{{{0,a},{0,d},{1,a},{1,b}}}){
            near(flatGeometry.dualVolume[component][id],fullVolume,1e-12,"full support dual volume");
            near(flatGeometry.apertureArea[component][id],fullArea,1e-12,"full support aperture");
            for(int normal=0;normal<3;++normal)for(int side=0;side<2;++side)
                near(flatGeometry.dualBoundaryArea[component][normal][side][id],fullArea,1e-12,
                     "full support dual patch");
            for(int normal=0;normal<3;++normal)for(int side=0;side<2;++side){
                const Vec worldPoint=flatGeometry.dualBoundaryCentroid[component][normal][side][id];
                const Vec point=worldPoint-flatGeometry.waterToWorld;
                const Vec q=(point-flatWater.origin)/flatWater.cellSize;
                int lo[3];double fraction[3];
                for(int axis=0;axis<3;++axis){
                    const double g=q[axis]-(axis==normal?1.:.5);
                    lo[axis]=int(std::floor(g));fraction[axis]=g-lo[axis];
                }
                for(int mask=0;mask<8;++mask){
                    const double weight=((mask&1)?fraction[0]:1.-fraction[0])*
                        ((mask&2)?fraction[1]:1.-fraction[1])*
                        ((mask&4)?fraction[2]:1.-fraction[2]);
                    if(weight<=1e-12)continue;
                    const int sx=lo[0]+(mask&1),sy=lo[1]+((mask>>1)&1),
                              sz=lo[2]+((mask>>2)&1);
                    assert(sx>=0&&sx<LocalWater::Side&&sy>=0&&sy<LocalWater::Side&&
                           sz>=0&&sz<LocalWater::Side);
                    assert(flatGeometry.faceOpen(normal,LocalWater::index(sx,sy,sz)));
                }
            }
        }
        flatVortexCandidate=true;flatVortexX=x;flatVortexY=y;flatVortexZ=z;
        constexpr double speed=.05;
        flatWater.velocity[a].x=speed;
        flatWater.velocity[d].x=-speed;
        flatWater.velocity[a].y=-speed;
        flatWater.velocity[b].y=speed;
        // Independently verify that this four-face streamfunction loop
        // has zero primal MAC divergence before asking the dual operator to
        // consume it. The later dual residual is therefore not a bad input
        // field or a boundary-crossing primal source.
        flatPrimalDivergence=0.;
        for(int z=0;z<LocalWater::Side;++z)
            for(int y=0;y<LocalWater::Side;++y)
                for(int x=0;x<LocalWater::Side;++x){
                    const int i=LocalWater::index(x,y,z);
                    const double uxRight=flatWater.velocity[i].x;
                    const double uxLeft=x>0?flatWater.velocity[LocalWater::index(x-1,y,z)].x:0.;
                    const double uyTop=flatWater.velocity[i].y;
                    const double uyBottom=y>0?flatWater.velocity[LocalWater::index(x,y-1,z)].y:0.;
                    flatPrimalDivergence=std::max(flatPrimalDivergence,
                        std::abs((uxRight-uxLeft+uyTop-uyBottom)/flatWater.cellSize));
                }
        near(flatPrimalDivergence,0.,1e-12,"flat full-cell primal MAC divergence");
        const auto beforeFlatVortex=flatWater.velocity;
        struct FluxDiagnostic {
            bool valid{true};double maxDivergence{};int component{-1},face{-1};
            std::array<double,6> signedFlux{};
        };
        const auto diagnoseFlux=[&](const auto& patchSampler){
            FluxDiagnostic result;
            for(int component=0;component<3;++component)
                for(int face=0;face<LocalWater::Count;++face){
                    if(!flatGeometry.faceOpen(component,face))continue;
                    const double volume=flatGeometry.dualVolume[component][face];
                    if(!std::isfinite(volume)||volume<=0.){result.valid=false;return result;}
                    double net=0.;std::array<double,6> flux{};
                    for(int normal=0;normal<3;++normal)for(int side=0;side<2;++side){
                        const double area=flatGeometry.dualBoundaryArea[component][normal][side][face];
                        if(!std::isfinite(area)||area<0.){result.valid=false;return result;}
                        if(area==0.)continue;
                        const auto velocity=patchSampler(component,normal,side,face);
                        if(!velocity||!std::isfinite(*velocity)){result.valid=false;return result;}
                        const double signedValue=(side?1.:-1.)*area*(*velocity);
                        flux[2*normal+side]=signedValue;net+=signedValue;
                    }
                    const double divergence=std::abs(net/volume);
                    if(!std::isfinite(divergence)){result.valid=false;return result;}
                    if(divergence>result.maxDivergence){
                        result.maxDivergence=divergence;result.component=component;
                        result.face=face;result.signedFlux=flux;
                    }
                }
            return result;
        };
        const auto flatReport=CutCellTransport{}.advance(
            flatWater,flatGeometry,flatSampler,flatWorld,flatWet,flatOffset,Step,.45,1e-8);
        pointVortexFailure=static_cast<int>(flatReport.failure);
        pointVortexDivergence=flatReport.maxMassDivergence;
        pointVortexCourant=flatReport.maxCourant;
        flatActiveDofs=flatReport.activeDofs;flatInternalEdges=flatReport.internalEdges;
        if(flatReport.accepted){
            for(int axis=0;axis<3;++axis)
                near(flatReport.momentumAfter[axis],flatReport.momentumBefore[axis],
                     1e-10*std::max(1.,std::abs(flatReport.momentumBefore[axis])),
                     "flat generated-world vortex momentum conservation");
            assert(flatReport.energyAfter<=flatReport.energyBefore+
                   1e-10*std::max(1.,flatReport.energyBefore));
        }else{
            assert(flatReport.failure==CutCellTransport::Failure::AdvectingFieldDivergence);
            pointVortexRollback=flatWater.velocity==beforeFlatVortex;
            assert(pointVortexRollback);
        }
        pointVortexAccepted=flatReport.accepted;
        flatWater.velocity=beforeFlatVortex;
        const auto pointFluxDiagnostic=diagnoseFlux(flatSampler);

        // Compare an area-integrated RT0 reference on the exact same field.
        // A zero-divergence primal MAC field is pointwise solenoidal under this
        // reconstruction, so every clipped dual half-volume should also close.
        Rt0HalfPatchSampler rt0{flatWorld,flatWet,flatWater,flatOffset,flatGeometry};
        assert(rt0.valid);
        const auto rt0Before=flatWater.velocity;
        const auto rt0Report=CutCellTransport{}.advance(
            flatWater,flatGeometry,rt0,flatWorld,flatWet,flatOffset,Step,.45,1e-8);
        if(rt0Report.accepted){
            for(int axis=0;axis<3;++axis)
                near(rt0Report.momentumAfter[axis],rt0Report.momentumBefore[axis],
                     1e-10*std::max(1.,std::abs(rt0Report.momentumBefore[axis])),
                     "RT0 generated-world vortex momentum conservation");
            assert(rt0Report.energyAfter<=rt0Report.energyBefore+
                   1e-10*std::max(1.,rt0Report.energyBefore));
        }else{
            assert(rt0Report.failure==CutCellTransport::Failure::BoundaryFlux||
                   rt0Report.failure==CutCellTransport::Failure::AdvectingFieldDivergence);
            assert(flatWater.velocity==rt0Before);
        }
        flatVortexFailure=static_cast<int>(rt0Report.failure);
        flatVortexDivergence=rt0Report.maxMassDivergence;
        flatVortexCourant=rt0Report.maxCourant;
        flatVortexAccepted=rt0Report.accepted;
        flatVortexRollback=!rt0Report.accepted&&flatWater.velocity==rt0Before;
        flatWater.velocity=rt0Before;
        const auto rt0FluxDiagnostic=diagnoseFlux(rt0);
        std::cout<<"FLAT_SUPPORT point_max_div="<<pointFluxDiagnostic.maxDivergence
            <<" point_max_dof="<<pointFluxDiagnostic.component<<","<<pointFluxDiagnostic.face
            <<" point_fluxes="<<pointFluxDiagnostic.signedFlux[0]<<","<<pointFluxDiagnostic.signedFlux[1]
            <<","<<pointFluxDiagnostic.signedFlux[2]<<","<<pointFluxDiagnostic.signedFlux[3]
            <<","<<pointFluxDiagnostic.signedFlux[4]<<","<<pointFluxDiagnostic.signedFlux[5]
            <<" rt0_max_div="<<rt0FluxDiagnostic.maxDivergence
            <<" rt0_max_dof="<<rt0FluxDiagnostic.component<<","<<rt0FluxDiagnostic.face
            <<" rt0_fluxes="<<rt0FluxDiagnostic.signedFlux[0]<<","<<rt0FluxDiagnostic.signedFlux[1]
            <<","<<rt0FluxDiagnostic.signedFlux[2]<<","<<rt0FluxDiagnostic.signedFlux[3]
            <<","<<rt0FluxDiagnostic.signedFlux[4]<<","<<rt0FluxDiagnostic.signedFlux[5]
            <<" point_diag_valid="<<(pointFluxDiagnostic.valid?1:0)
            <<" point_report_max_div="<<pointVortexDivergence
            <<" rt0_diag_valid="<<(rt0FluxDiagnostic.valid?1:0)
            <<" rt0_report_max_div="<<flatVortexDivergence
            <<" point_accepted="<<(pointVortexAccepted?1:0)
            <<" rt0_accepted="<<(flatVortexAccepted?1:0)<<" full_support=1"<<std::endl;
    }

    // Partial free-surface control: a horizontal closed circulation in a
    // half-wet layer is tangent to the free surface. This tests RT0 flux
    // compatibility on positive partial dual volumes, not just full cells.
    bool surfaceLoopFound=false,surfacePointAccepted=false,surfaceRt0Accepted=false,surfaceRt0Rollback=false;
    int surfacePointFailure=-1,surfaceRt0Failure=-1,surfaceX=-1,surfaceZ=-1;
    double surfacePartialVolume=0.,surfacePrimalFluxResidual=0.;
    double surfacePointDivergence=0.,surfacePointCfl=0.;
    double surfaceRt0Divergence=0.,surfaceRt0Cfl=0.;
    int surfaceActiveDofs=0,surfaceInternalEdges=0;
    {
        LabWorld surfaceWorld(true);surfaceWorld.base.fill(-100.);surfaceWorld.resources=1000000;
        const WetFootprint surfaceWet{-4,4,-10,-2,0.};
        LocalWater surfaceWater(.75,{-4.5,-5.25,-10.5});
        const Vec surfaceOffset{.25,.375,-.25};
        const auto surfaceGeometry=measureCutFaceGeometry(surfaceWorld,surfaceWet,surfaceWater,surfaceOffset);
        assert(surfaceGeometry.valid&&surfaceGeometry.matches(surfaceWorld,surfaceWet,surfaceWater,surfaceOffset));
        MacDualBoundarySampler<CutFaceGeometry> surfacePointSampler{surfaceWater,surfaceGeometry};
        Rt0HalfPatchSampler surfaceRt0Sampler{surfaceWorld,surfaceWet,surfaceWater,surfaceOffset,surfaceGeometry};
        assert(surfaceRt0Sampler.valid);
        const double fullVolume=surfaceWater.cellSize*surfaceWater.cellSize*surfaceWater.cellSize;
        const int layer=6; // world y = [-0.375, +0.375], half below the y=0 free surface
        for(int z=4;z<LocalWater::Side-2&&!surfaceLoopFound;++z)
            for(int x=4;x<LocalWater::Side-2&&!surfaceLoopFound;++x){
                const int a=LocalWater::index(x-1,layer,z-1);
                const int b=LocalWater::index(x,layer,z-1);
                const int d=LocalWater::index(x-1,layer,z);
                if(!surfaceGeometry.faceOpen(0,a)||!surfaceGeometry.faceOpen(0,d)||
                   !surfaceGeometry.faceOpen(2,a)||!surfaceGeometry.faceOpen(2,b))continue;
                const double va=surfaceGeometry.dualVolume[0][a];
                const double vd=surfaceGeometry.dualVolume[0][d];
                const double vzA=surfaceGeometry.dualVolume[2][a];
                const double vzB=surfaceGeometry.dualVolume[2][b];
                if(!(va>0.&&va<fullVolume*(1.-1e-9)&&vd>0.&&vd<fullVolume*(1.-1e-9)&&
                     vzA>0.&&vzA<fullVolume*(1.-1e-9)&&vzB>0.&&vzB<fullVolume*(1.-1e-9)))continue;
                const double axA=surfaceGeometry.apertureArea[0][a];
                const double axD=surfaceGeometry.apertureArea[0][d];
                const double azA=surfaceGeometry.apertureArea[2][a];
                const double azB=surfaceGeometry.apertureArea[2][b];
                if(std::min({axA,axD,azA,azB})<=1e-10*surfaceWater.cellSize*surfaceWater.cellSize)continue;
                const double flux=.05*std::min({axA,axD,azA,azB});
                surfaceWater.velocity[a].x=flux/axA;
                surfaceWater.velocity[d].x=-flux/axD;
                surfaceWater.velocity[a].z=-flux/azA;
                surfaceWater.velocity[b].z=flux/azB;
                surfaceLoopFound=true;surfaceX=x;surfaceZ=z;
                surfacePartialVolume=std::min({va,vd,vzA,vzB});
            }
        assert(surfaceLoopFound);
        // Independently verify the cut-cell primal face-flux divergence is zero.
        for(int z=0;z<LocalWater::Side;++z)
            for(int y=0;y<LocalWater::Side;++y)
                for(int x=0;x<LocalWater::Side;++x){
                    const int i=LocalWater::index(x,y,z);
                    const double rightX=surfaceGeometry.apertureArea[0][i]*surfaceWater.velocity[i].x;
                    const double leftX=x>0?
                        surfaceGeometry.apertureArea[0][LocalWater::index(x-1,y,z)]*
                        surfaceWater.velocity[LocalWater::index(x-1,y,z)].x:0.;
                    const double frontZ=surfaceGeometry.apertureArea[2][i]*surfaceWater.velocity[i].z;
                    const double backZ=z>0?
                        surfaceGeometry.apertureArea[2][LocalWater::index(x,y,z-1)]*
                        surfaceWater.velocity[LocalWater::index(x,y,z-1)].z:0.;
                    surfacePrimalFluxResidual=std::max(surfacePrimalFluxResidual,
                        std::abs(rightX-leftX+frontZ-backZ));
                }
        near(surfacePrimalFluxResidual,0.,1e-12,"half-wet primal cut-cell flux divergence");
        const auto surfaceBefore=surfaceWater.velocity;
        const auto pointReport=CutCellTransport{}.advance(
            surfaceWater,surfaceGeometry,surfacePointSampler,surfaceWorld,surfaceWet,surfaceOffset,Step,.45,1e-8);
        surfacePointAccepted=pointReport.accepted;
        surfacePointFailure=static_cast<int>(pointReport.failure);
        surfacePointDivergence=pointReport.maxMassDivergence;
        surfacePointCfl=pointReport.maxCourant;
        if(pointReport.accepted){
            for(int axis=0;axis<3;++axis)
                near(pointReport.momentumAfter[axis],pointReport.momentumBefore[axis],
                     1e-10*std::max(1.,std::abs(pointReport.momentumBefore[axis])),
                     "half-wet point-sampler momentum conservation");
            assert(pointReport.energyAfter<=pointReport.energyBefore+
                   1e-10*std::max(1.,pointReport.energyBefore));
        }else{
            assert(pointReport.failure==CutCellTransport::Failure::AdvectingFieldDivergence||
                   pointReport.failure==CutCellTransport::Failure::BoundaryFlux);
            assert(surfaceWater.velocity==surfaceBefore);
        }
        surfaceWater.velocity=surfaceBefore;
        const auto rt0Report=CutCellTransport{}.advance(
            surfaceWater,surfaceGeometry,surfaceRt0Sampler,surfaceWorld,surfaceWet,surfaceOffset,Step,.45,1e-8);
        surfaceRt0Accepted=rt0Report.accepted;
        surfaceRt0Failure=static_cast<int>(rt0Report.failure);
        surfaceRt0Divergence=rt0Report.maxMassDivergence;
        surfaceRt0Cfl=rt0Report.maxCourant;
        surfaceActiveDofs=rt0Report.activeDofs;surfaceInternalEdges=rt0Report.internalEdges;
        if(rt0Report.accepted){
            for(int axis=0;axis<3;++axis)
                near(rt0Report.momentumAfter[axis],rt0Report.momentumBefore[axis],
                     1e-10*std::max(1.,std::abs(rt0Report.momentumBefore[axis])),
                     "half-wet RT0 momentum conservation");
            assert(rt0Report.energyAfter<=rt0Report.energyBefore+
                   1e-10*std::max(1.,rt0Report.energyBefore));
        }else{
            assert(rt0Report.failure==CutCellTransport::Failure::BoundaryFlux||
                   rt0Report.failure==CutCellTransport::Failure::AdvectingFieldDivergence);
            surfaceRt0Rollback=surfaceWater.velocity==surfaceBefore;
            assert(surfaceRt0Rollback);
        }
    }

    // A terrain edit on a watched page must reject before publishing any
    // transport candidate, even when the velocity field is otherwise valid.
    bool edited=false;
    for(int z=-9;z<=-3&&!edited;++z)for(int x=-3;x<=3&&!edited;++x){
        if(std::abs(x-blockX)<=2&&std::abs(z-blockZ)<=2)continue;
        edited=world.edit({double(x),0.,double(z)},-1,{20,0,20});
    }
    assert(edited);
    const auto beforeStale=water.velocity;
    const auto stale=CutCellTransport{}.advance(water,geometry,sampler,world,wet,offset,Step,.45,1e-8);
    assert(!stale.accepted&&stale.failure==CutCellTransport::Failure::GeometryChanged);
    assert(water.velocity==beforeStale);

    std::cout<<"NEXUS_GENERATED_WORLD_TRANSPORT geometry_partial_cells="<<geometry.partialCells
        <<" free_surface_cells="<<geometry.freeSurfaceCells<<" sampled_axes="<<sampledAxes
        <<" affine_sampler_max_error="<<affineSamplerMaxError
        <<" zero_active_dofs="<<zero.activeDofs<<" zero_internal_edges="<<zero.internalEdges
        <<" zero_max_mass_divergence="<<zero.maxMassDivergence<<" zero_cfl="<<zero.maxCourant
        <<" boundary_sample_mps="<<*boundarySample<<" boundary_rejected=1 boundary_rollback=1"
        <<" rt0_boundary_sample_mps="<<rt0BoundarySample<<" rt0_boundary_rejected=1 rt0_boundary_rollback=1"
        <<" rt0_zero_active_dofs="<<rt0Zero.activeDofs<<" rt0_zero_internal_edges="<<rt0Zero.internalEdges
        <<" vortex_candidate="<<(vortex?1:0)
        <<" vortex_region="<<(vortex?"partial":"none")
        <<" vortex_xyz="<<(vortex?vortex->x:-1)<<","<<(vortex?vortex->y:-1)<<","<<(vortex?vortex->z:-1)
        <<" vortex_plane="<<(vortex?vortex->axisA:-1)<<","<<(vortex?vortex->axisB:-1)
        <<" vortex_primal_divergence="<<vortexPrimalDivergence
        <<" vortex_accepted="<<(vortexAccepted?1:0)<<" vortex_failure="<<vortexFailure
        <<" vortex_max_mass_divergence="<<vortexDivergence<<" vortex_cfl="<<vortexCourant
        <<" vortex_rollback="<<(vortexRollback?1:0)
        <<" partial_rt0_vortex_accepted="<<(partialRt0Accepted?1:0)
        <<" partial_rt0_vortex_failure="<<partialRt0Failure
        <<" partial_rt0_vortex_dual_divergence="<<partialRt0Divergence
        <<" partial_rt0_vortex_cfl="<<partialRt0Courant
        <<" partial_rt0_vortex_rollback="<<(partialRt0Rollback?1:0)
        <<" flat_vortex_candidate="<<(flatVortexCandidate?1:0)
        <<" flat_vortex_xyz="<<flatVortexX<<","<<flatVortexY<<","<<flatVortexZ
        <<" point_vortex_failure="<<pointVortexFailure
        <<" point_vortex_primal_divergence="<<flatPrimalDivergence
        <<" point_vortex_dual_divergence="<<pointVortexDivergence
        <<" point_vortex_cfl="<<pointVortexCourant
        <<" point_vortex_rollback="<<(pointVortexRollback?1:0)
        <<" rt0_vortex_accepted="<<(flatVortexAccepted?1:0)<<" rt0_vortex_failure="<<flatVortexFailure
        <<" rt0_vortex_dual_divergence="<<flatVortexDivergence<<" rt0_vortex_cfl="<<flatVortexCourant
        <<" flat_active_dofs="<<flatActiveDofs<<" flat_internal_edges="<<flatInternalEdges
        <<" rt0_vortex_rollback="<<(flatVortexRollback?1:0)
        <<" surface_loop_found="<<(surfaceLoopFound?1:0)<<" surface_loop_xz="<<surfaceX<<","<<surfaceZ
        <<" surface_min_dual_volume_m3="<<surfacePartialVolume
        <<" surface_primal_flux_residual="<<surfacePrimalFluxResidual
        <<" surface_point_accepted="<<(surfacePointAccepted?1:0)<<" surface_point_failure="<<surfacePointFailure
        <<" surface_point_dual_divergence="<<surfacePointDivergence<<" surface_point_cfl="<<surfacePointCfl
        <<" surface_rt0_accepted="<<(surfaceRt0Accepted?1:0)<<" surface_rt0_failure="<<surfaceRt0Failure
        <<" surface_rt0_dual_divergence="<<surfaceRt0Divergence<<" surface_rt0_cfl="<<surfaceRt0Cfl
        <<" surface_rt0_rollback="<<(surfaceRt0Rollback?1:0)
        <<" surface_active_dofs="<<surfaceActiveDofs<<" surface_internal_edges="<<surfaceInternalEdges
        <<" stale_rejected=1 stale_rollback=1"<<std::endl;
    std::cout<<"PASS generated LabWorld geometry -> production MAC sampler -> production transport acceptance/rejection boundary"<<std::endl;
}
