#pragma once
#include "leviathan-joint.hpp"

namespace leviathan {
// Opt-in passive attachment with a small gap. Measure velocity at the
// actual anchors, but apply equal/opposite impulses at their common midpoint
// for exact pair angular-momentum balance. Cross response is not generally
// symmetric, so enforce a small gap envelope and reject net energy injection.
// Not a positional constraint, pose snap, or arbitrary separated-anchor joint.
inline JointResult solveTrueAnchor(RigidSwimBody& a,RigidSwimBody& b,const JointAnchor& joint,
    double maxGap,double tolerance,double dt=Step,unsigned iterations=32){
    if(&a==&b||!jointBodyValid(a)||!jointBodyValid(b)||!finite(joint.localA)||!finite(joint.localB)||
       joint.stabilization!=0||joint.maxCorrectionSpeed!=0||
       !std::isfinite(joint.maxImpulse)||joint.maxImpulse<0||
       !std::isfinite(maxGap)||maxGap<0||!std::isfinite(tolerance)||tolerance<0||
       !std::isfinite(dt)||dt<=0||dt>Step||iterations==0||iterations>32)return {};
    auto x=a,y=b;
    const Vec actualA=scalevr::rotate(x.orientation,joint.localA),actualB=scalevr::rotate(y.orientation,joint.localB);
    const Vec pa=x.body.position+actualA,pb=y.body.position+actualB;
    const Vec error=pb-pa,p=pa+error*.5,ra=p-x.body.position,rb=p-y.body.position;
    const double gap=length(error),before=x.energy()+y.energy();
    if(!finite(p)||!std::isfinite(gap)||gap>maxGap||!std::isfinite(before))return {};
    double used=0;
    auto velocity=[&](){return y.pointVelocity(actualB)-x.pointVelocity(actualA);};
    for(unsigned pass=0;pass<iterations;++pass){
        for(int i=0;i<3;++i){
            Vec n{};n[i]=1.;
            // Actual measurement arm and common impulse arm differ.
            const double k=1./x.body.mass+1./y.body.mass+
                dot(cross(actualA,n),x.inverseInertia(cross(ra,n)))+
                dot(cross(actualB,n),y.inverseInertia(cross(rb,n)));
            const double v=dot(velocity(),n);
            if(!std::isfinite(k)||k<=0||!std::isfinite(v))return {};
            const double rem=std::max(0.,joint.maxImpulse-used);
            const double j=std::clamp(-v/k,-rem,rem);
            const Vec impulse=n*j;
            y.body.velocity+=impulse/y.body.mass;x.body.velocity+=impulse*(-1./x.body.mass);
            y.angularMomentum+=cross(rb,impulse);x.angularMomentum+=cross(ra,impulse*(-1.));
            used+=std::abs(j);
        }
        if(length(velocity())<=tolerance)break;
    }
    const double residual=length(velocity()),change=x.energy()+y.energy()-before;
    if(!jointBodyValid(x)||!jointBodyValid(y)||!std::isfinite(residual)||!std::isfinite(change)||
       !std::isfinite(used)||residual>tolerance||change>0)return {false,gap,residual,used,change};
    a=x;b=y;return {true,gap,residual,used,change};
}
}
