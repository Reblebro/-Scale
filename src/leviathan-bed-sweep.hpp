#pragma once
#include "leviathan-finite-construction.hpp"

namespace leviathan {
// One canonical roof triangle extended vertically below the entire query.
// Its bottom is a computational cap, never a collidable seabed surface.
// The solid is convex even when adjacent roof triangles are not coplanar.
inline FiniteSweep sweepRoofTriangle(const RigidSwimBody& b,Vec half,
    const std::array<Vec,3>& roof,double bottom,double dt=Step){
    if(!contactBodyValid(b)||!finite(half)||half.x<=0||half.y<=0||half.z<=0||
       !std::isfinite(dt)||dt<0||dt>Step||!std::isfinite(bottom))return {};
    const auto q=b.orientation;
    if(std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1.)>1e-12)return {};
    const double radius=length(half);
    const Vec travel=b.body.velocity*dt;
    const double minY=b.body.position.y+std::min(0.,travel.y)-radius;
    if(!std::isfinite(radius)||!finite(travel)||!std::isfinite(minY)||bottom>=minY)return {};
    std::array<Vec,6> vertices;
    for(int i=0;i<3;++i){
        if(!finite(roof[i])||roof[i].y<=bottom)return {};
        vertices[i]=roof[i]-b.body.position;
        vertices[i+3]=Vec{roof[i].x,bottom,roof[i].z}-b.body.position;
        if(!finite(vertices[i])||!finite(vertices[i+3]))return {};
    }
    const Vec up{0,1,0};
    const Vec rawNormal=cross(roof[1]-roof[0],roof[2]-roof[0]);
    if(!finite(rawNormal)||std::abs(rawNormal.y)<=1e-15)return {};
    const std::array<Vec,3> basis{{{1,0,0},{0,1,0},{0,0,1}}};
    std::array<Vec,3> local;
    for(int i=0;i<3;++i)local[i]=scalevr::rotate(q,basis[i]);
    std::array<Vec,7> edges;
    edges[6]=up;
    for(int i=0;i<3;++i){
        edges[i]=roof[(i+1)%3]-roof[i];
        edges[i+3]={edges[i].x,0,edges[i].z};
    }
    // Face normals of both convex solids and all nonredundant edge cross
    // products. Horizontal bottom and vertical side edges are explicit.
    std::array<Vec,29> axes;
    unsigned count=0;
    for(auto a:local)axes[count++]=a;
    axes[count++]=rawNormal;axes[count++]=up;
    for(int i=0;i<3;++i)axes[count++]=cross(edges[i+3],up);
    for(auto a:local)for(auto e:edges)axes[count++]=cross(a,unit(e));
    const double omega=length(b.angularMomentum)/std::min({b.inertia.x,b.inertia.y,b.inertia.z});
    const double angular=radius*std::min(2.,omega*dt);
    if(!std::isfinite(omega)||!std::isfinite(angular))return {};
    const double tol=1e-12*std::max({half.x,half.y,half.z,length(edges[3]),length(edges[4]),length(edges[5])});
    bool overlap=true,touching=true,rotClear=false;
    double enter=0.,leave=1.,minDepth=std::numeric_limits<double>::infinity();
    Vec initialAxis{},entryAxis{};
    for(unsigned i=0;i<count;++i){
        auto n=axes[i];
        const double mag=length(n);
        if(!std::isfinite(mag))return {};
        if(mag<1e-12)continue;
        n=n/mag;
        double r=0.;for(int j=0;j<3;++j)r+=half[j]*std::abs(dot(n,local[j]));
        double lo=dot(vertices[0],n),hi=lo;
        for(auto p:vertices){const auto x=dot(p,n);lo=std::min(lo,x);hi=std::max(hi,x);}
        const double v=dot(travel,n);
        if(!std::isfinite(r)||!std::isfinite(lo)||!std::isfinite(hi)||!std::isfinite(v))return {};
        const double positive=r-lo,negative=hi+r,depth=std::min(positive,negative);
        if(depth<=tol)overlap=false;
        if(depth< -tol)touching=false;
        if(depth<minDepth){minDepth=depth;initialAxis=n*(positive<=negative?1.:-1.);}
        if(std::max(0.,v)+r+angular+tol<lo||std::min(0.,v)-r-angular-tol>hi)rotClear=true;
        if(angular>0.)continue;
        if(v==0.){
            if(lo>r||hi< -r){enter=2.;leave=-1.;}
            continue;
        }
        double near=(lo-r)/v,far=(hi+r)/v;
        if(near>far)std::swap(near,far);
        if(near>enter){enter=near;entryAxis=n*(v>0?1.:-1.);}
        leave=std::min(leave,far);
    }
    if(overlap)return {FiniteSweepKind::InitialOverlap,0.,initialAxis};
    if(touching)return {FiniteSweepKind::Touch,0.,initialAxis};
    if(angular>0.)return {rotClear?FiniteSweepKind::Clear:FiniteSweepKind::PossibleRotation,0.,{}};
    if(enter>leave||enter>1.||leave<0.)return {FiniteSweepKind::Clear,dt,{}};
    return {FiniteSweepKind::Touch,enter*dt,entryAxis};
}

