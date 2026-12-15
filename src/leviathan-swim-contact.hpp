#pragma once
#include "leviathan-swim3d.hpp"
#include "vr-world.hpp"

namespace leviathan {
// Distributed volume proxies, not a resolved anatomical fluid boundary.
// Weights sum to one, and the buoyancy centre is slightly above the COM.
struct VolumeSection {double y,radius,fraction;};
inline constexpr std::array<VolumeSection,5> HumanVolume{{
    {.60,.12,.08},{.28,.24,.42},{-.08,.20,.30},{-.40,.14,.16},{-.72,.10,.04}
}};
static_assert([]{double sum=0,center=0;for(auto s:HumanVolume){sum+=s.fraction;center+=s.y*s.fraction;}return sum>.999999&&sum<1.000001&&center>0;}());
inline double sphereWet(double y,double radius){
    const double h=std::clamp(radius-y,0.,2*radius);
    return h*h*(3*radius-h)/(4*radius*radius*radius);
}
struct Immersion {double fraction{};Vec torque{};};
template<class Footprint>
Immersion immersion(const RigidSwimBody& b,double density,Footprint&& inWater){
    Immersion result;
    for(auto s:HumanVolume){
        Vec r=scalevr::rotate(b.orientation,{0,s.y,0});
        Vec at=b.body.position+r;
        if(!inWater(at))continue;
        double displaced=s.fraction*sphereWet(at.y,s.radius);
        result.fraction+=displaced;
        result.torque+=cross(r,{0,density*Gravity*b.body.volume*displaced,0});
    }
    result.fraction=std::clamp(result.fraction,0.,1.);
    return result;
}
inline double palmImmersion(Vec local,double minX,double maxX,double minZ,double maxZ){
    // A smooth palm-sized transition at the finite water patch boundary.
    double edge=std::min({local.x-minX,maxX-local.x,local.z-minZ,maxZ-local.z});
    return std::clamp(edge/.05,0.,1.)*sphereWet(local.y,.05);
}
// A torso/head clearance proxy in world coordinates. Tests only the nearby
// grid cells, not the entire map, and uses the real construction box heights.
inline constexpr Vec SwimLower{-.27,-.80,-.27},SwimUpper{.27,.78,.27};
inline Box swimBounds(Vec center){return {center+SwimLower,center+SwimUpper};}
inline bool swimBlockOverlap(const scalevr::LabWorld& world,Vec center){
    if(!scalevr::LabWorld::interior(center))return true;
    const Box body=swimBounds(center);
    int x0=std::max(0,int(std::floor(body.lo.x))+scalevr::TerrainRadius);
    int z0=std::max(0,int(std::floor(body.lo.z))+scalevr::TerrainRadius);
    int x1=std::min(scalevr::GridSide-1,int(std::floor(body.hi.x))+scalevr::TerrainRadius);
    int z1=std::min(scalevr::GridSide-1,int(std::floor(body.hi.z))+scalevr::TerrainRadius);
    for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)
        if(world.blocks[z*scalevr::GridSide+x]&&body.intersects(world.blockBox(x,z)))return true;
    return false;
}
// Exact swept axis-aligned proxy vs static box. The other two axes retain
// strict overlap semantics so resting at a face does not obstruct sliding.
// The starting pose must be clear; actual tracked overlap is handled above
// the sweep, not corrected by artificially moving the headset.
inline double sweptBoxAxis(Vec center,Vec lower,Vec upper,const Box& solid,int axis,double target){
    if(target==center[axis])return target;
    const Box start{center+lower,center+upper};
    for(int i=0;i<3;++i)if(i!=axis &&
        (start.hi[i]<=solid.lo[i]||start.lo[i]>=solid.hi[i]))return target;
    if(target>center[axis] && start.hi[axis]<=solid.lo[axis]){
        const double boundary=solid.lo[axis]-upper[axis];
        if(target>=boundary)return std::max(center[axis],std::nextafter(boundary,center[axis]));
    }else if(target<center[axis] && start.lo[axis]>=solid.hi[axis]){
        const double boundary=solid.hi[axis]-lower[axis];
        if(target<=boundary)return std::min(center[axis],std::nextafter(boundary,center[axis]));
    }
    return target;
}
// Query authoritative occupancy, never the render mesh. The original one
// metre per-axis safety envelope is retained; within it there are at most
// three grid columns on the moving axis and two on the other horizontal axis.
struct SwimConstructionContact {
    const scalevr::LabWorld& world;
    bool operator()(Vec center)const{return swimBlockOverlap(world,center);}
    double sweepAxis(Vec center,int axis,double distance)const{
        double target=center[axis]+distance;
        if(axis!=1){
            const double limit=std::nextafter(double(scalevr::TerrainRadius-1),0.);
            target=std::clamp(target,-limit,limit);
        }
        Vec end=center;end[axis]=target;
        const Box a=swimBounds(center),b=swimBounds(end);
        auto grid=[](double p){return std::clamp(int(std::floor(p))+scalevr::TerrainRadius,0,scalevr::GridSide-1);};
        const int x0=grid(std::min(a.lo.x,b.lo.x)),x1=grid(std::max(a.hi.x,b.hi.x));
        const int z0=grid(std::min(a.lo.z,b.lo.z)),z1=grid(std::max(a.hi.z,b.hi.z));
        for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)
            if(world.blocks[z*scalevr::GridSide+x])
                target=sweptBoxAxis(center,SwimLower,SwimUpper,world.blockBox(x,z),axis,target);
        // A final occupancy check protects against floating-point roundoff
        // at extremely close faces. Never accept an overlapping endpoint.
        end[axis]=target;
        if((*this)(end))return center[axis];
        return target;
    }
};
struct NoSwimObstacle {bool operator()(Vec)const{return false;}};
// Clip only simulated translation. Never correct the actual tracked head
// position or inject an outward impulse if the user is already overlapping.
// Axis-separated short sweeps allow tangential sliding along a wall.
template<class Obstacle>
Vec clipSwimMotion(Vec before,Vec desired,Vec& velocity,Obstacle&& blocked){
    Vec current=before;
    if(!finite(before)||!finite(desired)||!finite(velocity)){velocity={};return before;}
    if(blocked(before)){
        if constexpr(!requires{blocked.sweepAxis(before,0,0.);}){
            if(!blocked(desired))return desired;
        }
        // Native tracked overlap: freeze artificial translation, allow
        // physical movement to clear the proxy; never jump across geometry.
        velocity={};return before;
    }
    for(int axis:{0,2,1}){
        const double distance=desired[axis]-current[axis];
        // Bound work even if a caller supplies an extreme displacement.
        if(std::abs(distance)>1.){velocity[axis]=0;continue;}
        if constexpr(requires{blocked.sweepAxis(current,axis,distance);}){
            const double wanted=desired[axis];
            current[axis]=blocked.sweepAxis(current,axis,distance);
            if(current[axis]!=wanted)velocity[axis]=0;
            continue;
        }
        int steps=std::max(1,int(std::ceil(std::abs(distance)/.04)));
        double start=current[axis];
        for(int k=1;k<=steps;++k){
            Vec candidate=current;candidate[axis]=start+distance*k/steps;
            if(blocked(candidate)){velocity[axis]=0;break;}
            current=candidate;
        }
    }
    return current;
}
}
