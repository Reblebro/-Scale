#pragma once
#include "leviathan-bed-sweep.hpp"
#include "leviathan-rotating-plane.hpp"

namespace leviathan {
enum class CanonicalHullStatus {Invalid,Accepted,Construction,NonPlanar,ContactRejected};
struct CanonicalHullReport {
    CanonicalHullStatus status=CanonicalHullStatus::Invalid;
    RotatingPlaneReport motion{};
    BedSweep bed{};
    unsigned certifiedCells{},verifiedContactPoints{};
    double planeError{},maxBedDrop{};
};
// Force-staged hull in water-local coordinates. Terrain is world-space;
// the only transform is the declared water surface Y. No water mutation,
// force duplication, clock, or assumptions about fluid pressure masks.
// For contact, certify that a supporting plane bounds ALL bed triangles
// along accepted free segments, and each active impulse is backed by an
// actual canonical surface point. Lower terrain is allowed but cannot
// generate virtual wall forces. Otherwise discard the trial.
inline CanonicalHullReport advanceCanonicalHull(RigidSwimBody& body,Vec half,
    const scalevr::LabWorld& world,double surface,double dt=Step,RotatingPlaneOptions options={}){
    CanonicalHullReport out;
    if(!std::isfinite(surface)||!std::isfinite(dt)||dt<=0||dt>Step||
       !contactBodyValid(body)||!finite(half)||half.x<=0||half.y<=0||half.z<=0)return out;
    const Vec offset{0,surface,0};
    auto wb=body;wb.body.position+=offset;
    out.bed=sweepTerrainBed(world,wb,half,dt);
    if(!out.bed.valid)return out;
    const auto construction=sweepConstruction(world,wb,half,dt);
    if(!construction.valid)return out;
    if(construction.kind!=FiniteSweepKind::Clear){out.status=CanonicalHullStatus::Construction;return out;}
    auto next=body;
    if(out.bed.kind==FiniteSweepKind::Clear){
        if(!next.advance(dt))return out;
        out.motion.status=RotatingPlaneStatus::Accepted;out.motion.advanced=dt;
        for(int i=0;i<3;++i){
            out.motion.centerPath.lo[i]=std::min(body.body.position[i],next.body.position[i]);
            out.motion.centerPath.hi[i]=std::max(body.body.position[i],next.body.position[i]);
        }
        out.motion.rotationEnergyChange=next.energy()-body.energy();
        if(!std::isfinite(out.motion.rotationEnergyChange))return out;
        body=next;out.status=CanonicalHullStatus::Accepted;return out;
    }
    if(out.bed.cell<0||out.bed.triangle<0)return out;
    const auto roof=world.roof(out.bed.cell%scalevr::GridSide,out.bed.cell/scalevr::GridSide);
    const auto vertices=roof.vertices();const auto tri=TerrainRoof::faces[out.bed.triangle];
    const Vec n=unit(cross(vertices[tri[1]]-vertices[tri[0]],vertices[tri[2]]-vertices[tri[0]]))*(-1.);
    const StaticPlane plane{n,dot(n,vertices[tri[0]]-offset)};
    if(!validPlane(plane)||n.y>=0.)return out;
    const double radius=length(half),tol=1e-10*std::max(1.,radius);
    const auto guard=[&](Vec local,double skin){
        const Vec p=local+offset;
        const auto ground=world.height(p);
        if(!ground||!std::isfinite(*ground)||!std::isfinite(skin))return false;
        const auto roofAt=world.roof(int(std::floor(p.x))+scalevr::TerrainRadius,
                                     int(std::floor(p.z))+scalevr::TerrainRadius);
        const Vec normal=roofAt.normal(p.x,p.z)*(-1.);
        if(!finite(normal)||length(normal-n)>1e-10)return false;
        const double gap=dot(n,p-Vec{p.x,*ground,p.z});
        if(!std::isfinite(gap)||std::abs(gap)>skin*.5+tol)return false;
        ++out.verifiedContactPoints;return true;
    };
    auto trial=advanceRotatingBoxPlane(next,half,plane,dt,options,guard);
    if(trial.status!=RotatingPlaneStatus::Accepted){out.status=CanonicalHullStatus::ContactRejected;return out;}
    const double edge=scalevr::TerrainRadius;
    const auto lo=trial.centerPath.lo+offset-Vec{radius,radius,radius};
    const auto hi=trial.centerPath.hi+offset+Vec{radius,radius,radius};
    if(!finite(lo)||!finite(hi)||lo.x<=-edge||lo.z<=-edge||hi.x>=edge||hi.z>=edge)return out;
    auto index=[](double p){return int(std::floor(p))+scalevr::TerrainRadius;};
    for(int z=index(lo.z);z<=index(hi.z);++z)for(int x=index(lo.x);x<=index(hi.x);++x){
        if(world.blocks[z*scalevr::GridSide+x]){
            out.status=CanonicalHullStatus::Construction;return out;
        }
        for(Vec p:world.roof(x,z).vertices()){
            const double depth=dot(n,p-offset)-plane.offset;
            // Free space is n·x <= offset. Roof below the supporting
            // plane is harmless, provided no impulse is applied there.
            if(!std::isfinite(depth)||depth< -tol){out.status=CanonicalHullStatus::NonPlanar;return out;}
            out.planeError=std::max(out.planeError,-depth);
            out.maxBedDrop=std::max(out.maxBedDrop,depth);
        }
        ++out.certifiedCells;
    }
    out.motion=trial;body=next;out.status=CanonicalHullStatus::Accepted;
    return out;
}
}