struct BedSweep {
    bool valid{};
    FiniteSweepKind kind=FiniteSweepKind::Invalid;
    int cell=-1,triangle=-1;
    unsigned tested{};
    double time{};
    Vec axis{};
};
// Canonical occupancy only. A bounding sphere encloses every orientation
// and restricts candidate cells. Reject a query beyond the finite lab.
// Initial solid overlap and unresolved rotation outrank later linear hits.
inline BedSweep sweepTerrainBed(const scalevr::LabWorld& world,const RigidSwimBody& b,Vec half,double dt=Step){
    if(!contactBodyValid(b)||!finite(half)||half.x<=0||half.y<=0||half.z<=0||
       !std::isfinite(dt)||dt<0||dt>Step)return {};
    const double r=length(half);
    const Vec a=b.body.position,end=a+b.body.velocity*dt;
    if(!std::isfinite(r)||!finite(end))return {};
    const double x0=std::min(a.x,end.x)-r,x1=std::max(a.x,end.x)+r;
    const double z0=std::min(a.z,end.z)-r,z1=std::max(a.z,end.z)+r;
    const double low=std::min(a.y,end.y)-r,edge=scalevr::TerrainRadius;
    if(!std::isfinite(low)||x0< -edge||x1>=edge||z0< -edge||z1>=edge)return {};
    auto index=[](double v){return int(std::floor(v))+scalevr::TerrainRadius;};
    BedSweep out{true,FiniteSweepKind::Clear,-1,-1,0,dt,{}};
    for(int z=index(z0);z<=index(z1);++z)for(int x=index(x0);x<=index(x1);++x){
        const auto roof=world.roof(x,z);
        if(!std::isfinite(roof.low())||!std::isfinite(roof.high()))return {};
        if(roof.high()<low)continue;
        const double bottom=std::nextafter(std::min(low,roof.low()),-std::numeric_limits<double>::infinity());
        const auto vertices=roof.vertices();
        for(int j=0;j<2;++j){
            const auto face=TerrainRoof::faces[j];
            std::array<Vec,3> tri{vertices[face[0]],vertices[face[1]],vertices[face[2]]};
            const auto hit=sweepRoofTriangle(b,half,tri,bottom,dt);++out.tested;
            if(hit.kind==FiniteSweepKind::Invalid)return {};
            if(hit.kind==FiniteSweepKind::Clear)continue;
            if(out.cell<0||hit.kind==FiniteSweepKind::InitialOverlap||
               (out.kind!=FiniteSweepKind::InitialOverlap&&
                (hit.kind==FiniteSweepKind::PossibleRotation||hit.time<out.time))){
                out.kind=hit.kind;out.time=hit.time;out.axis=hit.axis;
                out.cell=z*scalevr::GridSide+x;out.triangle=j;
            }
        }
    }
    return out;
}
}
