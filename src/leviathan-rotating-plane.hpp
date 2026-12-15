#pragma once
#include "leviathan-box-plane.hpp"

namespace leviathan {
// Bounded rotating box vs one anchored infinite plane. No force application,
// scheduler, pose projection, or dynamic/dynamic manifold ownership.
// The numerical skin is relative to the box, not a hidden world-space offset.
enum class RotatingPlaneStatus { Invalid, Accepted, InitialOverlap, WorkLimit, Unresolved };
struct RotatingPlaneOptions {
    double friction=0.,restitution=0.;
    unsigned maxSubsteps=256,maxSweeps=32;
};
struct RotatingPlaneReport {
    RotatingPlaneStatus status=RotatingPlaneStatus::Invalid;
    unsigned substeps{},contactSweeps{},impulses{},maxSimultaneous{};
    double advanced{},skin{},maxPenetration{},maxImpulseGap{},contactEnergyChange{},rotationEnergyChange{};
    Vec anchorReaction{},anchorAngularReaction{};
    // Accepted center path, including every free segment after impulses.
    // Expand by shape radius for a conservative full-orientation envelope.
    Box centerPath{};
};
struct BoxVertexContact {Vec arm{};double gap{},closing{};};
inline std::optional<std::array<BoxVertexContact,8>> planeVertices(const RigidSwimBody& b,Vec half,StaticPlane p){
    const auto q=b.orientation;
    if(!contactBodyValid(b)||!validPlane(p)||!finite(half)||half.x<=0||half.y<=0||half.z<=0||
       std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1.)>1e-12)return {};
    const double centerGap=p.offset-dot(p.normal,b.body.position);
    std::array<BoxVertexContact,8> result;
    for(unsigned i=0;i<8;++i){
        const Vec local{(i&1)?half.x:-half.x,(i&2)?half.y:-half.y,(i&4)?half.z:-half.z};
        const Vec arm=scalevr::rotate(q,local);
        const double gap=centerGap-dot(p.normal,arm),closing=dot(p.normal,b.pointVelocity(arm));
        if(!finite(arm)||!std::isfinite(gap)||!std::isfinite(closing))return {};
        result[i]={arm,gap,closing};
    }
    return result;
}
// Bound displacement along the normal for the EXISTING midpoint integrator:
// dx <= v_point(normal)*t + 2*r*omegaBound^2*t^2.
// |omega_mid-omega_start| <= omegaBound^2*t from the rotated inverse
// inertia operator; the exponential rotation remainder contributes at most
// .5*r*omegaBound^2*t^2. The factor 2 includes a conservative margin.
// Applies to a single free advance with fixed angular momentum.
inline double planeSafeDuration(double margin,double closing,double curvature,double remaining){
    if(margin<=0)return 0.;
    if(curvature==0.)return closing>0?std::min(remaining,margin/closing):remaining;
    const double disc=std::hypot(closing,2.*std::sqrt(curvature)*std::sqrt(margin));
    const double root=closing>=0?2.*margin/(disc+closing):(disc-closing)/(2.*curvature);
    return std::min(remaining,root);
}
struct UnrestrictedPlaneContact {
    bool operator()(Vec,double)const{return true;}
};
// Optional caller-owned contact admission: it is queried before every
// active impulse, including each member of a symmetric feature. Rejection
// discards the complete trial. The default preserves the mechanical guide.
template<class ContactGuard=UnrestrictedPlaneContact>
inline RotatingPlaneReport advanceRotatingBoxPlane(RigidSwimBody& body,Vec half,StaticPlane plane,
    double dt=Step,RotatingPlaneOptions options={},ContactGuard guard={}){
    RotatingPlaneReport out;
    if(!std::isfinite(dt)||dt<=0||dt>Step||
       !std::isfinite(options.friction)||options.friction<0||
       !std::isfinite(options.restitution)||options.restitution<0||options.restitution>1||
       options.maxSubsteps==0||options.maxSubsteps>1024||options.maxSweeps==0||options.maxSweeps>64)return out;
    const auto first=planeVertices(body,half,plane);
    if(!first)return out;
    const double radius=length(half);
    out.skin=1e-8*std::max({half.x,half.y,half.z});
    if(!std::isfinite(radius)||!std::isfinite(out.skin)||out.skin<=0)return {};
    auto reject=[&](RotatingPlaneStatus status){
        // No successful time, reaction or energy change is published for
        // rejected trials; retain only diagnostic work and tolerance.
        RotatingPlaneReport failed;failed.status=status;failed.skin=out.skin;
        failed.substeps=out.substeps;failed.contactSweeps=out.contactSweeps;
        return failed;
    };
    for(auto v:*first)if(v.gap< -out.skin*.25)return reject(RotatingPlaneStatus::InitialOverlap);
    auto next=body;
    out.centerPath={body.body.position,body.body.position};
    double remaining=dt;
    const double speedTol=out.skin/dt*.01;
    while(remaining>0.){
        if(out.substeps>=options.maxSubsteps)return reject(RotatingPlaneStatus::WorkLimit);
        auto vertices=planeVertices(next,half,plane);
        if(!vertices)return reject(RotatingPlaneStatus::Invalid);
        unsigned simultaneous=0;
        for(auto v:*vertices)if(v.gap<=out.skin*.5)++simultaneous;
        out.maxSimultaneous=std::max(out.maxSimultaneous,simultaneous);
        // Project closing velocities at all touching vertices. Restitution
        // is applied only to the first impact row of this event; subsequent
        // rows are passive. No positional bias or accumulated warm start.
        bool solved=false,firstImpact=true;
        // A symmetric face/edge impact with equal normal closing speeds
        // has a resultant at its centroid. Avoid arbitrary corner ordering
        // injecting spin into a flat normal impact. Asymmetric contact
        // features still require individual vertex constraints below.
        if(simultaneous>1){
            Vec sum{};double minGap=out.skin,maxGap=-out.skin;
            double minSpeed=std::numeric_limits<double>::infinity(),maxSpeed=-minSpeed;
            for(auto v:*vertices)if(v.gap<=out.skin*.5){
                sum+=v.arm;minGap=std::min(minGap,v.gap);maxGap=std::max(maxGap,v.gap);
                minSpeed=std::min(minSpeed,v.closing);maxSpeed=std::max(maxSpeed,v.closing);
            }
            if(maxGap-minGap<=out.skin*.01&&minSpeed>speedTol&&maxSpeed-minSpeed<=speedTol){
                const Vec point=next.body.position+sum/double(simultaneous);
                for(auto v:*vertices)if(v.gap<=out.skin*.5&&
                    !guard(next.body.position+v.arm,out.skin))
                    return reject(RotatingPlaneStatus::Unresolved);
                if(!guard(point,out.skin))return reject(RotatingPlaneStatus::Unresolved);
                const auto response=solveContact(next,nullptr,{point,plane.normal,0.,options.friction,options.restitution,.2});
                if(!response.accepted)return reject(RotatingPlaneStatus::Unresolved);
                if(response.normalImpulse>0){
                    ++out.impulses;++out.contactSweeps;firstImpact=false;
                    out.maxImpulseGap=std::max({out.maxImpulseGap,std::abs(minGap),std::abs(maxGap)});
                    out.anchorReaction+=response.anchorReaction;
                    out.anchorAngularReaction+=cross(point,response.anchorReaction);
                    out.contactEnergyChange+=response.kineticChange;
                }
            }
        }
        for(unsigned pass=0;pass<options.maxSweeps;++pass){
            bool closing=false;
            for(unsigned i=0;i<8;++i){
                auto& v=(*vertices)[i];
                const double speed=dot(plane.normal,next.pointVelocity(v.arm));
                if(v.gap>out.skin*.5||speed<=speedTol)continue;
                closing=true;
                const Vec point=next.body.position+v.arm;
                if(!guard(point,out.skin))return reject(RotatingPlaneStatus::Unresolved);
                const ContactPoint c{point,plane.normal,0.,options.friction,
                    firstImpact?options.restitution:0.,.2};
                const auto response=solveContact(next,nullptr,c);
                if(!response.accepted)return reject(RotatingPlaneStatus::Unresolved);
                if(response.normalImpulse>0){
                    ++out.impulses;firstImpact=false;
                    out.maxImpulseGap=std::max(out.maxImpulseGap,std::abs(v.gap));
                    out.anchorReaction+=response.anchorReaction;
                    out.anchorAngularReaction+=cross(point,response.anchorReaction);
                    out.contactEnergyChange+=response.kineticChange;
                }
            }
            if(!closing){solved=true;break;}
            ++out.contactSweeps;
        }
        if(!solved){
            solved=true;
            for(auto v:*vertices)if(v.gap<=out.skin*.5&&
                dot(plane.normal,next.pointVelocity(v.arm))>speedTol)solved=false;
            if(!solved)return reject(RotatingPlaneStatus::WorkLimit);
        }
        vertices=planeVertices(next,half,plane);
        if(!vertices)return reject(RotatingPlaneStatus::Invalid);
        const double omegaBound=length(next.angularMomentum)/std::min({next.inertia.x,next.inertia.y,next.inertia.z});
        const double curvature=2.*radius*omegaBound*omegaBound;
        if(!std::isfinite(curvature))return reject(RotatingPlaneStatus::Invalid);
        double h=remaining;
        for(auto v:*vertices){
            if(v.gap< -out.skin*.25)return reject(RotatingPlaneStatus::Unresolved);
            // Approach from outside the skin to a positive gap first.
            // For a contact already in the skin, permit only the declared
            // roundoff-scale penetration; separating motion can proceed.
            const double margin=v.gap>out.skin*.5?v.gap-out.skin*.25:v.gap+out.skin*.125;
            h=std::min(h,planeSafeDuration(margin,v.closing,curvature,remaining));
        }
        if(!std::isfinite(h)||h<=0.||remaining-h==remaining)return reject(RotatingPlaneStatus::WorkLimit);
        const double before=next.energy();
        if(!std::isfinite(before)||!next.advance(h))return reject(RotatingPlaneStatus::Invalid);
        const auto after=planeVertices(next,half,plane);
        if(!after||!std::isfinite(next.energy()))return reject(RotatingPlaneStatus::Invalid);
        out.rotationEnergyChange+=next.energy()-before;
        for(int axis=0;axis<3;++axis){
            out.centerPath.lo[axis]=std::min(out.centerPath.lo[axis],next.body.position[axis]);
            out.centerPath.hi[axis]=std::max(out.centerPath.hi[axis],next.body.position[axis]);
        }
        for(auto v:*after){
            out.maxPenetration=std::max(out.maxPenetration,-v.gap);
            if(v.gap< -out.skin*.25)return reject(RotatingPlaneStatus::Unresolved);
        }
        remaining-=h;++out.substeps;
    }
    if(!finite(out.anchorReaction)||!finite(out.anchorAngularReaction)||
       !std::isfinite(out.rotationEnergyChange)||!std::isfinite(out.contactEnergyChange))
        return reject(RotatingPlaneStatus::Invalid);
    body=next;out.advanced=dt;out.status=RotatingPlaneStatus::Accepted;return out;
}
}
