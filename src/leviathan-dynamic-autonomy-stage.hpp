#pragma once
#include "leviathan-behavior.hpp"
#include "leviathan-dynamic-tail.hpp"
#include "leviathan-face-coupling.hpp"
#include "leviathan-cut-face-geometry.hpp"
#include "vr-wet-clearance.hpp"

namespace leviathan::behavior {
// Caller-owned one-tick AI trial. It mutates neither the accepted actor,
// water field, memory nor clock. The scene owner applies actuator, advances
// its one shared field transaction, then settles measured work and publishes
// memory only if that outer transaction commits.
// Read-only route preview shared by the canonical host reef and native
// Quest water transaction. Terrain uses the full conservative swept AABB;
// staggered field support samples the actual two articulated segment centers.
// The scene's own full-body support check remains authoritative per tick.
struct DynamicWetRouteSensor {
    const scalevr::LabWorld& world;
    scalevr::WetFootprint footprint;
    const LocalWater& water;
    const FaceMask& solid;
    const DynamicTail& animal;
    Vec worldOffset{};
    const CutFaceGeometry* cutGeometry{};
    unsigned queries{},inspectedCells{};
    bool cacheValid{};
    Vec cacheAt{},cacheDirection{};
    double cacheRange{},cacheRadius{};
    std::optional<double> cacheResult{};
    static constexpr unsigned Refinements=6;
    std::optional<double> operator()(Vec at,Vec direction,double range,double radius){
        if(!finite(at)||!finite(direction)||!finite(worldOffset)||
           (cutGeometry&&!cutGeometry->matchesField(water))||
           !std::isfinite(range)||range<=0.||range>128.||
           !std::isfinite(radius)||radius<=0.||radius>64.)return {};
        const double magnitude=length(direction);
        if(!std::isfinite(magnitude)||std::abs(magnitude-1.)>1e-8)return {};
        if(cacheValid&&at==cacheAt&&direction==cacheDirection&&range==cacheRange&&radius==cacheRadius)
            return cacheResult;
        auto remember=[&](std::optional<double> result){
            cacheValid=true;cacheAt=at;cacheDirection=direction;
            cacheRange=range;cacheRadius=radius;cacheResult=result;return result;
        };
        const Vec start=at+worldOffset,pad{radius,radius,radius};
        auto clear=[&](double distance){
            const Vec end=start+direction*distance;
            Box swept;
            for(int axis=0;axis<3;++axis){
                swept.lo[axis]=std::min(start[axis],end[axis])-pad[axis];
                swept.hi[axis]=std::max(start[axis],end[axis])+pad[axis];
            }
            const auto q=scalevr::wetClearance(world,footprint,swept);
            ++queries;inspectedCells+=q.cells;
            if(!q.clear())return false;
            const double spacing=std::max(water.cellSize*.5,.025);
            const unsigned steps=std::max(1u,static_cast<unsigned>(std::ceil(distance/spacing)));
            const Vec origin=animal.center();
            const std::array<Vec,2> offsets{{animal.torso.body.position-origin,
                                             animal.tail.body.position-origin}};
            const auto supported=[&](Vec point){
                return cutGeometry?FaceCoupling::sample(water,point,solid,*cutGeometry):
                                    FaceCoupling::sample(water,point,solid);
            };
            for(unsigned n=0;n<=steps;++n){
                const Vec center=at+direction*(distance*double(n)/steps);
                for(Vec offset:offsets)if(!supported(center+offset))return false;
            }
            return true;
        };
        if(!clear(0.))return remember({});
        if(clear(range))return remember(range);
        double lo=0.,hi=range;
        for(unsigned i=0;i<Refinements;++i){
            const double mid=lo+(hi-lo)*.5;
            if(clear(mid))lo=mid;else hi=mid;
        }
        return remember(lo);
    }
};
inline Box dynamicSegmentSweep(const RigidSwimBody& before,const RigidSwimBody& after,double lengthMetres){
    const double axial=lengthMetres*.5;
    if(!std::isfinite(axial)||axial<=0.)return {};
    const double minor=std::sqrt(3.*before.body.volume/(4.*Pi*axial));
    const double radius=std::max({axial,minor,before.body.radius()});
    Box out;
    for(int i=0;i<3;++i){
        out.lo[i]=std::min(before.body.position[i],after.body.position[i])-radius;
        out.hi[i]=std::max(before.body.position[i],after.body.position[i])+radius;
    }
    return out;
}
// Full per-tick actor admission mirrors CanonicalReef::supported. Route
// preview samples segment centers; this gate checks each segment's entire
// orientation-independent swept envelope and all eight staggered corners.
inline bool dynamicTailWetSupported(const DynamicTail& before,const DynamicTail& after,
    const LocalWater& water,const FaceMask& solid,const scalevr::LabWorld& world,
    const scalevr::WetFootprint& footprint,Vec worldOffset,
    const CutFaceGeometry* cutGeometry=nullptr){
    if(!jointBodyValid(before.torso)||!jointBodyValid(before.tail)||
       !jointBodyValid(after.torso)||!jointBodyValid(after.tail)||
       !finite(worldOffset)||(cutGeometry&&!cutGeometry->matchesField(water))||before.tailLength<=0.||before.tailLength>=before.species.length||
       std::abs(before.species.length-after.species.length)>1e-10)return false;
    const std::array<Box,2> bounds{{
        dynamicSegmentSweep(before.torso,after.torso,before.species.length-before.tailLength),
        dynamicSegmentSweep(before.tail,after.tail,before.tailLength)}};
    for(const auto& b:bounds)
        if(!finite(b.lo)||!finite(b.hi)||
           !scalevr::wetClearance(world,footprint,{b.lo+worldOffset,b.hi+worldOffset}).clear())return false;
    // The staggered interpolation stencil is required at every actual force
    // application point, not at the corners of an orientation-independent
    // bounding sphere. Requiring fictitious corner stencils would reject
    // otherwise supported animals in a shallow but valid wet column.
    const auto supportedAt=[&](const DynamicTail& actor){
        const Vec fin=actor.tail.body.position+
            scalevr::rotate(actor.tail.orientation,{0,0,actor.tailLength*.5});
        const auto supported=[&](Vec point){
            return cutGeometry?FaceCoupling::sample(water,point,solid,*cutGeometry):
                                FaceCoupling::sample(water,point,solid);
        };
        return supported(actor.torso.body.position)&&supported(actor.tail.body.position)&&supported(fin);
    };
    return supportedAt(before)&&supportedAt(after);
}
// Spawn-only whole-actor yaw rotation. Positive game yaw points toward +X,
// opposite the conventional positive right-handed Y quaternion rotation.
inline bool orientDynamicTail(DynamicTail& actor,Vec direction){
    direction.y=0.;const double magnitude=length(direction);
    if(!std::isfinite(magnitude)||magnitude<1e-10||!jointBodyValid(actor.torso)||
       !jointBodyValid(actor.tail))return false;
    direction=direction/magnitude;
    const double yaw=std::atan2(direction.x,-direction.z);
    const scalevr::Quaternion q{0.,-std::sin(yaw*.5),0.,std::cos(yaw*.5)};
    const Vec center=actor.center();
    for(RigidSwimBody* body:{&actor.torso,&actor.tail}){
        body->body.position=center+scalevr::rotate(q,body->body.position-center);
        body->body.velocity=scalevr::rotate(q,body->body.velocity);
        body->angularMomentum=scalevr::rotate(q,body->angularMomentum);
        body->orientation=scalevr::compose(q,body->orientation);
    }
    return actor.anchorGap()<1e-8&&std::abs(actor.jointAngle())<1e-8&&
           jointBodyValid(actor.torso)&&jointBodyValid(actor.tail);
}
// All autonomous body-fluid exchanges use the same staggered masked field
// as the tracked human. Missing face support rejects the entire outer tick.
struct SharedFaceTailLoads {
    const FaceMask& solid;
    const CutFaceGeometry* cutGeometry{};
    std::optional<ImpulseReport> thrust(RigidSwimBody& body,LocalWater& water,
        Vec at,Vec direction,double requested,double budget)const{
        const auto q=cutGeometry?FaceCoupling::point(body,water,at,direction,requested,budget,solid,*cutGeometry):
                                  FaceCoupling::point(body,water,at,direction,requested,budget,solid);
        if(!q.accepted)return {};
        return ImpulseReport{length(q.impulse),q.work};
    }
    bool resist(RigidSwimBody& body,LocalWater& water,double segmentLength,double dt)const{
        (void)segmentLength;
        if(!std::isfinite(dt)||dt<=0.||dt>Step)return false;
        const auto sample=cutGeometry?FaceCoupling::sample(water,body.body.position,solid,*cutGeometry):
                                       FaceCoupling::sample(water,body.body.position,solid);
        if(!sample)return false;
        const Vec relative=body.body.velocity-sample->velocity;
        const double speed=length(relative);
        if(!finite(relative)||!std::isfinite(speed))return false;
        if(speed<=1e-10)return true;
        const double requested=.5*water.density*body.body.drag*body.body.area*
            body.body.submerged()*speed*speed*dt;
        if(!std::isfinite(requested)||requested<0.)return false;
        const auto q=cutGeometry?FaceCoupling::point(body,water,{},relative*(-1./speed),requested,0.,solid,*cutGeometry):
                                  FaceCoupling::point(body,water,{},relative*(-1./speed),requested,0.,solid);
        return q.accepted;
    }
};
struct DynamicAutonomyTrial {
    bool valid{},deferredTurn{},settled{};
    Memory memory{};
    Request request{};
    TailIntent actuator{};
    double budgetBefore{},reservedWork{},actualWork{},refundedWork{};
};
template<class Clearance>
DynamicAutonomyTrial stageDynamicAutonomy(
    const DynamicTail& actor,const LocalWater& water,const FaceMask& solid,
    const Memory& acceptedMemory,std::uint64_t tick,Vec goal,Clearance&& clearance,
    Profile profile=Reef,double yawResponseTime=2.,
    const CutFaceGeometry* cutGeometry=nullptr){
    DynamicAutonomyTrial out;
    if(!jointBodyValid(actor.torso)||!jointBodyValid(actor.tail)||
       !std::isfinite(actor.species.mass)||actor.species.mass<=0.||
       !finite(goal)||!std::isfinite(acceptedMemory.remainingJoules)||
       acceptedMemory.remainingJoules<0.||
       !std::isfinite(yawResponseTime)||yawResponseTime<=0.||
       (cutGeometry&&!cutGeometry->matchesField(water)))return out;
    const auto torsoFlow=cutGeometry?FaceCoupling::sample(water,actor.torso.body.position,solid,*cutGeometry):
                                      FaceCoupling::sample(water,actor.torso.body.position,solid);
    const auto tailFlow=cutGeometry?FaceCoupling::sample(water,actor.tail.body.position,solid,*cutGeometry):
                                     FaceCoupling::sample(water,actor.tail.body.position,solid);
    const Vec forward=scalevr::rotate(actor.torso.orientation,{0,0,-1});
    const double forwardLength=length(Vec{forward.x,0.,forward.z});
    const double yaw=std::atan2(forward.x,-forward.z);
    const Vec position=actor.center();
    const Vec velocity=actor.momentum()/actor.species.mass;
    const Vec current=torsoFlow&&tailFlow?
        (torsoFlow->velocity*actor.torso.body.mass+
         tailFlow->velocity*actor.tail.body.mass)/actor.species.mass:Vec{};
    const Observation observation{tick,position,velocity,current,yaw,
        bool(torsoFlow)&&bool(tailFlow)&&forwardLength>.5&&finite(position)&&
        finite(velocity)&&finite(current)};
    out.budgetBefore=acceptedMemory.remainingJoules;
    out.memory=acceptedMemory;
    out.request=decide(out.memory,profile,actor.species,observation,goal,
        std::forward<Clearance>(clearance));
    if(!out.request.accepted)return {};
    const double effort=out.request.command.effort;
    const double maxYawRate=actor.species.maxYawRate;
    if(!std::isfinite(maxYawRate)||maxYawRate<=0.||
       !std::isfinite(yawResponseTime)||yawResponseTime<=0.)return {};
    const double headingError=std::remainder(out.request.command.desiredYaw-yaw,2*Pi);
    // Course error becomes a bounded desired torso yaw rate. The actual
    // two-body hinge supplies the torque and conserves angular momentum.
    const double desiredOmega=-std::clamp(headingError/yawResponseTime,-maxYawRate,maxYawRate);
    const double measuredOmega=actor.torso.omega().y;
    const double bend=effort>0.?std::clamp((desiredOmega-measuredOmega)/maxYawRate,-1.,1.):0.;
    out.actuator={effort,bend};
    out.reservedWork=out.request.reservedWork;
    out.valid=true;
    return out;
}
// Settle only after the outer physics transaction accepts. A rejected
// scene discards this entire trial, including its memory and reservation.
inline bool settleDynamicAutonomy(DynamicAutonomyTrial& trial,double actualWork){
    if(!trial.valid||trial.settled||!std::isfinite(actualWork)||actualWork<0.||
       actualWork>trial.reservedWork+1e-10*std::max(1.,trial.reservedWork))return false;
    trial.actualWork=actualWork;
    trial.refundedWork=std::max(0.,trial.reservedWork-actualWork);
    trial.memory.remainingJoules=std::min(trial.budgetBefore,
        trial.memory.remainingJoules+trial.refundedWork);
    trial.settled=true;
    return true;
}
}
