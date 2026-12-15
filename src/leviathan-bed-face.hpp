#pragma once
#include "leviathan-bed-sweep.hpp"

namespace leviathan {
struct BedFaceImpact {
    double time{},gap{},tolerance{};
    unsigned supportVertices{};
    int cell=-1,triangle=-1;
    ContactPoint contact{};
};
// Narrow supported envelope: translational impact with the *entire*
// exposed body feature on one actual roof triangle. Refuse seams, prism
// sides, initial overlap, separating motion and angular sweeps. There is
// no arbitrary terrain-plane extension, depenetration or pose mutation.
inline std::optional<BedFaceImpact> bedFaceImpact(const scalevr::LabWorld& world,
    const RigidSwimBody& b,Vec half,double dt=Step,double friction=0.,double restitution=0.){
    if(b.angularMomentum!=Vec{}||!std::isfinite(friction)||friction<0||
       !std::isfinite(restitution)||restitution<0||restitution>1)return {};
    const auto event=sweepTerrainBed(world,b,half,dt);
    if(!event.valid||event.kind!=FiniteSweepKind::Touch||event.cell<0||event.triangle<0)return {};
    const auto roof=world.roof(event.cell%scalevr::GridSide,event.cell/scalevr::GridSide);
    const auto indices=TerrainRoof::faces[event.triangle];
    const auto vertices=roof.vertices();
    const Vec center=b.body.position+b.body.velocity*event.time;
    const std::array<Vec,3> tri{vertices[indices[0]]-center,vertices[indices[1]]-center,vertices[indices[2]]-center};
    const Vec up=unit(cross(tri[1]-tri[0],tri[2]-tri[0]));
    const Vec n=up*(-1.);
    if(up.y<=0||length(n-event.axis)>1e-10||dot(b.body.velocity,n)<=0)return {};
    const std::array<Vec,3> basis{{{1,0,0},{0,1,0},{0,0,1}}};
    double extent=0.;
    for(int i=0;i<3;++i)extent+=half[i]*std::abs(dot(n,scalevr::rotate(b.orientation,basis[i])));
    const double gap=dot(tri[0],n)-extent;
    const double tol=1e-10*std::max({half.x,half.y,half.z,roof.span});
    if(!std::isfinite(gap)||!std::isfinite(tol)||std::abs(gap)>tol)return {};
    Vec sum{};unsigned count=0;
    for(unsigned i=0;i<8;++i){
        const Vec local{(i&1)?half.x:-half.x,(i&2)?half.y:-half.y,(i&4)?half.z:-half.z};
        const Vec arm=scalevr::rotate(b.orientation,local);
        if(extent-dot(arm,n)>tol)continue;
        // Project a roundoff-size gap to the actual roof, and check all
        // triangle halfspaces. Strict interior excludes ambiguous seams.
        const Vec p=arm+n*(dot(tri[0],n)-dot(arm,n));
        for(int k=0;k<3;++k){
            const Vec edge=tri[(k+1)%3]-tri[k];
            if(dot(cross(edge,p-tri[k]),up)<=tol*length(edge))return {};
        }
        sum+=p;++count;
    }
    if(!count)return {};
    const Vec point=center+sum/double(count);
    if(!finite(point))return {};
    return BedFaceImpact{event.time,gap,tol,count,event.cell,event.triangle,
        {point,n,0.,friction,restitution,.2}};
}
}
