#pragma once
#include "leviathan-terrain-water-mask.hpp"

namespace leviathan {
// Read-only admission for one measured tracked-palm path during one fixed
// physics tick. This joins W06's physical hand size, W03's canonical terrain
// mask and W07/W10's actual staggered face stencil. It does not apply force,
// mutate water, or replace the caller's transaction/clock owner.
//
// The entire swept palm AABB must be inside the authorized, fully wet,
// construction-free region. Every point-load location along the measured
// path must also have all three staggered velocity stencils. This is a
// conservative whole-cell gate, not partial-immersion/cut-cell physics.
struct SweptPalmAdmission {
    enum class Status {Invalid,FieldMismatch,SpeedLimit,Geometry,FaceSupport,Accepted};
    Status status=Status::Invalid;
    scalevr::WetClearance clearance{};
    unsigned samples{};
    double distance{},maximumSegment{};
    bool accepted()const{return status==Status::Accepted;}
};
inline SweptPalmAdmission admitSweptPalm(
    const scalevr::LabWorld& world,const scalevr::WetFootprint& footprint,
    const LocalWater& water,const TerrainWaterMask& admitted,
    Vec fromWorld,Vec toWorld,double radius=.05,double dt=Step,
    double maxSpeed=3.5,unsigned maxSamples=32){
    SweptPalmAdmission out;
    if(!WaterFlow::valid(water)||!finite(fromWorld)||!finite(toWorld)||
       !std::isfinite(radius)||radius<=0||!std::isfinite(dt)||dt<=0||dt>Step||
       !std::isfinite(maxSpeed)||maxSpeed<=0||maxSamples<1||maxSamples>64||
       !finite(admitted.waterToWorld)||admitted.fluid==0)return out;
    // A mask belongs to one exact staggered lattice and mass model. A
    // caller must hand off/rebuild it rather than reuse it after grid motion,
    // density changes, or a different local-to-world transform.
    if(admitted.fieldOrigin!=water.origin||admitted.cellSize!=water.cellSize||
       admitted.density!=water.density||admitted.cellMass!=water.cellMass){
        out.status=SweptPalmAdmission::Status::FieldMismatch;return out;
    }
    const Vec displacement=toWorld-fromWorld;
    out.distance=length(displacement);
    const double allowed=maxSpeed*dt;
    const double tolerance=64*std::numeric_limits<double>::epsilon()*std::max(1.,allowed);
    if(!std::isfinite(out.distance)||!std::isfinite(allowed)||out.distance>allowed+tolerance){
        out.status=SweptPalmAdmission::Status::SpeedLimit;return out;
    }
    const Vec extent{radius,radius,radius};
    const Box swept{{std::min(fromWorld.x,toWorld.x)-radius,
                     std::min(fromWorld.y,toWorld.y)-radius,
                     std::min(fromWorld.z,toWorld.z)-radius},
                    {std::max(fromWorld.x,toWorld.x)+radius,
                     std::max(fromWorld.y,toWorld.y)+radius,
                     std::max(fromWorld.z,toWorld.z)+radius}};
    (void)extent;
    out.clearance=scalevr::wetClearance(world,footprint,swept);
    if(!out.clearance.clear()){
        out.status=SweptPalmAdmission::Status::Geometry;return out;
    }
    // Bound sampling by both the fluid lattice and the physical palm radius.
    // At the native 3.5 m/s cap this tests the full measured path without
    // permitting an arbitrarily long sweep to consume unbounded work.
    const double spacing=std::min(.5*water.cellSize,.5*radius);
    if(!std::isfinite(spacing)||spacing<=0)return out;
    const unsigned segments=out.distance>0?
        std::max(1u,static_cast<unsigned>(std::ceil(out.distance/spacing))):0u;
    if(segments+1>maxSamples){
        out.status=SweptPalmAdmission::Status::SpeedLimit;return out;
    }
    out.maximumSegment=segments?out.distance/segments:0.;
    for(unsigned i=0;i<=segments;++i){
        const double f=segments?double(i)/segments:0.;
        const Vec point=fromWorld+displacement*f;
        const Vec local=point-admitted.waterToWorld;
        ++out.samples;
        if(!finite(point)||!finite(local)||!FaceCoupling::sample(water,local,admitted.solid)){
            out.status=SweptPalmAdmission::Status::FaceSupport;return out;
        }
    }
    out.status=SweptPalmAdmission::Status::Accepted;return out;
}
}
