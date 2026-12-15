#pragma once
#include "leviathan-dynamic-tail.hpp"
#include "leviathan-face-exchange.hpp"

namespace leviathan {
// Experimental W10 consumer, fully submerged reference domain only.
// Same aggregate Cd and axial coefficient as the legacy dynamic creature;
// only sampling and deposition change. No resolved pressure or extra skin
// load is included. W01/W07/W10 must choose the canonical API before use.
struct FaceTailLoads {
    const FaceMask& solid;
    std::optional<ImpulseReport> thrust(RigidSwimBody& body,LocalWater& water,Vec offset,
            Vec direction,double requested,double budget)const{
        const auto r=facePointImpulse(body,water,solid,offset,direction,requested,budget);
        if(!r.accepted)return {};
        return ImpulseReport{length(r.impulse),r.work};
    }
    bool resist(RigidSwimBody& body,LocalWater& water,double segmentLength,double dt)const{
        // Full wet reference only. Real bed/free-surface ownership belongs
        // to W02/W10. Center drag is not a surface collision check.
        const double radius=std::max(segmentLength*.5,body.body.radius());
        if(body.body.position.y+radius>=0)return false;
        const auto sample=sampleFaces(water,solid,body.body.position);
        if(!sample)return false;
        const Vec relative=body.body.velocity-sample->velocity;
        const double speed=length(relative);
        if(!std::isfinite(speed))return false;
        if(speed<1e-10)return true;
        const double request=.5*water.density*body.body.drag*body.body.area*speed*speed*dt;
        const auto r=facePointImpulse(body,water,solid,{},relative*(-1/speed),request,0.);
        return r.accepted&&r.work==0.;
    }
};
}
