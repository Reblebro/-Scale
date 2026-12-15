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

    // Exercise the actual production MAC sampler at real generated dual-patch
    // centroids. A linear field in the sampled normal coordinate must reproduce
    // exactly after world-to-local offset conversion.
    unsigned sampledAxes=0;
    for(int axis=0;axis<3;++axis){
        const auto target=findTarget(geometry,water,axis,false);
        assert(target);
        constexpr double slope=.125,intercept=.375;
        for(int face=0;face<LocalWater::Count;++face){
            water.velocity[face][axis]=0.;
            if(!geometry.faceOpen(axis,face))continue;
            const int x=face%LocalWater::Side;
            const int y=face/LocalWater::Side%LocalWater::Side;
            const int z=face/(LocalWater::Side*LocalWater::Side);
            const int p[3]={x,y,z};
            const double faceCoordinate=water.origin[axis]+(p[axis]+1.)*water.cellSize;
            water.velocity[face][axis]=slope*faceCoordinate+intercept;
        }
        const auto sampled=sampler(target->component,axis,target->side,target->face);
        assert(sampled);
        near(*sampled,slope*target->localPoint[axis]+intercept,2e-12,
             "generated-world MAC linear interpolation");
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
    water.velocity.fill(Vec{});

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
        <<" zero_active_dofs="<<zero.activeDofs<<" zero_internal_edges="<<zero.internalEdges
        <<" zero_max_mass_divergence="<<zero.maxMassDivergence<<" zero_cfl="<<zero.maxCourant
        <<" boundary_sample_mps="<<*boundarySample<<" boundary_rejected=1 boundary_rollback=1"
        <<" stale_rejected=1 stale_rollback=1"<<std::endl;
    std::cout<<"PASS generated LabWorld geometry -> production MAC sampler -> production transport acceptance/rejection boundary"<<std::endl;
}
