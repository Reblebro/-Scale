#pragma once
#include "leviathan-contact-impulse.hpp"
#include "vr-world.hpp"

namespace leviathan {
// Finite OBB/AABB query only: no inferred impact point, no pose writes.
// The SAT axes remain fixed during linear sweeps. Rotating sweeps may
// prove clearance; otherwise return PossibleRotation for a narrowphase.
enum class FiniteSweepKind { Invalid, Clear, Touch, InitialOverlap, PossibleRotation };
struct FiniteSweep {
    FiniteSweepKind kind=FiniteSweepKind::Invalid;
    double time{};
    Vec axis{}; // from moving box toward static box at linear entry
};
inline bool validBox(Box a){
    return finite(a.lo)&&finite(a.hi)&&a.hi.x>a.lo.x&&a.hi.y>a.lo.y&&a.hi.z>a.lo.z;
}
inline FiniteSweep sweepFiniteBox(const RigidSwimBody& b,Vec half,Box obstacle,double dt=Step){
    if(!contactBodyValid(b)||!validBox(obstacle)||!finite(half)||
       half.x<=0||half.y<=0||half.z<=0||!std::isfinite(dt)||dt<0||dt>Step)return {};
    const auto q=b.orientation;
    if(std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1.)>1e-12)return {};
    const Vec size=(obstacle.hi-obstacle.lo)*.5,center=obstacle.lo+size;
    const Vec offset=center-b.body.position,travel=b.body.velocity*dt;
    const std::array<Vec,3> world{{{1,0,0},{0,1,0},{0,0,1}}};
    std::array<Vec,3> local;
    for(int i=0;i<3;++i)local[i]=scalevr::rotate(q,world[i]);
    std::array<Vec,15> axes;
    for(int i=0;i<3;++i){axes[i]=world[i];axes[i+3]=local[i];}
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)axes[6+i*3+j]=cross(world[i],local[j]);
    const double radius=length(half);
    const double omega=length(b.angularMomentum)/std::min({b.inertia.x,b.inertia.y,b.inertia.z});
    // Rotational displacement bound around the start pose (metres).
    const double angular=radius*std::min(2.,omega*dt);
    if(!finite(offset)||!finite(travel)||!finite(size)||!std::isfinite(radius)||
       !std::isfinite(omega)||!std::isfinite(angular))return {};
    bool overlap=true,touching=true,rotClear=false;
    double enter=0,leave=1,minDepth=std::numeric_limits<double>::infinity();
    Vec enterAxis{},initialAxis{};
    const double tol=1e-12*std::max({half.x,half.y,half.z,size.x,size.y,size.z});
    for(Vec n:axes){
        const double norm=length(n);
        if(!std::isfinite(norm))return {};
        if(norm<1e-12)continue; // parallel cross-product axis is redundant
        n=n/norm;
        double extent=0.;
        for(int j=0;j<3;++j)extent+=half[j]*std::abs(dot(n,local[j]))+size[j]*std::abs(n[j]);
        const double s=dot(offset,n),v=dot(travel,n);
        if(!std::isfinite(extent)||!std::isfinite(s)||!std::isfinite(v))return {};
        const double depth=extent-std::abs(s);
        if(depth<=tol)overlap=false;
        if(depth< -tol)touching=false;
        if(depth<minDepth){minDepth=depth;initialAxis=n*(s>=0?1.:-1.);}
        // A single fixed separating direction throughout the interval
        // certifies clearance even if the moving box rotates.
        const double low=std::min(s,s-v),high=std::max(s,s-v);
        if(low>extent+angular+tol||high< -extent-angular-tol)rotClear=true;
        if(angular>0.)continue;
        if(v==0.){
            if(std::abs(s)>extent){enter=2.;leave=-1.;}
            continue;
        }
        double near=(s-extent)/v,far=(s+extent)/v;
        if(near>far)std::swap(near,far);
        if(near>enter){enter=near;enterAxis=n*(v>0?1.:-1.);}
        leave=std::min(leave,far);
    }
    if(overlap)return {FiniteSweepKind::InitialOverlap,0,initialAxis};
    if(touching)return {FiniteSweepKind::Touch,0,initialAxis};
    if(angular>0.)return {rotClear?FiniteSweepKind::Clear:FiniteSweepKind::PossibleRotation,0,{}};
    if(enter>leave||enter>1||leave<0)return {FiniteSweepKind::Clear,dt,{}};
    return {FiniteSweepKind::Touch,enter*dt,enterAxis};
}
struct ConstructionSweep {
    bool valid{};
    FiniteSweepKind kind=FiniteSweepKind::Invalid;
    int block=-1;
    unsigned queried{};
    double time{};
    Vec axis{};
};
// Canonical LabWorld occupancy; no mesh/renderer dependency. Refuse
// requests leaving the finite lab instead of silently clipping their query.
// A possible rotating obstacle takes priority over a later linear event.
inline ConstructionSweep sweepConstruction(const scalevr::LabWorld& world,const RigidSwimBody& b,Vec half,double dt=Step){
    if(!contactBodyValid(b)||!finite(half)||half.x<=0||half.y<=0||half.z<=0||
       !std::isfinite(dt)||dt<0||dt>Step)return {};
    const double radius=length(half);
    const auto from=b.body.position,to=from+b.body.velocity*dt;
    if(!finite(to)||!std::isfinite(radius))return {};
    const double x0=std::min(from.x,to.x)-radius,x1=std::max(from.x,to.x)+radius;
    const double z0=std::min(from.z,to.z)-radius,z1=std::max(from.z,to.z)+radius;
    const double edge=scalevr::TerrainRadius;
    if(x0< -edge||x1>=edge||z0< -edge||z1>=edge)return {};
    auto cell=[](double x){return int(std::floor(x))+scalevr::TerrainRadius;};
    ConstructionSweep result{true,FiniteSweepKind::Clear,-1,0,dt,{}};
    for(int z=cell(z0);z<=cell(z1);++z)for(int x=cell(x0);x<=cell(x1);++x){
        const int i=z*scalevr::GridSide+x;
        if(!world.blocks[i])continue;
        ++result.queried;
        const auto hit=sweepFiniteBox(b,half,world.blockBox(x,z),dt);
        if(hit.kind==FiniteSweepKind::Invalid)return {};
        if(hit.kind==FiniteSweepKind::Clear)continue;
        if(result.block<0||hit.kind==FiniteSweepKind::InitialOverlap||
            (result.kind!=FiniteSweepKind::InitialOverlap&&
            (hit.kind==FiniteSweepKind::PossibleRotation||hit.time<result.time))){
            result.kind=hit.kind;result.block=i;result.time=hit.time;result.axis=hit.axis;
        }
    }
    return result;
}
}
