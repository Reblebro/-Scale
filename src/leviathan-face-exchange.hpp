#pragma once
#include "leviathan-flow.hpp"

namespace leviathan {
// Outgoing normal face velocity, at cell centre + h/2 on its axis.
// Each free face has rho*h^3 lumped mass. No stencil wrapping: callers
// must retain the halo. Explicit occupancy prevents deposition into solids.
using FaceMask=std::array<bool,LocalWater::Count>;
struct FaceSample {
    std::array<std::array<int,8>,3> id{};
    std::array<std::array<double,8>,3> weight{};
    Vec velocity{},inverseMass{};
};
inline std::optional<FaceSample> faceStencil(const LocalWater& water,Vec at){
    if(!finite(at)||!water.validMetadata())return {};
    const double h=water.cellSize;
    const Vec cell=(at-water.origin)/h;
    if(!finite(cell))return {};
    FaceSample out;
    for(int a=0;a<3;++a){
        Vec q=cell-Vec{.5,.5,.5};q[a]-=.5;
        int lo[3];double f[3];
        for(int d=0;d<3;++d){
            if(q[d]<0.||q[d]>LocalWater::Side-1)return {};
            lo[d]=std::min(int(std::floor(q[d])),LocalWater::Side-2);f[d]=q[d]-lo[d];
        }
        for(int k=0;k<8;++k){
            const int x=k&1,y=(k>>1)&1,z=(k>>2)&1;
            const int i=LocalWater::index(lo[0]+x,lo[1]+y,lo[2]+z);
            const double w=(x?f[0]:1-f[0])*(y?f[1]:1-f[1])*(z?f[2]:1-f[2]);
            out.id[a][k]=i;out.weight[a][k]=w;
        }
    }
    return out;
}
inline std::optional<FaceSample> sampleFaces(const LocalWater& water,const FaceMask& solid,Vec at){
    auto sample=faceStencil(water,at);if(!sample)return {};
    const double m=water.cellMass;
    for(int a=0;a<3;++a)for(int k=0;k<8;++k){
        const int i=sample->id[a][k];const double w=sample->weight[a][k];
        if(w==0.)continue;
        if(solid[i]||solid[WaterFlow::neighbor(i,a,1)]||!std::isfinite(water.velocity[i][a]))return {};
        sample->velocity[a]+=w*water.velocity[i][a];
        sample->inverseMass[a]+=w*w/m;
    }
    if(!finite(sample->velocity)||!finite(sample->inverseMass)||
       sample->inverseMass.x<=0.||sample->inverseMass.y<=0.||sample->inverseMass.z<=0.)return {};
    return sample;
}
struct FaceImpulseReport {bool accepted{};Vec impulse{};double work{},kineticChange{};};
// Uniform provider preserves the original rho*h^3 face inertia. Cut-cell
// providers expose matchesField(), inverseMass(FaceSample), and faceMass(a,i).
struct UniformFaceMass {
    double mass{};
    bool matchesField(const LocalWater& water)const{return water.validMetadata()&&water.cellMass==mass;}
    template<class Sample> std::optional<Vec> inverseMass(const Sample& sample)const{return sample.inverseMass;}
    double faceMass(int,int)const{return mass;}
};
// Prepared samples are shared by interpolation, effective inverse mass and
// transpose deposition. Geometry-aware Coupling must never re-sample here.
template<class Rigid,class MassModel>
FaceImpulseReport facePointImpulseWithSample(Rigid& body,LocalWater& water,const FaceMask& solid,
        Vec offset,Vec direction,double requested,double budget,const MassModel& masses,
        const FaceSample& sample){
    if(!body.valid()||!finite(offset)||!finite(direction)||!std::isfinite(requested)||requested<0.||
       !std::isfinite(budget)||budget<0.||!masses.matchesField(water)||!finite(sample.velocity))return {};
    for(int a=0;a<3;++a){
        double sum=0.;
        for(int k=0;k<8;++k){
            const int id=sample.id[a][k];const double w=sample.weight[a][k];
            if(id<0||id>=LocalWater::Count||!std::isfinite(w)||w<0.)return {};
            sum+=w;
            if(w==0.)continue;
            if(solid[id]||solid[WaterFlow::neighbor(id,a,1)]||
               !std::isfinite(water.velocity[id][a]))return {};
            if constexpr(requires { masses.dualVolumeCentroid[0][0];masses.waterToWorld;
                                    masses.fieldOrigin;masses.cellSize; }){
                const Vec centroid=masses.dualVolumeCentroid[a][id];
                const Vec local=(centroid-masses.waterToWorld-masses.fieldOrigin)/masses.cellSize;
                if(!finite(centroid)||!finite(local))return {};
            }
            if constexpr(requires { masses.faceOpen(a,id); })
                if(!masses.faceOpen(a,id))return {};
            const double mass=masses.faceMass(a,id);
            if(!std::isfinite(mass)||mass<=0.)return {};
        }
        if(!std::isfinite(sum)||std::abs(sum-1.)>1e-12)return {};
    }
    const auto inverseMass=masses.inverseMass(sample);if(!inverseMass||!finite(*inverseMass)||
       inverseMass->x<=0.||inverseMass->y<=0.||inverseMass->z<=0.)return {};
    const double norm=length(direction);
    if(!std::isfinite(norm)||norm<=1e-12)return {};
    const Vec n=direction/norm,torque=cross(offset,n);
    double inverse=1./body.body.mass+dot(torque,body.inverseInertia(torque));
    for(int a=0;a<3;++a)inverse+=n[a]*n[a]*(*inverseMass)[a];
    const double relative=dot(body.pointVelocity(offset)-sample.velocity,n);
    if(!std::isfinite(inverse)||inverse<=0.||!std::isfinite(relative))return {};
    double j=0.;
    if(budget==0.)j=std::min(requested,std::max(0.,-relative/inverse));
    else{
        const double disc=std::hypot(relative,std::sqrt(2.*inverse*budget));
        if(!std::isfinite(disc))return {};
        const double cap=relative>=0.?2.*budget/(disc+relative):(disc-relative)/inverse;
        if(!std::isfinite(cap)||cap<0.)return {};
        j=std::min(requested,cap);
    }
    if(!std::isfinite(j)||j<0.)return {};
    const Vec impulse=n*j;
    const double change=j*relative+.5*j*j*inverse;
    if(!finite(impulse)||!std::isfinite(change)||change>budget+1e-10*std::max(1.,budget))return {};
    auto candidate=body;
    candidate.body.velocity+=impulse/body.body.mass;
    candidate.angularMomentum+=cross(offset,impulse);
    if(!candidate.valid()||!std::isfinite(candidate.energy()))return {};
    std::array<std::array<double,8>,3> updated{};
    for(int a=0;a<3;++a)for(int k=0;k<8;++k){
        const double w=sample.weight[a][k];if(w==0.)continue;
        const int id=sample.id[a][k];const double mass=masses.faceMass(a,id);
        updated[a][k]=water.velocity[id][a]-impulse[a]*(w/mass);
        if(!std::isfinite(updated[a][k]))return {};
    }
    for(int a=0;a<3;++a)for(int k=0;k<8;++k)if(sample.weight[a][k]!=0.)
        water.velocity[sample.id[a][k]][a]=updated[a][k];
    body=candidate;return {true,impulse,std::max(0.,change),change};
}
// Low-level trilinear entry point. Cut-face actor exchange should use
// FaceCoupling::point so the prepared centroid-moment stencil is shared.
template<class Rigid,class MassModel>
FaceImpulseReport facePointImpulseWithMass(Rigid& body,LocalWater& water,const FaceMask& solid,
        Vec offset,Vec direction,double requested,double budget,const MassModel& masses){
    if(!body.valid()||!finite(offset)||!masses.matchesField(water))return {};
    const auto sample=sampleFaces(water,solid,body.body.position+offset);
    if(!sample)return {};
    return facePointImpulseWithSample(body,water,solid,offset,direction,requested,budget,masses,*sample);
}
template<class Rigid>
FaceImpulseReport facePointImpulse(Rigid& body,LocalWater& water,const FaceMask& solid,
        Vec offset,Vec direction,double requested,double budget){
    return facePointImpulseWithMass(body,water,solid,offset,direction,requested,budget,
                                    UniformFaceMass{water.cellMass});
}
}
