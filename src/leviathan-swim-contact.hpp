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
inline bool swimBlockOverlap(const scalevr::LabWorld& world,Vec center){
    if(!scalevr::LabWorld::interior(center))return true;
    constexpr double r=.27;
    Box body{{center.x-r,center.y-.80,center.z-r},{center.x+r,center.y+.78,center.z+r}};
    int x0=std::max(0,int(std::floor(body.lo.x))+scalevr::TerrainRadius);
    int z0=std::max(0,int(std::floor(body.lo.z))+scalevr::TerrainRadius);
    int x1=std::min(scalevr::GridSide-1,int(std::floor(body.hi.x))+scalevr::TerrainRadius);
    int z1=std::min(scalevr::GridSide-1,int(std::floor(body.hi.z))+scalevr::TerrainRadius);
    for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)
        if(world.blocks[z*scalevr::GridSide+x]&&body.intersects(world.blockBox(x,z)))return true;
    return false;
}
struct NoSwimObstacle {bool operator()(Vec)const{return false;}};
// Clip only simulated translation. Never correct the actual tracked head
// position or inject an outward impulse if the user is already overlapping.
// Axis-separated short sweeps allow tangential sliding along a wall.
template<class Obstacle>
Vec clipSwimMotion(Vec before,Vec desired,Vec& velocity,Obstacle&& blocked){
    Vec current=before;
    if(!finite(before)||!finite(desired)||!finite(velocity)){velocity={};return before;}
    if(blocked(before)){
        if(!blocked(desired))return desired;
        velocity={};return before;
    }
    for(int axis:{0,2,1}){
        const double distance=desired[axis]-current[axis];
        // Bound work even if a caller supplies an extreme displacement.
        if(std::abs(distance)>1.){velocity[axis]=0;continue;}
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
